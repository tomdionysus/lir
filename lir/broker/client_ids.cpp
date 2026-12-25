//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "lir/broker/client_ids.h"

#include <algorithm>
#include <atomic>
#include <boost/asio/post.hpp>
#include <boost/asio/strand.hpp>
#include <chrono>
#include <cstddef>
#include <deque>
#include <iterator>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "dannan/identity/random_id.h"
#include "lir/broker/majority.h"

namespace lir::broker {

namespace {

struct ConnectionTokenTag {};

constexpr int64_t nanoseconds_per_millisecond = 1'000'000;

// A client id is its register's key.
static_assert(contract::ClientIds::client_id_max_bytes <= dagda::heads::TreeLimits{}.key_max_bytes);

static_assert(ClientIdSpace::owner_token_bytes == 2 * sizeof(dannan::identity::RandomId<ConnectionTokenTag>::bytes));

// A register's value: a token of the connection that holds the client id,
// made for it alone. The register's version names the node that wrote it.
std::vector<uint8_t> owner_token() {
  const auto text = dannan::identity::to_string(dannan::identity::RandomId<ConnectionTokenTag>::random());
  return std::vector<uint8_t>(text.begin(), text.end());
}

}  // namespace

// Everything below on `strand`, but for the watch's fields, which the
// destructor also reads, behind `mutex`.
struct ClientIdSpace::Inner : std::enable_shared_from_this<ClientIdSpace::Inner> {
  // One connection on this node holding, or claiming, a client id.
  struct Live {
    std::string client_id;
    std::vector<uint8_t> owner;
    // The version its last put answered; none while its claim is in flight.
    std::optional<dagda::heads::RegisterVersion> version;
    boost::asio::any_io_executor executor;
    std::function<void()> taken;
    // Before its version was known: whether its register was seen absent or
    // another's, and the latest register seen.
    bool questioned = false;
    std::optional<dagda::heads::Register> seen = {};

    size_t bytes() const { return client_id.size() + owner.size(); }
  };
  // A claim that is not yet in a commit.
  struct Waiting {
    std::function<void(Claim)> done;
    dannan::contract::TimePoint since;
  };

  Inner(dagda::Context& context, Commit commits, dannan::Time& clock, boost::asio::any_io_executor executor, dannan::status::ScopedLogger scoped, Limits given)
      : store(context),
        commit(std::move(commits)),
        time(clock),
        strand(boost::asio::make_strand(std::move(executor))),
        logger(std::move(scoped)),
        limits(given) {}

  int64_t expires() const { return store.registers().now() + limits.expiry.count() * nanoseconds_per_millisecond; }

  void claim(uint64_t token, Live live, std::function<void(Claim)> done) {
    const auto refused = [&](std::string why, bool busy) {
      boost::asio::post(live.executor, [done = std::move(done), why = std::move(why), busy] { done({false, why, busy}); });
    };
    if (!space) return refused("the client ids' space is not open on this node", false);
    if (stopping()) return refused("the node is stopping", false);
    const auto bytes = live.bytes();
    // With no commit under way none waits, and this one goes at once.
    if (committing && (waiting.size() >= limits.claims_waiting || waiting_bytes + bytes > limits.bytes_waiting)) {
      logger.debug("client id " + live.client_id + " was refused: too many claims are waiting");
      return refused("too many client ids are waiting to be claimed", true);
    }
    live_by_id[live.client_id].insert(token);
    connections.emplace(token, std::move(live));
    waiting.emplace(token, Waiting{std::move(done), time.now()});
    waiting_bytes += bytes;
    next_commit();
    if (!waiting.empty() && !wait_armed) arm_wait(limits.wait);
  }

  // One commit of claims or of the refresh is under way at a time. The claims
  // waiting and the refresh's pieces take turns, so neither holds the other
  // up for more than one commit.
  void next_commit() {
    if (committing || stopping()) return;
    if (!refreshing.empty() && (waiting.empty() || claims_last) && commit_refresh()) return;
    if (!waiting.empty()) commit_claims();
  }

  void commit_ended(bool of_claims) {
    committing = false;
    claims_last = of_claims;
    next_commit();
  }

