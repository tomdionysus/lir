//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "lir/broker/client_ids.h"
#include "lir/test/fixtures/queued_commits.h"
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
using test::QueuedCommits;
namespace reason = mqtt::reason;

struct Cluster : test::StoreCluster {
  explicit Cluster(size_t size, ClientIdSpace::Limits limits = {}, std::optional<size_t> slow_node = {}, Commits commits = {},
                   dagda::test::SimStoreOptions store = {})
      : test::StoreCluster(size, std::move(store), 1, test::Cluster::faults(), limits, slow_node, std::move(commits)) {}
  contract::AllowAll authenticator;
};

class Client : public test::LinkClient {
 public:
  Client(Cluster& cluster, size_t node, Version version = Version::v5) : Client(cluster, node, *cluster.client_ids.at(node), version) {}
  Client(Cluster& cluster, size_t node, contract::ClientIds& client_ids, Version version = Version::v5)
      : test::LinkClient(cluster.world.io, cluster.stepper(), *cluster.deliveries.at(node), *cluster.retained.at(node), client_ids, cluster.authenticator,
                         cluster.nodes.node(node).context(), version),
        speaks(version) {}
  ~Client() { link->closed(); }

  mqtt::Connack connect_as(std::string client_id) {
    mqtt::Connect packet;
    packet.client_id = std::move(client_id);
    return connect(packet);
  }
  // As connect_as, not waiting for the answer.
  void begin(std::string client_id) {
    mqtt::Connect packet;
    packet.version = speaks;
    packet.client_id = std::move(client_id);
    send(packet);
  }
  uint8_t answer() { return expect<mqtt::Connack>().reason; }
  bool open() const { return !connection->closed; }

  const Version speaks;
};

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

// The end of what the cluster's nodes logged: the store says there, and only
// there, why a peer did not take a commit.
std::string last_said(Cluster& cluster, size_t count = 40) {
  const auto lines = cluster.nodes.log->lines();
  std::string out;
  for (size_t i = lines.size() - std::min(count, lines.size()); i < lines.size(); ++i) out += "\n  " + lines[i];
  return out;
}

// Commits on node `node` until its store has cut the client ids' history to the
// current head. Dagda cuts once it holds this many records. The node makes them
// itself: its own commits are a record each, while it takes a peer's several at
// a time and may never hold enough.
void cut_history(Cluster& cluster, size_t node) {
  auto& api = cluster.stores->api(node);
  const size_t threshold = dagda::heads::ExchangeOptions{}.truncate_records;
  const auto records = [&]() -> size_t {
    for (auto* exchange : cluster.stores->node(node).spaces()->exchanges())
      if (exchange->name() == client_id_space) return exchange->space().replica().diagnostics().history_records;
    return 0;
  };
  bool cut = false;
  size_t held_records = records();
  ASSERT_GT(held_records, 0u);
  for (size_t i = 0; i < threshold; ++i) {
    std::optional<dagda::RegisterEvidence> written;
    api.registers().commit(api.heads().id_of(client_id_space), {dagda::heads::RegisterOp::put("other-" + std::to_string(i), {1})}, 10s,
                           cluster.world.io.get_executor(), [&](dagda::RegisterEvidence evidence) { written = std::move(evidence); });
    ASSERT_TRUE(cluster.run([&] { return written.has_value(); }));
    ASSERT_TRUE(written->mutation.finished) << written->mutation.why << last_said(cluster);
    const size_t now = records();
    cut = cut || now < held_records;
    held_records = now;
  }
  ASSERT_TRUE(cut || held_records >= threshold) << held_records;
  ASSERT_TRUE(cluster.run([&] { return cut || records() < threshold; })) << records();
}

// What node `node` is told of its client ids' heads, as its ClientIdSpace is:
// the first move and the newest.
class Moves {
 public:
  Moves(Cluster& cluster, size_t node) : _api(cluster.stores->api(node)), _space(_api.heads().id_of(client_id_space)) {
    const auto watch = _api.heads().watch(_space, cluster.world.io.get_executor(), [this](dagda::heads::HeadMoved moved) {
      if (!first) first = moved;
      newest = moved;
    });
    EXPECT_TRUE(watch.watching) << watch.why;
    _token = watch.token;
  }
  ~Moves() { _api.heads().unwatch(_space, _token); }
  Moves(const Moves&) = delete;
  Moves& operator=(const Moves&) = delete;

  // The node's current view is not at the newest head it was told of.
  bool view_is_behind() const {
    const auto current = _api.heads().current(_space);
    return newest && current.finished && current.view && current.view->hash != newest->after.hash;
  }

  std::optional<dagda::heads::HeadMoved> first;
  std::optional<dagda::heads::HeadMoved> newest;

 private:
  dagda::Context& _api;
  const dagda::heads::SpaceId _space;
  uint64_t _token = 0;
};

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

