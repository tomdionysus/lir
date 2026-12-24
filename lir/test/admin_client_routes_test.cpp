//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The admin API's clients (TODO/2026-12-23-admin-plugin.md, "The clients, from
// any node", "Routes" and "Tests, from this design").

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "lir/admin/client_routes.h"
#include "lir/test/fixtures/admin_ports.h"
#include "lir/test/fixtures/admin_server.h"

namespace lir::admin {
namespace {

using contract::NodeClients;
using Names = std::vector<std::string>;

struct AdminClients : ::testing::Test {
  test::FakeNodeClients clients;
  std::unique_ptr<ClientRoutes> routes;
  test::AdminServer server{[this](dannan::admin::Api& api) { routes = std::make_unique<ClientRoutes>(api, clients); }};

  void add(const std::string& node, const std::string& connection, const std::string& client_id, std::vector<contract::ClientFilter> filters = {}) {
    contract::ConnectedClientDetail out;
    out.client = {connection, client_id, "192.0.2.9:50000", "tcp", "5.0", 1793600000000, 0};
    out.filters = std::move(filters);
    clients.held[node].add(std::move(out));
  }
  void three_nodes() {
    add("node-a", "1", "d");
    add("node-a", "2", "a", {{"x", 0}, {"y", 1}});
    add("node-b", "1", "b");
    add("node-b", "2", "f", {{"x", 0}});
    add("node-c", "1", "c");
    add("node-c", "2", "e", {{"x", 0}});
  }
  dannan::json::object list(const std::string& query) {
    const auto answer = server.ask("GET", "/api/v1/clients?" + query, "reader");
    EXPECT_EQ(answer.status, 200u) << answer.body;
    return answer.object();
  }
  static Names names(const dannan::json::object& page) {
    Names out;
    for (const auto& item : page.at("items").as_array()) out.emplace_back(item.as_object().at("client_id").as_string());
    return out;
  }
  static Names unanswered(const dannan::json::object& page) {
    Names out;
    for (const auto& node : page.at("unanswered").as_array()) out.emplace_back(node.as_string());
    return out;
  }
  static std::string cursor(const dannan::json::object& page) { return "&cursor=" + std::string(page.at("next").as_string()); }