  // Those waiting, in order, up to a commit's bounds and one for a client id:
  // of two puts of one key Dagda keeps the later and says nothing. The puts
  // have no condition, so no claim fails another.
  void commit_claims() {
    std::map<std::string, std::pair<uint64_t, std::function<void(Claim)>>> batch;
    std::vector<dagda::heads::RegisterOp> ops;
    size_t bytes = 0;
    const auto until = expires();
    for (auto it = waiting.begin(); it != waiting.end() && batch.size() < limits.claims_per_commit;) {
      const auto& live = connections.at(it->first);
      if (batch.contains(live.client_id)) {
        ++it;
        continue;
      }
      if (!batch.empty() && bytes + live.bytes() > limits.bytes_per_commit) break;
      bytes += live.bytes();
      ops.push_back(dagda::heads::RegisterOp::put(live.client_id, live.owner, {}, until));
      batch.emplace(live.client_id, std::pair(it->first, std::move(it->second.done)));
      it = waiting.erase(it);
    }
    waiting_bytes -= bytes;
    committing = true;
    auto self = shared_from_this();
    commit(*space, std::move(ops), limits.commit, strand, [self, batch = std::move(batch)](dagda::RegisterEvidence evidence) {
      const bool stood = self->stood(evidence, batch.size());
      if (!stood) self->logger.warn(std::to_string(batch.size()) + " client ids were not claimed: " + evidence.mutation.why);
      for (const auto& [client_id, claim] : batch) {
        const auto& [token, done] = claim;
        const auto it = self->connections.find(token);
        if (it == self->connections.end()) continue;  // released meanwhile
        if (!stood) {
          self->refuse(token, done, evidence.mutation.why);
          continue;
        }
        if (const auto written = evidence.written.find(client_id); written != evidence.written.end()) it->second.version = written->second;
        boost::asio::post(it->second.executor, [done] { done({true, {}}); });
        // A later claim may have been in a notice read while this one was in
        // flight. What the notice showed decides: this node's view may not
        // have reached it yet.
        if (it->second.questioned) self->apply(token, std::exchange(it->second.seen, std::nullopt));
      }
      if (stood) self->claimed += batch.size();
      self->commit_ended(true);
    });
  }

  // Whether a commit of `puts` stands on this node; says when what it keeps
  // stops being safe, and when it is again.
  bool stood(const dagda::RegisterEvidence& evidence, size_t puts) {
    switch (safety.ended(evidence, puts)) {
      case NotYetSafe::Turned::unsafe:
        logger.warn("client ids are claimed on this node and not yet safe: " + evidence.mutation.why);
        break;
      case NotYetSafe::Turned::safe:
        logger.info("the client ids claimed on this node are safe: a majority holds them");
        break;
      case NotYetSafe::Turned::no:
        break;
    }
    return stands(evidence.mutation);
  }

  void refuse(uint64_t token, std::function<void(Claim)> done, std::string why) {
    auto executor = connections.at(token).executor;
    forget(token);
    boost::asio::post(executor, [done = std::move(done), why = std::move(why)] { done({false, why}); });
  }

  // Refuses the claims that began to wait at `before` or earlier.
  void refuse_waiting(dannan::contract::TimePoint before, const std::string& why) {
    std::vector<uint64_t> tokens;
    for (const auto& [token, entry] : waiting)
      if (entry.since <= before) tokens.push_back(token);
    for (const auto token : tokens) refuse(token, std::move(waiting.at(token).done), why);
  }

  // One timer for all that wait, set for the oldest.
  void arm_wait(std::chrono::milliseconds after) {
    wait_armed = true;
    std::weak_ptr<Inner> weak = shared_from_this();
    time.after(after, [weak] {
      if (auto self = weak.lock()) boost::asio::post(self->strand, [self] { self->waited(); });
    });
  }

  void waited() {
    wait_armed = false;
    const auto now = time.now();
    refuse_waiting(now - limits.wait, "the client id waited too long for a commit");
    if (waiting.empty()) return;
    auto oldest = now;
    for (const auto& [token, entry] : waiting) oldest = std::min(oldest, entry.since);
    arm_wait(std::chrono::ceil<std::chrono::milliseconds>(oldest + limits.wait - now));
  }