// Client ids past ASCII, whose bytes a signed `char` makes negative: each
// claimed beside the others, read by its own name and taken over alone, then
// the same on the node restarted on the store it kept: there the claims are
// node 1's, whose connections live on.
TEST(ClientIds, ClientIdsPastAsciiAreKeptThroughARestart) {
  dagda::test::SimStoreOptions store;
  store.keeps_backend = true;
  Cluster cluster(2, {}, {}, {}, store);
  ASSERT_TRUE(cluster.joined);
  const std::vector<std::string> ids{"plain", "caf\xC3\xA9", "caf\xC3\xBC", "\xE6\x97\xA5\xE6\x9C\xAC", "\xF4\x8F\xBF\xBD"};
  std::map<std::string, mqtt::Bytes> kept;
  std::vector<std::unique_ptr<Client>> firsts;
  const auto connect_on = [&](size_t node) {
    for (const auto& id : ids) {
      firsts.push_back(std::make_unique<Client>(cluster, node));
      ASSERT_EQ(firsts.back()->connect_as(id).reason, reason::success);
    }
  };
  // Each of `firsts` is ended by a second connection on node 0, and no other.
  const auto taken_over_alone = [&] {
    for (size_t i = 0; i < ids.size(); ++i) {
      Client second(cluster, 0);
      ASSERT_EQ(second.connect_as(ids[i]).reason, reason::success);
      EXPECT_EQ(firsts[i]->expect<mqtt::Disconnect>().reason, reason::session_taken_over);
      EXPECT_TRUE(second.quiet());
      for (size_t j = i + 1; j < ids.size(); ++j) EXPECT_TRUE(firsts[j]->open()) << i << " ended " << j;
    }
    firsts.clear();
  };
  ASSERT_NO_FATAL_FAILURE(connect_on(0));
  ASSERT_NO_FATAL_FAILURE(taken_over_alone());
  ASSERT_NO_FATAL_FAILURE(connect_on(1));
  for (const auto& id : ids) {
    const auto value = held(cluster, 1, id);
    ASSERT_TRUE(value);
    kept[id] = value->value;
    const auto reached = [&] {
      const auto there = held(cluster, 0, id);
      return there && there->value == kept[id];
    };
    ASSERT_TRUE(cluster.run(reached, 10s));
  }
  cluster.nodes.restart(0);
  ASSERT_TRUE(cluster.run([&] { return cluster.opened[0] && cluster.claiming[0]; }));
  // The space is open before the head it kept is decoded; a read at the node's
  // current view has none until then.
  auto& api = cluster.stores->api(0);
  ASSERT_TRUE(cluster.run([&] { return api.heads().current(api.heads().id_of(client_id_space)).view.has_value(); }));
  for (const auto& id : ids) {
    const auto value = held(cluster, 0, id);
    ASSERT_TRUE(value);
    EXPECT_EQ(value->value, kept[id]);
  }
  ASSERT_NO_FATAL_FAILURE(taken_over_alone());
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
  ASSERT_NO_FATAL_FAILURE(cut_history(cluster, 0));
  ASSERT_FALSE(readable());
  api.heads().unwatch(space, watch.token);
  EXPECT_TRUE(first.open());
  cluster.slow_held = false;
  EXPECT_TRUE(cluster.run([&] { return !first.open(); }, 10s));
  EXPECT_EQ(cluster.client_ids[0]->taken(), 1u);
  EXPECT_TRUE(second.quiet());
  EXPECT_TRUE(second.open());
}

// The same when the takeover is the newest change and the node's current view
// has not reached it: a store tells of a peer's head as it takes it, and its
// view follows later. Nothing more is told of that head, so what is read then
// decides.
TEST(ClientIds, ATakeoverTheViewHasNotReachedEndsTheFirst) {
  Cluster cluster(2, {}, 0);
  ASSERT_TRUE(cluster.joined);
  // A maintenance pass may bring the view level before the test looks: then
  // the next pair is tried.
  std::vector<std::unique_ptr<Client>> firsts, seconds;
  for (size_t i = 0; i < 8; ++i) {
    firsts.push_back(std::make_unique<Client>(cluster, 0));
    ASSERT_EQ(firsts.back()->connect_as("c-" + std::to_string(i)).reason, reason::success);
  }
  cluster.settle();
  Moves moves(cluster, 0);
  cluster.slow_held = true;
  ASSERT_NO_FATAL_FAILURE(cut_history(cluster, 0));
  ASSERT_TRUE(moves.first);
  auto& api = cluster.stores->api(0);
  std::optional<dagda::RegisterChanges> read;
  api.registers().changed(api.heads().id_of(client_id_space), moves.first->before, moves.first->after, "", {}, 100, 10s, cluster.world.io.get_executor(),
                          [&](dagda::RegisterChanges changes) { read = std::move(changes); });
  ASSERT_TRUE(cluster.run([&] { return read.has_value(); }));
  ASSERT_FALSE(read->finished);
  cluster.settle();
  std::optional<size_t> behind;
  for (size_t i = 0; i < firsts.size() && !behind; ++i) {
    const auto told = moves.newest;
    seconds.push_back(std::make_unique<Client>(cluster, 1));
    seconds.back()->begin("c-" + std::to_string(i));
    ASSERT_TRUE(cluster.run([&] { return moves.newest != told; }));
    if (moves.view_is_behind()) behind = i;
  }
  ASSERT_TRUE(behind) << "node 0's view was never behind what it was told of";
  EXPECT_TRUE(firsts[*behind]->open());
  cluster.slow_held = false;
  EXPECT_TRUE(cluster.run([&] { return !firsts[*behind]->open(); }, 10s)) << "pair " << *behind;
  EXPECT_EQ(seconds[*behind]->answer(), reason::success);
  EXPECT_TRUE(seconds[*behind]->quiet());
  EXPECT_TRUE(seconds[*behind]->open());
}

