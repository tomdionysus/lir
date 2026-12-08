//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include <gtest/gtest.h>

#include <chrono>
#include <map>
#include <string>
#include <vector>

#include "lir/broker/retained.h"
#include "lir/test/fixtures/store_cluster.h"

// Retained messages on Dagda's register map (TODO/2026-11-23-retained.md),
// each test named by the statement it proves: clients on Dannan's simulated
// nodes, each node with its Dagda store. A retained read is the reading
// node's view, which reaches another node's write as the heads are
// exchanged, so a read on another node is asked again until it has it.
namespace lir::broker {
namespace {

using namespace std::chrono_literals;
using mqtt::Version;
using test::publish_of;
namespace reason = mqtt::reason;

struct Cluster : test::StoreCluster {
  using test::StoreCluster::StoreCluster;
  contract::AllowAll authenticator;
};

class Client : public test::LinkClient {
 public:
  Client(Cluster& cluster, size_t node, Version version = Version::v5)
      : test::LinkClient(cluster.world.io, cluster.stepper(), *cluster.deliveries.at(node), *cluster.retained.at(node), *cluster.client_ids.at(node),
                         cluster.authenticator, cluster.nodes.node(node).context(), version) {}
  ~Client() { link->closed(); }

  mqtt::Suback subscribe_with(const std::string& filter, uint8_t retain_handling, bool retain_as_published = false, uint16_t packet_id = 1) {
    mqtt::Subscribe subscribe;
    subscribe.packet_id = packet_id;
    mqtt::Subscription subscription{filter};
    subscription.retain_handling = retain_handling;
    subscription.retain_as_published = retain_as_published;
    subscribe.subscriptions.push_back(subscription);
    send(subscribe);
    return expect_suback();
  }
};

std::string text(const mqtt::Bytes& bytes) { return std::string(bytes.begin(), bytes.end()); }

mqtt::Publish retained_of(std::string topic, std::string payload) {
  auto out = publish_of(std::move(topic), std::move(payload));
  out.retain = true;
  return out;
}

using Seen = std::map<std::string, std::string>;

// What a new client on `node` is sent at SUBSCRIBE to `filter`, by topic;
// each carries RETAIN 1, once [MQTT-3.3.1-9]. A live publish that reaches the
// new subscription carries RETAIN 0 [MQTT-3.3.1-12] and is not one of them.
// With `refused` given, a SUBACK that does not grant (a peer missed the
// interest in time, as around a heal) sets it instead of failing the test.
Seen retained_at(Cluster& cluster, size_t node, const std::string& filter, Version version = Version::v5, bool* refused = nullptr) {
  Client client(cluster, node, version);
  EXPECT_EQ(client.connect().reason, reason::success);
  const auto suback = client.subscribe({filter});
  if (refused) {
    *refused = suback.reasons != std::vector<uint8_t>{reason::granted_qos_0};
    if (*refused) return {};
  } else {
    EXPECT_EQ(suback.reasons, std::vector<uint8_t>{reason::granted_qos_0});
  }
  Seen out;
  for (const auto& publish : client.publishes()) {
    if (!publish.retain) continue;
    EXPECT_EQ(out.count(publish.topic), 0u) << publish.topic << " sent twice";
    out[publish.topic] = text(publish.payload);
  }
  return out;
}

// Asks again until `node` grants and sends exactly `want`, 40 tries at
// most; what it last sent is in `last`.
bool eventually(Cluster& cluster, size_t node, const std::string& filter, const Seen& want, Seen* last = nullptr) {
  Seen seen;
  bool met = false;
  for (int attempt = 0; attempt < 40 && !met; ++attempt) {
    bool refused = false;
    seen = retained_at(cluster, node, filter, Version::v5, &refused);
    met = !refused && seen == want;
  }
  if (last) *last = seen;
  return met;
}

// Dagda's own sequence (its examples/registers.cpp), on a space of its own on
// the same simulated store: what a commit and a list come to with no Lir code
// between them.
TEST(Retained, DagdasOwnSequenceOnTheSimulatedStore) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  auto& api = cluster.stores->api(0);
  const auto executor = cluster.world.io.get_executor();
  std::optional<dagda::SpaceOpened> opened;
  api.registers().open("lir/diagnostic", dagda::Context::Registers::defaults(), 10s, executor, [&](dagda::SpaceOpened out) { opened = out; });
  ASSERT_TRUE(cluster.run([&] { return opened.has_value(); }));
  ASSERT_TRUE(opened->opened) << opened->why;
  std::optional<dagda::HeadReadEvidence> converged;
  api.heads().read(opened->space, dagda::HeadRead::converged, 10s, executor, [&](dagda::HeadReadEvidence out) { converged = out; });
  ASSERT_TRUE(cluster.run([&] { return converged.has_value(); }));
  EXPECT_TRUE(converged->finished) << converged->why;
  std::optional<dagda::RegisterEvidence> committed;
  api.registers().commit(opened->space, {dagda::heads::RegisterOp::put("colour/door", mqtt::Bytes{'r'})}, 10s, executor,
                         [&](dagda::RegisterEvidence out) { committed = out; });
  ASSERT_TRUE(cluster.run([&] { return committed.has_value(); }));
  EXPECT_TRUE(committed->mutation.finished) << committed->mutation.why;
  EXPECT_EQ(committed->written.size(), 1u);
  std::optional<dagda::RegisterRead> got;
  api.registers().get(opened->space, "colour/door", 10s, executor, [&](dagda::RegisterRead out) { got = out; });
  ASSERT_TRUE(cluster.run([&] { return got.has_value(); }));
  EXPECT_TRUE(got->finished) << got->why;
  EXPECT_TRUE(got->value.has_value()) << "get found nothing";
  std::optional<dagda::RegisterList> listed;
  api.registers().list(opened->space, "colour/", {}, 100, 10s, executor, [&](dagda::RegisterList out) { listed = out; });
  ASSERT_TRUE(cluster.run([&] { return listed.has_value(); }));
  EXPECT_TRUE(listed->finished) << listed->why;
  EXPECT_EQ(listed->page.items.size(), 1u);
  EXPECT_EQ(listed->page.stopped, dannan::sched::Stop::end) << "stopped: " << static_cast<int>(listed->page.stopped);
}

// The space on its own, under the links: a write is read back on its node,
// and Dagda's own list holds its register.
TEST(Retained, AWriteIsReadBackOnItsNode) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  auto& space = *cluster.retained[0];
  space.retain(retained_of("t", "one"), "writer");
  ASSERT_TRUE(cluster.run([&] { return space.committed() + space.failed() == 1; }));
  ASSERT_EQ(space.committed(), 1u);
  auto& registers = cluster.stores->api(0).registers();
  const auto id = cluster.stores->api(0).heads().id_of(retained_space);
  std::optional<dagda::RegisterList> listed;
  registers.list(id, "t", {}, 100, 10s, cluster.world.io.get_executor(), [&](dagda::RegisterList out) { listed = std::move(out); });
  ASSERT_TRUE(cluster.run([&] { return listed.has_value(); }));
  EXPECT_TRUE(listed->finished) << listed->why;
  EXPECT_EQ(listed->page.items.size(), 1u);
  std::vector<std::vector<mqtt::Publish>> pages;
  bool ended = false;
  space.matching("t", cluster.world.io.get_executor(), [&](std::vector<mqtt::Publish> found) {
    pages.push_back(std::move(found));
    ended = true;
  });
  ASSERT_TRUE(cluster.run([&] { return ended; }));
  ASSERT_EQ(pages.size(), 1u);
  ASSERT_EQ(pages[0].size(), 1u);
  EXPECT_EQ(text(pages[0][0].payload), "one");
  EXPECT_TRUE(pages[0][0].retain);
}