  // What the space holds for a live connection's client id, as a notice or
  // a read found it.
  void apply(uint64_t token, const std::optional<dagda::heads::Register>& found) {
    auto it = connections.find(token);
    if (it == connections.end()) return;
    auto& live = it->second;
    const bool held = found && !found->tombstone && (!found->expires_ns || *found->expires_ns > store.registers().now());
    if (!live.version) {
      live.questioned = live.questioned || !held || found->value != live.owner;
      if (found && (!live.seen || found->version() > live.seen->version())) live.seen = *found;
      return;
    }
    if (!held) return reclaim(token);
    if (found->value == live.owner) {
      if (found->version() > *live.version) live.version = found->version();
      return;
    }
    // Another owner: a later claim ends this connection [MQTT-3.1.4-3]; an
    // earlier one is a notice older than this claim.
    if (found->version() < *live.version) return;
    ++taken;
    auto executor = live.executor;
    auto ended = std::move(live.taken);
    logger.debug("client id " + live.client_id + " was taken by a later connection");
    forget(token);
    boost::asio::post(executor, std::move(ended));
  }

  // A live connection's client id reads absent (a removal won, or it
  // expired): it is put again only if still absent, so a later claim made
  // meanwhile is not taken back.
  void reclaim(uint64_t token) {
    auto& live = connections.at(token);
    const auto client_id = live.client_id;
    auto ops =
        std::vector<dagda::heads::RegisterOp>{dagda::heads::RegisterOp::put(client_id, live.owner, {}, expires(), dagda::heads::RegisterExpect::absent())};
    auto self = shared_from_this();
    commit(*space, std::move(ops), limits.deadline, strand, [self, token, client_id](dagda::RegisterEvidence evidence) {
      if (evidence.conflict) return self->apply(token, evidence.found);
      if (!self->stood(evidence, 1)) return self->logger.warn("client id " + client_id + " was not claimed again: " + evidence.mutation.why);
      auto it = self->connections.find(token);
      if (it == self->connections.end()) return;
      if (const auto written = evidence.written.find(client_id); written != evidence.written.end()) it->second.version = written->second;
    });
  }

  void forget(uint64_t token) {
    auto it = connections.find(token);
    if (it == connections.end()) return;
    auto ids = live_by_id.find(it->second.client_id);
    if (ids != live_by_id.end()) {
      ids->second.erase(token);
      if (ids->second.empty()) live_by_id.erase(ids);
    }
    if (waiting.erase(token) > 0) waiting_bytes -= it->second.bytes();
    connections.erase(it);
  }

  // The watch's notices: one being read, and one waiting that covers every
  // head since.
  void moved(dagda::heads::HeadMoved notice) {
    if (notices.size() > 1) {
      notices.back().after = notice.after;
      return;
    }
    notices.push_back(notice);
    if (notices.size() == 1) read_changes({});
  }

  void next_change() {
    notices.pop_front();
    if (!notices.empty()) read_changes({});
  }

  void read_changes(dannan::sched::Cursor<std::string> from) {
    const auto notice = notices.front();
    auto self = shared_from_this();
    store.registers().changed(*space, notice.before, notice.after, "", std::move(from), limits.page, limits.deadline, strand,
                              [self](dagda::RegisterChanges changes) {
                                if (!changes.finished) {
                                  self->logger.debug("the client ids' changes were not read, so each is: " + changes.why);
                                  return self->check_all();
                                }
                                for (const auto& change : changes.page.items) {
                                  const auto ids = self->live_by_id.find(change.key);
                                  if (ids == self->live_by_id.end()) continue;
                                  for (const auto token : std::set<uint64_t>(ids->second)) self->apply(token, change.after);
                                }
                                if (!changes.page.complete()) return self->read_changes(changes.page.next);
                                self->next_change();
                              });
  }

  // A store holds a notice's heads when it tells of them and may have dropped
  // them when they are read. Then every live connection's client id is read at
  // the newest head told of: the node's current view may not have reached it,
  // and a takeover missed here is in no later change.
  void check_all() {
    notices.erase(notices.begin(), std::prev(notices.end()));
    std::vector<uint64_t> tokens;
    for (const auto& [token, live] : connections) tokens.push_back(token);
    check_next(notices.front().after, std::move(tokens));
  }

