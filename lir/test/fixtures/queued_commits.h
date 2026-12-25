//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <boost/asio/post.hpp>
#include <chrono>
#include <cstddef>
#include <deque>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "lir/broker/client_ids.h"
#include "lir/test/fixtures/store_cluster.h"

// One node's commits of client ids, made as Dagda makes a space's: one at a
// time, first in first out, each taking `takes` of the world's time before the
// store's own commit, and one whose deadline passed in the queue never made.
// On the world's thread. Made before the cluster that uses it.
namespace lir::test {

class QueuedCommits {
 public:
  struct Asked {
    std::vector<std::string> keys;
    // Its operations name the version they replace: the refresh's.
    bool conditional = false;
    dannan::contract::TimePoint at;
  };

  // While one lives and is not released, the commit under way does not end.
  // Made after the cluster, so a test that ends early still lets the queue
  // drain before the world goes.
  class Hold {
   public:
    explicit Hold(QueuedCommits& commits) : _commits(commits) { _commits._held = true; }
    ~Hold() { release(); }
    Hold(const Hold&) = delete;
    Hold& operator=(const Hold&) = delete;
    void release() { _commits._held = false; }

   private:
    QueuedCommits& _commits;
  };

  std::chrono::milliseconds takes{25};
  // By the order asked: `refused` are not made and not finished; `late` are
  // not finished by their deadline, and made all the same, before the next;
  // `short_of` are made, and answered as held by no majority.
  std::set<size_t> refused;
  std::set<size_t> late;
  std::set<size_t> short_of;
  // Every commit asked for, in order.
  std::vector<Asked> asked;

  StoreCluster::Commits commits() {
    return [this](broker::ClientIdSpace::Commit store, dannan::Time& time) -> broker::ClientIdSpace::Commit {
      _store = std::move(store);
      _time = &time;
      return [this](const dagda::heads::SpaceId& space, std::vector<dagda::heads::RegisterOp> ops, std::chrono::milliseconds deadline,
                    boost::asio::any_io_executor executor, dagda::Context::Registers::Committed done) {
        Asked asking;
        for (const auto& op : ops) {
          asking.keys.push_back(op.key);
          asking.conditional = asking.conditional || op.expect.kind == dagda::heads::RegisterExpect::Kind::version;
        }
        asking.at = _time->now();
        asked.push_back(std::move(asking));
        _waiting.push_back({asked.size() - 1, space, std::move(ops), deadline, std::move(executor), std::move(done), _time->now()});
        if (_waiting.size() == 1) begin();
      };
    };
  }
  bool idle() const { return _waiting.empty(); }

 private:
  struct Waiting {
    size_t index;
    dagda::heads::SpaceId space;
    std::vector<dagda::heads::RegisterOp> ops;
    std::chrono::milliseconds deadline;
    boost::asio::any_io_executor executor;
    dagda::Context::Registers::Committed done;
    dannan::contract::TimePoint since;
  };

  void begin() {
    auto& front = _waiting.front();
    if (_time->now() - front.since > front.deadline) {
      unfinished(front, "the deadline passed before the commit was made");
      return next();
    }
    _time->after(takes, [this] { end(); });
  }

  void end() {
    if (_held) {
      _time->after(takes, [this] { end(); });
      return;
    }
    auto& front = _waiting.front();
    if (refused.contains(front.index)) {
      unfinished(front, "refused by the test");
      return next();
    }
    const bool is_late = late.contains(front.index);
    const bool is_short = short_of.contains(front.index);
    if (is_late) unfinished(front, "the deadline passed");
    _store(front.space, std::move(front.ops), front.deadline, front.executor, [this, is_late, is_short, done = front.done](dagda::RegisterEvidence evidence) {
      if (is_short && evidence.mutation.finished) {
        evidence.mutation.finished = false;
        evidence.mutation.short_of_majority = true;
        evidence.mutation.settled = dagda::MutationSettled::short_of_majority;
        evidence.mutation.why = "held by no majority, by the test";
      }
      if (!is_late) done(std::move(evidence));
      next();
    });
  }

  void next() {
    _waiting.pop_front();
    if (!_waiting.empty()) begin();
  }

  static void unfinished(const Waiting& waiting, std::string why) {
    boost::asio::post(waiting.executor, [done = waiting.done, why = std::move(why)] {
      dagda::RegisterEvidence evidence;
      evidence.mutation.why = why;
      done(std::move(evidence));
    });
  }

  broker::ClientIdSpace::Commit _store;
  dannan::Time* _time = nullptr;
  bool _held = false;
  std::deque<Waiting> _waiting;
};

}  // namespace lir::test