// A takeover told of while every live client id is being read at an older head
// is not taken as covered by that pass.
TEST(ClientIds, ATakeoverToldOfDuringAPassEndsTheFirst) {
  Cluster cluster(2, {}, 0);
  ASSERT_TRUE(cluster.joined);
  std::vector<std::unique_ptr<Client>> firsts;
  for (size_t i = 0; i < 4; ++i) {
    firsts.push_back(std::make_unique<Client>(cluster, 0));
    ASSERT_EQ(firsts.back()->connect_as("c-" + std::to_string(i)).reason, reason::success);
  }
  cluster.settle();
  Moves moves(cluster, 0);
  cluster.slow_held = true;
  // The newest connection is read first: its end shows a pass under way.
  Client third(cluster, 1);
  ASSERT_EQ(third.connect_as("c-3").reason, reason::success);
  ASSERT_TRUE(cluster.run([&] { return moves.first.has_value(); }));
  ASSERT_NO_FATAL_FAILURE(cut_history(cluster, 0));
  cluster.settle();
  const auto head = moves.newest->after;
  ASSERT_TRUE(cluster.run([&] {
    cluster.slow.poll_one();
    return cluster.client_ids[0]->taken() == 1;
  }));
  const auto told = moves.newest;
  Client second(cluster, 1);
  ASSERT_EQ(second.connect_as("c-2").reason, reason::success);
  ASSERT_TRUE(cluster.run([&] { return moves.newest != told; }));
  EXPECT_TRUE(firsts[2]->open());
  cluster.slow_held = false;
  EXPECT_TRUE(cluster.run([&] { return !firsts[2]->open(); }, 10s));
  EXPECT_TRUE(firsts[0]->open());
  EXPECT_TRUE(firsts[1]->open());
  EXPECT_EQ(cluster.client_ids[0]->taken(), 2u);
  // The pass's head is still held, so none of its reads failed for want of it.
  auto& api = cluster.stores->api(0);
  std::optional<dagda::RegisterRead> read;
  api.registers().get_register_at(api.heads().id_of(client_id_space), head, "c-2", 10s, cluster.world.io.get_executor(),
                                  [&](dagda::RegisterRead got) { read = std::move(got); });
  ASSERT_TRUE(cluster.run([&] { return read.has_value(); }));
  EXPECT_TRUE(read->finished) << read->why;
}

// A takeover told of while the first's own claim is still being answered, the
// view behind it when the answer comes, ends the first.
TEST(ClientIds, ATakeoverToldOfDuringAClaimEndsTheFirst) {
  bool hold = false;
  std::function<void()> answer;
  size_t nodes = 0;
  // Node 0's commits are made as ever; while held, one's answer waits.
  const auto commits = [&](ClientIdSpace::Commit store, dannan::Time&) -> ClientIdSpace::Commit {
    if (nodes++ != 0) return store;
    return [&, store = std::move(store)](const dagda::heads::SpaceId& space, std::vector<dagda::heads::RegisterOp> ops, std::chrono::milliseconds deadline,
                                         boost::asio::any_io_executor executor, dagda::Context::Registers::Committed done) {
      store(space, std::move(ops), deadline, executor, [&, executor, done = std::move(done)](dagda::RegisterEvidence evidence) {
        if (!hold) return done(std::move(evidence));
        answer = [executor, done, evidence = std::move(evidence)] { boost::asio::post(executor, [done, evidence] { done(evidence); }); };
      });
    };
  };
  Cluster cluster(2, {}, {}, commits);
  // An answer still held goes before the cluster whose executor it names.
  const std::shared_ptr<void> dropped(nullptr, [&](void*) {
    hold = false;
    answer = nullptr;
  });
  ASSERT_TRUE(cluster.joined);
  auto& api = cluster.stores->api(0);
  Moves moves(cluster, 0);
  bool behind = false;
  for (size_t i = 0; i < 8 && !behind; ++i) {
    const auto id = "c-" + std::to_string(i);
    Client first(cluster, 0), second(cluster, 1);
    hold = true;
    answer = nullptr;
    first.begin(id);
    ASSERT_TRUE(cluster.run([&] { return answer != nullptr; }));
    // Node 1 takes the first's claim, so the second's is the later one.
    for (size_t tries = 0; tries < 20 && !held(cluster, 1, id); ++tries) cluster.settle();
    ASSERT_TRUE(held(cluster, 1, id));
    const auto told = moves.newest;
    second.begin(id);
    ASSERT_TRUE(cluster.run([&] { return moves.newest != told; }));
    // Asked after the node's own read of the same move, so answered after it.
    std::optional<dagda::RegisterChanges> read;
    api.registers().changed(api.heads().id_of(client_id_space), moves.newest->before, moves.newest->after, "", {}, 100, 10s, cluster.world.io.get_executor(),
                            [&](dagda::RegisterChanges changes) { read = std::move(changes); });
    ASSERT_TRUE(cluster.run([&] { return read.has_value(); }));
    ASSERT_TRUE(read->finished) << read->why;
    behind = moves.view_is_behind();
    hold = false;
    answer();
    EXPECT_TRUE(cluster.run([&] { return !first.open(); }, 10s)) << "pair " << i << (behind ? ", the view behind" : ", the view level");
    EXPECT_EQ(second.answer(), reason::success);
    EXPECT_TRUE(second.open());
  }
  EXPECT_TRUE(behind) << "node 0's view was never behind what it was told of";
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
  // Neither side's claim stands in the way of the next.
  Client next(cluster, 0);
  EXPECT_EQ(next.connect_as("c").reason, reason::success);
  EXPECT_TRUE(next.open());
}