  // The last of `tokens` at `head`, then the rest. One not read starts them all
  // again, at the newest head by then: this one may have been dropped too.
  void check_next(dagda::heads::HeadIdentity head, std::vector<uint64_t> tokens) {
    if (stopping()) return;
    while (!tokens.empty() && !connections.contains(tokens.back())) tokens.pop_back();
    if (tokens.empty()) return next_change();
    const auto client_id = connections.at(tokens.back()).client_id;
    auto self = shared_from_this();
    store.registers().get_register_at(*space, head, client_id, limits.deadline, strand,
                                      [self, head, tokens = std::move(tokens)](dagda::RegisterRead read) mutable {
                                        if (!read.finished) {
                                          self->logger.warn("a client id was not read, and all are again: " + read.why);
                                          std::weak_ptr<Inner> weak = self;
                                          self->time.after(self->limits.retry, [weak] {
                                            if (auto later = weak.lock()) boost::asio::post(later->strand, [later] { later->check_all(); });
                                          });
                                          return;
                                        }
                                        const auto token = tokens.back();
                                        tokens.pop_back();
                                        self->apply(token, read.value);
                                        self->check_next(head, std::move(tokens));
                                      });
  }

  void arm_refresh() {
    std::weak_ptr<Inner> weak = shared_from_this();
    time.after(limits.refresh, [weak] {
      if (auto self = weak.lock()) boost::asio::post(self->strand, [self] { self->refresh(); });
    });
  }

  // Every live connection's register put again with a new expiry, each only
  // if it still holds this node's version. Of two live connections with one
  // client id, only the later is refreshed: the other is about to be told it
  // was taken.
  void refresh() {
    if (stopping()) return;
    for (const auto& [token, live] : connections) {
      if (!live.version) continue;
      auto [it, added] = refreshing.emplace(live.client_id, token);
      if (!added && *connections.at(it->second).version < *live.version) it->second = token;
    }
    if (refreshing.empty()) return arm_refresh();
    next_commit();
  }

  // The refresh's next piece, within a commit's bounds. False when none of
  // what was left is still live, and the refresh is over.
  bool commit_refresh() {
    std::map<std::string, uint64_t> batch;
    std::vector<dagda::heads::RegisterOp> ops;
    size_t bytes = 0;
    const auto until = expires();
    while (!refreshing.empty() && batch.size() < limits.claims_per_commit) {
      const auto first = refreshing.begin();
      const auto it = connections.find(first->second);
      if (it == connections.end()) {
        refreshing.erase(first);
        continue;
      }
      const auto& live = it->second;
      if (!batch.empty() && bytes + live.bytes() > limits.bytes_per_commit) break;
      bytes += live.bytes();
      ops.push_back(dagda::heads::RegisterOp::put(live.client_id, live.owner, {}, until, dagda::heads::RegisterExpect::at(*live.version)));
      batch.insert(refreshing.extract(first));
    }
    if (batch.empty()) {
      arm_refresh();
      return false;
    }
    committing = true;
    auto self = shared_from_this();
    commit(*space, std::move(ops), limits.commit, strand, [self, batch = std::move(batch)](dagda::RegisterEvidence evidence) mutable {
      if (evidence.conflict) {
        // All or nothing: the key whose condition failed is applied as found,
        // and the rest are put again in the next piece.
        if (const auto it = batch.find(*evidence.conflict); it != batch.end()) {
          const auto token = it->second;
          batch.erase(it);
          self->apply(token, evidence.found);
          self->refreshing.merge(batch);
        } else {
          self->logger.warn("the client ids' refresh conflicted on a key it did not write: " + *evidence.conflict);
        }
      } else if (!self->stood(evidence, batch.size())) {
        self->logger.warn(std::to_string(batch.size()) + " client ids were not refreshed: " + evidence.mutation.why);
      } else {
        ++self->refreshed;
        for (const auto& [client_id, version] : evidence.written) {
          const auto it = batch.find(client_id);
          if (it == batch.end()) continue;
          if (auto live = self->connections.find(it->second); live != self->connections.end()) live->second.version = version;
        }
      }
      if (self->refreshing.empty()) self->arm_refresh();
      self->commit_ended(false);
    });
    return true;
  }

  bool stopping() {
    std::lock_guard lock(mutex);
    return stopped;
  }

