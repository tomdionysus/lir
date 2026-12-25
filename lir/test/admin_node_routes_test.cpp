//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The admin API's nodes (TODO/2026-12-23-admin-plugin.md, "Routes").

#include <gtest/gtest.h>

#include <boost/asio/post.hpp>
#include <memory>
#include <string>

#include "lir/admin/node_routes.h"
#include "lir/test/fixtures/admin_server.h"

namespace lir::admin {
namespace {

namespace json = dannan::json;

struct AdminNodes : ::testing::Test {
  system::ClusterFigures figures;
  std::unique_ptr<NodeRoutes> routes;
  test::AdminServer server{[this](dannan::admin::Api& api) {
    routes = std::make_unique<NodeRoutes>(api, [this](boost::asio::any_io_executor executor, std::function<void(system::ClusterFigures)> done) {
      boost::asio::post(executor, [done = std::move(done), out = figures] { done(out); });
    });
  }};
};

TEST_F(AdminNodes, EachNodeIsShownWithItsFiguresAndLimits) {
  figures.nodes = {{"node-a", 2, 1.5, {{"maximum_qos", 1}}, "", 3, 0}, {"node-b", 0, 0.5, {{"maximum_qos", 1}}}};
  const auto answer = server.ask("GET", "/api/v1/nodes", "reader");
  ASSERT_EQ(answer.status, 200u) << answer.body;
  const auto page = answer.object();
  ASSERT_EQ(page.at("items").as_array().size(), 2u);
  EXPECT_EQ(page.at("items").as_array().at(0).as_object(), (json::object{{"id", "node-a"},
                                                                         {"connections", 2},
                                                                         {"published_per_second", 1.5},
                                                                         {"retained_not_yet_safe", 3},
                                                                         {"client_ids_not_yet_safe", 0},
                                                                         {"limits", json::object{{"maximum_qos", 1}}}}));
  // A node that does not say is not said to have none.
  const auto& silent = page.at("items").as_array().at(1).as_object();
  EXPECT_TRUE(silent.at("retained_not_yet_safe").is_null());
  EXPECT_TRUE(silent.at("client_ids_not_yet_safe").is_null());
  EXPECT_TRUE(page.at("next").is_null());
  EXPECT_TRUE(page.at("limits_agree").as_bool());
}

// A page that holds one of the nodes still says that the others differ.
TEST_F(AdminNodes, ADisagreementIsSaidOnEveryPage) {
  figures.nodes = {{"node-a", 2, 1.5, {{"maximum_qos", 1}}}, {"node-b", 0, 0.5, {{"maximum_qos", 0}}}};
  figures.limits_agree = false;
  const auto page = server.ask("GET", "/api/v1/nodes?limit=1&sort=connections", "reader").object();
  ASSERT_EQ(page.at("items").as_array().size(), 1u);
  EXPECT_EQ(page.at("items").as_array().at(0).as_object().at("id").as_string(), "node-b");
  EXPECT_FALSE(page.at("next").is_null());
  EXPECT_FALSE(page.at("limits_agree").as_bool());
}

TEST_F(AdminNodes, TheRouteAsksForACredentialItsScopeAndAGoodQuery) {
  EXPECT_EQ(server.ask("GET", "/api/v1/nodes", "").status, 401u);
  EXPECT_EQ(server.ask("GET", "/api/v1/nodes", "other").status, 403u);
  EXPECT_EQ(server.ask("GET", "/api/v1/nodes?sort=limits", "reader").status, 400u);
}

}  // namespace
}  // namespace lir::admin
