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
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "lir/contract/connected_clients.h"

namespace lir::broker {

class Link;

// The clients connected to this node: each link enters itself once its
// CONNECT is accepted and leaves when it closes. It keeps no link alive, and
// outlives them all. Thread-safe.
class ClientRegistry final : public contract::ConnectedClients {
 public:
  std::vector<contract::ConnectedClient> all() const override;
  void one(std::string connection, boost::asio::any_io_executor executor, std::function<void(std::optional<contract::ConnectedClientDetail>)> done) override;
  void end(std::string connection, boost::asio::any_io_executor executor, std::function<void(bool)> done) override;

  // The link's side. Enters `client` and returns the connection's name, which
  // is random, so that a node started again repeats none either. `link` is
  // reached on `strand` only.
  std::string joined(contract::ConnectedClient client, std::weak_ptr<Link> link, boost::asio::any_io_executor strand);
  // How many subscriptions the connection has been granted and still holds.
  void subscriptions(const std::string& connection, size_t count);
  void left(const std::string& connection);

 private:
  struct Entry {
    contract::ConnectedClient client;
    std::weak_ptr<Link> link;
    boost::asio::any_io_executor strand;
  };
  std::optional<Entry> find(const std::string& connection) const;

  // Never held while a link is called.
  mutable std::mutex _mutex;
  // By connection; guarded by _mutex.
  std::map<std::string, Entry> _entries;
};

}  // namespace lir::broker
