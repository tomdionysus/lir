//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "dannan/admin/lists.h"
#include "lir/contract/connected_clients.h"
#include "lir/contract/node_clients.h"

// The admin API's clients (TODO/2026-12-23-admin-plugin.md, "Routes"): the
// whole cluster's list from any node, one connection, and ending it.
namespace lir::admin {

// A client and the node that holds its connection.
struct ClusterClient {
  std::string node;
  contract::ConnectedClient client;
};

// The list's fields and JSON.
dannan::admin::ListSpec<ClusterClient> client_spec();

// What a node answers for NodeClients::page: the first `most` of `clients`,
// which `node` holds, that `query` asks for. Nothing for a query it cannot
// read. Every node orders by the same `spec`, so the pages merge.
std::optional<std::vector<contract::ConnectedClient>> client_page(const dannan::admin::ListSpec<ClusterClient>& spec, const std::string& node,
                                                                  std::vector<contract::ConnectedClient> clients, const contract::NodeClients::Query& query,
                                                                  size_t most);

// The three routes. It outlives the Api it adds them to, and `clients`
// outlives it.
class ClientRoutes {
 public:
  ClientRoutes(dannan::admin::Api& api, contract::NodeClients& clients);
  ClientRoutes(const ClientRoutes&) = delete;
  ClientRoutes& operator=(const ClientRoutes&) = delete;

 private:
  const dannan::admin::ListSpec<ClusterClient> _spec = client_spec();
};

}  // namespace lir::admin
