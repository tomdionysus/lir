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
  // What a client id's register is owed: a claim of this node's removed at the
  // version it was read at or, with no version, the live connection `token`'s
  // claim put again.
  struct Owed {
    std::optional<dagda::heads::RegisterVersion> remove;
    uint64_t token = 0;
  };

  Inner(dagda::Context& context, Commit commits, dagda::heads::NodeId node, dannan::Time& clock, boost::asio::any_io_executor executor,
        dannan::status::ScopedLogger scoped, Limits given)
      : store(context),
        commit(std::move(commits)),
        self_id(node),
        time(clock),
        strand(boost::asio::make_strand(std::move(executor))),
        logger(std::move(scoped)),
        limits(given) {}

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

  // One commit is under way at a time. The claims waiting and what is owed take
  // turns, so neither holds the other up for more than one commit.
  void next_commit() {
    if (committing || !space || stopping()) return;
    if (!owed.empty() && !owed_held && (waiting.empty() || claims_last) && commit_owed()) return;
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
    for (auto it = waiting.begin(); it != waiting.end() && batch.size() < limits.claims_per_commit;) {
      const auto& live = connections.at(it->first);
      if (batch.contains(live.client_id)) {
        ++it;
        continue;
      }
      if (!batch.empty() && bytes + live.bytes() > limits.bytes_per_commit) break;
      bytes += live.bytes();
      ops.push_back(dagda::heads::RegisterOp::put(live.client_id, live.owner));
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
        const auto written = evidence.written.find(client_id);
        if (stood && written != evidence.written.end()) {
          self->replaced(client_id, written->second);
          // Its connection ended meanwhile.
          if (it == self->connections.end()) self->owe_removal(client_id, written->second);
        }
        if (it == self->connections.end()) continue;
        if (!stood) {
          self->refuse(token, done, evidence.mutation.why);
          continue;
        }
        if (written != evidence.written.end()) it->second.version = written->second;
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

  // Whether a commit of `writes` stands on this node; says when what it keeps
  // stops being safe, and when it is again.
  bool stood(const dagda::RegisterEvidence& evidence, size_t writes) {
    switch (safety.ended(evidence, writes)) {
      case NotYetSafe::Turned::unsafe:
        logger.warn("client ids claimed or let go on this node are not yet safe: " + evidence.mutation.why);
        break;
      case NotYetSafe::Turned::safe:
        logger.info("the client ids claimed or let go on this node are safe: a majority holds them");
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
    const bool held = found && !found->tombstone;
    if (!live.version) {
      live.questioned = live.questioned || !held || found->value != live.owner;
      if (found && (!live.seen || found->version() > live.seen->version())) live.seen = *found;
      return;
    }
    // A notice older than this claim, of an earlier claim or its removal.
    if (found && found->version() < *live.version) return;
    // Absent under a live connection: a removal made across a split was the
    // later write. Put again only if still absent, so a later claim made
    // meanwhile is not taken back.
    if (!held) {
      owed.insert_or_assign(live.client_id, Owed{std::nullopt, token});
      return next_commit();
    }
    if (found->value == live.owner) {
      live.version = found->version();
      return;
    }
    // Another owner: a later claim ends this connection [MQTT-3.1.4-3].
    ++taken;
    auto executor = live.executor;
    auto ended = std::move(live.taken);
    logger.debug("client id " + live.client_id + " was taken by a later connection");
    forget(token);
    boost::asio::post(executor, std::move(ended));
  }

  // The connection has ended. One a later claim ended is no longer here, and
  // removes nothing.
  void release(uint64_t token) {
    const auto it = connections.find(token);
    if (it == connections.end()) return;
    const auto client_id = it->second.client_id;
    const auto version = it->second.version;
    forget(token);
    // With no version its claim is waiting, and never made, or in a commit,
    // whose answer owes the removal.
    if (!version) return;
    if (const auto again = owed.find(client_id); again != owed.end() && !again->second.remove && again->second.token == token) owed.erase(again);
    if (!later_here(client_id, *version)) owe_removal(client_id, *version);
    next_commit();
  }

  // A live connection here claimed `client_id` after `version`.
  bool later_here(const std::string& client_id, const dagda::heads::RegisterVersion& version) const {
    const auto ids = live_by_id.find(client_id);
    if (ids == live_by_id.end()) return false;
    return std::any_of(ids->second.begin(), ids->second.end(), [&](uint64_t token) {
      const auto& live = connections.at(token);
      return live.version && *live.version > version;
    });
  }

  void owe_removal(const std::string& client_id, const dagda::heads::RegisterVersion& version) {
    auto& entry = owed[client_id];
    // A live connection's claim owed again is the newer; an ended one's is not.
    if (!entry.remove && connections.contains(entry.token)) return;
    if (!entry.remove || *entry.remove < version) entry = Owed{version};
  }

  // `client_id`'s register is at `version`: a removal of an earlier one, owed
  // or made, has nothing left to do.
  void replaced(const std::string& client_id, const dagda::heads::RegisterVersion& version) {
    if (const auto it = owed.find(client_id); it != owed.end() && it->second.remove && *it->second.remove < version) owed.erase(it);
    if (const auto it = removing.find(client_id); it != removing.end() && it->second < version) removing.erase(it);
  }

  // A claim `node` made that no connection here holds: what a stop left, or a
  // commit made after its claim was refused. One whose removal is already
  // asked for is not asked again on a notice older than it.
  void remove_stray(const dagda::heads::NodeId& node, const std::string& client_id, const dagda::heads::Register& found) {
    const auto version = found.version();
    if (found.tombstone || version.node != node || later_here(client_id, version)) return;
    if (const auto ids = live_by_id.find(client_id); ids != live_by_id.end())
      for (const auto token : ids->second)
        if (connections.at(token).owner == found.value) return;
    if (const auto it = removing.find(client_id); it != removing.end() && it->second >= version) return;
    owe_removal(client_id, version);
  }

  // The next piece of what is owed, within a commit's bounds. False when none
  // of it is still to be done.
  bool commit_owed() {
    std::map<std::string, Owed> batch;
    std::vector<dagda::heads::RegisterOp> ops;
    size_t bytes = 0;
    while (!owed.empty() && batch.size() < limits.claims_per_commit) {
      const auto first = owed.begin();
      const auto& [client_id, entry] = *first;
      const auto live = entry.remove ? connections.end() : connections.find(entry.token);
      if (!entry.remove && live == connections.end()) {
        owed.erase(first);
        continue;
      }
      const auto more = entry.remove ? client_id.size() : live->second.bytes();
      if (!batch.empty() && bytes + more > limits.bytes_per_commit) break;
      bytes += more;
      if (entry.remove) {
        ops.push_back(dagda::heads::RegisterOp::remove(client_id, dagda::heads::RegisterExpect::at(*entry.remove)));
        if (watching) removing.insert_or_assign(client_id, *entry.remove);
      } else {
        ops.push_back(dagda::heads::RegisterOp::put(client_id, live->second.owner, {}, {}, dagda::heads::RegisterExpect::absent()));
      }
      batch.insert(owed.extract(first));
    }
    if (batch.empty()) return false;
    committing = true;
    auto self = shared_from_this();
    commit(*space, std::move(ops), limits.commit, strand, [self, batch = std::move(batch)](dagda::RegisterEvidence evidence) mutable {
      self->owed_ended(std::move(batch), evidence);
      self->commit_ended(false);
    });
    return true;
  }

  void owed_ended(std::map<std::string, Owed> batch, const dagda::RegisterEvidence& evidence) {
    // All or nothing: the key whose condition failed is settled by what was
    // found, and the rest are committed again.
    if (const auto it = evidence.conflict ? batch.find(*evidence.conflict) : batch.end(); it != batch.end()) {
      const auto entry = it->second;
      batch.erase(it);
      owed.merge(batch);
      if (entry.remove)
        removing.erase(*evidence.conflict);
      else
        apply(entry.token, evidence.found);
      return;
    }
    if (!stood(evidence, batch.size())) {
      logger.warn(std::to_string(batch.size()) + " client ids' registers were not brought up to date, and are to be again: " + evidence.mutation.why);
      owed.merge(batch);
      owed_held = true;
      std::weak_ptr<Inner> weak = shared_from_this();
      time.after(limits.retry, [weak] {
        if (auto later = weak.lock())
          boost::asio::post(later->strand, [later] {
            later->owed_held = false;
            later->next_commit();
          });
      });
      return;
    }
    for (const auto& [client_id, entry] : batch) {
      const auto written = evidence.written.find(client_id);
      if (entry.remove || written == evidence.written.end()) continue;
      if (const auto live = connections.find(entry.token); live != connections.end())
        live->second.version = written->second;
      else
        owe_removal(client_id, written->second);  // its connection ended meanwhile
    }
  }

  // Removes every claim of `node`'s that no connection here holds, a page at a
  // time. One asked for while it runs is run after it.
  void sweep(const dagda::heads::NodeId& node) {
    if (!space || stopping()) return;
    const auto [it, added] = sweeping.emplace(node, false);
    if (!added) {
      it->second = true;
      return;
    }
    sweep_page(node, {});
  }

  void sweep_page(const dagda::heads::NodeId& node, dannan::sched::Cursor<std::string> from) {
    auto self = shared_from_this();
    store.registers().list(*space, "", std::move(from), limits.page, limits.deadline, strand, [self, node](dagda::RegisterList list) {
      if (self->stopping()) return;
      if (!list.finished) {
        // A space nothing was written to has no head to list, nor any claim.
        self->logger.debug("the client ids were not listed, and are to be again: " + list.why);
        std::weak_ptr<Inner> weak = self;
        self->time.after(self->limits.retry, [weak, node] {
          if (auto later = weak.lock()) boost::asio::post(later->strand, [later, node] { later->sweep_page(node, {}); });
        });
        return;
      }
      for (const auto& [client_id, found] : list.page.items) self->remove_stray(node, client_id, found);
      self->next_commit();
      if (!list.page.complete()) return self->sweep_page(node, list.page.next);
      const bool again = self->sweeping.at(node);
      self->sweeping.erase(node);
      if (again) self->sweep(node);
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
                                  if (change.after) {
                                    self->replaced(change.key, change.after->version());
                                    self->remove_stray(self->self_id, change.key, *change.after);
                                  }
                                  const auto ids = self->live_by_id.find(change.key);
                                  if (ids == self->live_by_id.end()) continue;
                                  for (const auto token : std::set<uint64_t>(ids->second)) self->apply(token, change.after);
                                }
                                self->next_commit();
                                if (!changes.page.complete()) return self->read_changes(changes.page.next);
                                self->next_change();
                              });
  }

  // A store holds a notice's heads when it tells of them and may have dropped
  // them when they are read. Then every live connection's client id is read at
  // the newest head told of: the node's current view may not have reached it,
  // and a takeover missed here is in no later change. Nor is a claim of this
  // node's that no connection holds.
  void check_all() {
    removing.clear();
    sweep(self_id);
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

  bool stopping() {
    std::lock_guard lock(mutex);
    return stopped;
  }

  dagda::Context& store;
  const Commit commit;
  const dagda::heads::NodeId self_id;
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
  // By client id, one entry each; held after a commit of them did not stand,
  // until the retry.
  std::map<std::string, Owed> owed;
  bool owed_held = false;
  // Removals asked for whose change no notice has shown yet, by the version
  // removed.
  std::map<std::string, dagda::heads::RegisterVersion> removing;
  // The nodes being swept, and whether to sweep again after.
  std::map<dagda::heads::NodeId, bool> sweeping;
  bool watching = false;
  bool committing = false;
  bool claims_last = false;
  std::atomic<uint64_t> next_token{1};
  std::atomic<uint64_t> claimed{0};
  std::atomic<uint64_t> taken{0};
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

ClientIdSpace::ClientIdSpace(dagda::Context& store, Commit commit, dagda::heads::NodeId self, dannan::Time& time, boost::asio::any_io_executor executor,
                             dannan::status::ScopedLogger logger, Limits limits)
    : _inner(std::make_shared<Inner>(store, std::move(commit), self, time, std::move(executor), std::move(logger), limits)) {}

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
                                        inner->watching = true;
                                      } else {
                                        inner->logger.error("the client ids' space is not watched: " + watch.why);
                                      }
                                    }
                                  }
                                  // What this node's last stop left.
                                  inner->sweep(inner->self_id);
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
  boost::asio::post(_inner->strand, [inner = _inner, token] { inner->release(token); });
}

void ClientIdSpace::node_gone(dagda::heads::NodeId node) {
  boost::asio::post(_inner->strand, [inner = _inner, node] { inner->sweep(node); });
}

uint64_t ClientIdSpace::claimed() const noexcept { return _inner->claimed.load(); }
uint64_t ClientIdSpace::taken() const noexcept { return _inner->taken.load(); }
uint64_t ClientIdSpace::not_yet_safe() const noexcept { return _inner->safety.unsafe(); }

}  // namespace lir::broker
