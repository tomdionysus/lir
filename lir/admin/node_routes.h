//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <boost/asio/any_io_executor.hpp>
#include <functional>

#include "dannan/admin/lists.h"
#include "lir/system/views.h"

// The admin API's nodes (TODO/2026-12-23-admin-plugin.md, "Routes"): each Lir
// node's figures and limits. Limits are shown, never changed.
namespace lir::admin {

// The list's fields and JSON.
dannan::admin::ListSpec<system::NodeFigures> node_spec();

// The one route. It outlives the Api it adds it to.
class NodeRoutes {
 public:
  // The figures this node has, posted to the executor given: Views::figures.
  using Read = std::function<void(boost::asio::any_io_executor, std::function<void(system::ClusterFigures)>)>;

  NodeRoutes(dannan::admin::Api& api, Read read);
  NodeRoutes(const NodeRoutes&) = delete;
  NodeRoutes& operator=(const NodeRoutes&) = delete;

 private:
  const dannan::admin::ListSpec<system::NodeFigures> _spec = node_spec();
  const Read _read;
};

}  // namespace lir::admin
