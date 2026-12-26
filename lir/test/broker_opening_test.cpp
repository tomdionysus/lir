//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include <gtest/gtest.h>

#include <deque>
#include <map>
#include <optional>

#include "lir/broker/opening.h"
#include "lir/test/fixtures/cluster.h"

// A node's spaces are opened in order and tried until they open, so a node
// that waits to be founded, or whose store cannot be read yet, stays up.
namespace lir::broker {
namespace {

using namespace std::chrono_literals;

dagda::SpaceOpened refused(std::string why) {
  dagda::SpaceOpened out;
  out.why = std::move(why);
  return out;
}

dagda::SpaceOpened accepted() {
  dagda::SpaceOpened out;
  out.opened = true;
  return out;
}

struct Opens {
  explicit Opens(const std::vector<std::string>& names) {
    for (const auto& name : names) spaces.push_back({name, [this, name](auto done) { answer(name, done); }});
  }
  void answer(const std::string& name, const std::function<void(dagda::SpaceOpened)>& done) {
    asked.push_back(name);
    auto& left = answers[name];
    if (left.empty()) return done(accepted());
    auto next = std::move(left.front());
    left.pop_front();
    done(std::move(next));
  }
  Opening::Told told() {
    return {[this](const std::string& why) { waited.push_back(why); }, [this] { ++opened; }};
  }

  std::vector<Opening::Space> spaces;
  // What each space answers, in turn; past them, that it is open.
  std::map<std::string, std::deque<dagda::SpaceOpened>> answers;
  std::vector<std::string> asked;
  std::vector<std::string> waited;
  size_t opened = 0;
};

struct OneNode : test::Cluster {
  OneNode() : test::Cluster(1) {}
  bool until(const std::function<bool()>& done) { return world.run_until(done, test::max_steps); }
  dannan::Time& time() { return nodes.node(0).context().time(); }
};

TEST(Opening, OpensEachInOrder) {
  OneNode node;
  Opens opens({"retained", "clients"});
  Opening opening(opens.spaces, node.time(), node.world.io.get_executor(), 1s, opens.told());
  opening.start();
  ASSERT_TRUE(node.until([&] { return opens.opened == 1; }));
  EXPECT_EQ(opens.asked, (std::vector<std::string>{"retained", "clients"}));
  EXPECT_TRUE(opens.waited.empty());
}

// The client ids' space comes last, and a CONNECT is refused until it is
// open, so none is taken before every space is.
TEST(Opening, OneThatDoesNotOpenIsTriedUntilItDoes) {
  OneNode node;
  Opens opens({"retained", "clients"});
  opens.answers["retained"] = {refused("not founded"), refused("not founded"), refused("not founded")};
  Opening opening(opens.spaces, node.time(), node.world.io.get_executor(), 1s, opens.told());
  const auto from = node.world.now_ms();
  opening.start();
  ASSERT_TRUE(node.until([&] { return opens.opened == 1; }));
  EXPECT_EQ(opens.asked, (std::vector<std::string>{"retained", "retained", "retained", "retained", "clients"}));
  EXPECT_GE(node.world.now_ms() - from, 3000u);
}

TEST(Opening, WhatItWaitsForIsToldWhenItChanges) {
  OneNode node;
  Opens opens({"retained", "clients"});
  opens.answers["retained"] = {refused("not founded"), refused("not founded"), refused("store unavailable")};
  opens.answers["clients"] = {refused("store unavailable")};
  Opening opening(opens.spaces, node.time(), node.world.io.get_executor(), 1s, opens.told());
  opening.start();
  ASSERT_TRUE(node.until([&] { return opens.opened == 1; }));
  EXPECT_EQ(opens.waited, (std::vector<std::string>{"retained: not founded", "retained: store unavailable", "clients: store unavailable"}));
}

TEST(Opening, NoTryFollowsItsEnd) {
  OneNode node;
  Opens opens({"retained"});
  for (int i = 0; i < 100; ++i) opens.answers["retained"].push_back(refused("not founded"));
  auto opening = std::make_unique<Opening>(opens.spaces, node.time(), node.world.io.get_executor(), 1s, opens.told());
  opening->start();
  ASSERT_TRUE(node.until([&] { return opens.asked.size() == 3; }));
  opening.reset();
  const auto from = node.world.now_ms();
  ASSERT_TRUE(node.until([&] { return node.world.now_ms() - from > 5000; }));
  EXPECT_EQ(opens.asked.size(), 3u);
  EXPECT_EQ(opens.opened, 0u);
}

}  // namespace
}  // namespace lir::broker
