//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include <gtest/gtest.h>

#include <boost/asio/post.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "lir/broker/retained.h"
#include "lir/test/fixtures/cluster.h"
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
using End = contract::Retained::Page::End;

// One read of a retained space, as a link makes it: wanted until let go.
class Reading {
 public:
  Reading(Cluster& cluster, RetainedSpace& space, const std::string& filter) : _cluster(cluster) {
    space.matching(filter, _wanted, cluster.world.io.get_executor(), [pages = _pages](contract::Retained::Page page) { pages->push_back(std::move(page)); });
  }
  bool ended() const { return !_pages->empty() && _pages->back().end != End::more; }
  bool ends() {
    return _cluster.run([this] { return ended(); });
  }
  End end() const { return _pages->back().end; }
  size_t pages() const { return _pages->size(); }
  std::vector<mqtt::Publish> messages() const {
    std::vector<mqtt::Publish> out;
    for (const auto& page : *_pages) out.insert(out.end(), page.messages.begin(), page.messages.end());
    return out;
  }
  void let_go() { _wanted.reset(); }

 private:
  Cluster& _cluster;
  std::shared_ptr<const void> _wanted = std::make_shared<int>();
  std::shared_ptr<std::vector<contract::Retained::Page>> _pages = std::make_shared<std::vector<contract::Retained::Page>>();
};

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
  Reading reading(cluster, space, "t");
  ASSERT_TRUE(reading.ends());
  EXPECT_EQ(reading.end(), End::done);
  const auto found = reading.messages();
  ASSERT_EQ(found.size(), 1u);
  EXPECT_EQ(text(found[0].payload), "one");
  EXPECT_TRUE(found[0].retain);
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
  // Neither side's write stands in the way of the next.
  left.send(retained_of("t", "after"));
  EXPECT_TRUE(eventually(cluster, 0, "t", {{"t", "after"}}, &last)) << last["t"];
  EXPECT_TRUE(eventually(cluster, 1, "t", {{"t", "after"}}, &last)) << last["t"];
  EXPECT_EQ(cluster.retained[0]->failed(), 0u);
}

// A write on a node cut off from its peers is kept and served there, not
// failed, and counted as not yet safe (the maintainer, 2026-12-24); after the
// heal the next write that finishes makes it so, and the peer has both.
TEST(Retained, AWriteOnACutOffNodeIsKeptAndNotYetSafe) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  auto& space = *cluster.retained[0];
  space.retain(retained_of("t", "before"), "writer");
  ASSERT_TRUE(cluster.run([&] { return space.committed() + space.failed() == 1; }));
  ASSERT_EQ(space.committed(), 1u);
  EXPECT_EQ(space.not_yet_safe(), 0u);
  cluster.nodes.network().partition({{0}, {1}});
  space.retain(retained_of("t", "cut off"), "writer");
  ASSERT_TRUE(cluster.run([&] { return space.committed() + space.failed() == 2; }));
  EXPECT_EQ(space.failed(), 0u);
  EXPECT_EQ(space.not_yet_safe(), 1u);
  Reading reading(cluster, space, "t");
  ASSERT_TRUE(reading.ends());
  const auto found = reading.messages();
  ASSERT_EQ(found.size(), 1u);
  EXPECT_EQ(text(found[0].payload), "cut off");
  cluster.nodes.network().heal();
  Seen last;
  EXPECT_TRUE(eventually(cluster, 1, "t", {{"t", "cut off"}}, &last)) << last["t"];
  space.retain(retained_of("u", "after"), "writer");
  ASSERT_TRUE(cluster.run([&] { return space.committed() + space.failed() == 3; }));
  EXPECT_EQ(space.failed(), 0u);
  EXPECT_EQ(space.not_yet_safe(), 0u);
}

// A node alone so long that its roster has dropped its peer is still not a
// majority: the peer is a member until an operator retires it.
TEST(Retained, AWriteOnANodeLongAloneIsNotYetSafe) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  auto& space = *cluster.retained[0];
  cluster.nodes.network().partition({{0}, {1}});
  ASSERT_TRUE(cluster.run([&] { return cluster.nodes.node(0).context().nodes().active().size() == 1; }));
  space.retain(retained_of("t", "alone"), "writer");
  ASSERT_TRUE(cluster.run([&] { return space.committed() + space.failed() == 1; }));
  EXPECT_EQ(space.committed(), 1u);
  EXPECT_EQ(space.not_yet_safe(), 1u);
}