// The same however long the split lasts: a claim keeps the time it was made at,
// so no other write a node makes for its live connections puts the older one
// above the newer. The newer one's node makes none here.
TEST(ClientIds, AfterALongSplitTheOlderConnectionEnds) {
  size_t nodes = 0;
  const auto commits = [&](ClientIdSpace::Commit store, dannan::Time&) -> ClientIdSpace::Commit {
    if (nodes++ != 1) return store;
    return [store = std::move(store)](const dagda::heads::SpaceId& space, std::vector<dagda::heads::RegisterOp> ops, std::chrono::milliseconds deadline,
                                      boost::asio::any_io_executor executor, dagda::Context::Registers::Committed done) {
      const bool conditional = std::any_of(ops.begin(), ops.end(), [](const auto& op) { return op.expect.kind != dagda::heads::RegisterExpect::Kind::any; });
      if (!conditional) return store(space, std::move(ops), deadline, std::move(executor), std::move(done));
      boost::asio::post(executor, [done = std::move(done)] {
        dagda::RegisterEvidence evidence;
        evidence.mutation.why = "refused by the test";
        done(std::move(evidence));
      });
    };
  };
  Cluster cluster(2, {}, {}, commits);
  ASSERT_TRUE(cluster.joined);
  cluster.nodes.network().partition({{0}, {1}});
  Client older(cluster, 0);
  ASSERT_EQ(older.connect_as("c").reason, reason::success);
  const auto claimed = held(cluster, 0, "c");
  ASSERT_TRUE(claimed);
  const auto from = cluster.world.now_ms();
  ASSERT_TRUE(cluster.run([&] { return cluster.world.now_ms() - from > 50; }));
  Client newer(cluster, 1);
  ASSERT_EQ(newer.connect_as("c").reason, reason::success);
  ASSERT_TRUE(cluster.run([&] { return cluster.world.now_ms() - from > 2500; }));
  EXPECT_TRUE(older.open());
  EXPECT_TRUE(newer.open());
  const auto kept = held(cluster, 0, "c");
  ASSERT_TRUE(kept);
  EXPECT_EQ(kept->version(), claimed->version());
  cluster.nodes.network().heal();
  const auto healed = cluster.world.now_ms();
  EXPECT_TRUE(cluster.run([&] { return !older.open() || !newer.open() || cluster.world.now_ms() - healed > 30000; }));
  EXPECT_FALSE(older.open());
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

// A connection that ends has its claim removed, on every node, and no other's.
TEST(ClientIds, ADisconnectRemovesTheClaim) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  Client stays(cluster, 0);
  ASSERT_EQ(stays.connect_as("stays").reason, reason::success);
  {
    Client client(cluster, 0);
    ASSERT_EQ(client.connect_as("c").reason, reason::success);
    const auto claimed = held(cluster, 0, "c");
    ASSERT_TRUE(claimed);
    // Nothing removes it by itself, and nothing puts it again.
    EXPECT_FALSE(claimed->expires_ns);
    client.send(mqtt::Disconnect{});
    EXPECT_TRUE(client.closes());
  }
  for (size_t node = 0; node < 2; ++node) {
    EXPECT_TRUE(cluster.run([&] { return !held(cluster, node, "c").has_value(); }, 10s)) << node;
    EXPECT_TRUE(held(cluster, node, "stays").has_value()) << node;
  }
  EXPECT_EQ(cluster.client_ids[0]->claimed(), 2u);
  EXPECT_TRUE(stays.quiet());
}

// A connection ended by a later claim removes nothing: the claim is the later
// one's.
TEST(ClientIds, AConnectionTakenOverRemovesNothing) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  auto first = std::make_unique<Client>(cluster, 0);
  ASSERT_EQ(first->connect_as("c").reason, reason::success);
  Client second(cluster, 0);
  ASSERT_EQ(second.connect_as("c").reason, reason::success);
  const auto claimed = held(cluster, 0, "c");
  ASSERT_TRUE(claimed);
  EXPECT_TRUE(first->closes());
  first.reset();
  cluster.settle();
  const auto kept = held(cluster, 0, "c");
  ASSERT_TRUE(kept);
  EXPECT_EQ(kept->version(), claimed->version());
}

// A client gone while its claim is in a commit leaves nothing behind it.
TEST(ClientIds, AClientGoneWhileItsClaimIsCommittedLeavesNoClaim) {
  QueuedCommits commits;
  Cluster cluster(1, {}, {}, commits.commits());
  ASSERT_TRUE(cluster.joined);
  QueuedCommits::Hold hold(commits);
  auto gone = std::make_unique<Client>(cluster, 0);
  gone->begin("gone");
  ASSERT_TRUE(cluster.run([&] { return commits.asked.size() == 1; }));
  gone.reset();
  cluster.settle();
  hold.release();
  ASSERT_TRUE(cluster.run([&] { return commits.idle(); }));
  EXPECT_TRUE(cluster.run([&] { return !held(cluster, 0, "gone").has_value(); }, 10s));
}

// A claim its commit made too late to be answered is removed: its CONNECT was
// refused.
TEST(ClientIds, AClaimMadeAfterItWasRefusedIsRemoved) {
  QueuedCommits commits;
  Cluster cluster(1, {}, {}, commits.commits());
  ASSERT_TRUE(cluster.joined);
  commits.late = {0};
  Client client(cluster, 0);
  client.begin("c");
  ASSERT_EQ(client.answer(), reason::server_unavailable);
  ASSERT_TRUE(cluster.run([&] { return commits.idle(); }));
  EXPECT_TRUE(cluster.run([&] { return !held(cluster, 0, "c").has_value(); }, 10s));
}

// A node that stopped with connections open removes their claims when it is
// back, and no other node's.
TEST(ClientIds, ANodeBackFromAStopRemovesTheClaimsItLeft) {
  dagda::test::SimStoreOptions store;
  store.keeps_backend = true;
  Cluster cluster(2, {}, {}, {}, store);
  ASSERT_TRUE(cluster.joined);
  Client other(cluster, 1);
  ASSERT_EQ(other.connect_as("other").reason, reason::success);
  // Claimed and never released, as when a node loses its power.
  std::optional<contract::ClientIds::Claim> claim;
  cluster.client_ids[0]->claim("left", cluster.world.io.get_executor(), [&](contract::ClientIds::Claim got) { claim = std::move(got); }, [] {});
  ASSERT_TRUE(cluster.run([&] { return claim.has_value(); }));
  ASSERT_TRUE(claim->claimed) << claim->why;
  ASSERT_TRUE(cluster.run([&] { return held(cluster, 1, "left").has_value() && held(cluster, 0, "other").has_value(); }, 10s));
  cluster.nodes.restart(0);
  ASSERT_TRUE(cluster.run([&] { return cluster.opened[0] && cluster.claiming[0]; }));
  EXPECT_TRUE(cluster.run([&] { return !held(cluster, 1, "left").has_value(); }, 20s));
  EXPECT_TRUE(held(cluster, 1, "other").has_value());
  EXPECT_TRUE(other.quiet());
  EXPECT_TRUE(other.open());
}

