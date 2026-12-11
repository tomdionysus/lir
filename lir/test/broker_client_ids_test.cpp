//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include <gtest/gtest.h>

#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "lir/broker/client_ids.h"
#include "lir/test/fixtures/store_cluster.h"

// One connection per client id on Dagda's register map
// (TODO/2026-12-02-client-ids.md), each test named by the statement it proves
// or by what the design requires: clients on Dannan's simulated nodes, each
// node with its Dagda store, maintenance on as on a real node.
namespace lir::broker {
namespace {

using namespace std::chrono_literals;
using mqtt::Version;
using test::publish_of;
namespace reason = mqtt::reason;

struct Cluster : test::StoreCluster {
  explicit Cluster(size_t size, ClientIdSpace::Limits limits = {}, std::optional<size_t> slow_node = {}, Commits commits = {})
      : test::StoreCluster(size, {}, 1, test::Cluster::faults(), limits, slow_node, std::move(commits)) {}
  contract::AllowAll authenticator;
};

class Client : public test::LinkClient {
 public:
  Client(Cluster& cluster, size_t node, Version version = Version::v5) : Client(cluster, node, *cluster.client_ids.at(node), version) {}
  Client(Cluster& cluster, size_t node, contract::ClientIds& client_ids, Version version = Version::v5)
      : test::LinkClient(cluster.world.io, cluster.stepper(), *cluster.deliveries.at(node), *cluster.retained.at(node), client_ids, cluster.authenticator,
                         cluster.nodes.node(node).context(), version) {}
  ~Client() { link->closed(); }

  mqtt::Connack connect_as(std::string client_id) {
    mqtt::Connect packet;
    packet.client_id = std::move(client_id);
    return connect(packet);
  }
  bool open() const { return !connection->closed; }
};

// Seconds, so a test can watch a refresh and an expiry pass.
ClientIdSpace::Limits brief() {
  ClientIdSpace::Limits out;
  out.refresh = 1s;
  out.expiry = 3s;
  return out;
}

// What node `node`'s view holds for `client_id`, live: none when absent or
// expired. Read in the space the node's ClientIdSpace opened: Dagda refuses
// a second open of a space a node has open.
std::optional<dagda::heads::Register> held(Cluster& cluster, size_t node, const std::string& client_id) {
  auto& api = cluster.stores->api(node);
  std::optional<dagda::RegisterRead> read;
  api.registers().get(api.heads().id_of(client_id_space), client_id, 10s, cluster.world.io.get_executor(),
                      [&](dagda::RegisterRead got) { read = std::move(got); });
  EXPECT_TRUE(cluster.run([&] { return read.has_value(); }));
  EXPECT_TRUE(read && read->finished) << (read ? read->why : std::string("no answer"));
  if (!read || !read->finished) return std::nullopt;
  return read->value;
}

// A second CONNECT with the client id, on the same node, ends the first with
// Session taken over; the second is served.
TEST(ClientIds, MQTT_3_1_4_3) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  Client first(cluster, 0);
  ASSERT_EQ(first.connect_as("c").reason, reason::success);
  Client second(cluster, 0);
  ASSERT_EQ(second.connect_as("c").reason, reason::success);
  EXPECT_EQ(first.expect<mqtt::Disconnect>().reason, reason::session_taken_over);
  EXPECT_TRUE(first.closes());
  ASSERT_EQ(second.subscribe({"t"}).reasons, std::vector<uint8_t>{reason::granted_qos_0});
  Client publisher(cluster, 0);
  publisher.connect();
  publisher.send(publish_of("t", "x"));
  EXPECT_EQ(second.publishes().size(), 1u);
  EXPECT_TRUE(second.open());
  EXPECT_EQ(cluster.client_ids[0]->taken(), 1u);
}

// The same across nodes: the node holding the first learns of the second
// from its watch.
TEST(ClientIds, ASecondConnectOnAnotherNodeEndsTheFirst) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  Client first(cluster, 0);
  ASSERT_EQ(first.connect_as("c").reason, reason::success);
  Client second(cluster, 1);
  ASSERT_EQ(second.connect_as("c").reason, reason::success);
  EXPECT_EQ(first.expect<mqtt::Disconnect>().reason, reason::session_taken_over);
  EXPECT_TRUE(first.closes());
  EXPECT_TRUE(second.quiet());
  EXPECT_TRUE(second.open());
}

