//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "lir/broker/retained_admin.h"
#include "lir/test/fixtures/cluster.h"
#include "lir/test/fixtures/store_cluster.h"

// The retained messages as an administrator reads and clears them
// (TODO/2026-12-23-admin-plugin.md), on Dannan's simulated nodes, each with
// its Dagda store.
namespace lir::broker {
namespace {

using namespace std::chrono_literals;
using contract::RetainedEntry;
using Removed = contract::RetainedAdmin::Removed;
using test::publish_of;
namespace reason = mqtt::reason;

struct Cluster : test::StoreCluster {
  using test::StoreCluster::StoreCluster;
  contract::AllowAll authenticator;
};

struct Client : test::LinkClient {
  Client(Cluster& cluster, size_t node)
      : test::LinkClient(cluster.world.io, cluster.stepper(), *cluster.deliveries.at(node), *cluster.retained.at(node), *cluster.client_ids.at(node),
                         cluster.authenticator, cluster.nodes.node(node).context()) {}
  ~Client() { link->closed(); }
};

// A store with somewhere to put an object; the default keeps registers only.
dagda::test::SimStoreOptions keeps_objects() {
  dagda::test::SimStoreOptions out;
  out.keeps_backend = true;
  return out;
}

std::string text(const mqtt::Bytes& bytes) { return std::string(bytes.begin(), bytes.end()); }

mqtt::Publish retained_of(std::string topic, std::string payload) {
  auto out = publish_of(std::move(topic), std::move(payload));
  out.retain = true;
  return out;
}

// One node's administrator, each call waited for.
class Admin {
 public:
  Admin(Cluster& cluster, size_t node) : _cluster(cluster), _node(node), _admin(*cluster.retained.at(node), *cluster.deliveries.at(node)) {}

  contract::RetainedAdmin::Page page(std::string after, size_t most) {
    return wait<contract::RetainedAdmin::Page>([&](auto done) { _admin.page(std::move(after), most, executor(), done); });
  }
  contract::RetainedAdmin::One one(const std::string& topic) {
    return wait<contract::RetainedAdmin::One>([&](auto done) { _admin.one(topic, executor(), done); });
  }
  contract::RetainedAdmin::Payload payload(const std::string& topic) {
    return wait<contract::RetainedAdmin::Payload>([&](auto done) { _admin.payload(topic, executor(), done); });
  }
  Removed remove(const std::string& topic, const std::optional<std::string>& version) {
    return wait<Removed>([&](auto done) { _admin.remove(topic, version, executor(), done); });
  }
  // Writes `publish` on this node and waits until it is committed.
  void retain(const mqtt::Publish& publish, const std::string& publisher = "sensor") {
    auto& space = *_cluster.retained.at(_node);
    const auto before = space.committed();
    space.retain(publish, publisher);
    ASSERT_TRUE(_cluster.run([&] { return space.committed() > before; }));
  }
  boost::asio::any_io_executor executor() { return _cluster.world.io.get_executor(); }
  RetainedAdministration& port() { return _admin; }

 private:
  template <class T, class Ask>
  T wait(Ask ask) {
    auto out = std::make_shared<std::optional<T>>();
    ask([out](T answer) { *out = std::move(answer); });
    // Posted, never called inline.
    EXPECT_FALSE(out->has_value());
    EXPECT_TRUE(_cluster.run([&] { return out->has_value(); }));
    return out->value_or(T{});
  }