// The client left one side of a split for the other, and the side it left
// removes its claim after the other made one: at the heal the removal is the
// later write, and the live connection's claim is made again.
TEST(ClientIds, ARemovalAcrossASplitLeavesTheLiveConnectionItsClaim) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  auto left = std::make_unique<Client>(cluster, 0);
  ASSERT_EQ(left->connect_as("c").reason, reason::success);
  ASSERT_TRUE(cluster.run([&] { return held(cluster, 1, "c").has_value(); }, 10s));
  cluster.nodes.network().partition({{0}, {1}});
  Client live(cluster, 1);
  ASSERT_EQ(live.connect_as("c").reason, reason::success);
  const auto claimed = held(cluster, 1, "c");
  ASSERT_TRUE(claimed);
  const auto from = cluster.world.now_ms();
  ASSERT_TRUE(cluster.run([&] { return cluster.world.now_ms() - from > 50; }));
  left.reset();
  ASSERT_TRUE(cluster.run([&] { return !held(cluster, 0, "c").has_value(); }, 10s));
  cluster.nodes.network().heal();
  EXPECT_TRUE(cluster.run([&] {
    const auto now = held(cluster, 0, "c");
    return now && now->value == claimed->value;
  }));
  EXPECT_TRUE(live.quiet());
  EXPECT_TRUE(live.open());
  Client next(cluster, 0);
  ASSERT_EQ(next.connect_as("c").reason, reason::success);
  EXPECT_EQ(live.expect<mqtt::Disconnect>().reason, reason::session_taken_over);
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

// Claims joined in one commit (TODO/2026-12-11-joined-claims.md), each commit
// taking 25 ms of the world's time.
using Keys = std::vector<std::string>;

std::string burst_id(size_t i) { return "burst-" + std::to_string(i); }

// `count` clients connecting at once: how many were accepted.
size_t burst(Cluster& cluster, std::vector<std::unique_ptr<Client>>& clients, size_t count) {
  for (size_t i = 0; i < count; ++i) clients.push_back(std::make_unique<Client>(cluster, 0));
  for (size_t i = 0; i < count; ++i) clients[i]->begin(burst_id(i));
  size_t accepted = 0;
  for (auto& client : clients) accepted += client->answer() == reason::success ? 1 : 0;
  return accepted;
}

// One by one, 1000 commits of 25 ms take 25 s, past the 10 s a claim has. Their
// leaving at once is a few commits too.
TEST(ClientIds, AThousandConnectsAtOnceAreAccepted) {
  QueuedCommits commits;
  Cluster cluster(1, {}, {}, commits.commits());
  ASSERT_TRUE(cluster.joined);
  std::vector<std::unique_ptr<Client>> clients;
  EXPECT_EQ(burst(cluster, clients, 1000), 1000u);
  EXPECT_LE(commits.asked.size(), 3u);
  const auto made = commits.asked.size();
  clients.clear();
  EXPECT_TRUE(cluster.run([&] { return commits.asked.size() > made && commits.idle(); }));
  cluster.settle();
  EXPECT_LE(commits.asked.size(), made + 3);
  for (const size_t i : {0u, 500u, 999u}) EXPECT_FALSE(held(cluster, 0, burst_id(i)).has_value()) << i;
  EXPECT_EQ(cluster.client_ids[0]->claimed(), 1000u);
}

// The same when each client id has a register already, of connections on
// another node: there, or node 1 would remove them as left over.
TEST(ClientIds, AThousandConnectsAtOnceWithTheirRegistersHeldAreAccepted) {
  QueuedCommits commits;
  size_t nodes = 0;
  // Node 0's commits only.
  Cluster cluster(2, {}, {}, [&, queued = commits.commits()](ClientIdSpace::Commit store, dannan::Time& time) -> ClientIdSpace::Commit {
    if (nodes++ == 0) return queued(std::move(store), time);
    return store;
  });
  ASSERT_TRUE(cluster.joined);
  std::vector<std::optional<contract::ClientIds::Claim>> claims(1000);
  for (size_t i = 0; i < claims.size(); ++i)
    cluster.client_ids[1]->claim(
        burst_id(i), cluster.world.io.get_executor(), [&claims, i](contract::ClientIds::Claim got) { claims[i] = std::move(got); }, [] {});
  ASSERT_TRUE(cluster.run([&] { return std::all_of(claims.begin(), claims.end(), [](const auto& claim) { return claim && claim->claimed; }); }));
  ASSERT_TRUE(cluster.run([&] { return held(cluster, 0, burst_id(0)).has_value() && held(cluster, 0, burst_id(999)).has_value(); }, 10s));
  std::vector<std::unique_ptr<Client>> clients;
  EXPECT_EQ(burst(cluster, clients, 1000), 1000u);
  EXPECT_LE(commits.asked.size(), 3u);
  EXPECT_EQ(cluster.client_ids[0]->taken(), 0u);
}

// A client alone waits for no other: its claim is in a commit with no time
// passed.
TEST(ClientIds, AConnectAloneIsCommittedAtOnce) {
  QueuedCommits commits;
  Cluster cluster(1, {}, {}, commits.commits());
  ASSERT_TRUE(cluster.joined);
  Client client(cluster, 0);
  const auto before = cluster.nodes.node(0).context().time().now();
  client.begin("c");
  ASSERT_TRUE(cluster.run([&] { return !commits.asked.empty(); }));
  EXPECT_TRUE(commits.asked[0].at == before);
  EXPECT_EQ(client.answer(), reason::success);
}