// A node too busy to read a change before its store has dropped the heads the
// notice named still ends the connection that was taken over [MQTT-3.1.4-3].
TEST(ClientIds, ATakeoverInAChangeNoLongerHeldEndsTheFirst) {
  Cluster cluster(2, {}, 0);
  ASSERT_TRUE(cluster.joined);
  Client first(cluster, 0);
  ASSERT_EQ(first.connect_as("c").reason, reason::success);
  cluster.settle();
  auto& api = cluster.stores->api(0);
  const auto space = api.heads().id_of(client_id_space);
  std::optional<dagda::heads::HeadMoved> notice;
  const auto watch = api.heads().watch(space, cluster.world.io.get_executor(), [&](dagda::heads::HeadMoved moved) {
    if (!notice) notice = moved;
  });
  ASSERT_TRUE(watch.watching) << watch.why;
  cluster.slow_held = true;
  Client second(cluster, 1);
  ASSERT_EQ(second.connect_as("c").reason, reason::success);
  ASSERT_TRUE(cluster.run([&] { return notice.has_value(); }));
  const auto readable = [&] {
    std::optional<dagda::RegisterChanges> read;
    api.registers().changed(space, notice->before, notice->after, "", {}, 100, 10s, cluster.world.io.get_executor(),
                            [&](dagda::RegisterChanges changes) { read = std::move(changes); });
    EXPECT_TRUE(cluster.run([&] { return read.has_value(); }));
    return read && read->finished;
  };
  // Dagda cuts a node's history once it holds this many records. Node 0 makes
  // them itself: its own commits are a record each, while it takes a peer's
  // several at a time and may never hold enough.
  const size_t threshold = dagda::heads::ExchangeOptions{}.truncate_records;
  const auto records = [&]() -> size_t {
    for (auto* exchange : cluster.stores->node(0).spaces()->exchanges())
      if (exchange->name() == client_id_space) return exchange->space().replica().diagnostics().history_records;
    return 0;
  };
  bool cut = false;
  size_t held_records = records();
  ASSERT_GT(held_records, 0u);
  for (size_t i = 0; i < threshold; ++i) {
    std::optional<dagda::RegisterEvidence> written;
    api.registers().commit(space, {dagda::heads::RegisterOp::put("other-" + std::to_string(i), {1})}, 10s, cluster.world.io.get_executor(),
                           [&](dagda::RegisterEvidence evidence) { written = std::move(evidence); });
    ASSERT_TRUE(cluster.run([&] { return written.has_value(); }));
    ASSERT_TRUE(written->mutation.finished) << written->mutation.why;
    const size_t now = records();
    cut = cut || now < held_records;
    held_records = now;
  }
  ASSERT_TRUE(cut || held_records >= threshold) << held_records;
  ASSERT_TRUE(cluster.run([&] { return cut || records() < threshold; })) << records();
  ASSERT_FALSE(readable());
  api.heads().unwatch(space, watch.token);
  EXPECT_TRUE(first.open());
  cluster.slow_held = false;
  EXPECT_TRUE(cluster.run([&] { return !first.open(); }, 10s));
  EXPECT_EQ(cluster.client_ids[0]->taken(), 1u);
  EXPECT_TRUE(second.quiet());
  EXPECT_TRUE(second.open());
}

// 3.1.1 [MQTT-3.1.4-2]: the existing client is disconnected, which a 3.1.1
// client is told by its connection closing.
TEST(ClientIds, MQTT311_3_1_4_2) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  Client first(cluster, 0, Version::v3_1_1);
  ASSERT_EQ(first.connect_as("c").reason, 0);
  Client second(cluster, 1, Version::v3_1_1);
  ASSERT_EQ(second.connect_as("c").reason, 0);
  EXPECT_TRUE(first.closes());
  EXPECT_EQ(first.connection->sent.size(), 1u);  // the CONNACK only
  EXPECT_TRUE(second.open());
}