// The same of a payload kept as an object, whose copies are owed as well as
// its register: both are counted, and both are safe after the heal.
TEST(Retained, ALargePayloadOnACutOffNodeIsKeptAndNotYetSafe) {
  dagda::test::SimStoreOptions options;
  options.keeps_backend = true;
  Cluster cluster(2, options);
  ASSERT_TRUE(cluster.joined);
  auto& space = *cluster.retained[0];
  space.retain(retained_of("t", "before"), "writer");
  ASSERT_TRUE(cluster.run([&] { return space.committed() + space.failed() == 1; }));
  ASSERT_EQ(space.committed(), 1u);
  cluster.nodes.network().partition({{0}, {1}});
  const std::string large(100 * 1024, 'x');
  space.retain(retained_of("big", large), "writer");
  ASSERT_TRUE(cluster.run([&] { return space.committed() + space.failed() == 2; }));
  EXPECT_EQ(space.failed(), 0u);
  EXPECT_EQ(space.not_yet_safe(), 2u);
  Reading reading(cluster, space, "big");
  ASSERT_TRUE(reading.ends());
  const auto found = reading.messages();
  ASSERT_EQ(found.size(), 1u);
  EXPECT_EQ(text(found[0].payload), large);
  cluster.nodes.network().heal();
  Seen last;
  EXPECT_TRUE(eventually(cluster, 1, "big", {{"big", large}}, &last)) << last["big"].size();
  space.retain(retained_of("u", "after"), "writer");
  EXPECT_TRUE(cluster.run([&] { return space.not_yet_safe() == 0; })) << space.not_yet_safe();
  EXPECT_EQ(space.failed(), 0u);
}

// A payload whose message was replaced is no longer kept, so it is not
// counted: only the two registers are.
TEST(Retained, ALargePayloadReplacedOnACutOffNodeIsNotCounted) {
  dagda::test::SimStoreOptions options;
  options.keeps_backend = true;
  Cluster cluster(2, options);
  ASSERT_TRUE(cluster.joined);
  auto& space = *cluster.retained[0];
  space.retain(retained_of("t", "before"), "writer");
  ASSERT_TRUE(cluster.run([&] { return space.committed() + space.failed() == 1; }));
  ASSERT_EQ(space.committed(), 1u);
  cluster.nodes.network().partition({{0}, {1}});
  space.retain(retained_of("t", std::string(100 * 1024, 'x')), "writer");
  space.retain(retained_of("t", "small"), "writer");
  ASSERT_TRUE(cluster.run([&] { return space.committed() + space.failed() == 3; }));
  EXPECT_EQ(space.failed(), 0u);
  EXPECT_EQ(space.not_yet_safe(), 2u);
}