// Two claims of one client id are never in one commit, which would keep the
// later and say nothing: both are accepted, in order, and the first is then
// taken over.
TEST(ClientIds, TwoConnectsWaitingWithOneClientIdAreCommittedInOrder) {
  QueuedCommits commits;
  Cluster cluster(1, {}, {}, commits.commits());
  ASSERT_TRUE(cluster.joined);
  QueuedCommits::Hold hold(commits);
  Client other(cluster, 0);
  other.begin("other");
  ASSERT_TRUE(cluster.run([&] { return commits.asked.size() == 1; }));
  Client first(cluster, 0);
  first.begin("c");
  cluster.settle();
  Client second(cluster, 0);
  second.begin("c");
  cluster.settle();
  hold.release();
  EXPECT_EQ(other.answer(), reason::success);
  EXPECT_EQ(first.answer(), reason::success);
  EXPECT_EQ(second.answer(), reason::success);
  EXPECT_EQ(first.expect<mqtt::Disconnect>().reason, reason::session_taken_over);
  EXPECT_TRUE(second.quiet());
  EXPECT_TRUE(second.open());
  ASSERT_EQ(commits.asked.size(), 3u);
  EXPECT_EQ(commits.asked[1].keys, Keys{"c"});
  EXPECT_EQ(commits.asked[2].keys, Keys{"c"});
}

TEST(ClientIds, NoConnackComesBeforeItsCommitHasFinished) {
  QueuedCommits commits;
  Cluster cluster(1, {}, {}, commits.commits());
  ASSERT_TRUE(cluster.joined);
  QueuedCommits::Hold hold(commits);
  Client one(cluster, 0), two(cluster, 0), three(cluster, 0);
  one.begin("one");
  two.begin("two");
  three.begin("three");
  EXPECT_TRUE(one.quiet());
  EXPECT_TRUE(two.quiet());
  EXPECT_TRUE(three.quiet());
  EXPECT_EQ(commits.asked.size(), 1u);
  hold.release();
  EXPECT_EQ(one.answer(), reason::success);
  EXPECT_EQ(two.answer(), reason::success);
  EXPECT_EQ(three.answer(), reason::success);
  EXPECT_EQ(commits.asked.size(), 2u);
}

TEST(ClientIds, ACommitNotFinishedRefusesItsOwnClaimsOnly) {
  QueuedCommits commits;
  Cluster cluster(1, {}, {}, commits.commits());
  ASSERT_TRUE(cluster.joined);
  commits.refused = {1};
  QueuedCommits::Hold hold(commits);
  Client before(cluster, 0), one(cluster, 0), two(cluster, 0), after(cluster, 0);
  before.begin("before");
  ASSERT_TRUE(cluster.run([&] { return commits.asked.size() == 1; }));
  one.begin("one");
  two.begin("two");
  cluster.settle();
  hold.release();
  ASSERT_TRUE(cluster.run([&] { return commits.asked.size() == 2; }));
  after.begin("after");
  EXPECT_EQ(before.answer(), reason::success);
  EXPECT_EQ(one.answer(), reason::server_unavailable);
  EXPECT_EQ(two.answer(), reason::server_unavailable);
  EXPECT_EQ(after.answer(), reason::success);
}

// A claim no majority holds yet stands on this node: its CONNECT is accepted
// (the maintainer, 2026-12-24), a later one still ends it, and the next commit
// that finishes makes it safe.
TEST(ClientIds, AClaimShortOfAMajorityIsAccepted) {
  QueuedCommits commits;
  Cluster cluster(1, {}, {}, commits.commits());
  ASSERT_TRUE(cluster.joined);
  commits.short_of = {0};
  Client first(cluster, 0);
  ASSERT_EQ(first.connect_as("c").reason, reason::success);
  EXPECT_EQ(cluster.client_ids[0]->claimed(), 1u);
  EXPECT_EQ(cluster.client_ids[0]->not_yet_safe(), 1u);
  EXPECT_TRUE(held(cluster, 0, "c").has_value());
  EXPECT_TRUE(first.quiet());
  Client second(cluster, 0);
  ASSERT_EQ(second.connect_as("c").reason, reason::success);
  EXPECT_EQ(cluster.client_ids[0]->not_yet_safe(), 0u);
  EXPECT_EQ(first.expect<mqtt::Disconnect>().reason, reason::session_taken_over);
}

// The same on a node cut off from its peers.
TEST(ClientIds, AConnectOnACutOffNodeIsAcceptedAndNotYetSafe) {
  Cluster cluster(2);
  ASSERT_TRUE(cluster.joined);
  Client before(cluster, 0);
  ASSERT_EQ(before.connect_as("before").reason, reason::success);
  EXPECT_EQ(cluster.client_ids[0]->not_yet_safe(), 0u);
  cluster.nodes.network().partition({{0}, {1}});
  Client client(cluster, 0);
  ASSERT_EQ(client.connect_as("c").reason, reason::success);
  EXPECT_EQ(cluster.client_ids[0]->not_yet_safe(), 1u);
  EXPECT_TRUE(client.open());
}

// Dagda may land a commit past its deadline, before the next one starts. The
// refused connection's claim does not end the newer one.
TEST(ClientIds, ACommitThatLandsLateDoesNotEndTheNextConnection) {
  QueuedCommits commits;
  Cluster cluster(1, {}, {}, commits.commits());
  ASSERT_TRUE(cluster.joined);
  commits.late = {0};
  Client older(cluster, 0);
  older.begin("c");
  EXPECT_EQ(older.answer(), reason::server_unavailable);
  Client newer(cluster, 0);
  newer.begin("c");
  EXPECT_EQ(newer.answer(), reason::success);
  EXPECT_TRUE(newer.quiet());
  EXPECT_TRUE(newer.open());
  EXPECT_EQ(cluster.client_ids[0]->taken(), 0u);
}

