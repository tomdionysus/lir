//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "lir/admin/node_client_calls.h"
#include "lir/test/fixtures/admin_ports.h"
#include "lir/test/fixtures/cluster.h"

// Every node's clients, asked for by Dannan's calls
// (TODO/2026-12-23-admin-plugin.md, "The clients, from any node"), on Dannan's
// simulated nodes, each with clients of its own.
namespace lir::admin {
namespace {

using namespace std::chrono_literals;
using contract::ConnectedClient;
using contract::NodeClients;
using dannan::test::sim::SimNetwork;
using test::max_steps;

struct Cluster {
  // The nodes in `earlier` run a release that has none of the calls.
  explicit Cluster(size_t size, std::vector<size_t> earlier = {})
      : world(1), nodes(world, size, test::Cluster::faults(), 0, 0, false), held(size), calls(size) {
    const auto knows = [earlier](size_t i) { return std::find(earlier.begin(), earlier.end(), i) == earlier.end(); };
    nodes.prepare = [this, knows](size_t i, dannan::Node& node) {
      if (knows(i)) types = register_client_calls(node.context().routes());
    };
    nodes.host = [this, knows](size_t i, dannan::Node& node, bool) {
      if (knows(i)) calls[i] = std::make_unique<NodeClientCalls>(node.context(), types, held[i], 2s);
    };
    nodes.stopping.push_back([this](size_t i) { calls[i].reset(); });
    nodes.start_all();
    joined = world.run_until([&] { return test::everyone_knows_everyone(nodes); }, max_steps);
    for (size_t i = 0; i < size; ++i) add(i, "client-" + std::to_string(i));
  }

  // The nodes go after the calls, and must not reach back for them.
  ~Cluster() {
    calls.clear();
    nodes.stopping.clear();
  }

  std::string id(size_t i) { return dannan::identity::to_string(nodes.id(i)); }
  // A client of node `i`, whose connection is "c-" and its client id.
  void add(size_t i, const std::string& client_id) {
    ConnectedClient client;
    client.connection = "c-" + client_id;
    client.client_id = client_id;
    client.address = "198.51.100.7:50000";
    client.transport = "tcp";
    client.protocol = "5.0";
    client.connected_unix_ms = 1'000 + static_cast<int64_t>(i);
    held[i].add({client, {{"a/#", 0}, {"b", 1}}});
  }

  // What each call answers node `from`.
  template <typename T, typename Call>
  T wait(Call call) {
    std::optional<T> out;
    call([&](T answer) { out.emplace(std::move(answer)); });
    EXPECT_FALSE(out.has_value()) << "posted, never called inline";
    EXPECT_TRUE(world.run_until([&] { return out.has_value(); }, max_steps));
    return out ? std::move(*out) : T{};
  }
  std::optional<std::vector<ConnectedClient>> page(size_t from, const std::string& node, NodeClients::Query query = {}, size_t most = 100) {
    return wait<std::optional<std::vector<ConnectedClient>>>(
        [&](auto done) { calls[from]->page(node, std::move(query), most, world.io.get_executor(), std::move(done)); });
  }
  NodeClients::One one(size_t from, const std::string& node, const std::string& connection) {
    return wait<NodeClients::One>([&](auto done) { calls[from]->one(node, connection, world.io.get_executor(), std::move(done)); });
  }
  NodeClients::Ended end(size_t from, const std::string& node, const std::string& connection) {
    return wait<NodeClients::Ended>([&](auto done) { calls[from]->end(node, connection, world.io.get_executor(), std::move(done)); });
  }

  dannan::test::sim::World world;
  dannan::test::sim::SimNodes nodes;
  // One name gives one number, so every node's are the same.
  ClientCallTypes types;
  std::vector<test::FakeConnectedClients> held;
  std::vector<std::unique_ptr<NodeClientCalls>> calls;
  bool joined = false;
};

TEST(NodeClientCalls, AnyNodeReadsEveryNodesClients) {
  Cluster cluster(3);
  ASSERT_TRUE(cluster.joined);
  std::vector<std::string> ids{cluster.id(0), cluster.id(1), cluster.id(2)};
  std::sort(ids.begin(), ids.end());
  for (size_t from = 0; from < 3; ++from) {
    auto nodes = cluster.calls[from]->nodes();
    std::sort(nodes.begin(), nodes.end());
    EXPECT_EQ(nodes, ids);
    // Its own among them, every field as the node that holds it gives it.
    for (size_t at = 0; at < 3; ++at) {
      const auto page = cluster.page(from, cluster.id(at));
      ASSERT_TRUE(page.has_value()) << from << " asks " << at;
      EXPECT_EQ(*page, cluster.held[at].all());
    }
  }
}

TEST(NodeClientCalls, TheNodeAskedFiltersSortsAndCuts) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  for (const auto* name : {"b", "d", "a", "c"}) cluster.add(1, name);
  const auto names = [](const std::optional<std::vector<ConnectedClient>>& page) {
    std::vector<std::string> out;
    for (const auto& client : page.value_or(std::vector<ConnectedClient>{})) out.push_back(client.client_id);
    return out;
  };
  EXPECT_EQ(names(cluster.page(0, cluster.id(1), {}, 3)), (std::vector<std::string>{"a", "b", "c"}));
  EXPECT_EQ(names(cluster.page(0, cluster.id(1), {{"sort", "-client_id"}}, 2)), (std::vector<std::string>{"d", "client-1"}));
  EXPECT_EQ(names(cluster.page(0, cluster.id(1), {{"filter[client_id]", "c"}})), (std::vector<std::string>{"c"}));
  // A field it does not know, as a node of another release may not.
  EXPECT_FALSE(cluster.page(0, cluster.id(1), {{"sort", "nothing"}}).has_value());
}

TEST(NodeClientCalls, OneConnectionIsReadWithItsFilters) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  for (size_t at = 0; at < 2; ++at) {
    const auto connection = "c-client-" + std::to_string(at);
    const auto found = cluster.one(0, cluster.id(at), connection);
    EXPECT_TRUE(found.answered);
    ASSERT_TRUE(found.client.has_value());
    EXPECT_EQ(found.client->client, cluster.held[at].clients.at(connection).client);
    EXPECT_EQ(found.client->filters, cluster.held[at].clients.at(connection).filters);
    const auto missing = cluster.one(0, cluster.id(at), "c-nobody");
    EXPECT_TRUE(missing.answered);
    EXPECT_FALSE(missing.client.has_value());
  }
}