// A write that finished is held by a majority, so it is still read when the
// node that took it goes, at once and for good.
TEST(Retained, AWriteThatFinishedOutlivesItsNode) {
  Cluster cluster(3);
  ASSERT_TRUE(cluster.joined);
  auto& space = *cluster.retained[0];
  space.retain(retained_of("t", "one"), "writer");
  ASSERT_TRUE(cluster.run([&] { return space.committed() + space.failed() == 1; }));
  cluster.nodes.network().partition({{0}, {1, 2}});
  ASSERT_EQ(space.committed(), 1u);
  EXPECT_EQ(space.not_yet_safe(), 0u);
  for (size_t i = 1; i < 3; ++i) {
    Seen last;
    EXPECT_TRUE(eventually(cluster, i, "t", {{"t", "one"}}, &last)) << i << ": " << last["t"];
  }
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

// Node 0 started again on the store it kept, its retained space not opened.
void restart_unopened(Cluster& cluster) {
  cluster.opens_retained = false;
  cluster.nodes.restart(0);
}

dagda::test::SimStoreOptions kept_store() {
  dagda::test::SimStoreOptions options;
  options.keeps_backend = true;
  return options;
}

// Topics past ASCII, whose bytes a signed `char` makes negative: written, read
// by their own name and by a filter, among ASCII ones, then read again, two to a
// page, by the node restarted on the store it kept.
TEST(Retained, TopicsPastAsciiAreKeptThroughARestart) {
  Cluster cluster(1, kept_store());
  ASSERT_TRUE(cluster.joined);
  const std::string accented = "caf\xC3\xA9", kanji = "\xE6\x97\xA5\xE6\x9C\xAC", last = "\xF4\x8F\xBF\xBD";
  const Seen all{{"a/plain", "0"}, {accented + "/door", "1"}, {accented + "/\xC3\xBC", "2"}, {kanji, "3"}, {last + "/z", "4"}};
  for (const auto& [topic, payload] : all) cluster.retained[0]->retain(retained_of(topic, payload), "writer");
  ASSERT_TRUE(cluster.run([&] { return cluster.retained[0]->committed() + cluster.retained[0]->failed() == all.size(); }));
  ASSERT_EQ(cluster.retained[0]->committed(), all.size());
  const auto kept = [&] {
    EXPECT_EQ(retained_at(cluster, 0, "#"), all);
    EXPECT_EQ(retained_at(cluster, 0, accented + "/+"), (Seen{{accented + "/door", "1"}, {accented + "/\xC3\xBC", "2"}}));
    for (const auto& [topic, payload] : all) EXPECT_EQ(retained_at(cluster, 0, topic), (Seen{{topic, payload}}));
  };
  kept();
  cluster.retained_limits.page = 2;
  cluster.nodes.restart(0);
  ASSERT_TRUE(cluster.run([&] { return cluster.opened[0] && cluster.claiming[0]; }));
  kept();
  // Removed by its own name, and no other with it.
  cluster.retained[0]->retain(retained_of(accented + "/\xC3\xBC", ""), "writer");
  ASSERT_TRUE(cluster.run([&] { return cluster.retained[0]->committed() + cluster.retained[0]->failed() == 1; }));
  EXPECT_EQ(retained_at(cluster, 0, accented + "/#"), (Seen{{accented + "/door", "1"}}));
}

// When a read fails (TODO/2026-11-23-retained.md): first what the space does
// about it, on a real store.

// A try that fails is followed by another, and the read then finds what is
// there: here the space opens between two tries.
TEST(Retained, AReadThatFailsIsTriedAgain) {
  Cluster cluster(1, kept_store());
  ASSERT_TRUE(cluster.joined);
  cluster.retained[0]->retain(retained_of("t", "one"), "writer");
  ASSERT_TRUE(cluster.run([&] { return cluster.retained[0]->committed() == 1; }));
  restart_unopened(cluster);
  Reading reading(cluster, *cluster.retained[0], "t");
  // Asked after the read, so it cannot have opened before the first try.
  cluster.open_retained(0);
  ASSERT_TRUE(reading.ends());
  EXPECT_TRUE(cluster.opened[0]);
  EXPECT_EQ(reading.end(), End::done);
  ASSERT_EQ(reading.messages().size(), 1u);
  EXPECT_EQ(text(reading.messages()[0].payload), "one");
}

// A read that cannot be made yet does not end: after its first tries it says
// that more follows, so a SUBACK need not wait, and what is there is sent once
// it can be read.
TEST(Retained, AReadThatCannotBeMadeYetIsGoneOnWith) {
  Cluster cluster(1, kept_store());
  ASSERT_TRUE(cluster.joined);
  cluster.retained[0]->retain(retained_of("t", "one"), "writer");
  ASSERT_TRUE(cluster.run([&] { return cluster.retained[0]->committed() == 1; }));
  restart_unopened(cluster);
  const auto from = cluster.world.now_ms();
  Reading reading(cluster, *cluster.retained[0], "t");
  ASSERT_TRUE(cluster.run([&] { return reading.pages() == 1; }));
  EXPECT_EQ(reading.end(), End::more);
  EXPECT_TRUE(reading.messages().empty());
  // Three tries, with the delay between them on the node's clock.
  EXPECT_GE(cluster.world.now_ms() - from, 1000u);
  // Further tries that fail say nothing.
  cluster.settle(2500ms);
  EXPECT_EQ(reading.pages(), 1u);
  cluster.open_retained(0);
  ASSERT_TRUE(reading.ends());
  EXPECT_EQ(reading.end(), End::done);
  ASSERT_EQ(reading.messages().size(), 1u);
  EXPECT_EQ(text(reading.messages()[0].payload), "one");
}

// Nobody waits for it any more: no try follows, though one would now succeed.
TEST(Retained, AReadNoLongerWantedIsNotTriedAgain) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  restart_unopened(cluster);
  Reading reading(cluster, *cluster.retained[0], "t");
  reading.let_go();
  cluster.open_retained(0);
  const auto from = cluster.world.now_ms();
  ASSERT_TRUE(cluster.run([&] { return cluster.opened[0] && cluster.world.now_ms() - from > 3000; }));
  EXPECT_EQ(reading.pages(), 0u);
}