// Past either bound of the claims waiting a CONNECT is told at once that the
// server is busy, 3.1.1 with return code 3; those waiting are accepted, and so
// is the client when it tries again.
void refuses_past(ClientIdSpace::Limits limits, const std::string& id) {
  QueuedCommits commits;
  Cluster cluster(1, limits, {}, commits.commits());
  ASSERT_TRUE(cluster.joined);
  QueuedCommits::Hold hold(commits);
  std::vector<std::unique_ptr<Client>> waiting;
  for (size_t i = 0; i < 4; ++i) {
    waiting.push_back(std::make_unique<Client>(cluster, 0));
    waiting.back()->begin(id + std::to_string(i));
    cluster.settle(50ms);
  }
  // The first is in the commit under way; three wait.
  ASSERT_EQ(commits.asked.size(), 1u);
  Client five(cluster, 0);
  five.begin(id + "5");
  EXPECT_EQ(five.answer(), reason::server_busy);
  EXPECT_TRUE(five.closes());
  Client three(cluster, 0, Version::v3_1_1);
  three.begin(id + "6");
  EXPECT_EQ(three.answer(), 3);
  EXPECT_TRUE(three.closes());
  hold.release();
  for (auto& client : waiting) EXPECT_EQ(client->answer(), reason::success);
  Client again(cluster, 0);
  again.begin(id + "5");
  EXPECT_EQ(again.answer(), reason::success);
}

TEST(ClientIds, PastTheClaimsWaitingAConnectIsToldTheServerIsBusy) {
  ClientIdSpace::Limits limits;
  limits.claims_per_commit = 2;
  limits.claims_waiting = 3;
  refuses_past(limits, "c");
}

TEST(ClientIds, PastTheBytesWaitingAConnectIsToldTheServerIsBusy) {
  ClientIdSpace::Limits limits;
  limits.bytes_per_commit = 2500;
  limits.bytes_waiting = 3500;  // three claims of 1000 bytes and a token
  refuses_past(limits, std::string(1000, 'c'));
}

// A commit holds no more than either of its bounds.
TEST(ClientIds, ACommitHoldsNoMoreThanItsBounds) {
  ClientIdSpace::Limits by_count;
  by_count.claims_per_commit = 2;
  ClientIdSpace::Limits by_bytes;
  by_bytes.bytes_per_commit = 2500;
  for (const auto& limits : {by_count, by_bytes}) {
    QueuedCommits commits;
    Cluster cluster(1, limits, {}, commits.commits());
    ASSERT_TRUE(cluster.joined);
    QueuedCommits::Hold hold(commits);
    std::vector<std::unique_ptr<Client>> clients;
    for (size_t i = 0; i < 6; ++i) {
      clients.push_back(std::make_unique<Client>(cluster, 0));
      clients.back()->begin(std::string(1000, 'c') + std::to_string(i));
      cluster.settle(50ms);
    }
    hold.release();
    for (auto& client : clients) EXPECT_EQ(client->answer(), reason::success);
    std::vector<size_t> sizes;
    for (const auto& commit : commits.asked) sizes.push_back(commit.keys.size());
    EXPECT_EQ(sizes, (std::vector<size_t>{1, 2, 2, 1}));
  }
}

// A claim not in a commit in time is refused, though the one under way has
// not ended, and is in none after.
TEST(ClientIds, AClaimThatWaitsTooLongIsRefused) {
  QueuedCommits commits;
  ClientIdSpace::Limits limits;
  limits.wait = 200ms;
  Cluster cluster(1, limits, {}, commits.commits());
  ASSERT_TRUE(cluster.joined);
  QueuedCommits::Hold hold(commits);
  Client one(cluster, 0);
  one.begin("one");
  ASSERT_TRUE(cluster.run([&] { return commits.asked.size() == 1; }));
  Client two(cluster, 0);
  two.begin("two");
  cluster.settle();
  hold.release();
  EXPECT_EQ(two.answer(), reason::server_unavailable);
  EXPECT_TRUE(two.closes());
  EXPECT_EQ(one.answer(), reason::success);
  cluster.settle();
  EXPECT_EQ(commits.asked.size(), 1u);
}

TEST(ClientIds, AClientGoneWhileItsClaimWaitsIsNotCommitted) {
  QueuedCommits commits;
  Cluster cluster(1, {}, {}, commits.commits());
  ASSERT_TRUE(cluster.joined);
  QueuedCommits::Hold hold(commits);
  Client one(cluster, 0);
  one.begin("one");
  ASSERT_TRUE(cluster.run([&] { return commits.asked.size() == 1; }));
  auto gone = std::make_unique<Client>(cluster, 0);
  gone->begin("gone");
  Client stays(cluster, 0);
  stays.begin("stays");
  cluster.settle();
  gone.reset();
  cluster.settle();
  hold.release();
  EXPECT_EQ(one.answer(), reason::success);
  EXPECT_EQ(stays.answer(), reason::success);
  ASSERT_EQ(commits.asked.size(), 2u);
  EXPECT_EQ(commits.asked[1].keys, Keys{"stays"});
}

