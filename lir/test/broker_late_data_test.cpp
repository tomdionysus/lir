//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include <gtest/gtest.h>

#include <boost/asio/post.hpp>
#include <map>
#include <optional>

#include "dannan/test/fixtures/recording_sink.h"
#include "lir/broker/late_data.h"
#include "lir/test/fixtures/cluster.h"

// What a node wrote while it was away too long to be merged is settled by the
// later write, with its original stamp (the cluster design, 3.9). A message
// the cluster does not hold and may have cleared is left out and logged (the
// maintainer, 2026-12-26).
namespace lir::broker {
namespace {

using namespace std::chrono_literals;
namespace v10 = dagda::v10;
using dagda::heads::Register;
using dannan::status::LogLevel;
using v10::BroughtStanding;
using v10::HandoverSide;

template <typename Id>
Id id_of(uint8_t byte) {
  Id id{};
  id.bytes.fill(byte);
  return id;
}

const auto messages = id_of<dagda::heads::SpaceId>(1);
const auto clients = id_of<dagda::heads::SpaceId>(2);
const auto another = id_of<dagda::heads::SpaceId>(3);
const auto object = id_of<dagda::ObjectId>(9);

Register written(uint64_t stamp, std::vector<dagda::ObjectId> refs = {}) {
  Register out;
  out.stamp = stamp;
  out.refs = std::move(refs);
  return out;
}

Register removal(uint64_t stamp) {
  auto out = written(stamp);
  out.tombstone = true;
  return out;
}

// The hand-over as the contract's text has it: the greater stamp is first,
// and keeping a key as written merges it unless the cluster saw it removed or
// it is below the frontier and not asked for.
class FakeLateData final : public v10::LateDataPort {
 public:
  struct Key {
    std::optional<Register> brought;
    std::optional<Register> held;
    BroughtStanding standing = BroughtStanding::unseen;
  };
  struct Batch {
    v10::LateData told;
    std::map<std::string, Key> keys;
  };

  std::vector<v10::LateData> pending() const override {
    std::vector<v10::LateData> out;
    for (const auto& [token, batch] : batches) out.push_back(batch.told);
    return out;
  }
  uint64_t watch(boost::asio::any_io_executor executor, std::function<void(v10::LateData)> notice) override {
    _watcher = [executor, notice = std::move(notice)](const v10::LateData& late) { boost::asio::post(executor, [notice, late] { notice(late); }); };
    return 7;
  }
  void unwatch(uint64_t token) override {
    EXPECT_EQ(token, 7u);
    _watcher = nullptr;
  }
  void keys(uint64_t token, std::string after, uint32_t limit, std::chrono::milliseconds, boost::asio::any_io_executor executor,
            std::function<void(v10::LateKeys)> done) override {
    ++lists;
    v10::LateKeys out;
    out.refused = refusal(token);
    if (!out.refused.refused()) {
      const auto& held = batches.at(token).keys;
      auto it = held.upper_bound(after);
      for (; it != held.end() && out.keys.size() < limit; ++it) {
        out.keys.push_back({it->first, it->second.standing, it->second.brought && it->second.brought->tombstone});
      }
      if (it != held.end()) out.next = out.keys.back().key;
    }
    answer_with(executor, std::move(done), std::move(out));
  }
  void keep_as_written(uint64_t token, std::string key, bool below_frontier_too, std::chrono::milliseconds, boost::asio::any_io_executor executor,
                       std::function<void(v10::KeptAsWritten)> done) override {
    v10::KeptAsWritten out;
    out.refused = refusal(token);
    if (!out.refused.refused()) {
      auto& at = batches.at(token).keys.at(key);
      out.standing = at.standing;
      const bool below = at.standing == BroughtStanding::below_frontier;
      if (at.standing == BroughtStanding::unseen || (below && below_frontier_too)) {
        out.merged = true;
        if (first(at) == HandoverSide::brought) kept[key] = at.brought->stamp;
        if (first(at) == HandoverSide::brought) at.held = at.brought;
        at.standing = BroughtStanding::none;
      }
      out.stands = first(at);
    }
    answer_with(executor, std::move(done), std::move(out));
  }
  void read_handover(uint64_t token, std::string key, std::chrono::milliseconds, boost::asio::any_io_executor executor,
                     std::function<void(v10::HandoverRead)> done) override {
    v10::HandoverRead out;
    out.refused = refusal(token);
    if (!out.refused.refused()) {
      const auto& at = batches.at(token).keys.at(key);
      out.held_register = at.held;
      out.brought_register = at.brought;
      out.first = first(at);
      out.standing = at.standing;
    }
    answer_with(executor, std::move(done), std::move(out));
  }
  void read_handover(uint64_t token, const dagda::ObjectId&, std::chrono::milliseconds, boost::asio::any_io_executor executor,
                     std::function<void(v10::HandoverRead)> done) override {
    v10::HandoverRead out;
    out.refused = refusal(token);
    if (payload == v10::Absence::none) out.brought = dagda::store::Bytes{1};
    out.absence = payload;
    answer_with(executor, std::move(done), std::move(out));
  }
  void answer(uint64_t token, v10::LateAnswer answer, std::chrono::milliseconds, boost::asio::any_io_executor executor,
              std::function<void(v10::DomainAnswer)> done) override {
    v10::DomainAnswer out;
    out.refused = refusal(token);
    if (!out.refused.refused()) {
      answered.emplace_back(token, answer);
      batches.erase(token);
    }
    answer_with(executor, std::move(done), std::move(out));
  }