// The store's data files, cut away under it and put back.
class CutData {
 public:
  explicit CutData(const std::filesystem::path& data) {
    for (const auto& entry : std::filesystem::recursive_directory_iterator(data)) {
      if (!entry.is_regular_file()) continue;
      std::ifstream in(entry.path(), std::ios::binary);
      _files[entry.path()] = std::string(std::istreambuf_iterator<char>(in), {});
      in.close();
      std::filesystem::resize_file(entry.path(), 0);
    }
  }
  size_t count() const { return _files.size(); }
  // Written into the same files, which the store may hold open.
  void put_back() const {
    for (const auto& [path, bytes] : _files) {
      std::fstream out(path, std::ios::binary | std::ios::in | std::ios::out);
      out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }
  }

 private:
  std::map<std::filesystem::path, std::string> _files;
};

// A node whose store holds a large message, `big`, and a small one, `small`.
void keep_big_and_small(Cluster& cluster, const std::string& large) {
  ASSERT_TRUE(cluster.joined);
  auto& space = *cluster.retained[0];
  space.retain(retained_of("big", large), "writer");
  space.retain(retained_of("small", "one"), "writer");
  ASSERT_TRUE(cluster.run([&] { return space.committed() + space.failed() == 2; }));
  ASSERT_EQ(space.committed(), 2u);
}

// A large payload whose object cannot be read holds nothing else back: what
// can be read is sent, and the read goes on until the payload can be too.
TEST(Retained, APayloadThatCannotBeReadFollowsOnceItCan) {
  Cluster cluster(1, kept_store());
  const std::string large(100 * 1024, 'x');
  ASSERT_NO_FATAL_FAILURE(keep_big_and_small(cluster, large));
  const CutData cut(cluster.stores->state(0).parent_path() / "data");
  ASSERT_GT(cut.count(), 0u);
  Reading reading(cluster, *cluster.retained[0], "#");
  ASSERT_TRUE(cluster.run([&] { return reading.pages() > 0; }));
  EXPECT_EQ(reading.end(), End::more);
  ASSERT_EQ(reading.messages().size(), 1u);
  EXPECT_EQ(reading.messages()[0].topic, "small");
  cut.put_back();
  ASSERT_TRUE(reading.ends());
  EXPECT_EQ(reading.end(), End::done);
  const auto found = reading.messages();
  ASSERT_EQ(found.size(), 2u);
  EXPECT_EQ(found[1].topic, "big");
  EXPECT_EQ(text(found[1].payload), large);
}

// A message still missing is sent as it is when it can be read, so one since
// replaced is sent as its replacement.
TEST(Retained, AMissingMessageSinceReplacedIsSentAsItIsNow) {
  Cluster cluster(1, kept_store());
  ASSERT_NO_FATAL_FAILURE(keep_big_and_small(cluster, std::string(100 * 1024, 'x')));
  const CutData cut(cluster.stores->state(0).parent_path() / "data");
  ASSERT_GT(cut.count(), 0u);
  Reading reading(cluster, *cluster.retained[0], "#");
  ASSERT_TRUE(cluster.run([&] { return reading.pages() > 0; }));
  EXPECT_EQ(reading.end(), End::more);
  cluster.retained[0]->retain(retained_of("big", "now small"), "writer");
  ASSERT_TRUE(reading.ends());
  EXPECT_EQ(reading.end(), End::done);
  const auto found = reading.messages();
  ASSERT_EQ(found.size(), 2u);
  EXPECT_EQ(found[1].topic, "big");
  EXPECT_EQ(text(found[1].payload), "now small");
}

