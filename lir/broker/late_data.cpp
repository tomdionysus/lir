//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "lir/broker/late_data.h"

#include <algorithm>
#include <boost/asio/post.hpp>
#include <boost/asio/strand.hpp>
#include <deque>
#include <functional>
#include <mutex>
#include <set>
#include <utility>

namespace lir::broker {

namespace v10 = dagda::v10;

struct LateData::Inner : std::enable_shared_from_this<LateData::Inner> {
  struct Batch {
    uint64_t token = 0;
    const Space* space = nullptr;
    std::chrono::milliseconds delay{};
    // Of this try: a key that could not be settled, and why.
    std::string unsettled;
    // The page being settled, and where the next starts.
    std::vector<v10::LateKey> keys;
    size_t at = 0;
    std::string next;
    // Told of already, so a later try does not tell again.
    std::set<std::string> left_out;
    bool warned = false;
  };
  using Held = std::shared_ptr<Batch>;

  Inner(v10::LateDataPort& late, std::vector<Space> ours, dannan::Time& clock, boost::asio::any_io_executor executor, dannan::status::ScopedLogger log,
        Limits bounds)
      : port(late), spaces(std::move(ours)), time(clock), strand(boost::asio::make_strand(std::move(executor))), logger(std::move(log)), limits(bounds) {}

  // Every step runs on the strand under the lock, so none is under way once
  // the destructor has returned.
  template <typename Fn>
  static void step(const std::weak_ptr<Inner>& weak, Fn&& fn) {
    auto self = weak.lock();
    if (!self) return;
    std::lock_guard lock(self->mutex);
    if (!self->stopped) fn(*self);
  }

  template <typename Answer, typename Fn>
  std::function<void(Answer)> then(Fn fn) {
    return [weak = weak_from_this(), fn = std::move(fn)](Answer answer) { step(weak, [&](Inner& self) { fn(self, std::move(answer)); }); };
  }

  void handed(const v10::LateData& late) {
    if (!known.insert(late.token).second) return;
    const auto* space = ours(late);
    if (!space) {
      logger.warn("late data the store holds is not Lir's to settle, and waits for an operator: batch " + std::to_string(late.token));
      return;
    }
    auto batch = std::make_shared<Batch>();
    batch->token = late.token;
    batch->space = space;
    batch->delay = limits.delay;
    queue(std::move(batch));
  }

  const Space* ours(const v10::LateData& late) const {
    const bool mergeable = late.why == v10::LateWhy::below_frontier || late.why == v10::LateWhy::brought || late.why == v10::LateWhy::options_differ;
    if (!mergeable || !late.space) return nullptr;
    const auto found = std::find_if(spaces.begin(), spaces.end(), [&](const Space& space) { return space.id == *late.space; });
    return found == spaces.end() ? nullptr : &*found;
  }

  void queue(Held batch) {
    waiting.push_back(std::move(batch));
    if (!busy) next_batch();
  }

  void next_batch() {
    busy = !waiting.empty();
    if (!busy) return;
    auto batch = std::move(waiting.front());
    waiting.pop_front();
    batch->unsettled.clear();
    list(std::move(batch), "");
  }

  void list(Held batch, std::string after) {
    port.keys(batch->token, std::move(after), limits.page, limits.deadline, strand, then<v10::LateKeys>([batch](Inner& self, v10::LateKeys listed) {
                if (listed.refused.refused()) return self.try_later(batch, "its keys cannot be read: " + said(listed.refused));
                batch->keys = std::move(listed.keys);
                batch->next = std::move(listed.next);
                batch->at = 0;
                self.next_key(batch);
              }));
  }

  void next_key(Held batch) {
    if (batch->at < batch->keys.size()) return read(batch, batch->keys[batch->at].key);
    if (!batch->next.empty()) return list(batch, batch->next);
    if (!batch->unsettled.empty()) return try_later(batch, batch->unsettled);
    take(batch);
  }

  void settled(Held batch) {
    ++batch->at;
    next_key(std::move(batch));
  }

  // The other keys are settled meanwhile, and the batch is tried again.
  void not_settled(Held batch, const std::string& key, const std::string& why) {
    if (batch->unsettled.empty()) batch->unsettled = batch->space->what + " " + key + ": " + why;
    settled(std::move(batch));
  }

  void leave_out(Held batch, const std::string& key, const std::string& why) {
    if (batch->space->log_left_out && batch->left_out.insert(key).second) {
      logger.warn(batch->space->what + " " + key + " was written by a node while it was away and is left out: " + why);
    }
    settled(std::move(batch));
  }

  void read(Held batch, const std::string& key) {
    port.read_handover(batch->token, key, limits.deadline, strand, then<v10::HandoverRead>([batch, key](Inner& self, v10::HandoverRead found) {
                         if (found.refused.refused()) return self.not_settled(batch, key, said(found.refused));
                         self.judge(batch, key, found);
                       }));
  }

