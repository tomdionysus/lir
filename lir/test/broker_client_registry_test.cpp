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

#include "lir/broker/client_registry.h"
#include "lir/test/fixtures/cluster.h"
#include "lir/test/fixtures/link_client.h"

// A node's connected clients as its administrators see and end them
// (TODO/2026-12-23-admin-plugin.md), through links on Dannan's simulated
// nodes.
namespace lir::broker {
namespace {

using mqtt::Version;
using test::max_steps;
namespace reason = mqtt::reason;

// One node whose links are registered.
struct Cluster : test::Cluster {
  Cluster() : test::Cluster(1) {}

  std::optional<contract::ConnectedClientDetail> one(const std::string& connection) {
    std::optional<std::optional<contract::ConnectedClientDetail>> out;
    clients.one(connection, world.io.get_executor(), [&](std::optional<contract::ConnectedClientDetail> found) { out = std::move(found); });
    EXPECT_FALSE(out.has_value()) << "posted, never called inline";
    EXPECT_TRUE(world.run_until([&] { return out.has_value(); }, max_steps));
    return out.value_or(std::nullopt);
  }
  bool end(const std::string& connection) {
    std::optional<bool> out;
    clients.end(connection, world.io.get_executor(), [&](bool ended) { out = ended; });
    EXPECT_FALSE(out.has_value()) << "posted, never called inline";
    EXPECT_TRUE(world.run_until([&] { return out.has_value(); }, max_steps));
    return out.value_or(false);
  }

  contract::AllowAll authenticator;
  ClientRegistry clients;
};

class Client : public test::LinkClient {
 public:
  explicit Client(Cluster& cluster, Version version = Version::v5)
      : test::LinkClient(cluster.world.io, stepper(cluster), *cluster.deliveries.at(0), cluster.retained, cluster.client_ids, cluster.authenticator,
                         cluster.nodes.node(0).context(), version, {}, std::nullopt, &cluster.clients) {}
  ~Client() { link->closed(); }

  mqtt::Connack connect_as(std::string client_id) {
    mqtt::Connect connect;
    connect.client_id = std::move(client_id);
    return connect_with(std::move(connect));
  }
  mqtt::Connack connect_with(mqtt::Connect connect) { return LinkClient::connect(std::move(connect)); }