TEST(Retained, EveryNodeOpensTheSpace) {
  Cluster cluster(3);
  ASSERT_TRUE(cluster.joined);
  for (size_t i = 0; i < 3; ++i) EXPECT_TRUE(cluster.opened[i]) << i;
}

// Stored, replacing what was there, and sent at SUBSCRIBE on another node.
TEST(Retained, MQTT_3_3_1_5) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  Client publisher(cluster, 0);
  publisher.connect();
  publisher.send(retained_of("t", "one"));
  Seen last;
  EXPECT_TRUE(eventually(cluster, 1, "t", {{"t", "one"}}, &last)) << last["t"];
  publisher.send(retained_of("t", "two"));
  EXPECT_TRUE(eventually(cluster, 1, "t", {{"t", "two"}}, &last)) << last["t"];
  EXPECT_TRUE(eventually(cluster, 0, "t", {{"t", "two"}}, &last)) << last["t"];
  EXPECT_EQ(cluster.retained[0]->committed(), 2u);
  EXPECT_EQ(cluster.retained[0]->failed(), 0u);
}

// An empty retained payload removes the topic's retained message, on every
// node, and is itself never stored.
TEST(Retained, MQTT_3_3_1_6_and_7) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  Client publisher(cluster, 0);
  publisher.connect();
  publisher.send(retained_of("t", "one"));
  ASSERT_TRUE(eventually(cluster, 1, "t", {{"t", "one"}}));
  publisher.send(retained_of("t", ""));
  EXPECT_TRUE(eventually(cluster, 1, "t", {}));
  EXPECT_TRUE(eventually(cluster, 0, "t", {}));
}