// One since removed is missing no longer, and the read ends without it.
TEST(Retained, AMissingMessageSinceRemovedIsNoLongerMissing) {
  Cluster cluster(1, kept_store());
  ASSERT_NO_FATAL_FAILURE(keep_big_and_small(cluster, std::string(100 * 1024, 'x')));
  const CutData cut(cluster.stores->state(0).parent_path() / "data");
  ASSERT_GT(cut.count(), 0u);
  Reading reading(cluster, *cluster.retained[0], "#");
  ASSERT_TRUE(cluster.run([&] { return reading.pages() > 0; }));
  EXPECT_EQ(reading.end(), End::more);
  cluster.retained[0]->retain(retained_of("big", ""), "writer");
  ASSERT_TRUE(reading.ends());
  EXPECT_EQ(reading.end(), End::done);
  ASSERT_EQ(reading.messages().size(), 1u);
  EXPECT_EQ(reading.messages()[0].topic, "small");
}

// A read of more than one page is whole, in topic order, each message once.
TEST(Retained, AReadOfManyPagesIsWhole) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  cluster.retained_limits.page = 2;
  cluster.nodes.restart(0);
  ASSERT_TRUE(cluster.run([&] { return bool(cluster.opened[0]); }));
  auto& space = *cluster.retained[0];
  for (int i = 0; i < 5; ++i) space.retain(retained_of("s/" + std::to_string(i), "ok"), "writer");
  ASSERT_TRUE(cluster.run([&] { return space.committed() == 5; }));
  Reading reading(cluster, space, "s/+");
  ASSERT_TRUE(reading.ends());
  EXPECT_EQ(reading.end(), End::done);
  EXPECT_GE(reading.pages(), 3u);
  const auto found = reading.messages();
  ASSERT_EQ(found.size(), 5u);
  for (int i = 0; i < 5; ++i) EXPECT_EQ(found[i].topic, "s/" + std::to_string(i));
}

// Then what the link does with it, the read answered by the test, so each
// order is the test's.
class ToldRetained final : public contract::Retained {
 public:
  struct Asked {
    std::string filter;
    std::weak_ptr<const void> wanted;
    boost::asio::any_io_executor executor;
    Found found;
    void tell(std::vector<mqtt::Publish> messages, Page::End end) const {
      boost::asio::post(executor, [found = found, page = Page{std::move(messages), end}] { found(page); });
    }
  };
  void retain(const mqtt::Publish&, std::string_view) override {}
  void matching(std::string filter, std::weak_ptr<const void> wanted, boost::asio::any_io_executor executor, Found found) override {
    asked.push_back({std::move(filter), std::move(wanted), std::move(executor), std::move(found)});
  }
  uint64_t not_yet_safe() const noexcept override { return 0; }
  std::vector<Asked> asked;
};

struct ToldCluster : test::Cluster {
  using test::Cluster::Cluster;
  contract::AllowAll authenticator;
  ToldRetained told;
  bool reads(size_t count) {
    return world.run_until([&] { return told.asked.size() >= count; }, test::max_steps);
  }
};

class ToldClient : public test::LinkClient {
 public:
  ToldClient(ToldCluster& cluster, Version version = Version::v5, size_t node = 0)
      : test::LinkClient(
            cluster.world.io,
            {[&cluster](std::function<bool()> done) { return cluster.world.run_until(std::move(done), test::max_steps); }, [&cluster] { cluster.settle(); }},
            *cluster.deliveries.at(node), cluster.told, cluster.client_ids, cluster.authenticator, cluster.nodes.node(node).context(), version) {
    EXPECT_EQ(connect().reason, reason::success);
  }
  // SUBSCRIBE sent, its SUBACK not waited for.
  void ask(const std::string& filter, uint8_t retain_handling = 0, uint16_t packet_id = 1) {
    mqtt::Subscribe subscribe;
    subscribe.packet_id = packet_id;
    mqtt::Subscription subscription{filter};
    subscription.retain_handling = retain_handling;
    subscribe.subscriptions.push_back(subscription);
    send(subscribe);
  }
};

