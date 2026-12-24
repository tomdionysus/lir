//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "dannan/context.h"
#include "lir/admin/client_routes.h"
#include "lir/contract/connected_clients.h"
#include "lir/contract/node_clients.h"

namespace lir::admin {

// The calls' message types. A layout never changes under its name: another
// layout is another name.
struct ClientCallTypes {
  dannan::net::MessageType page;
  dannan::net::MessageType page_reply;
  dannan::net::MessageType one;
  dannan::net::MessageType one_reply;
  dannan::net::MessageType end;
  dannan::net::MessageType end_reply;
};

// Registers them, on every node and before it starts, whether or not the node
// serves administrators itself.
ClientCallTypes register_client_calls(dannan::Routes& routes);

// Every node's clients, over Dannan's calls: answers the other nodes for
// `local`, this node's, and asks them for theirs. A node Dannan does not hear
// from is not asked. `context` and `local` outlive it.
class NodeClientCalls final : public contract::NodeClients {
 public:
  // `deadline` bounds each call to another node.
  NodeClientCalls(dannan::Context& context, const ClientCallTypes& types, contract::ConnectedClients& local, std::chrono::milliseconds deadline);
  // Waits for the handlers now running. An answer still awaited is given all
  // the same.
  ~NodeClientCalls() override;
  NodeClientCalls(const NodeClientCalls&) = delete;
  NodeClientCalls& operator=(const NodeClientCalls&) = delete;

  std::vector<std::string> nodes() const override;
  void page(std::string node, Query query, size_t most, boost::asio::any_io_executor executor,
            std::function<void(std::optional<std::vector<contract::ConnectedClient>>)> done) override;
  void one(std::string node, std::string connection, boost::asio::any_io_executor executor, std::function<void(One)> done) override;
  void end(std::string node, std::string connection, boost::asio::any_io_executor executor, std::function<void(Ended)> done) override;

 private:
  void bind();
  std::string self() const;
  // The node's record while Dannan hears from it.
  std::optional<dannan::membership::NodeRecord> active(const std::string& node) const;

  dannan::Context& _context;
  const ClientCallTypes _types;
  contract::ConnectedClients& _local;
  const std::chrono::milliseconds _deadline;
  const dannan::admin::ListSpec<ClusterClient> _spec = client_spec();
};

}  // namespace lir::admin