  Cluster& _cluster;
  size_t _node;
  RetainedAdministration _admin;
};

TEST(RetainedAdministration, AMessageIsDescribedAsItWasWritten) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  Admin admin(cluster, 0);
  auto publish = retained_of("a/b", "secret");
  publish.properties.message_expiry_interval = 60;
  const auto before = cluster.stores->api(0).registers().now() / 1'000'000;
  admin.retain(publish, "client-1");
  const auto after = cluster.stores->api(0).registers().now() / 1'000'000;
  const auto found = admin.one("a/b");
  ASSERT_TRUE(found.read);
  ASSERT_TRUE(found.entry.has_value());
  EXPECT_EQ(found.entry->topic, "a/b");
  EXPECT_EQ(found.entry->size, 6u);
  EXPECT_EQ(found.entry->qos, 0);
  EXPECT_EQ(found.entry->publisher, "client-1");
  EXPECT_GE(found.entry->written_unix_ms, before);
  EXPECT_LE(found.entry->written_unix_ms, after);
  ASSERT_TRUE(found.entry->expires_unix_ms.has_value());
  EXPECT_GE(*found.entry->expires_unix_ms, before + 60'000);
  EXPECT_LE(*found.entry->expires_unix_ms, after + 60'000);
  EXPECT_FALSE(found.entry->version.empty());
  EXPECT_EQ(admin.page("", 10).entries, std::vector<RetainedEntry>{*found.entry});
}

TEST(RetainedAdministration, ATopicWithNoMessageHasNone) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  Admin admin(cluster, 0);
  const auto found = admin.one("a/b");
  EXPECT_TRUE(found.read);
  EXPECT_FALSE(found.entry.has_value());
  const auto payload = admin.payload("a/b");
  EXPECT_TRUE(payload.read);
  EXPECT_FALSE(payload.version.has_value());
}

// Read in parts, each topic comes once, in order of its bytes; a cleared one
// does not come.
TEST(RetainedAdministration, TheListIsReadInPartsInTopicOrder) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  Admin admin(cluster, 0);
  for (const auto* topic : {"d", "a/b", "c", "a", "B"}) admin.retain(retained_of(topic, "x"));
  admin.retain(retained_of("c", ""));
  std::vector<std::string> topics;
  std::string after;
  bool ended = false;
  for (int parts = 0; parts < 20 && !ended; ++parts) {
    const auto page = admin.page(after, 2);
    ASSERT_TRUE(page.read);
    EXPECT_LE(page.entries.size(), 2u);
    for (const auto& entry : page.entries) topics.push_back(entry.topic);
    ended = !page.next;
    if (page.next) after = *page.next;
  }
  EXPECT_TRUE(ended);
  EXPECT_EQ(topics, (std::vector<std::string>{"B", "a", "a/b", "d"}));
}

TEST(RetainedAdministration, AnExpiredMessageIsNotShown) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  Admin admin(cluster, 0);
  auto publish = retained_of("short", "x");
  publish.properties.message_expiry_interval = 1;
  admin.retain(publish);
  admin.retain(retained_of("stays", "x"));
  auto& registers = cluster.stores->api(0).registers();
  const auto expired = registers.now() + 1'100'000'000;
  ASSERT_TRUE(cluster.run([&] { return registers.now() > expired; }));
  EXPECT_FALSE(admin.one("short").entry.has_value());
  const auto page = admin.page("", 10);
  ASSERT_EQ(page.entries.size(), 1u);
  EXPECT_EQ(page.entries[0].topic, "stays");
}

// A payload too large for a register is an object: its size is told from the
// register, and its payload read whole, by an administrator and a subscriber.
TEST(RetainedAdministration, ALargePayloadsSizeIsToldFromItsRegister) {
  Cluster cluster(1, keeps_objects());
  ASSERT_TRUE(cluster.joined);
  Admin admin(cluster, 0);
  std::string large(100 * 1024, 'x');
  for (size_t i = 0; i < large.size(); i += 97) large[i] = static_cast<char>('a' + i % 26);
  admin.retain(retained_of("big", large));
  const auto found = admin.one("big");
  ASSERT_TRUE(found.entry.has_value());
  EXPECT_EQ(found.entry->size, large.size());
  const auto payload = admin.payload("big");
  ASSERT_TRUE(payload.read);
  EXPECT_EQ(payload.version, found.entry->version);
  EXPECT_TRUE(text(payload.payload) == large) << payload.payload.size();
  Client client(cluster, 0);
  client.connect();
  client.subscribe({"big"});
  const auto sent = client.publishes();
  ASSERT_EQ(sent.size(), 1u);
  EXPECT_TRUE(text(sent[0].payload) == large) << sent[0].payload.size();
}

// A message written before its size was kept beside the object: the size is
// not known, and is not said to be nothing.
TEST(RetainedAdministration, ASizeThatWasNotRecordedIsNotKnown) {
  Cluster cluster(1, keeps_objects());
  ASSERT_TRUE(cluster.joined);
  Admin admin(cluster, 0);
  auto& api = cluster.stores->api(0);
  const std::string large(100 * 1024, 'x');
  std::optional<dagda::WriteEvidence> written;
  api.objects().write(mqtt::Bytes(large.begin(), large.end()), dagda::WriteOptions{}, 10s, admin.executor(), [&](dagda::WriteEvidence out) { written = out; });
  ASSERT_TRUE(cluster.run([&] { return written.has_value(); }));
  ASSERT_TRUE(written->met);
  std::optional<dagda::RegisterEvidence> committed;
  api.registers().commit(cluster.retained_ids.at(0), {dagda::heads::RegisterOp::put("old", encode_retained(retained_of("old", ""), "sensor"), {written->id})},
                         10s, admin.executor(), [&](dagda::RegisterEvidence out) { committed = out; });
  ASSERT_TRUE(cluster.run([&] { return committed.has_value(); }));
  ASSERT_TRUE(committed->mutation.finished) << committed->mutation.why;
  const auto found = admin.one("old");
  ASSERT_TRUE(found.entry.has_value());
  EXPECT_FALSE(found.entry->size.has_value());
  EXPECT_TRUE(text(admin.payload("old").payload) == large);
}

