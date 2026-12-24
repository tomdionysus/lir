//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <boost/asio/any_io_executor.hpp>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "dannan/admin/common.h"
#include "dannan/admin/dannan_routes.h"
#include "dannan/admin/lists.h"
#include "dannan/context.h"
#include "lir/admin/node_routes.h"

// The members /api/v1/cluster lists (TODO/2026-12-23-admin-plugin.md, "Code").
namespace lir::admin {

// Dannan's members in the admin contract's words, so this list and
// /api/v1/dannan/members never disagree: present is up, draining is leaving,
// silent and departed are down. The address is the roster's, and the version is
// the one the node advertises with its figures; each is empty where not known.
class ClusterSource final : public dannan::admin::ListSource<dannan::admin::ClusterMember> {
 public:
  using Members = std::function<std::vector<dannan::admin::DannanMember>()>;
  using Records = std::function<std::vector<dannan::membership::NodeRecord>()>;

  // DannanRoutes::members, Nodes::snapshot's records and Views::figures. Each
  // is asked at every read, and outlives the reads it answers.
  ClusterSource(Members members, Records records, NodeRoutes::Read figures);

  // Thread-safe as the three are. Waits on nothing.
  void read(const dannan::admin::ListQuery& query, size_t most, boost::asio::any_io_executor executor,
            std::function<void(std::optional<std::vector<dannan::admin::ClusterMember>> items, std::string why)> done) override;

 private:
  const dannan::admin::ListSpec<dannan::admin::ClusterMember> _spec = dannan::admin::cluster_spec();
  const Members _members;
  const Records _records;
  const NodeRoutes::Read _figures;
};

}  // namespace lir::admin
