//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <boost/asio/any_io_executor.hpp>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "lir/contract/connected_clients.h"

// Every node's connected clients, asked of the node that holds them
// (TODO/2026-12-23-admin-plugin.md, "The clients, from any node").
namespace lir::contract {

class NodeClients {
 public:
  // A list's query string, decoded and otherwise as the administrator sent it.
  // The node asked reads it itself.
  using Query = std::multimap<std::string, std::string>;

  struct One {
    // False when the node did not answer; `client` is then nothing.
    bool answered = false;
    std::optional<ConnectedClientDetail> client;
  };
  enum class Ended {
    ended,
    // The connection had already ended.
    gone,
    // The node was not reached, so nothing was done.
    unreachable,
    // The node did not answer in time: it may have ended it, or may yet.
    unknown,
  };

  virtual ~NodeClients() = default;

  // The nodes in Dannan's roster, this one included, whether or not they can
  // be reached. Waits on nothing. Thread-safe.
  virtual std::vector<std::string> nodes() const = 0;

  // The first `most` of one node's clients that `query` asks for, in its order
  // and after its cursor. Each call below waits for the node no longer than the
  // adapter's deadline, and posts `done` to `executor`, never calling it inline.
  // Nothing when the node did not answer, or could not read the query.
  // Thread-safe.
  virtual void page(std::string node, Query query, size_t most, boost::asio::any_io_executor executor,
                    std::function<void(std::optional<std::vector<ConnectedClient>>)> done) = 0;

  // One connection of one node, with its subscriptions.
  virtual void one(std::string node, std::string connection, boost::asio::any_io_executor executor, std::function<void(One)> done) = 0;

  // Ends one connection of one node, as ConnectedClients::end does.
  virtual void end(std::string node, std::string connection, boost::asio::any_io_executor executor, std::function<void(Ended)> done) = 0;
};

}  // namespace lir::contract