  void add(uint64_t token, dagda::heads::SpaceId space, std::map<std::string, Key> keys, v10::LateWhy why = v10::LateWhy::brought) {
    auto& batch = batches[token];
    batch.told.token = token;
    batch.told.why = why;
    batch.told.space = space;
    batch.keys = std::move(keys);
  }
  void tell(uint64_t token) {
    ASSERT_TRUE(_watcher);
    _watcher(batches.at(token).told);
  }
  bool watched() const { return static_cast<bool>(_watcher); }

  std::map<uint64_t, Batch> batches;
  // Calls refused before one is taken.
  size_t refusals = 0;
  // What is known of any payload read.
  v10::Absence payload = v10::Absence::none;
  // The stamp each key was kept under, where the brought write now stands.
  std::map<std::string, uint64_t> kept;
  std::vector<std::pair<uint64_t, v10::LateAnswer>> answered;
  size_t lists = 0;

 private:
  static HandoverSide first(const Key& key) {
    if (!key.brought) return key.held ? HandoverSide::held : HandoverSide::neither;
    return key.held && key.held->stamp >= key.brought->stamp ? HandoverSide::held : HandoverSide::brought;
  }
  v10::Refusal refusal(uint64_t token) {
    v10::Refusal out;
    if (batches.count(token) == 0) out.reason = "no_such_batch";
    if (refusals > 0) {
      --refusals;
      out.reason = "store_unavailable";
    }
    return out;
  }
  template <typename Answer>
  static void answer_with(const boost::asio::any_io_executor& executor, std::function<void(Answer)> done, Answer answer) {
    boost::asio::post(executor, [done = std::move(done), answer = std::move(answer)] { done(answer); });
  }

  std::function<void(const v10::LateData&)> _watcher;
};

struct LateDataTest : testing::Test, test::Cluster {
  LateDataTest() : test::Cluster(1) {}

  void start(LateData::Limits limits = {}) {
    late = std::make_unique<LateData>(port, std::vector<LateData::Space>{{messages, "the retained message on", true}, {clients, "the claim of", false}},
                                      nodes.node(0).context().time(), world.io.get_executor(), dannan::status::ScopedLogger(sink, "late"), limits);
    late->start();
  }
  bool until(const std::function<bool()>& done) { return world.run_until(done, test::max_steps); }
  bool settles(size_t batches = 1) {
    return until([&] { return port.answered.size() == batches; });
  }
  void pass(uint64_t milliseconds) {
    const auto from = world.now_ms();
    ASSERT_TRUE(until([&] { return world.now_ms() - from > milliseconds; }));
  }