// A publish with RETAIN 0 neither stores nor replaces nor removes.
TEST(Retained, MQTT_3_3_1_8) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  Client publisher(cluster, 0);
  publisher.connect();
  publisher.send(retained_of("t", "one"));
  ASSERT_TRUE(eventually(cluster, 1, "t", {{"t", "one"}}));
  publisher.send(publish_of("t", "two"));
  publisher.send(publish_of("t", ""));
  publisher.send(publish_of("u", "three"));
  cluster.settle();
  EXPECT_EQ(retained_at(cluster, 1, "#"), (Seen{{"t", "one"}}));
  EXPECT_EQ(retained_at(cluster, 0, "#"), (Seen{{"t", "one"}}));
}

// Retain Handling 0: sent at every SUBSCRIBE, the same filter again included.
TEST(Retained, MQTT_3_3_1_9) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  Client publisher(cluster, 0);
  publisher.connect();
  publisher.send(retained_of("t", "one"));
  ASSERT_TRUE(eventually(cluster, 0, "t", {{"t", "one"}}));
  Client client(cluster, 0);
  client.connect();
  client.subscribe_with("t", 0, false, 1);
  auto got = client.publishes();
  ASSERT_EQ(got.size(), 1u);
  EXPECT_TRUE(got[0].retain);
  EXPECT_EQ(text(got[0].payload), "one");
  client.subscribe_with("t", 0, false, 2);
  got = client.publishes();
  ASSERT_EQ(got.size(), 1u);
  EXPECT_TRUE(got[0].retain);
}

// Retain Handling 1: sent only for a subscription that did not exist.
TEST(Retained, MQTT_3_3_1_10) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  Client publisher(cluster, 0);
  publisher.connect();
  publisher.send(retained_of("t", "one"));
  ASSERT_TRUE(eventually(cluster, 0, "t", {{"t", "one"}}));
  Client client(cluster, 0);
  client.connect();
  client.subscribe_with("t", 1, false, 1);
  EXPECT_EQ(client.publishes().size(), 1u);
  client.subscribe_with("t", 1, false, 2);
  EXPECT_TRUE(client.publishes().empty());
}