// Every claim is answered when the space is destroyed, as a node stops: those
// waiting refused, the one under way by its commit.
TEST(ClientIds, DestroyingTheSpaceAnswersTheClaimsWaiting) {
  QueuedCommits commits;
  Cluster cluster(1, {}, {}, commits.commits());
  ASSERT_TRUE(cluster.joined);
  QueuedCommits::Hold hold(commits);
  std::vector<std::optional<contract::ClientIds::Claim>> answers(3);
  for (size_t i = 0; i < answers.size(); ++i)
    cluster.client_ids[0]->claim(
        burst_id(i), cluster.world.io.get_executor(), [&answers, i](contract::ClientIds::Claim claim) { answers[i] = std::move(claim); }, [] {});
  cluster.settle();
  EXPECT_EQ(commits.asked.size(), 1u);
  cluster.client_ids[0].reset();
  cluster.settle();
  hold.release();
  ASSERT_TRUE(cluster.run([&] { return answers[0] && answers[1] && answers[2]; }));
  EXPECT_TRUE(answers[0]->claimed);
  EXPECT_FALSE(answers[1]->claimed);
  EXPECT_FALSE(answers[2]->claimed);
  cluster.settle();
  EXPECT_EQ(commits.asked.size(), 1u);
}

// Removals past one commit's bound are made a commit at a time.
TEST(ClientIds, RemovalsPastACommitsBoundAreMadeInSeveral) {
  QueuedCommits commits;
  ClientIdSpace::Limits limits;
  limits.claims_per_commit = 3;
  Cluster cluster(1, limits, {}, commits.commits());
  ASSERT_TRUE(cluster.joined);
  std::vector<std::unique_ptr<Client>> clients;
  ASSERT_EQ(burst(cluster, clients, 7), 7u);
  clients.clear();
  for (size_t i = 0; i < 7; ++i) EXPECT_TRUE(cluster.run([&] { return !held(cluster, 0, burst_id(i)).has_value(); }, 10s)) << i;
  std::map<std::string, size_t> removals;
  size_t largest = 0;
  for (const auto& commit : commits.asked) {
    largest = std::max(largest, commit.keys.size());
    if (!commit.conditional) continue;
    for (const auto& key : commit.keys) ++removals[key];
  }
  EXPECT_EQ(largest, 3u);
  EXPECT_EQ(removals.size(), 7u);
  for (const auto& [key, count] : removals) EXPECT_EQ(count, 1u) << key;
}

// A CONNECT during removals of several commits is in the next one.
TEST(ClientIds, AConnectDuringRemovalsIsInTheNextCommit) {
  QueuedCommits commits;
  ClientIdSpace::Limits limits;
  limits.claims_per_commit = 2;
  Cluster cluster(1, limits, {}, commits.commits());
  ASSERT_TRUE(cluster.joined);
  std::vector<std::unique_ptr<Client>> clients;
  ASSERT_EQ(burst(cluster, clients, 5), 5u);
  ASSERT_TRUE(cluster.run([&] { return commits.idle(); }));
  const auto removing = commits.asked.size();
  QueuedCommits::Hold hold(commits);
  clients.clear();
  ASSERT_TRUE(cluster.run([&] { return commits.asked.size() > removing; }));
  ASSERT_TRUE(commits.asked[removing].conditional);
  Client client(cluster, 0);
  client.begin("new");
  cluster.settle(100ms);
  hold.release();
  EXPECT_EQ(client.answer(), reason::success);
  ASSERT_TRUE(cluster.run([&] { return commits.asked.size() >= removing + 3; }));
  EXPECT_EQ(commits.asked[removing + 1].keys, Keys{"new"});
  EXPECT_TRUE(commits.asked[removing + 2].conditional);
  EXPECT_EQ(commits.asked[removing + 2].keys.size(), 2u);
}

// A removal that does not stand is made again, and no claim waits for it.
TEST(ClientIds, ARemovalThatDoesNotStandIsMadeAgain) {
  QueuedCommits commits;
  Cluster cluster(1, {}, {}, commits.commits());
  ASSERT_TRUE(cluster.joined);
  auto client = std::make_unique<Client>(cluster, 0);
  ASSERT_EQ(client->connect_as("c").reason, reason::success);
  ASSERT_TRUE(cluster.run([&] { return commits.idle(); }));
  const auto removal = commits.asked.size();
  commits.refused = {removal};
  client.reset();
  ASSERT_TRUE(cluster.run([&] { return commits.asked.size() > removal && commits.idle(); }));
  Client other(cluster, 0);
  ASSERT_EQ(other.connect_as("other").reason, reason::success);
  EXPECT_TRUE(cluster.run([&] { return !held(cluster, 0, "c").has_value(); }, 10s));
  EXPECT_TRUE(other.open());
}

// A node gone for good can remove nothing itself: another removes the claims
// it made, and no one else's.
TEST(ClientIds, ANodeGoneForGoodHasItsClaimsRemoved) {
  Cluster cluster(3);
  ASSERT_TRUE(cluster.joined);
  const auto gone = cluster.nodes.node(2).context().nodes().self();
  Client here(cluster, 0);
  ASSERT_EQ(here.connect_as("here").reason, reason::success);
  Client there(cluster, 1);
  ASSERT_EQ(there.connect_as("there").reason, reason::success);
  std::optional<contract::ClientIds::Claim> claim;
  cluster.client_ids[2]->claim("left", cluster.world.io.get_executor(), [&](contract::ClientIds::Claim got) { claim = std::move(got); }, [] {});
  ASSERT_TRUE(cluster.run([&] { return claim.has_value(); }));
  ASSERT_TRUE(claim->claimed) << claim->why;
  ASSERT_TRUE(cluster.run([&] { return held(cluster, 0, "left").has_value() && held(cluster, 0, "there").has_value(); }, 10s));
  cluster.nodes.stop(2);
  cluster.client_ids[0]->node_gone(gone);
  EXPECT_TRUE(cluster.run([&] { return !held(cluster, 1, "left").has_value(); }, 20s));
  EXPECT_TRUE(held(cluster, 0, "here").has_value());
  EXPECT_TRUE(held(cluster, 0, "there").has_value());
  EXPECT_TRUE(here.quiet());
  EXPECT_TRUE(there.quiet());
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
