//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The cluster's members as the admin API lists them
// (TODO/2026-12-23-admin-plugin.md, "Code").

#include <gtest/gtest.h>

#include <boost/asio/post.hpp>
#include <memory>
#include <string>
#include <vector>

#include "dannan/identity/node_id.h"
#include "lir/admin/cluster_source.h"
#include "lir/test/fixtures/admin_server.h"

namespace lir::admin {
namespace {

namespace json = dannan::json;
using dannan::admin::ClusterMember;

dannan::identity::NodeId node(uint8_t last) {
  dannan::identity::NodeId id{};
  id.bytes.back() = last;
  return id;
}
std::string id(uint8_t last) { return dannan::identity::to_string(node(last)); }

struct AdminCluster : ::testing::Test {
  void member(uint8_t last, const std::string& state) {
    dannan::admin::DannanMember out;
    out.id = id(last);
    out.state = state;
    members.push_back(out);
  }
  void record(uint8_t last, const std::string& host, uint16_t port) {
    dannan::membership::NodeRecord out;
    out.id = node(last);
    out.host = host;
    out.port = port;
    records.push_back(out);
  }

  std::vector<dannan::admin::DannanMember> members;
  std::vector<dannan::membership::NodeRecord> records;
  system::ClusterFigures figures;
  ClusterSource source{[this] { return members; }, [this] { return records; },
                       [this](boost::asio::any_io_executor executor, std::function<void(system::ClusterFigures)> done) {
                         boost::asio::post(executor, [done = std::move(done), out = figures] { done(out); });
                       }};
  const dannan::admin::ListSpec<ClusterMember> spec = dannan::admin::cluster_spec();
  test::AdminServer server{[this](dannan::admin::Api& api) { dannan::admin::add_list(api, "/api/v1/cluster", "lir:read", spec, source); }};
};

TEST_F(AdminCluster, AMemberIsShownWithItsAddressAndVersion) {
  member(1, "present");
  member(2, "present");
  record(1, "192.0.2.1", 7000);
  record(2, "2001:db8::2", 7000);
  figures.nodes = {{id(1), 0, 0, {}, "0.4.0"}, {id(2), 0, 0, {}, "0.4.1"}};
  const auto answer = server.ask("GET", "/api/v1/cluster", "reader");
  ASSERT_EQ(answer.status, 200u) << answer.body;
  const auto items = answer.object().at("items").as_array();
  ASSERT_EQ(items.size(), 2u);
  EXPECT_EQ(items.at(0).as_object(), (json::object{{"id", id(1)}, {"address", "192.0.2.1:7000"}, {"state", "up"}, {"version", "0.4.0"}}));
  EXPECT_EQ(items.at(1).as_object(), (json::object{{"id", id(2)}, {"address", "[2001:db8::2]:7000"}, {"state", "up"}, {"version", "0.4.1"}}));
}

// The admin contract's mapping of Dannan's states.
TEST_F(AdminCluster, EachOfDannansStatesHasItsWord) {
  member(1, "present");
  member(2, "draining");
  member(3, "silent");
  member(4, "departed");
  const auto items = server.ask("GET", "/api/v1/cluster", "reader").object().at("items").as_array();
  ASSERT_EQ(items.size(), 4u);
  std::vector<std::string> states;
  for (const auto& item : items) states.emplace_back(item.as_object().at("state").as_string());
  EXPECT_EQ(states, (std::vector<std::string>{"up", "leaving", "down", "down"}));
}

// A member never heard from is still a member.
TEST_F(AdminCluster, AMemberNothingIsKnownOfIsListedWithBothEmpty) {
  member(3, "silent");
  const auto items = server.ask("GET", "/api/v1/cluster", "reader").object().at("items").as_array();
  ASSERT_EQ(items.size(), 1u);
  EXPECT_EQ(items.at(0).as_object(), (json::object{{"id", id(3)}, {"address", ""}, {"state", "down"}, {"version", ""}}));
}

// Known to the roster but not agreed: not the cluster's.
TEST_F(AdminCluster, ANodeThatIsNoMemberIsNotListed) {
  member(1, "present");
  record(1, "192.0.2.1", 7000);
  record(9, "192.0.2.9", 7000);
  figures.nodes = {{id(9), 0, 0, {}, "0.4.0"}};
  EXPECT_EQ(server.ask("GET", "/api/v1/cluster", "reader").object().at("items").as_array().size(), 1u);
}

TEST_F(AdminCluster, TheListIsFilteredAndPagedByTheQuery) {
  for (const uint8_t last : std::initializer_list<uint8_t>{1, 2, 3}) member(last, last == 2 ? "silent" : "present");
  const auto down = server.ask("GET", "/api/v1/cluster?filter%5Bstate%5D=down", "reader").object().at("items").as_array();
  ASSERT_EQ(down.size(), 1u);
  EXPECT_EQ(down.at(0).as_object().at("id").as_string(), id(2));
  const auto first = server.ask("GET", "/api/v1/cluster?limit=2", "reader").object();
  ASSERT_FALSE(first.at("next").is_null());
  const auto rest = server.ask("GET", "/api/v1/cluster?limit=2&cursor=" + std::string(first.at("next").as_string()), "reader").object().at("items").as_array();
  ASSERT_EQ(rest.size(), 1u);
  EXPECT_EQ(rest.at(0).as_object().at("id").as_string(), id(3));
}

}  // namespace
}  // namespace lir::admin