TEST(NodeClientCalls, AConnectionIsEndedOnTheNodeThatHoldsIt) {
  Cluster cluster(3);
  ASSERT_TRUE(cluster.joined);
  EXPECT_EQ(cluster.end(0, cluster.id(1), "c-client-1"), NodeClients::Ended::ended);
  EXPECT_TRUE(cluster.held[1].clients.empty());
  EXPECT_EQ(cluster.end(0, cluster.id(1), "c-client-1"), NodeClients::Ended::gone);
  EXPECT_EQ(cluster.end(0, cluster.id(0), "c-client-0"), NodeClients::Ended::ended);
  EXPECT_EQ(cluster.held[2].clients.size(), 1u);
}

// A node just cut off is still in the roster: it is asked, and the deadline
// answers for it. Nobody can say what became of the end asked of it.
TEST(NodeClientCalls, ANodeCutOffAnswersNothingWithinTheDeadline) {
  Cluster cluster(3);
  ASSERT_TRUE(cluster.joined);
  cluster.nodes.network().partition({{0, 1}, {2}});
  EXPECT_FALSE(cluster.page(0, cluster.id(2)).has_value());
  EXPECT_TRUE(cluster.page(0, cluster.id(1)).has_value());
  EXPECT_FALSE(cluster.one(0, cluster.id(2), "c-client-2").answered);
}

// The end was carried out and its answer lost, so it is not called undone.
TEST(NodeClientCalls, AnEndWhoseAnswerIsLostIsUnknown) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  cluster.nodes.network().hold({cluster.types.end, SimNetwork::Leg::answer});
  EXPECT_EQ(cluster.end(0, cluster.id(1), "c-client-1"), NodeClients::Ended::unknown);
  EXPECT_TRUE(cluster.held[1].clients.empty());
}

// A node long gone keeps its place in the roster, so its clients are never
// left out in silence. It is not asked: nothing was done, and nobody waits.
TEST(NodeClientCalls, ANodeThatIsDownIsNamedAndNotReached) {
  Cluster cluster(3);
  ASSERT_TRUE(cluster.joined);
  cluster.nodes.stop(2);
  ASSERT_TRUE(cluster.world.run_until([&] { return cluster.nodes.node(0).context().nodes().active().size() == 2; }, max_steps));
  const auto nodes = cluster.calls[0]->nodes();
  EXPECT_EQ(nodes.size(), 3u);
  EXPECT_NE(std::find(nodes.begin(), nodes.end(), cluster.id(2)), nodes.end());
  EXPECT_FALSE(cluster.page(0, cluster.id(2)).has_value());
  EXPECT_FALSE(cluster.one(0, cluster.id(2), "c-client-2").answered);
  EXPECT_EQ(cluster.end(0, cluster.id(2), "c-client-2"), NodeClients::Ended::unreachable);
}

// During an upgrade: a node of an earlier release has no handler, says so, and
// did nothing.
TEST(NodeClientCalls, ANodeOfAnEarlierReleaseIsNotReached) {
  Cluster cluster(2, {1});
  ASSERT_TRUE(cluster.joined);
  EXPECT_FALSE(cluster.page(0, cluster.id(1)).has_value());
  EXPECT_FALSE(cluster.one(0, cluster.id(1), "c-client-1").answered);
  EXPECT_EQ(cluster.end(0, cluster.id(1), "c-client-1"), NodeClients::Ended::unreachable);
  EXPECT_EQ(cluster.held[1].clients.size(), 1u);
}

TEST(NodeClientCalls, AnUnknownNodeIsNotReached) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  EXPECT_FALSE(cluster.page(0, "nobody").has_value());
  EXPECT_FALSE(cluster.one(0, "nobody", "c-client-0").answered);
  EXPECT_EQ(cluster.end(0, "nobody", "c-client-0"), NodeClients::Ended::unreachable);
}

}  // namespace
}  // namespace lir::admin