  dagda::Context& store;
  const Commit commit;
  dannan::Time& time;
  boost::asio::strand<boost::asio::any_io_executor> strand;
  dannan::status::ScopedLogger logger;
  const Limits limits;
  std::optional<dagda::heads::SpaceId> space;
  std::map<uint64_t, Live> connections;
  std::map<std::string, std::set<uint64_t>> live_by_id;
  std::deque<dagda::heads::HeadMoved> notices;
  // By token, the order the claims were made in; every token is live.
  std::map<uint64_t, Waiting> waiting;
  size_t waiting_bytes = 0;
  bool wait_armed = false;
  // What the refresh has still to put again.
  std::map<std::string, uint64_t> refreshing;
  bool committing = false;
  bool claims_last = false;
  std::atomic<uint64_t> next_token{1};
  std::atomic<uint64_t> claimed{0};
  std::atomic<uint64_t> taken{0};
  std::atomic<uint64_t> refreshed{0};
  NotYetSafe safety;

  // The watch, which the destructor withdraws.
  std::mutex mutex;
  bool stopped = false;
  std::optional<dagda::heads::SpaceId> watched;
  uint64_t watch = 0;
};

ClientIdSpace::Commit ClientIdSpace::commits_of(dagda::Context& store) {
  return [&store](const dagda::heads::SpaceId& space, std::vector<dagda::heads::RegisterOp> ops, std::chrono::milliseconds deadline,
                  boost::asio::any_io_executor executor, dagda::Context::Registers::Committed done) {
    store.registers().commit(space, std::move(ops), deadline, std::move(executor), std::move(done));
  };
}

ClientIdSpace::ClientIdSpace(dagda::Context& store, Commit commit, dannan::Time& time, boost::asio::any_io_executor executor,
                             dannan::status::ScopedLogger logger, Limits limits)
    : _inner(std::make_shared<Inner>(store, std::move(commit), time, std::move(executor), std::move(logger), limits)) {}

ClientIdSpace::~ClientIdSpace() {
  {
    std::lock_guard lock(_inner->mutex);
    _inner->stopped = true;
    if (_inner->watched) _inner->store.heads().unwatch(*_inner->watched, _inner->watch);
  }
  boost::asio::post(_inner->strand, [inner = _inner] { inner->refuse_waiting(inner->time.now(), "the node is stopping"); });
}

void ClientIdSpace::open(std::function<void(dagda::SpaceOpened)> done) {
  auto inner = _inner;
  inner->store.registers().open(std::string(client_id_space), majority_registers(), inner->limits.deadline, inner->strand,
                                [inner, done = std::move(done)](dagda::SpaceOpened opened) {
                                  if (!opened.opened) {
                                    inner->logger.error("the client ids' space did not open: " + opened.why);
                                    return done(std::move(opened));
                                  }
                                  inner->space = opened.space;
                                  {
                                    std::lock_guard lock(inner->mutex);
                                    if (!inner->stopped) {
                                      std::weak_ptr<Inner> weak = inner;
                                      const auto watch = inner->store.heads().watch(opened.space, inner->strand, [weak](dagda::heads::HeadMoved notice) {
                                        if (auto self = weak.lock()) self->moved(notice);
                                      });
                                      if (watch.watching) {
                                        inner->watched = opened.space;
                                        inner->watch = watch.token;
                                      } else {
                                        inner->logger.error("the client ids' space is not watched: " + watch.why);
                                      }
                                    }
                                  }
                                  inner->arm_refresh();
                                  done(std::move(opened));
                                });
}

uint64_t ClientIdSpace::claim(std::string client_id, boost::asio::any_io_executor executor, std::function<void(Claim)> done, std::function<void()> taken) {
  const auto token = _inner->next_token++;
  Inner::Live live{std::move(client_id), owner_token(), std::nullopt, std::move(executor), std::move(taken)};
  boost::asio::post(_inner->strand, [inner = _inner, token, live = std::move(live), done = std::move(done)]() mutable {
    inner->claim(token, std::move(live), std::move(done));
  });
  return token;
}

void ClientIdSpace::release(uint64_t token) {
  boost::asio::post(_inner->strand, [inner = _inner, token] { inner->forget(token); });
}

uint64_t ClientIdSpace::claimed() const noexcept { return _inner->claimed.load(); }
uint64_t ClientIdSpace::taken() const noexcept { return _inner->taken.load(); }
uint64_t ClientIdSpace::refreshed() const noexcept { return _inner->refreshed.load(); }
uint64_t ClientIdSpace::not_yet_safe() const noexcept { return _inner->safety.unsafe(); }

}  // namespace lir::broker