  FakeLateData port;
  std::shared_ptr<dannan::test::RecordingSink> sink = std::make_shared<dannan::test::RecordingSink>();
  std::unique_ptr<LateData> late;
};

using Kept = std::map<std::string, uint64_t>;
using Answered = std::vector<std::pair<uint64_t, v10::LateAnswer>>;

TEST_F(LateDataTest, TheLaterWriteStandsUnderItsOwnStamp) {
  port.add(1, messages,
           {{"a/alone", {written(10), std::nullopt}},
            {"a/later", {written(20), written(10)}},
            {"a/earlier", {written(10), written(20)}},
            {"a/removed", {removal(20), written(10)}}});
  start();
  ASSERT_TRUE(settles());
  EXPECT_EQ(port.kept, (Kept{{"a/alone", 10}, {"a/later", 20}, {"a/removed", 20}}));
  EXPECT_EQ(port.answered, (Answered{{1, v10::LateAnswer::take}}));
  EXPECT_EQ(sink->count(LogLevel::warn, ""), 0u);
}

TEST_F(LateDataTest, WhatTheClusterSawRemovedStaysRemoved) {
  port.add(1, messages, {{"a", {written(10), std::nullopt, BroughtStanding::seen_and_removed}}});
  start();
  ASSERT_TRUE(settles());
  EXPECT_TRUE(port.kept.empty());
}

TEST_F(LateDataTest, AMessageTheClusterMayHaveClearedIsLeftOutAndLogged) {
  port.add(1, messages,
           {{"a/message", {written(10), std::nullopt, BroughtStanding::below_frontier}},
            {"a/removal", {removal(10), std::nullopt, BroughtStanding::below_frontier}},
            {"b/live", {written(30), std::nullopt}}},
           v10::LateWhy::below_frontier);
  start();
  ASSERT_TRUE(settles());
  EXPECT_EQ(port.kept, (Kept{{"b/live", 30}}));
  EXPECT_EQ(sink->count(LogLevel::warn, "the retained message on a/message"), 1u);
  EXPECT_EQ(sink->count(LogLevel::warn, ""), 1u);
}

TEST_F(LateDataTest, AClaimTheClusterMayHaveClearedIsDropped) {
  port.add(1, clients, {{"client", {written(10), std::nullopt, BroughtStanding::below_frontier}}}, v10::LateWhy::below_frontier);
  start();
  ASSERT_TRUE(settles());
  EXPECT_TRUE(port.kept.empty());
  EXPECT_EQ(sink->count(LogLevel::warn, ""), 0u);
}

// The cluster still holds an older write, so it never saw the one brought.
TEST_F(LateDataTest, AWriteLaterThanTheOneStillHeldIsKeptBelowTheFrontierToo) {
  port.add(
      1, messages,
      {{"a/later", {written(20), written(10), BroughtStanding::below_frontier}}, {"a/earlier", {written(10), written(20), BroughtStanding::below_frontier}}},
      v10::LateWhy::below_frontier);
  start();
  ASSERT_TRUE(settles());
  EXPECT_EQ(port.kept, (Kept{{"a/later", 20}}));
  EXPECT_EQ(sink->count(LogLevel::warn, ""), 0u);
}

TEST_F(LateDataTest, AMessageWhosePayloadIsGoneIsLeftOutAndLogged) {
  port.payload = v10::Absence::named_and_gone;
  port.add(1, messages, {{"a/large", {written(10, {object}), std::nullopt}}, {"a/small", {written(10), std::nullopt}}});
  start();
  ASSERT_TRUE(settles());
  EXPECT_EQ(port.kept, (Kept{{"a/small", 10}}));
  EXPECT_EQ(sink->count(LogLevel::warn, "the retained message on a/large"), 1u);
}

TEST_F(LateDataTest, AMessageWhosePayloadIsOutOfReachWaitsAndHoldsNoOtherBack) {
  port.payload = v10::Absence::copies_unreachable;
  port.add(1, messages, {{"a/large", {written(10, {object}), std::nullopt}}, {"b/small", {written(10), std::nullopt}}});
  port.add(2, clients, {{"client", {written(10), std::nullopt}}});
  start();
  ASSERT_TRUE(settles());
  EXPECT_EQ(port.kept, (Kept{{"b/small", 10}, {"client", 10}}));
  EXPECT_EQ(port.answered, (Answered{{2, v10::LateAnswer::take}}));
  pass(10000);
  EXPECT_EQ(port.answered.size(), 1u);
  port.payload = v10::Absence::none;
  ASSERT_TRUE(settles(2));
  EXPECT_EQ(port.kept.at("a/large"), 10u);
}

TEST_F(LateDataTest, ARefusalIsTriedAgainAfterADelayThatGrows) {
  port.refusals = 4;
  port.add(1, messages, {{"a", {written(10), std::nullopt}}});
  start({.delay = 1s, .delay_most = 2s});
  const auto from = world.now_ms();
  ASSERT_TRUE(settles());
  // 1 s, then 2 s three times.
  EXPECT_GE(world.now_ms() - from, 7000u);
  EXPECT_LT(world.now_ms() - from, 9000u);
  EXPECT_EQ(port.lists, 5u);
  EXPECT_EQ(port.kept, (Kept{{"a", 10}}));
  EXPECT_EQ(sink->count(LogLevel::warn, "store_unavailable"), 1u);
}

TEST_F(LateDataTest, EveryPageIsSettled) {
  std::map<std::string, FakeLateData::Key> keys;
  Kept all;
  for (int i = 0; i < 25; ++i) {
    const auto key = "topic/" + std::to_string(i);
    keys[key] = {written(10), std::nullopt};
    all[key] = 10;
  }
  port.add(1, messages, std::move(keys));
  start({.page = 10});
  ASSERT_TRUE(settles());
  EXPECT_EQ(port.kept, all);
  EXPECT_EQ(port.lists, 3u);
}

TEST_F(LateDataTest, ABatchHandedOverLaterIsSettledOnce) {
  start();
  pass(100);
  port.add(1, messages, {{"a", {written(10), std::nullopt}}});
  port.tell(1);
  port.tell(1);
  ASSERT_TRUE(settles());
  pass(5000);
  EXPECT_EQ(port.answered.size(), 1u);
  EXPECT_EQ(port.lists, 1u);
}

TEST_F(LateDataTest, WhatIsNotLirsToSettleIsLeftForAnOperator) {
  port.add(1, another, {{"a", {written(10), std::nullopt}}});
  port.add(2, messages, {{"a", {written(10), std::nullopt}}}, v10::LateWhy::no_entry);
  port.add(3, messages, {{"a", {written(10), std::nullopt}}}, v10::LateWhy::after_end);
  port.add(4, clients, {{"client", {written(10), std::nullopt}}});
  start();
  ASSERT_TRUE(settles());
  pass(5000);
  EXPECT_EQ(port.answered, (Answered{{4, v10::LateAnswer::take}}));
  EXPECT_EQ(port.kept, (Kept{{"client", 10}}));
  EXPECT_EQ(sink->count(LogLevel::warn, "waits for an operator"), 3u);
}

// An operator answered it between two tries.
TEST_F(LateDataTest, ABatchAnsweredElsewhereIsLetGo) {
  port.refusals = 1;
  port.add(1, messages, {{"a", {written(10), std::nullopt}}});
  start();
  ASSERT_TRUE(until([&] { return port.lists == 1; }));
  port.batches.clear();
  pass(200000);
  EXPECT_LE(port.lists, 2u);
}

TEST_F(LateDataTest, NoCallFollowsItsEnd) {
  port.refusals = 1000;
  port.add(1, messages, {{"a", {written(10), std::nullopt}}});
  start();
  ASSERT_TRUE(until([&] { return port.lists == 3; }));
  late.reset();
  EXPECT_FALSE(port.watched());
  pass(200000);
  EXPECT_EQ(port.lists, 3u);
  EXPECT_TRUE(port.answered.empty());
}

}  // namespace
}  // namespace lir::broker