 private:
  static test::Stepper stepper(Cluster& cluster) {
    return {[&cluster](std::function<bool()> done) { return cluster.world.run_until(std::move(done), max_steps); }, [&cluster] { cluster.settle(); }};
  }
};

TEST(ClientRegistry, AClientIsListedFromItsConnackToItsEnd) {
  Cluster cluster;
  ASSERT_TRUE(cluster.joined);
  Client client(cluster);
  auto& time = cluster.nodes.node(0).context().time();
  // A transport alone is no client yet. The wait is short of the deadline for
  // a CONNECT, past which the link closes.
  const auto waited = time.now() + std::chrono::seconds(1);
  ASSERT_TRUE(cluster.world.run_until([&] { return time.now() >= waited; }, max_steps));
  ASSERT_FALSE(client.connection->closed);
  EXPECT_TRUE(cluster.clients.all().empty());
  const auto before = static_cast<int64_t>(time.unix_ms());
  ASSERT_EQ(client.connect_as("one").reason, reason::success);
  const auto listed = cluster.clients.all();
  ASSERT_EQ(listed.size(), 1u);
  EXPECT_FALSE(listed[0].connection.empty());
  EXPECT_EQ(listed[0].client_id, "one");
  EXPECT_EQ(listed[0].address, "198.51.100.7:50000");
  EXPECT_EQ(listed[0].transport, client.connection->transport());
  EXPECT_EQ(listed[0].protocol, "5.0");
  EXPECT_GE(listed[0].connected_unix_ms, before);
  EXPECT_LE(listed[0].connected_unix_ms, static_cast<int64_t>(time.unix_ms()));
  EXPECT_EQ(listed[0].subscriptions, 0u);
  client.send(mqtt::Disconnect{});
  ASSERT_TRUE(client.closes());
  EXPECT_TRUE(cluster.clients.all().empty());
}

TEST(ClientRegistry, ARefusedConnectIsNeverListed) {
  Cluster cluster;
  ASSERT_TRUE(cluster.joined);
  Client client(cluster);
  mqtt::Connect connect;
  connect.client_id = "willing";
  connect.will = mqtt::Will{"gone", mqtt::Bytes{'x'}, mqtt::QoS::at_most_once, false, {}};
  EXPECT_NE(client.connect_with(connect).reason, reason::success);
  EXPECT_TRUE(cluster.clients.all().empty());
}

TEST(ClientRegistry, EachProtocolVersionIsNamed) {
  Cluster cluster;
  ASSERT_TRUE(cluster.joined);
  for (const auto& [version, name] : std::vector<std::pair<Version, std::string>>{{Version::v3_1, "3.1"}, {Version::v3_1_1, "3.1.1"}, {Version::v5, "5.0"}}) {
    Client client(cluster, version);
    ASSERT_EQ(client.connect_as("c").reason, 0);
    const auto listed = cluster.clients.all();
    ASSERT_EQ(listed.size(), 1u);
    EXPECT_EQ(listed[0].protocol, name);
  }
}

// A client that comes back is another connection, so a page read before it
// did cannot end the new one.
TEST(ClientRegistry, AConnectionsNameIsNotUsedAgain) {
  Cluster cluster;
  ASSERT_TRUE(cluster.joined);
  std::string first;
  {
    Client client(cluster);
    ASSERT_EQ(client.connect_as("one").reason, reason::success);
    ASSERT_EQ(cluster.clients.all().size(), 1u);
    first = cluster.clients.all()[0].connection;
  }
  Client again(cluster);
  ASSERT_EQ(again.connect_as("one").reason, reason::success);
  ASSERT_EQ(cluster.clients.all().size(), 1u);
  EXPECT_NE(cluster.clients.all()[0].connection, first);
  EXPECT_FALSE(cluster.end(first));
  EXPECT_FALSE(again.connection->closed);
  EXPECT_FALSE(cluster.one(first).has_value());
}

TEST(ClientRegistry, SubscriptionsAreCountedAndListedWhileTheyAreHeld) {
  Cluster cluster;
  ASSERT_TRUE(cluster.joined);
  Client client(cluster);
  ASSERT_EQ(client.connect_as("one").reason, reason::success);
  const auto connection = cluster.clients.all().at(0).connection;
  // The invalid one is refused, and the one asked for twice is one.
  client.subscribe({"a/#", "b", "a/#/c"});
  client.subscribe({"b"}, 2);
  EXPECT_EQ(cluster.clients.all().at(0).subscriptions, 2u);
  auto found = cluster.one(connection);
  ASSERT_TRUE(found.has_value());
  EXPECT_EQ(found->client, cluster.clients.all().at(0));
  EXPECT_EQ(found->filters, (std::vector<contract::ClientFilter>{{"a/#", 0}, {"b", 0}}));
  mqtt::Unsubscribe unsubscribe;
  unsubscribe.packet_id = 3;
  unsubscribe.filters = {"a/#"};
  client.send(unsubscribe);
  (void)client.expect<mqtt::Unsuback>();
  EXPECT_EQ(cluster.clients.all().at(0).subscriptions, 1u);
  found = cluster.one(connection);
  ASSERT_TRUE(found.has_value());
  EXPECT_EQ(found->filters, (std::vector<contract::ClientFilter>{{"b", 0}}));
}

TEST(ClientRegistry, AClientEndedIsToldWhyAndMayConnectAgain) {
  Cluster cluster;
  ASSERT_TRUE(cluster.joined);
  Client client(cluster);
  Client other(cluster);
  ASSERT_EQ(client.connect_as("one").reason, reason::success);
  const auto connection = cluster.clients.all().at(0).connection;
  ASSERT_EQ(other.connect_as("two").reason, reason::success);
  EXPECT_TRUE(cluster.end(connection));
  EXPECT_EQ(client.expect<mqtt::Disconnect>().reason, reason::administrative_action);
  EXPECT_TRUE(client.connection->closed);
  // Only that one, and only once.
  EXPECT_FALSE(other.connection->closed);
  ASSERT_EQ(cluster.clients.all().size(), 1u);
  EXPECT_EQ(cluster.clients.all()[0].client_id, "two");
  EXPECT_FALSE(cluster.end(connection));
  Client again(cluster);
  EXPECT_EQ(again.connect_as("one").reason, reason::success);
}

// 3.x has no DISCONNECT from a server: the close is all it is told by.
TEST(ClientRegistry, A3xClientEndedIsClosedWithNothingSent) {
  Cluster cluster;
  ASSERT_TRUE(cluster.joined);
  Client client(cluster, Version::v3_1_1);
  ASSERT_EQ(client.connect_as("one").reason, 0);
  EXPECT_TRUE(cluster.end(cluster.clients.all().at(0).connection));
  EXPECT_TRUE(client.connection->closed);
  EXPECT_TRUE(client.quiet());
}

}  // namespace
}  // namespace lir::broker