// Retain Handling 2: never sent at SUBSCRIBE; live publishes still are.
TEST(Retained, MQTT_3_3_1_11) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  Client publisher(cluster, 0);
  publisher.connect();
  publisher.send(retained_of("t", "one"));
  ASSERT_TRUE(eventually(cluster, 0, "t", {{"t", "one"}}));
  Client client(cluster, 0);
  client.connect();
  client.subscribe_with("t", 2);
  EXPECT_TRUE(client.publishes().empty());
  publisher.send(publish_of("t", "two"));
  const auto got = client.publishes();
  ASSERT_EQ(got.size(), 1u);
  EXPECT_EQ(text(got[0].payload), "two");
}

// Retain As Published 0: a retained publish forwarded live has RETAIN 0.
TEST(Retained, MQTT_3_3_1_12) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  Client client(cluster, 1);
  client.connect();
  client.subscribe_with("t", 2, false);
  Client publisher(cluster, 0);
  publisher.connect();
  publisher.send(retained_of("t", "one"));
  // CONNACK and SUBACK, then the publish.
  ASSERT_TRUE(cluster.run([&] { return client.connection->sent.size() > 2; }));
  const auto got = client.publishes();
  ASSERT_EQ(got.size(), 1u);
  EXPECT_FALSE(got[0].retain);
}

// Retain As Published 1: forwarded live with the RETAIN it was published with.
TEST(Retained, MQTT_3_3_1_13) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  Client client(cluster, 1);
  client.connect();
  client.subscribe_with("t", 2, true);
  Client publisher(cluster, 0);
  publisher.connect();
  publisher.send(retained_of("t", "one"));
  publisher.send(publish_of("t", "two"));
  ASSERT_TRUE(cluster.run([&] { return client.connection->sent.size() > 3; }));
  const auto got = client.publishes();
  ASSERT_EQ(got.size(), 2u);
  EXPECT_TRUE(got[0].retain);
  EXPECT_FALSE(got[1].retain);
}

// A retained message past its Message Expiry Interval is not sent.
TEST(Retained, MQTT_3_3_2_5) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  Client publisher(cluster, 0);
  publisher.connect();
  auto brief = retained_of("t", "one");
  brief.properties.message_expiry_interval = 2;
  publisher.send(brief);
  ASSERT_TRUE(eventually(cluster, 0, "t", {{"t", "one"}}));
  const auto from = cluster.world.now_ms();
  ASSERT_TRUE(cluster.run([&] { return cluster.world.now_ms() - from > 2500; }));
  EXPECT_EQ(retained_at(cluster, 0, "t"), Seen{});
  EXPECT_EQ(retained_at(cluster, 1, "t"), Seen{});
}

// One sent carries what is left of its interval.
TEST(Retained, MQTT_3_3_2_6) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  Client publisher(cluster, 0);
  publisher.connect();
  auto lasting = retained_of("t", "one");
  lasting.properties.message_expiry_interval = 60;
  publisher.send(lasting);
  ASSERT_TRUE(eventually(cluster, 0, "t", {{"t", "one"}}));
  const auto from = cluster.world.now_ms();
  ASSERT_TRUE(cluster.run([&] { return cluster.world.now_ms() - from > 3000; }));
  Client client(cluster, 0);
  client.connect();
  client.subscribe({"t"});
  const auto got = client.publishes();
  ASSERT_EQ(got.size(), 1u);
  ASSERT_TRUE(got[0].properties.message_expiry_interval.has_value());
  EXPECT_LE(*got[0].properties.message_expiry_interval, 57u);
  EXPECT_GE(*got[0].properties.message_expiry_interval, 40u);
}