// Across a split each side serves its own CONNECT; after the heal the
// earlier one ends and the later one is served.
TEST(ClientIds, AfterAHealTheOlderConnectionEnds) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  cluster.nodes.network().partition({{0}, {1}});
  Client older(cluster, 0);
  ASSERT_EQ(older.connect_as("c").reason, reason::success);
  const auto from = cluster.world.now_ms();
  ASSERT_TRUE(cluster.run([&] { return cluster.world.now_ms() - from > 50; }));
  Client newer(cluster, 1);
  ASSERT_EQ(newer.connect_as("c").reason, reason::success);
  cluster.settle();
  EXPECT_TRUE(older.open());
  EXPECT_TRUE(newer.open());
  // Dagda converges within convergence_max_delay (10 s) of the sides
  // reaching each other, plus a maintenance pass: 30 s of world time.
  cluster.nodes.network().heal();
  const auto healed = cluster.world.now_ms();
  EXPECT_TRUE(cluster.run([&] { return older.connection->sent.size() > 1 || cluster.world.now_ms() - healed > 30000; }));
  EXPECT_LE(cluster.world.now_ms() - healed, 30000);
  EXPECT_EQ(older.expect<mqtt::Disconnect>().reason, reason::session_taken_over);
  EXPECT_TRUE(older.closes());
  EXPECT_TRUE(newer.quiet());
  EXPECT_TRUE(newer.open());
}

TEST(ClientIds, OtherClientIdsAreUntouched) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  Client one(cluster, 0);
  ASSERT_EQ(one.connect_as("one").reason, reason::success);
  Client two(cluster, 1);
  ASSERT_EQ(two.connect_as("two").reason, reason::success);
  EXPECT_TRUE(one.quiet());
  EXPECT_TRUE(two.quiet());
  EXPECT_TRUE(one.open());
  EXPECT_TRUE(two.open());
  EXPECT_EQ(cluster.client_ids[0]->taken() + cluster.client_ids[1]->taken(), 0u);
}

// A DISCONNECT commits nothing: the register is left to expire, and no
// refresh keeps it.
TEST(ClientIds, ADisconnectWritesNothingAndTheKeyExpires) {
  Cluster cluster(1, brief());
  ASSERT_TRUE(cluster.joined);
  {
    Client client(cluster, 0);
    ASSERT_EQ(client.connect_as("c").reason, reason::success);
    client.send(mqtt::Disconnect{});
    EXPECT_TRUE(client.closes());
  }
  EXPECT_TRUE(held(cluster, 0, "c").has_value());
  EXPECT_TRUE(cluster.run([&] { return !held(cluster, 0, "c").has_value(); }));
  EXPECT_EQ(cluster.client_ids[0]->claimed(), 1u);
  EXPECT_EQ(cluster.client_ids[0]->refreshed(), 0u);
}

// A live connection's register is put again before it expires, and is
// still its own: a later CONNECT still ends it.
TEST(ClientIds, ALiveConnectionIsRefreshed) {
  Cluster cluster(2, brief());
  ASSERT_TRUE(cluster.joined);
  Client first(cluster, 0);
  ASSERT_EQ(first.connect_as("c").reason, reason::success);
  ASSERT_TRUE(cluster.run([&] { return cluster.client_ids[0]->refreshed() >= 4; }));
  EXPECT_TRUE(held(cluster, 0, "c").has_value());
  EXPECT_TRUE(first.open());
  Client second(cluster, 1);
  ASSERT_EQ(second.connect_as("c").reason, reason::success);
  EXPECT_EQ(first.expect<mqtt::Disconnect>().reason, reason::session_taken_over);
}

