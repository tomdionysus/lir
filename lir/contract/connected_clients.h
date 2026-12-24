//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <boost/asio/any_io_executor.hpp>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// The MQTT clients connected to this node now, for its administrators
// (TODO/2026-12-23-admin-plugin.md). A node has one, over its own links. The
// other nodes' clients are asked of those nodes, never kept here.
namespace lir::contract {

// One connection. `connection` names it on its node, and is never used again
// for another: a client that reconnects is another connection.
struct ConnectedClient {
  std::string connection;
  std::string client_id;
  std::string address;
  std::string transport;
  // "3.1", "3.1.1" or "5.0".
  std::string protocol;
  int64_t connected_unix_ms = 0;
  size_t subscriptions = 0;
  bool operator==(const ConnectedClient&) const = default;
};

struct ClientFilter {
  std::string filter;
  // The QoS granted.
  uint8_t qos = 0;
  bool operator==(const ClientFilter&) const = default;
};

struct ConnectedClientDetail {
  ConnectedClient client;
  std::vector<ClientFilter> filters;
  bool operator==(const ConnectedClientDetail&) const = default;
};

class ConnectedClients {
 public:
  virtual ~ConnectedClients() = default;

  // Every client whose CONNECT was accepted and whose connection has not
  // ended, in no order. Waits on nothing. Thread-safe.
  virtual std::vector<ConnectedClient> all() const = 0;

  // One connection with its subscriptions: `done` is posted to `executor`,
  // never called inline, with nothing once it has ended. Waits on nothing.
  // Thread-safe.
  virtual void one(std::string connection, boost::asio::any_io_executor executor, std::function<void(std::optional<ConnectedClientDetail>)> done) = 0;

  // Ends one connection as an administrator's act: MQTT 5.0 is sent
  // DISCONNECT 0x98, 3.x is closed. `done` is posted to
  // `executor`, never called inline: true when this call ended it, false when
  // it had already ended. The client may connect again. Waits on nothing.
  // Thread-safe.
  virtual void end(std::string connection, boost::asio::any_io_executor executor, std::function<void(bool)> done) = 0;
};

}  // namespace lir::contract