// A 3.1.1 client's retained publish is stored, and a new 3.1.1 subscription
// is sent it with RETAIN 1 (3.1.1 [MQTT-3.3.1-5], [MQTT-3.3.1-6]).
TEST(Retained, MQTT311_3_3_1_5_and_6) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  Client publisher(cluster, 0, Version::v3_1_1);
  publisher.connect();
  publisher.send(retained_of("t", "one"));
  EXPECT_TRUE(publisher.quiet());
  EXPECT_FALSE(publisher.connection->closed);
  Seen last;
  bool seen = false;
  for (int attempt = 0; attempt < 40 && !seen; ++attempt) {
    last = retained_at(cluster, 1, "t", Version::v3_1_1);
    seen = last == Seen{{"t", "one"}};
  }
  EXPECT_TRUE(seen) << last["t"];
}

// A late subscriber on any node has every retained message under its
// filter, whichever node each was published on (AthenaSIP's step 2).
TEST(Retained, ALateSubscriberAnywhereHasEveryRetainedMessage) {
  Cluster cluster(3);
  ASSERT_TRUE(cluster.joined);
  std::vector<std::unique_ptr<Client>> publishers;
  for (size_t i = 0; i < 3; ++i) {
    publishers.push_back(std::make_unique<Client>(cluster, i));
    publishers.back()->connect();
    publishers.back()->send(retained_of("s/" + std::to_string(i), "ok"));
  }
  const Seen all{{"s/0", "ok"}, {"s/1", "ok"}, {"s/2", "ok"}};
  for (size_t i = 0; i < 3; ++i) {
    Seen last;
    EXPECT_TRUE(eventually(cluster, i, "s/+", all, &last)) << "node " << i << " had " << last.size();
  }
}

// Across a split each side keeps its own latest; after the heal every node
// sends the later of the two writes, by (hlc stamp, node id) (AthenaSIP's
// step 7, its retained half).
TEST(Retained, AfterAHealEveryNodeSendsTheLaterWrite) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  Client left(cluster, 0), right(cluster, 1);
  left.connect();
  right.connect();
  left.send(retained_of("t", "first"));
  ASSERT_TRUE(eventually(cluster, 1, "t", {{"t", "first"}}));
  cluster.nodes.network().partition({{0}, {1}});
  left.send(retained_of("t", "left"));
  ASSERT_TRUE(eventually(cluster, 0, "t", {{"t", "left"}}));
  const auto from = cluster.world.now_ms();
  ASSERT_TRUE(cluster.run([&] { return cluster.world.now_ms() - from > 50; }));
  right.send(retained_of("t", "right"));
  ASSERT_TRUE(eventually(cluster, 1, "t", {{"t", "right"}}));
  EXPECT_EQ(retained_at(cluster, 0, "t"), (Seen{{"t", "left"}}));
  cluster.nodes.network().heal();
  Seen last;
  EXPECT_TRUE(eventually(cluster, 0, "t", {{"t", "right"}}, &last)) << last["t"];
  EXPECT_TRUE(eventually(cluster, 1, "t", {{"t", "right"}}, &last)) << last["t"];
}

// A payload too large for a register is a Dagda object the register names,
// read back whole on another node.
TEST(Retained, APayloadPastARegistersBoundIsKeptAsAnObject) {
  dagda::test::SimStoreOptions options;
  options.keeps_backend = true;
  Cluster cluster(2, options);
  ASSERT_TRUE(cluster.joined);
  Client publisher(cluster, 0);
  publisher.connect();
  std::string large(100 * 1024, 'x');
  for (size_t i = 0; i < large.size(); i += 97) large[i] = static_cast<char>('a' + i % 26);
  publisher.send(retained_of("big", large));
  Seen last;
  EXPECT_TRUE(eventually(cluster, 1, "big", {{"big", large}}, &last)) << last["big"].size();
  EXPECT_EQ(cluster.retained[0]->failed(), 0u);
}