// Cleared on one node: a subscriber on another is told with an empty message,
// as when a client clears it, and nobody who subscribes later is sent it.
TEST(RetainedAdministration, AClearReachesLiveSubscribersAndLaterOnesGetNothing) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  Admin admin(cluster, 0);
  admin.retain(retained_of("a/b", "one"));
  Client live(cluster, 1);
  live.connect();
  ASSERT_EQ(live.subscribe({"a/#"}).reasons, std::vector<uint8_t>{reason::granted_qos_0});
  (void)live.publishes();
  const auto found = admin.one("a/b");
  ASSERT_TRUE(found.entry.has_value());
  EXPECT_EQ(admin.remove("a/b", found.entry->version), Removed::removed);
  const auto told = live.publishes();
  ASSERT_EQ(told.size(), 1u);
  EXPECT_EQ(told[0].topic, "a/b");
  EXPECT_TRUE(told[0].payload.empty());
  EXPECT_FALSE(admin.one("a/b").entry.has_value());
  Client later(cluster, 0);
  later.connect();
  later.subscribe({"a/#"});
  EXPECT_TRUE(later.publishes().empty());
}

// On a node cut off from its peers a clear stands there, as a client's write
// does (the maintainer, 2026-12-24): it is made, told to the subscribers
// there, said to be not yet safe and counted so, and reaches the peer after
// the heal.
TEST(RetainedAdministration, AClearOnACutOffNodeIsMadeAndNotYetSafe) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  Admin admin(cluster, 0);
  Admin peer(cluster, 1);
  auto& space = *cluster.retained[0];
  admin.retain(retained_of("a/b", "one"));
  ASSERT_EQ(space.not_yet_safe(), 0u);
  ASSERT_TRUE(cluster.run([&] { return peer.one("a/b").entry.has_value(); }));
  Client live(cluster, 0);
  live.connect();
  live.subscribe({"a/#"});
  (void)live.publishes();
  const auto found = admin.one("a/b");
  ASSERT_TRUE(found.entry.has_value());
  const auto failed = space.failed();
  cluster.nodes.network().partition({{0}, {1}});
  EXPECT_EQ(admin.remove("a/b", found.entry->version), Removed::removed_not_yet_safe);
  EXPECT_EQ(space.failed(), failed);
  EXPECT_EQ(space.not_yet_safe(), 1u);
  EXPECT_FALSE(admin.one("a/b").entry.has_value());
  const auto told = live.publishes();
  ASSERT_EQ(told.size(), 1u);
  EXPECT_TRUE(told[0].payload.empty());
  cluster.nodes.network().heal();
  EXPECT_TRUE(cluster.run([&] {
    const auto there = peer.one("a/b");
    return there.read && !there.entry;
  }));
  admin.retain(retained_of("u", "after"));
  EXPECT_EQ(space.not_yet_safe(), 0u);
}

// A large message cleared is no longer kept, so the copies its payload was
// owed are not counted: only the two registers are.
TEST(RetainedAdministration, AClearedPayloadIsOwedNoCopies) {
  Cluster cluster(2, keeps_objects());
  ASSERT_TRUE(cluster.joined);
  Admin admin(cluster, 0);
  auto& space = *cluster.retained[0];
  cluster.nodes.network().partition({{0}, {1}});
  admin.retain(retained_of("big", std::string(100 * 1024, 'x')));
  ASSERT_EQ(space.not_yet_safe(), 2u);
  const auto found = admin.one("big");
  ASSERT_TRUE(found.entry.has_value());
  EXPECT_EQ(admin.remove("big", found.entry->version), Removed::removed_not_yet_safe);
  EXPECT_EQ(space.not_yet_safe(), 2u);
}