// The SUBACK waits for the read's first page, and comes before it.
TEST(RetainedRead, TheSubackWaitsForTheFirstPage) {
  ToldCluster cluster(1);
  ToldClient client(cluster);
  client.ask("t");
  ASSERT_TRUE(cluster.reads(1));
  EXPECT_TRUE(client.quiet());
  cluster.told.asked[0].tell({retained_of("t", "one")}, End::done);
  EXPECT_EQ(client.expect<mqtt::Suback>().reasons, std::vector<uint8_t>{reason::granted_qos_0});
  EXPECT_EQ(text(client.expect<mqtt::Publish>().payload), "one");
}

// A read that cannot be whole yet: the subscription is granted in every
// version, live messages come, and what is retained follows when it is read.
TEST(RetainedRead, ASubscriptionIsGrantedBeforeItsReadIsWhole) {
  for (const auto version : {Version::v5, Version::v3_1_1, Version::v3_1}) {
    ToldCluster cluster(1);
    ToldClient client(cluster, version), publisher(cluster);
    client.ask("#");
    ASSERT_TRUE(cluster.reads(1));
    cluster.told.asked[0].tell({}, End::more);
    EXPECT_EQ(client.expect<mqtt::Suback>().reasons, std::vector<uint8_t>{reason::granted_qos_0});
    publisher.send(publish_of("live", "now"));
    EXPECT_EQ(client.expect<mqtt::Publish>().topic, "live");
    EXPECT_FALSE(cluster.told.asked[0].wanted.expired());
    cluster.told.asked[0].tell({retained_of("t", "one")}, End::done);
    const auto late = client.expect<mqtt::Publish>();
    EXPECT_EQ(late.topic, "t");
    EXPECT_TRUE(late.retain);
    EXPECT_FALSE(client.connection->closed);
  }
}

// One filter's unfinished read leaves the others as they are.
TEST(RetainedRead, AnUnfinishedReadHoldsBackNoOtherFilter) {
  ToldCluster cluster(1);
  ToldClient client(cluster), publisher(cluster);
  mqtt::Subscribe subscribe;
  subscribe.packet_id = 1;
  subscribe.subscriptions.push_back({"a"});
  subscribe.subscriptions.push_back({"b"});
  client.send(subscribe);
  ASSERT_TRUE(cluster.reads(2));
  for (const auto& asked : cluster.told.asked) asked.tell({}, asked.filter == "a" ? End::more : End::done);
  EXPECT_EQ(client.expect<mqtt::Suback>().reasons, (std::vector<uint8_t>{reason::granted_qos_0, reason::granted_qos_0}));
  publisher.send(publish_of("a", "one"));
  publisher.send(publish_of("b", "two"));
  EXPECT_EQ(client.expect<mqtt::Publish>().topic, "a");
  EXPECT_EQ(client.expect<mqtt::Publish>().topic, "b");
}

// The same filter again while its read goes on, asking for no other: both
// SUBACKs wait for the one read.
TEST(RetainedRead, ASecondSubscribeSharesTheFirstsRead) {
  ToldCluster cluster(1);
  ToldClient client(cluster);
  client.ask("t", 1, 1);
  ASSERT_TRUE(cluster.reads(1));
  client.ask("t", 1, 2);
  EXPECT_TRUE(client.quiet());
  EXPECT_EQ(cluster.told.asked.size(), 1u);
  cluster.told.asked[0].tell({}, End::more);
  EXPECT_EQ(client.expect<mqtt::Suback>().reasons, std::vector<uint8_t>{reason::granted_qos_0});
  EXPECT_EQ(client.expect<mqtt::Suback>().reasons, std::vector<uint8_t>{reason::granted_qos_0});
}

// Asking for them again starts one read in the place of the one still going
// on, which may last as long as a partition: a filter never has two.
TEST(RetainedRead, AskingAgainReplacesTheReadStillGoingOn) {
  ToldCluster cluster(1);
  ToldClient client(cluster);
  client.ask("#", 0, 1);
  ASSERT_TRUE(cluster.reads(1));
  cluster.told.asked[0].tell({retained_of("a", "one")}, End::more);
  client.expect<mqtt::Suback>();
  client.expect<mqtt::Publish>();
  client.ask("#", 0, 2);
  ASSERT_TRUE(cluster.reads(2));
  EXPECT_TRUE(cluster.told.asked[0].wanted.expired());
  cluster.told.asked[0].tell({retained_of("b", "old read")}, End::done);
  EXPECT_TRUE(client.quiet());
  cluster.told.asked[1].tell({retained_of("a", "one"), retained_of("b", "two")}, End::done);
  client.expect<mqtt::Suback>();
  EXPECT_EQ(client.expect<mqtt::Publish>().topic, "a");
  EXPECT_EQ(text(client.expect<mqtt::Publish>().payload), "two");
}