  void judge(Held batch, const std::string& key, const v10::HandoverRead& found) {
    // The cluster holds this write or a later one, or saw it and removed it.
    if (!found.brought_register || found.standing == v10::BroughtStanding::none || found.standing == v10::BroughtStanding::seen_and_removed ||
        found.first == v10::HandoverSide::held) {
      return settled(batch);
    }
    const bool below = found.standing == v10::BroughtStanding::below_frontier;
    // An older write still held says the cluster never saw this one, which
    // would have replaced it. With none held it cannot be told.
    if (below && !found.held_register) {
      if (found.brought_register->tombstone) return settled(batch);
      return leave_out(batch, key, "the cluster holds none there and may have cleared it");
    }
    payload(batch, key, below, found.brought_register->refs, 0);
  }

  // Each object the write names is held by someone, or the write would name
  // one that every read of it looks for in vain.
  void payload(Held batch, const std::string& key, bool below, std::vector<dagda::ObjectId> refs, size_t at) {
    if (at == refs.size()) return keep(batch, key, below);
    const auto id = refs[at];
    port.read_handover(batch->token, id, limits.deadline, strand,
                       then<v10::HandoverRead>([batch, key, below, refs = std::move(refs), at](Inner& self, v10::HandoverRead found) {
                         if (found.refused.refused()) return self.not_settled(batch, key, said(found.refused));
                         if (found.held || found.brought) return self.payload(batch, key, below, refs, at + 1);
                         if (found.absence == v10::Absence::named_and_gone) return self.leave_out(batch, key, "its payload is gone");
                         self.not_settled(batch, key, "no copy of its payload is in reach");
                       }));
  }

  void keep(Held batch, const std::string& key, bool below) {
    port.keep_as_written(batch->token, key, below, limits.deadline, strand, then<v10::KeptAsWritten>([batch, key](Inner& self, v10::KeptAsWritten kept) {
                           if (kept.refused.refused()) return self.not_settled(batch, key, said(kept.refused));
                           // The frontier passed it since it was read: judged again.
                           if (!kept.merged && kept.standing == v10::BroughtStanding::below_frontier) {
                             return self.not_settled(batch, key, "the store's frontier moved past it");
                           }
                           self.settled(batch);
                         }));
  }

  void take(Held batch) {
    port.answer(batch->token, v10::LateAnswer::take, limits.deadline, strand, then<v10::DomainAnswer>([batch](Inner& self, v10::DomainAnswer answered) {
                  if (answered.refused.refused()) return self.try_later(batch, "it is not answered: " + said(answered.refused));
                  self.logger.info("late data is settled: batch " + std::to_string(batch->token));
                  self.next_batch();
                }));
  }

  // Every step may be repeated, so the batch starts again from its first key.
  void try_later(Held batch, const std::string& why) {
    // Answered by someone else meanwhile, an operator say.
    const auto pending = port.pending();
    if (std::none_of(pending.begin(), pending.end(), [&](const v10::LateData& late) { return late.token == batch->token; })) {
      return next_batch();
    }
    const auto text = "late data is not settled yet, and is tried again: batch " + std::to_string(batch->token) + ", " + why;
    if (batch->warned) {
      logger.debug(text);
    } else {
      logger.warn(text);
    }
    batch->warned = true;
    std::weak_ptr<Inner> weak = weak_from_this();
    time.after(batch->delay, [weak, batch] {
      auto self = weak.lock();
      if (!self) return;
      boost::asio::post(self->strand, [weak, batch] { step(weak, [&](Inner& inner) { inner.queue(batch); }); });
    });
    batch->delay = std::min(batch->delay * 2, limits.delay_most);
    next_batch();
  }

  static std::string said(const v10::Refusal& refused) { return refused.names.empty() ? refused.reason : refused.reason + " (" + refused.names + ")"; }

  v10::LateDataPort& port;
  const std::vector<Space> spaces;
  dannan::Time& time;
  boost::asio::strand<boost::asio::any_io_executor> strand;
  const dannan::status::ScopedLogger logger;
  const Limits limits;
  std::deque<Held> waiting;
  // Every batch told of, so none is taken up twice.
  std::set<uint64_t> known;
  bool busy = false;
  std::mutex mutex;
  // Guarded by `mutex`.
  bool stopped = false;
};

LateData::LateData(v10::LateDataPort& port, std::vector<Space> spaces, dannan::Time& time, boost::asio::any_io_executor executor,
                   dannan::status::ScopedLogger logger, Limits limits)
    : _inner(std::make_shared<Inner>(port, std::move(spaces), time, std::move(executor), std::move(logger), limits)) {}

LateData::~LateData() {
  {
    std::lock_guard lock(_inner->mutex);
    _inner->stopped = true;
  }
  // Unlocked: it waits for a notice in flight, which takes the lock.
  if (_watching) _inner->port.unwatch(_watch);
}

void LateData::start() {
  std::weak_ptr<Inner> weak = _inner;
  // Watched first, so a batch handed over between the two is not missed.
  _watch = _inner->port.watch(_inner->strand, [weak](v10::LateData late) { Inner::step(weak, [&](Inner& self) { self.handed(late); }); });
  _watching = true;
  boost::asio::post(_inner->strand, [weak] {
    Inner::step(weak, [](Inner& self) {
      for (const auto& late : self.port.pending()) self.handed(late);
    });
  });
}

}  // namespace lir::broker
