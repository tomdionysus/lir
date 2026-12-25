//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <atomic>
#include <boost/asio/any_io_executor.hpp>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "dannan/context.h"
#include "dannan/listen/listener.h"
#include "dannan/listen/stream.h"
#include "dannan/status/log.h"
#include "lir/broker/client_registry.h"
#include "lir/broker/delivery.h"
#include "lir/broker/link.h"
#include "lir/broker/seats.h"
#include "lir/contract/authenticator.h"
#include "lir/contract/connection.h"
#include "lir/edge/websocket.h"
#include "lir/system/views.h"

// The MQTT edge of one node (the rewrite's design, "Connection"): each stream
// Dannan's listener accepts is one client, served by a broker::Link. The
// listener is Dannan's (accept, TLS, limits, the bounded close, a stream in
// memory inside the simulation's world); the edge only reads what arrives
// into the link and gives the link the stream to answer through. Lir keeps no
// socket of its own.
namespace lir::edge {

// A Dannan stream as the contract's Connection.
class StreamConnection final : public contract::Connection {
 public:
  explicit StreamConnection(std::shared_ptr<dannan::listen::Stream> stream);

  void send(mqtt::Bytes bytes) override;
  void close() override;
  std::string peer() const override;
  // Only a certificate whose chain the listener verified.
  std::optional<contract::ClientCertificate> certificate() const override;
  // The stream's: "tcp", "tls", or "memory" inside a test.
  std::string transport() const override;

 private:
  std::shared_ptr<dannan::listen::Stream> _stream;
  std::string _peer;
  std::atomic<bool> _closed{false};
};

// "host:port", an IPv6 host in brackets.
std::string endpoint_string(const boost::asio::ip::tcp::endpoint& endpoint);

// The most clients one node serves at once, unless it is told.
inline constexpr size_t default_connections = 10000;

class Edge {
 public:
  // `delivery`, `retained`, `client_ids`, `authenticator` and `time` outlive
  // every stream served. `logger` is each link's.
  // `views` and `clients`, when given, outlive every stream too
  // (broker::Link::create).
  // `connections` is the most clients served at once, over every listener.
  Edge(broker::Delivery& delivery, contract::Retained& retained, contract::ClientIds& client_ids, contract::Authenticator& authenticator, dannan::Time& time,
       dannan::status::ScopedLogger logger, broker::Link::Limits limits = {}, system::Views* views = nullptr, size_t connections = default_connections,
       broker::ClientRegistry* clients = nullptr);
  Edge(const Edge&) = delete;
  Edge& operator=(const Edge&) = delete;

  // The listener's Accepted: `listener.start(executor, edge.accepted())`.
  // Each stream must be on a strand of its own (the listener's
  // strand_per_stream, its default), which becomes its link's.
  dannan::listen::StreamListener::Accepted accepted();
  void serve(std::shared_ptr<dannan::listen::Stream> stream);
  // The same for a listener of MQTT over WebSocket (edge/websocket.h).
  dannan::listen::StreamListener::Accepted accepted_websocket(WebSocketLimits limits = {});

  // Counts as a stream served until the last copy is destroyed. What serves
  // a stream holds one and destroys it after its link. May outlive the edge.
  std::shared_ptr<void> serving();
  // `done` posted to `executor` once nothing is served: the last link is
  // closed and gone, so what they all refer to may go too. A listener says
  // only that its streams have closed, which a link learns from a completion
  // that may still be queued. Each caller is told; from any thread.
  void when_idle(boost::asio::any_io_executor executor, std::function<void()> done);

 private:
  // Shared with every serving(), so one may outlive the edge.
  struct Serving {
    void left();
    std::mutex mutex;
    size_t streams = 0;
    std::vector<std::function<void()>> idle;
  };

  broker::Delivery& _delivery;
  contract::Retained& _retained;
  contract::ClientIds& _client_ids;
  contract::Authenticator& _authenticator;
  dannan::Time& _time;
  dannan::status::ScopedLogger _logger;
  broker::Link::Limits _limits;
  broker::Seats _seats;
  system::Views* _views;
  broker::ClientRegistry* _clients;
  std::shared_ptr<Serving> _serving = std::make_shared<Serving>();
};

}  // namespace lir::edge