  // The list read to its end, two to a page.
  Names whole(const std::string& query) {
    Names out;
    std::string next;
    // Bounded, so a cursor that never ends fails instead of hanging.
    for (size_t pages = 0; pages < 100; ++pages) {
      const auto page = list("limit=2" + query + next);
      const auto some = names(page);
      EXPECT_LE(some.size(), 2u);
      EXPECT_EQ(unanswered(page), Names{});
      out.insert(out.end(), some.begin(), some.end());
      if (page.at("next").is_null()) return out;
      next = cursor(page);
    }
    ADD_FAILURE() << "the list never ended";
    return out;
  }
};

const std::string b_1 = "/api/v1/clients/node-b_1";
const std::string b_1_tag = "\"node-b_1\"";

TEST_F(AdminClients, EveryNodesClientsAreListedInOneOrder) {
  three_nodes();
  EXPECT_EQ(whole(""), (Names{"a", "b", "c", "d", "e", "f"}));
  EXPECT_EQ(whole("&sort=-client_id"), (Names{"f", "e", "d", "c", "b", "a"}));
  EXPECT_EQ(whole("&sort=-subscriptions,client_id"), (Names{"a", "e", "f", "b", "c", "d"}));
  EXPECT_EQ(whole("&filter[node]=node-c"), (Names{"c", "e"}));
}

TEST_F(AdminClients, OneClientIdOnTwoNodesIsTwoConnections) {
  add("node-a", "1", "same");
  add("node-b", "1", "same");
  add("node-c", "1", "same");
  EXPECT_EQ(whole(""), (Names{"same", "same", "same"}));
}

TEST_F(AdminClients, ANodeIsAskedForNoMoreThanThePageNeeds) {
  three_nodes();
  list("limit=2");
  EXPECT_EQ(clients.largest_page, 3u);
}

TEST_F(AdminClients, ANodeThatDoesNotAnswerIsNamed) {
  three_nodes();
  clients.silent = {"node-b"};
  const auto page = list("");
  EXPECT_EQ(names(page), (Names{"a", "c", "d", "e"}));
  EXPECT_EQ(unanswered(page), Names{"node-b"});
}

TEST_F(AdminClients, ANodeLostBetweenTwoPagesLosesNoOthersClients) {
  three_nodes();
  const auto first = list("limit=2");
  EXPECT_EQ(names(first), (Names{"a", "b"}));
  // The page ended on a client of the node that goes.
  clients.silent = {"node-b"};
  const auto second = list("limit=10" + cursor(first));
  EXPECT_EQ(names(second), (Names{"c", "d", "e"}));
  EXPECT_EQ(unanswered(second), Names{"node-b"});
  EXPECT_TRUE(second.at("next").is_null());
}

TEST_F(AdminClients, AMalformedQueryIsRefused) {
  three_nodes();
  for (const auto* query : {"sort=nothing", "limit=0", "cursor=x"}) {
    const auto answer = server.ask("GET", std::string("/api/v1/clients?") + query, "reader");
    EXPECT_EQ(answer.status, 400u) << query;
    EXPECT_EQ(answer.code(), "invalid") << query;
  }
}

TEST_F(AdminClients, OneConnectionIsShownWithItsSubscriptions) {
  add("node-b", "1", "meter", {{"home/#", 1}});
  dannan::json::object expected{{"id", "node-b_1"},
                                {"client_id", "meter"},
                                {"node", "node-b"},
                                {"address", "192.0.2.9:50000"},
                                {"transport", "tcp"},
                                {"protocol", "5.0"},
                                {"connected_unix_ms", 1793600000000},
                                {"subscriptions", 1}};
  EXPECT_EQ(list("").at("items").as_array().at(0).as_object(), expected);
  const auto answer = server.ask("GET", b_1, "reader");
  ASSERT_EQ(answer.status, 200u) << answer.body;
  EXPECT_EQ(answer.etag, b_1_tag);
  expected["filters"] = dannan::json::array{dannan::json::object{{"filter", "home/#"}, {"qos", 1}}};
  EXPECT_EQ(answer.object(), expected);
}

TEST_F(AdminClients, AConnectionThatIsNotThereIsNotFound) {
  three_nodes();
  // No such connection, no such node, and no connection named.
  for (const auto* id : {"node-b_9", "node-z_1", "node-b", "node-b_"})
    EXPECT_EQ(server.ask("GET", std::string("/api/v1/clients/") + id, "reader").status, 404u) << id;
}

TEST_F(AdminClients, AConnectionOnAnotherNodeIsEnded) {
  three_nodes();
  EXPECT_EQ(server.ask("DELETE", b_1, "ender", b_1_tag).status, 204u);
  EXPECT_FALSE(clients.held.at("node-b").clients.contains("1"));
  EXPECT_EQ(whole(""), (Names{"a", "c", "d", "e", "f"}));
  EXPECT_EQ(server.ask("DELETE", b_1, "ender", b_1_tag).status, 404u);
}

TEST_F(AdminClients, AStaleTagEndsNothing) {
  three_nodes();
  EXPECT_EQ(server.ask("DELETE", b_1, "ender", "\"node-b_0\"").status, 412u);
  EXPECT_EQ(server.ask("DELETE", b_1, "ender").status, 428u);
  EXPECT_TRUE(clients.held.at("node-b").clients.contains("1"));
}

TEST_F(AdminClients, AnEndThatWasNotConfirmedIsNotSaidToBe) {
  three_nodes();
  clients.silent = {"node-b"};
  EXPECT_EQ(server.ask("GET", b_1, "reader").code(), "unavailable");
  EXPECT_EQ(server.ask("DELETE", b_1, "ender", b_1_tag).code(), "unavailable");
  clients.when_silent = NodeClients::Ended::unknown;
  EXPECT_EQ(server.ask("DELETE", b_1, "ender", b_1_tag).code(), "timed_out");
}

TEST_F(AdminClients, EveryRouteAsksForACredentialAndItsScope) {
  three_nodes();
  const std::vector<std::pair<std::string, std::string>> all{{"GET", "/api/v1/clients"}, {"GET", b_1}, {"DELETE", b_1}};
  for (const auto& [method, target] : all) {
    EXPECT_EQ(server.ask(method, target, "").status, 401u) << method << " " << target;
    EXPECT_EQ(server.ask(method, target, "other", b_1_tag).status, 403u) << method << " " << target;
  }
  EXPECT_EQ(server.ask("DELETE", b_1, "reader", b_1_tag).status, 403u);
  EXPECT_EQ(server.ask("DELETE", b_1, "clearer", b_1_tag).status, 403u);
  EXPECT_TRUE(clients.held.at("node-b").clients.contains("1"));
}

}  // namespace
}  // namespace lir::admin