// A retained message whose PUBLISH is past a register's bound even without
// its payload cannot be named by a register: it is refused, counted and
// logged, before its payload is written as an object no commit would claim.
TEST(Retained, APublishPastARegistersBoundWithoutItsPayloadIsRefused) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  auto& space = *cluster.retained[0];
  auto publish = retained_of("wide", std::string(100 * 1024, 'x'));
  // Two properties, each within an MQTT string's 65,535 bytes, past the
  // register's bound together.
  const std::string half(dagda::heads::RegisterMap::value_max_bytes / 2 + 1, 'v');
  publish.properties.user_properties = {{"k", half}, {"l", half}};
  space.retain(publish, "writer");
  ASSERT_TRUE(cluster.run([&] { return space.committed() + space.failed() == 1; }));
  EXPECT_EQ(space.failed(), 1u);
  EXPECT_EQ(retained_at(cluster, 0, "#"), Seen{});
}

// A payload past what one Dagda object holds is refused, counted and
// logged; the node goes on serving.
TEST(Retained, APayloadPastAnObjectsBoundIsRefused) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  auto& space = *cluster.retained[0];
  space.retain(retained_of("huge", std::string(16 * 1024 * 1024 + 1, 'x')), "writer");
  ASSERT_TRUE(cluster.run([&] { return space.committed() + space.failed() == 1; }));
  EXPECT_EQ(space.failed(), 1u);
  space.retain(retained_of("t", "one"), "writer");
  ASSERT_TRUE(cluster.run([&] { return space.committed() + space.failed() == 2; }));
  EXPECT_EQ(space.committed(), 1u);
  EXPECT_EQ(retained_at(cluster, 0, "#"), (Seen{{"t", "one"}}));
}

// Dannan's channel carries a topic of up to 4096 bytes, inside the store's
// 8 KiB key bound, so the channel's is the bound a retained publish meets: a
// topic at it is delivered and kept.
TEST(Retained, ATopicAtTheChannelsBoundIsKept) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  const std::string topic(4096, 'k');
  Client publisher(cluster, 0);
  publisher.connect();
  publisher.send(retained_of(topic, "one"));
  EXPECT_TRUE(eventually(cluster, 0, "#", {{topic, "one"}}));
  EXPECT_EQ(cluster.retained[0]->failed(), 0u);
}

// A retained publish to a topic past the channel's bound ends only that
// connection, Topic Name invalid, before it is delivered or kept.
TEST(Retained, ATopicPastTheChannelsBoundIsNeitherDeliveredNorKept) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  Client client(cluster, 0);
  client.connect();
  client.subscribe({"#"});
  Client publisher(cluster, 0);
  publisher.connect();
  publisher.send(retained_of(std::string(4097, 'k'), "one"));
  EXPECT_EQ(publisher.expect<mqtt::Disconnect>().reason, reason::topic_name_invalid);
  EXPECT_TRUE(publisher.closes());
  EXPECT_TRUE(client.publishes().empty());
  EXPECT_EQ(retained_at(cluster, 0, "#"), Seen{});
  EXPECT_EQ(cluster.retained[0]->failed(), 0u);
}

// The register's value is the publisher's id and its PUBLISH, as sent.
TEST(Retained, AValueRoundTripsThePublishAndItsPublisher) {
  auto publish = retained_of("a/b", "payload");
  publish.properties.content_type = "text/plain";
  publish.properties.user_properties = {{"k", "v"}};
  std::string publisher;
  const auto decoded = decode_retained(encode_retained(publish, "client-1"), &publisher);
  EXPECT_EQ(publisher, "client-1");
  EXPECT_EQ(decoded.topic, "a/b");
  EXPECT_EQ(text(decoded.payload), "payload");
  EXPECT_EQ(decoded.properties.content_type, "text/plain");
  EXPECT_EQ(decoded.properties.user_properties, publish.properties.user_properties);
  EXPECT_THROW(decode_retained(mqtt::Bytes{0, 1, 'x', 0x20}), dannan::net::DecodeError);
}

}  // namespace
}  // namespace lir::broker