// A register removed under a live connection is put again, if still absent.
TEST(ClientIds, AKeyReadAbsentIsClaimedAgain) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  Client client(cluster, 0);
  ASSERT_EQ(client.connect_as("c").reason, reason::success);
  const auto before = held(cluster, 0, "c");
  ASSERT_TRUE(before.has_value());
  auto& registers = cluster.stores->api(0).registers();
  std::optional<dagda::SpaceOpened> opened;
  registers.open(std::string(client_id_space), dagda::Context::Registers::defaults(), 10s, cluster.world.io.get_executor(),
                 [&](dagda::SpaceOpened space) { opened = std::move(space); });
  ASSERT_TRUE(cluster.run([&] { return opened.has_value(); }));
  std::optional<dagda::RegisterEvidence> removed;
  registers.commit(opened->space, {dagda::heads::RegisterOp::remove("c")}, 10s, cluster.world.io.get_executor(),
                   [&](dagda::RegisterEvidence evidence) { removed = std::move(evidence); });
  ASSERT_TRUE(cluster.run([&] { return removed.has_value(); }));
  ASSERT_TRUE(removed->mutation.finished) << removed->mutation.why;
  EXPECT_TRUE(cluster.run([&] {
    const auto now = held(cluster, 0, "c");
    return now && now->value == before->value;
  }));
  EXPECT_TRUE(client.open());
}

// With no register written, a CONNECT is refused as Server unavailable (the
// maintainer, 2026-12-02), 3.1.1 with return code 3.
TEST(ClientIds, ARegisterNotWrittenRefusesTheConnect) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  ClientIdSpace unopened(cluster.stores->api(0), ClientIdSpace::commits_of(cluster.stores->api(0)), cluster.nodes.node(0).context().time(),
                         cluster.world.io.get_executor(), cluster.nodes.node(0).context().logger("lir.clients"));
  Client five(cluster, 0, unopened);
  EXPECT_EQ(five.connect_as("c").reason, reason::server_unavailable);
  EXPECT_TRUE(five.closes());
  Client three(cluster, 0, unopened, Version::v3_1_1);
  EXPECT_EQ(three.connect_as("c").reason, 3);
  EXPECT_TRUE(three.closes());
}

// An identifier the server assigns is claimed as any other.
TEST(ClientIds, AnAssignedClientIdIsClaimed) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  Client client(cluster, 0);
  const auto connack = client.connect();
  ASSERT_EQ(connack.reason, reason::success);
  ASSERT_TRUE(connack.properties.assigned_client_identifier.has_value());
  EXPECT_TRUE(held(cluster, 0, *connack.properties.assigned_client_identifier).has_value());
  EXPECT_EQ(cluster.client_ids[0]->claimed(), 1u);
}

// The longest client id a register can be keyed by is served; one byte more is
// refused with Client Identifier not valid [MQTT-3.1.3-8], 3.1.1 with return
// code 2, and the node goes on serving.
TEST(ClientIds, MQTT_3_1_3_8_AClientIdTooLongToClaimIsRefused) {
  const size_t longest = dagda::heads::TreeLimits{}.key_max_bytes;
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  Client longest_served(cluster, 0);
  EXPECT_EQ(longest_served.connect_as(std::string(longest, 'c')).reason, reason::success);
  Client five(cluster, 0);
  EXPECT_EQ(five.connect_as(std::string(longest + 1, 'c')).reason, reason::client_identifier_not_valid);
  EXPECT_TRUE(five.closes());
  Client three(cluster, 0, Version::v3_1_1);
  EXPECT_EQ(three.connect_as(std::string(longest + 1, 'c')).reason, 2);
  EXPECT_TRUE(three.closes());
  Client after(cluster, 0);
  EXPECT_EQ(after.connect_as("c").reason, reason::success);
}

// What a client sends before its CONNACK waits for the claim, then is read
// in order [MQTT-3.1.4-6].
TEST(ClientIds, APacketSentBeforeTheConnackWaitsForTheClaim) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  Client client(cluster, 0);
  mqtt::Connect connect;
  connect.client_id = "c";
  mqtt::Subscribe subscribe;
  subscribe.packet_id = 7;
  subscribe.subscriptions.push_back({"t"});
  client.send(connect);
  client.send(subscribe);
  EXPECT_EQ(client.expect<mqtt::Connack>().reason, reason::success);
  const auto suback = client.expect_suback();
  EXPECT_EQ(suback.packet_id, 7);
  EXPECT_EQ(suback.reasons, std::vector<uint8_t>{reason::granted_qos_0});
}

}  // namespace
}  // namespace lir::broker
