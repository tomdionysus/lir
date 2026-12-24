//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "lir/admin/cluster_source.h"

#include <map>
#include <utility>

#include "dannan/identity/node_id.h"
#include "lir/contract/endpoints.h"

namespace lir::admin {

namespace kit = dannan::admin;

namespace {

std::string state_of(const std::string& dannans) {
  if (dannans == "present") return "up";
  if (dannans == "draining") return "leaving";
  return "down";
}

}  // namespace

ClusterSource::ClusterSource(Members members, Records records, NodeRoutes::Read figures)
    : _members(std::move(members)), _records(std::move(records)), _figures(std::move(figures)) {}

void ClusterSource::read(const kit::ListQuery& query, size_t most, boost::asio::any_io_executor executor,
                         std::function<void(std::optional<std::vector<kit::ClusterMember>> items, std::string why)> done) {
  _figures(executor, [this, query, most, executor, done = std::move(done)](system::ClusterFigures figures) mutable {
    std::map<std::string, std::string> versions;
    for (auto& node : figures.nodes) versions[node.node] = std::move(node.version);
    std::map<std::string, std::string> addresses;
    for (const auto& record : _records())
      if (!record.host.empty()) addresses[dannan::identity::to_string(record.id)] = contract::host_port(record.host, record.port);
    std::vector<kit::ClusterMember> out;
    for (const auto& member : _members()) out.push_back({member.id, addresses[member.id], state_of(member.state), versions[member.id]});
    kit::VectorSource<kit::ClusterMember>(_spec, [&out] { return std::move(out); }).read(query, most, std::move(executor), std::move(done));
  });
}

}  // namespace lir::admin