// A message published with RETAIN 1 that arrives live while the read goes on
// settles its topic: the read, which may have found the one before it, sends
// none for it. A removal settles it too; a publish with RETAIN 0 does not.
TEST(RetainedRead, NeverOlderAfterNewer) {
  ToldCluster cluster(2);
  ToldClient client(cluster), publisher(cluster, Version::v5, 1);
  client.ask("#");
  ASSERT_TRUE(cluster.reads(1));
  publisher.send(retained_of("replaced", "new"));
  publisher.send(retained_of("removed", ""));
  publisher.send(publish_of("passing", "live"));
  for (const std::string topic : {"replaced", "removed", "passing"}) EXPECT_EQ(client.expect<mqtt::Publish>().topic, topic);
  cluster.told.asked[0].tell({retained_of("passing", "kept"), retained_of("removed", "old")}, End::more);
  EXPECT_EQ(client.expect<mqtt::Suback>().reasons, std::vector<uint8_t>{reason::granted_qos_0});
  cluster.told.asked[0].tell({retained_of("replaced", "old")}, End::done);
  const auto got = client.publishes();
  ASSERT_EQ(got.size(), 1u);
  EXPECT_EQ(got[0].topic, "passing");
  EXPECT_EQ(text(got[0].payload), "kept");
}

// Once its read has ended, a topic is settled no longer: a later read of the
// same filter sends what it finds.
TEST(RetainedRead, ALaterReadSendsWhatItFinds) {
  ToldCluster cluster(1);
  ToldClient client(cluster), publisher(cluster);
  client.ask("t", 0, 1);
  ASSERT_TRUE(cluster.reads(1));
  publisher.send(retained_of("t", "one"));
  EXPECT_EQ(text(client.expect<mqtt::Publish>().payload), "one");
  cluster.told.asked[0].tell({}, End::done);
  client.expect<mqtt::Suback>();
  client.ask("t", 0, 2);
  ASSERT_TRUE(cluster.reads(2));
  cluster.told.asked[1].tell({retained_of("t", "one")}, End::done);
  client.expect<mqtt::Suback>();
  EXPECT_TRUE(client.expect<mqtt::Publish>().retain);
}

// UNSUBSCRIBE ends the read: it is wanted no longer, the SUBACK is answered,
// and what it still finds is not sent.
TEST(RetainedRead, AnUnsubscribeEndsTheRead) {
  ToldCluster cluster(1);
  ToldClient client(cluster);
  client.ask("t");
  ASSERT_TRUE(cluster.reads(1));
  EXPECT_FALSE(cluster.told.asked[0].wanted.expired());
  mqtt::Unsubscribe unsubscribe;
  unsubscribe.packet_id = 2;
  unsubscribe.filters = {"t"};
  client.send(unsubscribe);
  EXPECT_EQ(client.expect<mqtt::Suback>().reasons, std::vector<uint8_t>{reason::granted_qos_0});
  client.expect<mqtt::Unsuback>();
  EXPECT_TRUE(cluster.told.asked[0].wanted.expired());
  cluster.told.asked[0].tell({retained_of("t", "one")}, End::done);
  EXPECT_TRUE(client.quiet());
}

// So does the end of the connection.
TEST(RetainedRead, ADisconnectEndsTheRead) {
  ToldCluster cluster(1);
  ToldClient client(cluster);
  client.ask("t");
  ASSERT_TRUE(cluster.reads(1));
  client.send(mqtt::Disconnect{});
  ASSERT_TRUE(client.closes());
  EXPECT_TRUE(cluster.told.asked[0].wanted.expired());
  cluster.told.asked[0].tell({}, End::more);
  EXPECT_TRUE(client.quiet());
}

}  // namespace
}  // namespace lir::broker
