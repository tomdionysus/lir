//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The admin API's retained messages (TODO/2026-12-23-admin-plugin.md,
// "Routes" and "Tests, from this design").

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "lir/admin/retained_routes.h"
#include "lir/test/fixtures/admin_ports.h"
#include "lir/test/fixtures/admin_server.h"

namespace lir::admin {
namespace {

using contract::RetainedAdmin;
using contract::RetainedEntry;

struct AdminRetained : ::testing::Test {
  test::FakeRetainedAdmin retained;
  std::unique_ptr<RetainedRoutes> routes;
  test::AdminServer server{[this](dannan::admin::Api& api) { routes = std::make_unique<RetainedRoutes>(api, retained); }};

  void put(const std::string& topic, const std::string& payload, const std::string& publisher = "sensor") {
    RetainedEntry entry;
    entry.topic = topic;
    entry.publisher = publisher;
    entry.qos = 1;
    entry.written_unix_ms = 1793600000000;
    retained.put(entry, mqtt::Bytes(payload.begin(), payload.end()));
  }

  // "a/b" cleared, guarded by the version `held` unless it is empty.
  test::AdminServer::Answer clear(const std::string& held) { return server.ask("DELETE", "/api/v1/retained/YS9i", "clearer", held, "If-Held"); }

  // The topics of a list read to its end, `limit` to a page.
  std::vector<std::string> topics(const std::string& query, size_t limit) {
    std::vector<std::string> out;
    std::string cursor;
    // Bounded, so a cursor that never ends fails instead of hanging.
    for (size_t pages = 0; pages < 100; ++pages) {
      const auto answer = server.ask("GET", "/api/v1/retained?limit=" + std::to_string(limit) + query + cursor, "reader");
      EXPECT_EQ(answer.status, 200u) << answer.body;
      if (answer.status != 200) return out;
      const auto page = answer.object();
      const auto& items = page.at("items").as_array();
      EXPECT_LE(items.size(), limit);
      for (const auto& item : items) out.emplace_back(item.as_object().at("topic").as_string());
      if (page.at("next").is_null()) return out;
      cursor = "&cursor=" + std::string(page.at("next").as_string());
    }
    ADD_FAILURE() << "the list never ended";
    return out;
  }
};

// "a/b" in base64url.
const std::string a_b = "/api/v1/retained/YS9i";

TEST_F(AdminRetained, AMessageIsShownWithoutItsPayload) {
  put("a/b", "secret");
  retained.messages.at("a/b").first.expires_unix_ms = 1793800000000;
  const auto answer = server.ask("GET", a_b, "reader");
  ASSERT_EQ(answer.status, 200u) << answer.body;
  EXPECT_EQ(answer.etag, "\"1\"");
  const dannan::json::object expected{{"id", "YS9i"},
                                      {"topic", "a/b"},
                                      {"size", 6},
                                      {"qos", 1},
                                      {"publisher", "sensor"},
                                      {"written_unix_ms", 1793600000000},
                                      {"expires_unix_ms", 1793800000000}};
  EXPECT_EQ(answer.object(), expected);

  const auto list = server.ask("GET", "/api/v1/retained", "reader");
  ASSERT_EQ(list.status, 200u) << list.body;
  EXPECT_EQ(list.object().at("items").as_array().at(0).as_object(), expected);
}

TEST_F(AdminRetained, AMessageThatNeverExpiresSaysNull) {
  put("a/b", "x");
  EXPECT_TRUE(server.ask("GET", a_b, "reader").object().at("expires_unix_ms").is_null());
}

// Not nothing: a size of 0 would be another claim.
TEST_F(AdminRetained, ASizeThatIsNotKnownSaysNull) {
  put("a/b", "x");
  retained.messages.at("a/b").first.size.reset();
  EXPECT_TRUE(server.ask("GET", a_b, "reader").object().at("size").is_null());
  EXPECT_TRUE(server.ask("GET", "/api/v1/retained?sort=size", "reader").object().at("items").as_array().at(0).as_object().at("size").is_null());
}

TEST_F(AdminRetained, ThePayloadNeedsTheAdministratorsScope) {
  put("a/b", "secret");
  const auto refused = server.ask("GET", a_b + "/payload", "clearer");
  EXPECT_EQ(refused.status, 403u);
  EXPECT_EQ(refused.body.find("c2VjcmV0"), std::string::npos);
  const auto answer = server.ask("GET", a_b + "/payload", "admin");
  ASSERT_EQ(answer.status, 200u) << answer.body;
  EXPECT_EQ(answer.object(), (dannan::json::object{{"payload_base64", "c2VjcmV0"}}));
  EXPECT_EQ(answer.etag, "\"1\"");
}

TEST_F(AdminRetained, EveryRouteAsksForACredentialAndItsScope) {
  put("a/b", "x");
  const std::vector<std::pair<std::string, std::string>> all{{"GET", "/api/v1/retained"}, {"GET", a_b}, {"GET", a_b + "/payload"}, {"DELETE", a_b}};
  for (const auto& [method, target] : all) {
    EXPECT_EQ(server.ask(method, target, "").status, 401u) << method << " " << target;
    EXPECT_EQ(server.ask(method, target, "other", "\"1\"").status, 403u) << method << " " << target;
  }
  EXPECT_EQ(server.ask("DELETE", a_b, "reader", "\"1\"").status, 403u);
  EXPECT_EQ(retained.messages.size(), 1u);
}

TEST_F(AdminRetained, AListIsReadWholeInAnyOrder) {
  for (const auto* topic : {"d", "b", "a", "e", "c"}) put(topic, std::string(topic) == "c" ? "longest" : "x");
  EXPECT_EQ(topics("", 2), (std::vector<std::string>{"a", "b", "c", "d", "e"}));
  EXPECT_EQ(topics("&sort=-topic", 2), (std::vector<std::string>{"e", "d", "c", "b", "a"}));
  EXPECT_EQ(topics("&sort=-size,topic", 2), (std::vector<std::string>{"c", "a", "b", "d", "e"}));
}

TEST_F(AdminRetained, AMessageRemovedBetweenTwoPagesDropsNoOther) {
  for (const auto* topic : {"a", "b", "c", "d"}) put(topic, "x");
  const auto first = server.ask("GET", "/api/v1/retained?limit=2", "reader").object();
  retained.messages.erase("b");
  const auto second = server.ask("GET", "/api/v1/retained?limit=2&cursor=" + std::string(first.at("next").as_string()), "reader").object();
  ASSERT_EQ(second.at("items").as_array().size(), 2u);
  EXPECT_EQ(second.at("items").as_array().at(0).as_object().at("topic").as_string(), "c");
  EXPECT_TRUE(second.at("next").is_null());
}

TEST_F(AdminRetained, AListIsSearchedByTopic) {
  for (const auto* topic : {"home/kitchen", "home/hall", "garden"}) put(topic, "x");
  EXPECT_EQ(topics("&q=HOME", 1), (std::vector<std::string>{"home/hall", "home/kitchen"}));
}

TEST_F(AdminRetained, APageInTopicOrderReadsNoMoreThanItNeeds) {
  for (int i = 0; i < 50; ++i) put("t/" + std::to_string(100 + i), "x");
  const auto answer = server.ask("GET", "/api/v1/retained?limit=3", "reader");
  ASSERT_EQ(answer.status, 200u) << answer.body;
  EXPECT_EQ(retained.pages, 1u);
  // The page and the one after it, which says there is a next.
  EXPECT_EQ(retained.largest_page, 4u);
}

TEST_F(AdminRetained, AListThatCannotBeReadIsNotShownAsEmpty) {
  retained.readable = false;
  for (const auto& target : {std::string("/api/v1/retained"), a_b}) {
    const auto answer = server.ask("GET", target, "reader");
    EXPECT_EQ(answer.status, 503u) << target;
    EXPECT_EQ(answer.code(), "unavailable") << target;
  }
}

TEST_F(AdminRetained, AnIdThatNamesNothingIsNotFound) {
  put("a/b", "x");
  // Another topic; not base64url; "a/b" as no encoder writes it.
  for (const auto* id : {"YS9j", "a.b", "YS9i="}) {
    const auto answer = server.ask("GET", std::string("/api/v1/retained/") + id, "reader");
    EXPECT_EQ(answer.status, 404u) << id;
    EXPECT_EQ(answer.code(), "not_found") << id;
  }
}

TEST_F(AdminRetained, AMessageIsClearedAtTheVersionRead) {
  put("a/b", "x");
  const auto read = server.ask("GET", a_b, "clearer");
  EXPECT_EQ(clear(read.etag).status, 204u);
  EXPECT_TRUE(retained.messages.empty());
  EXPECT_EQ(clear(read.etag).status, 404u);
}

// Made on a node that no majority answers: it is not a plain success.
TEST_F(AdminRetained, AClearThatIsNotYetSafeSaysSo) {
  put("a/b", "x");
  const auto read = server.ask("GET", a_b, "clearer");
  retained.removal = RetainedAdmin::Removed::removed_not_yet_safe;
  const auto answer = clear(read.etag);
  EXPECT_EQ(answer.status, 200u);
  EXPECT_EQ(answer.object(), (dannan::json::object{{"not_yet_safe", true}}));
  EXPECT_TRUE(retained.messages.empty());
}

// A retained message is a merged object (the web standard, 1.5): the guard is
// If-Held, checked against what this node holds.
TEST_F(AdminRetained, AMessageRewrittenSinceItWasReadIsNotCleared) {
  put("a/b", "x");
  const auto read = server.ask("GET", a_b, "clearer");
  put("a/b", "y");
  const auto answer = clear(read.etag);
  EXPECT_EQ(answer.status, 412u);
  EXPECT_EQ(answer.code(), "lir.not_held");
  EXPECT_EQ(retained.messages.size(), 1u);
}

// No guard is forced on a merged object: with none, whatever the node holds
// goes, a write that came after the route's own read included.
TEST_F(AdminRetained, AClearWithoutAGuardClearsWhatIsHeld) {
  put("a/b", "x");
  EXPECT_EQ(clear("").status, 204u);
  EXPECT_TRUE(retained.messages.empty());

  put("a/b", "y");
  retained.before_removal = [this] { put("a/b", "z"); };
  EXPECT_EQ(clear("").status, 204u);
  EXPECT_TRUE(retained.messages.empty());
}

// The write that comes between the route's read and its removal, and the
// removal that is not known to have been made.
TEST_F(AdminRetained, ARemovalThatWasNotMadeIsNotSaidToBe) {
  put("a/b", "x");
  const std::vector<std::pair<RetainedAdmin::Removed, std::pair<unsigned, std::string>>> all{
      {RetainedAdmin::Removed::changed, {412, "lir.not_held"}},
      {RetainedAdmin::Removed::failed, {503, "unavailable"}},
      {RetainedAdmin::Removed::unknown, {503, "timed_out"}},
  };
  for (const auto& [removal, expected] : all) {
    retained.removal = removal;
    const auto answer = clear("\"1\"");
    EXPECT_EQ(answer.status, expected.first);
    EXPECT_EQ(answer.code(), expected.second);
  }
}

}  // namespace
}  // namespace lir::admin