TEST(RetainedAdministration, AMessageRewrittenSinceItWasReadIsNotCleared) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  Admin admin(cluster, 0);
  admin.retain(retained_of("a/b", "one"));
  const auto first = admin.one("a/b");
  ASSERT_TRUE(first.entry.has_value());
  // The same bytes again are another write.
  admin.retain(retained_of("a/b", "one"));
  const auto second = admin.one("a/b");
  ASSERT_TRUE(second.entry.has_value());
  EXPECT_NE(second.entry->version, first.entry->version);
  Client live(cluster, 0);
  live.connect();
  live.subscribe({"a/#"});
  (void)live.publishes();
  const auto failed = cluster.retained[0]->failed();
  EXPECT_EQ(admin.remove("a/b", first.entry->version), Removed::changed);
  EXPECT_EQ(admin.remove("a/b", "not a version"), Removed::changed);
  EXPECT_TRUE(live.publishes().empty());
  EXPECT_EQ(admin.one("a/b").entry, second.entry);
  // Nothing went wrong in the store.
  EXPECT_EQ(cluster.retained[0]->failed(), failed);
}

// With no version named, what the node holds is cleared, whichever write it is.
TEST(RetainedAdministration, AClearNamingNoVersionClearsWhatIsHeld) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  Admin admin(cluster, 0);
  admin.retain(retained_of("a/b", "one"));
  admin.retain(retained_of("a/b", "two"));
  Client live(cluster, 0);
  live.connect();
  live.subscribe({"a/#"});
  (void)live.publishes();
  EXPECT_EQ(admin.remove("a/b", std::nullopt), Removed::removed);
  EXPECT_FALSE(admin.one("a/b").entry.has_value());
  const auto told = live.publishes();
  ASSERT_EQ(told.size(), 1u);
  EXPECT_TRUE(told[0].payload.empty());
}

// A client's write that follows the clear on its topic has already been
// delivered: an empty message after it would say it was cleared too.
TEST(RetainedAdministration, AClearFollowedByAWriteDoesNotTellSubscribersItIsGone) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  Admin admin(cluster, 0);
  admin.retain(retained_of("a/b", "one"));
  const auto found = admin.one("a/b");
  ASSERT_TRUE(found.entry.has_value());
  Client live(cluster, 0);
  live.connect();
  live.subscribe({"a/#"});
  (void)live.publishes();
  std::optional<Removed> removed;
  admin.port().remove("a/b", found.entry->version, admin.executor(), [&](Removed out) { removed = out; });
  cluster.deliveries[0]->publish(retained_of("a/b", "two"), "sensor");
  cluster.retained[0]->retain(retained_of("a/b", "two"), "sensor");
  ASSERT_TRUE(cluster.run([&] { return removed.has_value(); }));
  EXPECT_EQ(*removed, Removed::removed);
  const auto told = live.publishes();
  ASSERT_EQ(told.size(), 1u);
  EXPECT_EQ(text(told[0].payload), "two");
  EXPECT_EQ(text(admin.payload("a/b").payload), "two");
}

// A node stopping destroys the administration, then its delivery, then the
// store: a removal still under way is made, and reaches for neither.
TEST(RetainedAdministration, ARemovalThatOutlivesItTellsNobody) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  auto admin = std::make_unique<Admin>(cluster, 0);
  admin->retain(retained_of("a/b", "one"));
  const auto found = admin->one("a/b");
  ASSERT_TRUE(found.entry.has_value());
  Client live(cluster, 0);
  live.connect();
  live.subscribe({"a/#"});
  (void)live.publishes();
  const auto before = cluster.retained[0]->committed();
  std::optional<Removed> removed;
  admin->port().remove("a/b", found.entry->version, admin->executor(), [&](Removed out) { removed = out; });
  admin.reset();
  ASSERT_TRUE(cluster.run([&] { return removed.has_value() && cluster.retained[0]->committed() > before; }));
  EXPECT_EQ(*removed, Removed::removed);
  EXPECT_TRUE(live.publishes().empty());
}

TEST(RetainedAdministration, ASpaceThatIsNotOpenIsNotReadAsEmpty) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  cluster.opens_retained = false;
  cluster.nodes.restart(0);
  Admin admin(cluster, 0);
  EXPECT_FALSE(admin.page("", 10).read);
  EXPECT_FALSE(admin.one("a/b").read);
  EXPECT_FALSE(admin.payload("a/b").read);
  EXPECT_EQ(admin.remove("a/b", "1." + std::string(32, '0')), Removed::failed);
}

}  // namespace
}  // namespace lir::broker
