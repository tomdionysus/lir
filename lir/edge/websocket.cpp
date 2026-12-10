//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "lir/edge/websocket.h"

#include <boost/asio/buffer.hpp>
#include <boost/asio/post.hpp>
#include <boost/beast/core/flat_buffer.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/websocket.hpp>
#include <deque>
#include <span>
#include <string>
#include <utility>

#include "dannan/listen/beast.h"
#include "lir/edge/edge.h"

namespace lir::edge {

namespace beast = boost::beast;
namespace http = beast::http;
namespace websocket = beast::websocket;

namespace {

// The most read of a message at once.
constexpr size_t read_piece = 16 * 1024;

// The subprotocol to answer with, from the comma-separated list offered;
// empty for neither of MQTT's.
std::string choose(std::string_view offered) {
  bool mqtt31 = false;
  while (!offered.empty()) {
    const auto comma = offered.find(',');
    auto item = offered.substr(0, comma);
    while (!item.empty() && (item.front() == ' ' || item.front() == '\t')) item.remove_prefix(1);
    while (!item.empty() && (item.back() == ' ' || item.back() == '\t')) item.remove_suffix(1);
    if (item == mqtt_subprotocol) return std::string(mqtt_subprotocol);
    if (item == mqtt31_subprotocol) mqtt31 = true;
    if (comma == std::string_view::npos) break;
    offered.remove_prefix(comma + 1);
  }
  return mqtt31 ? std::string(mqtt31_subprotocol) : std::string();
}

// One WebSocket client: the handshake, then its link fed each binary
// message and answering through it. Everything on the stream's strand.
class Session final : public contract::Connection, public std::enable_shared_from_this<Session> {
 public:
  Session(std::shared_ptr<void> serving, std::shared_ptr<dannan::listen::Stream> stream, dannan::Time& time, WebSocketLimits limits)
      : _serving(std::move(serving)), _stream(std::move(stream)), _ws(*_stream), _time(time), _limits(limits), _peer(endpoint_string(_stream->peer())) {}

  void start(MakeLink make) {
    _make = std::move(make);
    after(_limits.handshake_deadline, [](Session& late) {
      if (late._make) late.abandon();
    });
    http::async_read(*_stream, _buffer, _request, [self = shared_from_this()](beast::error_code error, std::size_t) { self->on_request(error); });
  }

  void send(mqtt::Bytes bytes) override {
    if (_closing) return;
    // A reader too slow for what it is sent: the read ends, and the link with it.
    if (_outbound_bytes + bytes.size() > _limits.outbound_bound) return abandon();
    _outbound_bytes += bytes.size();
    _outbound.push_back(std::move(bytes));
    if (!_writing) write_next();
  }
  void close() override {
    if (_closing) return;
    _closing = true;
    // What is queued and the closing handshake both wait on the client.
    after(_limits.close_bound, [](Session& late) { late.abandon(); });
    if (!_writing) shut();
  }
  std::string peer() const override { return _peer; }
  std::optional<contract::ClientCertificate> certificate() const override {
    const auto& presented = _stream->client_certificate();
    if (!presented || !presented->verified) return std::nullopt;
    return contract::ClientCertificate{presented->subject, presented->thumbprint};
  }
  std::string transport() const override { return _stream->is_tls() ? "wss" : "ws"; }

 private:
  void on_request(beast::error_code error) {
    if (error || !websocket::is_upgrade(_request)) return finish();
    const auto chosen = choose(_request[http::field::sec_websocket_protocol]);
    if (chosen.empty()) return finish();
    _ws.binary(true);
    // No bound on a message: it is fed to the link in pieces, and the link
    // bounds a packet.
    _ws.read_message_max(0);
    _ws.set_option(
        websocket::stream_base::decorator([chosen](websocket::response_type& response) { response.set(http::field::sec_websocket_protocol, chosen); }));
    _ws.async_accept(_request, [self = shared_from_this()](beast::error_code accepted) { self->on_accept(accepted); });
  }

  void on_accept(beast::error_code error) {
    if (error || _closing) return finish();
    _link = std::exchange(_make, {})(shared_from_this());
    read();
  }

  void read() {
    _ws.async_read_some(_message, read_piece, [self = shared_from_this()](beast::error_code error, std::size_t) { self->on_read(error); });
  }

  void on_read(beast::error_code error) {
    // The client went, or sent other than a binary message [MQTT-6.0.0-1].
    if (error || !_ws.got_binary()) return end();
    const auto data = _message.cdata();
    _link->receive(std::span<const uint8_t>(static_cast<const uint8_t*>(data.data()), data.size()));
    _message.consume(_message.size());
    // Closed by the link, or failed under it.
    if (_closing) return end();
    read();
  }

  // The link drops what it holds; then the connection, once.
  void end() {
    if (_link) _link->closed();
    _link.reset();
    close();
  }

  void write_next() {
    if (_outbound.empty()) {
      _writing = false;
      if (_closing) shut();
      return;
    }
    _writing = true;
    auto bytes = std::make_shared<mqtt::Bytes>(std::move(_outbound.front()));
    _outbound.pop_front();
    _ws.async_write(boost::asio::buffer(*bytes), [self = shared_from_this(), bytes](beast::error_code error, std::size_t) {
      self->_outbound_bytes -= bytes->size();
      if (error) {
        self->_writing = false;
        return self->abandon();
      }
      self->write_next();
    });
  }

  // The closing handshake, then the stream (within its close bound).
  void shut() {
    if (_shut) return;
    _shut = true;
    if (!_ws.is_open()) return finish();
    _ws.async_close(websocket::close_code::normal, [self = shared_from_this()](beast::error_code) { self->finish(); });
  }

  // The stream's close, within the listener's close bound; once.
  void finish() {
    if (std::exchange(_finished, true)) return;
    _closing = true;
    _stream->close();
  }

  // At once, dropping what is queued. A read in progress ends, and tells the
  // link.
  void abandon() {
    if (std::exchange(_finished, true)) return;
    _closing = true;
    for (const auto& bytes : _outbound) _outbound_bytes -= bytes.size();
    _outbound.clear();
    _stream->abort();
  }

  void after(std::chrono::milliseconds delay, void (*fn)(Session&)) {
    _time.after(delay, [weak = weak_from_this(), strand = _stream->get_executor(), fn] {
      boost::asio::post(strand, [weak, fn] {
        if (auto self = weak.lock()) fn(*self);
      });
    });
  }

  // First, so destroyed last.
  std::shared_ptr<void> _serving;
  std::shared_ptr<dannan::listen::Stream> _stream;
  websocket::stream<dannan::listen::Stream&> _ws;
  dannan::Time& _time;
  const WebSocketLimits _limits;
  const std::string _peer;
  MakeLink _make;
  std::shared_ptr<broker::Link> _link;
  beast::flat_buffer _buffer;
  http::request<http::string_body> _request;
  beast::flat_buffer _message;
  std::deque<mqtt::Bytes> _outbound;
  // Queued and being written.
  size_t _outbound_bytes = 0;
  bool _writing = false;
  bool _closing = false;
  bool _shut = false;
  bool _finished = false;
};

}  // namespace

void serve_websocket(std::shared_ptr<void> serving, std::shared_ptr<dannan::listen::Stream> stream, dannan::Time& time, WebSocketLimits limits, MakeLink make) {
  std::make_shared<Session>(std::move(serving), std::move(stream), time, limits)->start(std::move(make));
}

}  // namespace lir::edge
