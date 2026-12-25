//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "lir/edge/edge.h"

#include <array>
#include <atomic>
#include <boost/asio/buffer.hpp>
#include <boost/asio/post.hpp>
#include <span>
#include <utility>

namespace lir::edge {

namespace {

// Reads a stream into its link until either ends. Runs on the stream's
// strand, which is the link's.
class Reader : public std::enable_shared_from_this<Reader> {
 public:
  Reader(std::shared_ptr<void> serving, std::shared_ptr<dannan::listen::Stream> stream, std::shared_ptr<contract::Connection> connection,
         std::shared_ptr<broker::Link> link)
      : _serving(std::move(serving)), _stream(std::move(stream)), _connection(std::move(connection)), _link(std::move(link)) {}

  void read() {
    _stream->async_read_some(boost::asio::buffer(_buffer), [self = shared_from_this()](boost::system::error_code error, std::size_t bytes) {
      if (bytes > 0) self->_link->receive(std::span<const uint8_t>(self->_buffer.data(), bytes));
      if (error) {
        // The peer went, the link closed it, or the listener did: either way
        // the link drops what it holds, and the stream is closed once.
        self->_link->closed();
        self->_connection->close();
        return;
      }
      self->read();
    });
  }

 private:
  // First, so destroyed last: the edge counts this stream until its link is gone.
  std::shared_ptr<void> _serving;
  std::shared_ptr<dannan::listen::Stream> _stream;
  std::shared_ptr<contract::Connection> _connection;
  std::shared_ptr<broker::Link> _link;
  std::array<uint8_t, 16 * 1024> _buffer{};
};

}  // namespace

std::string endpoint_string(const boost::asio::ip::tcp::endpoint& endpoint) {
  const auto address = endpoint.address();
  const auto host = address.is_v6() ? "[" + address.to_string() + "]" : address.to_string();
  return host + ":" + std::to_string(endpoint.port());
}

StreamConnection::StreamConnection(std::shared_ptr<dannan::listen::Stream> stream) : _stream(std::move(stream)), _peer(endpoint_string(_stream->peer())) {}

void StreamConnection::send(mqtt::Bytes bytes) { _stream->send(std::string(bytes.begin(), bytes.end())); }

void StreamConnection::close() {
  // The contract's close is idempotent; the stream's is once.
  if (!_closed.exchange(true)) _stream->close();
}

std::string StreamConnection::peer() const { return _peer; }

std::optional<contract::ClientCertificate> StreamConnection::certificate() const {
  const auto& presented = _stream->client_certificate();
  if (!presented || !presented->verified) return std::nullopt;
  return contract::ClientCertificate{presented->subject, presented->thumbprint};
}

std::string StreamConnection::transport() const { return _stream->transport(); }

Edge::Edge(broker::Delivery& delivery, contract::Retained& retained, contract::ClientIds& client_ids, contract::Authenticator& authenticator,
           dannan::Time& time, dannan::status::ScopedLogger logger, broker::Link::Limits limits, system::Views* views, size_t connections,
           broker::ClientRegistry* clients)
    : _delivery(delivery),
      _retained(retained),
      _client_ids(client_ids),
      _authenticator(authenticator),
      _time(time),
      _logger(std::move(logger)),
      _limits(limits),
      _seats(connections),
      _views(views),
      _clients(clients) {}

dannan::listen::StreamListener::Accepted Edge::accepted() {
  return [this](std::shared_ptr<dannan::listen::Stream> stream) { serve(std::move(stream)); };
}

dannan::listen::StreamListener::Accepted Edge::accepted_websocket(WebSocketLimits limits) {
  return [this, limits](std::shared_ptr<dannan::listen::Stream> stream) {
    auto strand = stream->get_executor();
    serve_websocket(serving(), std::move(stream), _time, limits, [this, strand](std::shared_ptr<contract::Connection> connection) {
      return broker::Link::create(strand, _delivery, _retained, _client_ids, _seats, _authenticator, _time, std::move(connection), _logger, _limits, _views,
                                  _clients);
    });
  };
}

void Edge::serve(std::shared_ptr<dannan::listen::Stream> stream) {
  auto connection = std::make_shared<StreamConnection>(stream);
  auto link = broker::Link::create(stream->get_executor(), _delivery, _retained, _client_ids, _seats, _authenticator, _time, connection, _logger, _limits,
                                   _views, _clients);
  std::make_shared<Reader>(serving(), std::move(stream), std::move(connection), std::move(link))->read();
}

void Edge::when_idle(boost::asio::any_io_executor executor, std::function<void()> done) {
  auto post = [executor = std::move(executor), done = std::move(done)] { boost::asio::post(executor, done); };
  {
    std::lock_guard lock(_serving->mutex);
    if (_serving->streams > 0) {
      _serving->idle.push_back(std::move(post));
      return;
    }
  }
  post();
}

std::shared_ptr<void> Edge::serving() {
  {
    std::lock_guard lock(_serving->mutex);
    ++_serving->streams;
  }
  return std::shared_ptr<void>(nullptr, [serving = _serving](void*) { serving->left(); });
}

void Edge::Serving::left() {
  std::vector<std::function<void()>> tell;
  {
    std::lock_guard lock(mutex);
    if (--streams == 0) tell = std::exchange(idle, {});
  }
  for (const auto& post : tell) post();
}

}  // namespace lir::edge
