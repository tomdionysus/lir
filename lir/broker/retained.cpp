//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "lir/broker/retained.h"

#include <algorithm>
#include <boost/asio/post.hpp>
#include <boost/asio/strand.hpp>
#include <charconv>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <utility>
#include <variant>
#include <vector>

#include "dannan/identity/node_id.h"
#include "dannan/net/codec.h"
#include "lir/broker/delivery.h"
#include "lir/broker/majority.h"
#include "lir/mqtt/topic.h"
#include "lir/mqtt/wire.h"

namespace lir::broker {

namespace {

using contract::RetainedAdmin;

constexpr int64_t nanoseconds_per_second = 1'000'000'000;
constexpr int64_t nanoseconds_per_millisecond = 1'000'000;

// What the PUBLISH in a register that names its payload's object carries.
mqtt::Publish without_payload(mqtt::Publish publish) {
  dannan::net::Writer size;
  size.u64(publish.payload.size());
  publish.payload = size.take();
  return publish;
}

std::optional<uint64_t> payload_size(const mqtt::Publish& publish, bool in_object) {
  if (!in_object) return publish.payload.size();
  if (publish.payload.size() != sizeof(uint64_t)) return std::nullopt;
  return dannan::net::Reader(publish.payload).u64();
}

// A register's version as the port's opaque text, and back.
std::string text_of(const dagda::heads::RegisterVersion& version) { return std::to_string(version.stamp) + "." + dannan::identity::to_string(version.node); }

std::optional<dagda::heads::RegisterVersion> version_of(const std::string& text) {
  dagda::heads::RegisterVersion out;
  const auto* end = text.data() + text.size();
  const auto [at, error] = std::from_chars(text.data(), end, out.stamp);
  if (error != std::errc{} || at == end || *at != '.') return std::nullopt;
  const auto node = dannan::identity::NodeId::parse(std::string(at + 1, end));
  if (!node) return std::nullopt;
  out.node = *node;
  return out;
}

RetainedAdmin::Removed removed_of(const dagda::RegisterEvidence& evidence) {
  if (evidence.conflict) return RetainedAdmin::Removed::changed;
  if (evidence.mutation.finished) return RetainedAdmin::Removed::removed;
  if (stands(evidence.mutation)) return RetainedAdmin::Removed::removed_not_yet_safe;
  if (evidence.mutation.settled == dagda::MutationSettled::refused) return RetainedAdmin::Removed::failed;
  return RetainedAdmin::Removed::unknown;
}

template <class Answer>
void answer(const boost::asio::any_io_executor& executor, std::function<void(Answer)> done, Answer out) {
  boost::asio::post(executor, [done = std::move(done), out = std::move(out)]() mutable { done(std::move(out)); });
}

}  // namespace

mqtt::Bytes encode_retained(const mqtt::Publish& publish, std::string_view publisher) {
  dannan::net::Writer writer;
  mqtt::write_string(writer, publisher);
  writer.raw(mqtt::encode(publish, mqtt::Version::v5));
  return writer.take();
}

mqtt::Publish decode_retained(std::span<const uint8_t> value, std::string* publisher) {
  dannan::net::Reader reader(value);
  auto id = mqtt::read_string(reader);
  mqtt::Packet packet;
  try {
    packet = mqtt::decode(value.subspan(value.size() - reader.remaining()), mqtt::Version::v5);
  } catch (const std::exception& error) {
    throw dannan::net::DecodeError(std::string("not a retained message: ") + error.what());
  }
  auto* publish = std::get_if<mqtt::Publish>(&packet);
  if (publish == nullptr) throw dannan::net::DecodeError("not a retained message: not a PUBLISH");
  if (publisher) *publisher = std::move(id);
  return std::move(*publish);
}

// Everything below on `strand`. The store's completions hold the inner
// state, so it lives until the last of them has run.
struct RetainedSpace::Inner : std::enable_shared_from_this<RetainedSpace::Inner> {
  // An administrator's removal of one version, or of whichever is held.
  struct Removal {
    std::optional<dagda::heads::RegisterVersion> version;
    std::function<void()> cleared;
    boost::asio::any_io_executor executor;
    std::function<void(RetainedAdmin::Removed)> done;
  };
  // One write waiting its turn on its topic.
  struct Write {
    mqtt::Publish publish;
    std::string publisher;
    std::optional<int64_t> expires_ns;
    std::optional<Removal> removal;
  };
  // One read in progress: the page being resolved, and where it goes. It walks
  // the list once, then asks for what it could not read, by topic, until none
  // of it is missing.
  struct Read {
    std::string filter;
    std::string prefix;
    std::weak_ptr<const void> wanted;
    boost::asio::any_io_executor executor;
    Found found;
    // Where the page being read starts; moved on only once it is listed, so a
    // page tried again is read from its start.
    dannan::sched::Cursor<std::string> from;
    bool walked = false;
    // The topics whose messages were not read, and the last of them asked for
    // in this pass over them.
    std::set<std::string> missing;
    std::string after;
    // The tries, or passes over what is missing, that have failed in a row.
    size_t failures = 0;
    bool resolved = false;
    // A page has been posted; and a warning logged that the read is not whole.
    bool told = false;
    bool warned = false;
    // This try: its messages, the topics asked for by name, where the next
    // page starts, how many answers are still out, and the topics whose
    // messages could not be read.
    std::vector<mqtt::Publish> page;
    std::vector<std::string> asked;
    dannan::sched::Cursor<std::string> next;
    bool last = false;
    size_t outstanding = 0;
    std::set<std::string> unread;
  };

  Inner(dagda::Context& context, dannan::Time& clock, boost::asio::any_io_executor executor, dannan::status::ScopedLogger scoped, Limits given)
      : store(context), time(clock), strand(boost::asio::make_strand(std::move(executor))), logger(std::move(scoped)), limits(given) {}

  void enqueue(Write write) {
    const auto topic = write.publish.topic;
    auto& queue = queues[topic];
    queue.push_back(std::move(write));
    if (queue.size() == 1) start(topic);
  }

  void start(const std::string& topic) {
    auto& write = queues.at(topic).front();
    if (write.removal) return remove(topic, write.removal->version);
    if (!space) return finish(topic, false, "the space is not open on this node");
    try {
      if (write.publish.payload.empty()) return commit(topic, {dagda::heads::RegisterOp::remove(topic)});
      auto value = encode_retained(write.publish, write.publisher);
      if (value.size() <= dagda::heads::RegisterMap::value_max_bytes) {
        return commit(topic, {dagda::heads::RegisterOp::put(topic, std::move(value), {}, write.expires_ns)});
      }
      // The register that would name the payload's object must fit before
      // the object is written: an object no commit claims is never freed.
      if (encode_retained(without_payload(write.publish), write.publisher).size() > dagda::heads::RegisterMap::value_max_bytes)
        return finish(topic, false, "it is too large for a register even without its payload");
    } catch (const std::invalid_argument& error) {
      // Past the register's bounds: a topic longer than its key bound.
      return finish(topic, false, error.what());
    }
    // Too large for a register: the payload is an object the register names,
    // claimed by the commit that writes it.
    auto self = shared_from_this();
    try {
      store.objects().write(write.publish.payload, dagda::WriteOptions{}, limits.deadline, strand, [self, topic](dagda::WriteEvidence evidence) {
        // With fewer copies than asked it stands here, as the register does,
        // and Dagda owes the rest.
        if (evidence.acknowledged() == 0) return self->finish(topic, false, "its payload's object was not written");
        const auto uncopied = evidence.met ? std::nullopt : std::optional(evidence.id);
        auto& pending = self->queues.at(topic).front();
        try {
          auto value = encode_retained(without_payload(pending.publish), pending.publisher);
          self->commit(topic, {dagda::heads::RegisterOp::put(topic, std::move(value), {evidence.id}, pending.expires_ns)}, uncopied);
        } catch (const std::invalid_argument& error) {
          self->finish(topic, false, error.what());
        }
      });
    } catch (const std::exception& error) {
      // Past what one object holds (an extent): refused before anything is
      // written.
      finish(topic, false, error.what());
    }
  }

  // `uncopied` is the payload's object, when it has fewer copies than asked.
  void commit(const std::string& topic, std::vector<dagda::heads::RegisterOp> ops, std::optional<dagda::ObjectId> uncopied = std::nullopt) {
    auto self = shared_from_this();
    store.registers().commit(*space, std::move(ops), limits.deadline, strand, [self, topic, uncopied](dagda::RegisterEvidence evidence) {
      self->ended(topic, evidence, uncopied);
      self->finish(topic, stands(evidence.mutation), evidence.mutation.why);
    });
  }

  // A commit of the topic has ended: whether it is safe, and what it owes.
  void ended(const std::string& topic, const dagda::RegisterEvidence& evidence, const std::optional<dagda::ObjectId>& uncopied) {
    switch (safety.ended(evidence, 1)) {
      case NotYetSafe::Turned::unsafe:
        logger.warn("retained messages are kept on this node and not yet safe: " + evidence.mutation.why);
        break;
      case NotYetSafe::Turned::safe:
        logger.info("the retained messages kept on this node are safe: a majority holds them");
        break;
      case NotYetSafe::Turned::no:
        break;
    }
    if (stands(evidence.mutation)) owe(topic, uncopied);
  }

  // The topic's message now names `object`, short of its copies, or nothing
  // that is; what it named before is no longer kept.
  void owe(const std::string& topic, const std::optional<dagda::ObjectId>& object) {
    if (!object) return settle(topic);
    if (owed.empty()) logger.warn("large retained messages are kept on this node and not yet safe: their payloads are short of their copies");
    owed.insert_or_assign(topic, *object);
    owed_count = owed.size();
    if (!counting) count_later();
  }

  void settle(const std::string& topic) {
    if (owed.erase(topic) == 0) return;
    owed_count = owed.size();
    if (owed.empty()) logger.info("no large retained message kept on this node is short of its copies any more");
  }

  // While any object is owed copies, Dagda is asked of each in turn, and again
  // after the delay: its count holds for a split of any length, where a
  // write's ticket is forgotten.
  void count_later() {
    counting = true;
    std::weak_ptr<Inner> weak = weak_from_this();
    time.after(limits.copies_delay, [weak] {
      auto self = weak.lock();
      if (!self) return;
      boost::asio::post(self->strand, [self] { self->count_after(""); });
    });
  }

  void count_after(const std::string& last) {
    const auto it = owed.upper_bound(last);
    if (it == owed.end()) {
      counting = false;
      if (!owed.empty()) count_later();
      return;
    }
    auto self = shared_from_this();
    store.objects().copies(it->second, limits.read_deadline, strand, [self, topic = it->first](dagda::store::DistributedStore::CopyCount count) {
      const auto found = self->owed.find(topic);
      // Another write may have replaced it since it was asked of.
      if (found != self->owed.end() && found->second == count.id) {
        const bool safe = !count.owed && count.held * 2 > count.wanted;
        // Freed: a later write on another node replaced the message.
        const bool gone = count.wanted > 0 && count.held == 0 && count.unanswered.empty() && count.absent.empty();
        if (safe || gone) self->settle(topic);
      }
      self->count_after(topic);
    });
  }

  void remove(const std::string& topic, const std::optional<dagda::heads::RegisterVersion>& version) {
    if (!space) return removed(topic, RetainedAdmin::Removed::failed, "the space is not open on this node");
    auto self = shared_from_this();
    try {
      auto op = version ? dagda::heads::RegisterOp::remove(topic, dagda::heads::RegisterExpect::at(*version)) : dagda::heads::RegisterOp::remove(topic);
      store.registers().commit(*space, {std::move(op)}, limits.deadline, strand, [self, topic](dagda::RegisterEvidence evidence) {
        if (!evidence.conflict) self->ended(topic, evidence, std::nullopt);
        self->removed(topic, removed_of(evidence), evidence.mutation.why);
      });
    } catch (const std::invalid_argument& error) {
      removed(topic, RetainedAdmin::Removed::failed, error.what());
    }
  }

  // The removal at the topic's front has ended. One that found another version
  // is the store's right answer, not a write that failed.
  void removed(const std::string& topic, RetainedAdmin::Removed came_to, const std::string& why) {
    auto& queue = queues.at(topic);
    auto removal = std::move(*queue.front().removal);
    const bool made = came_to == RetainedAdmin::Removed::removed || came_to == RetainedAdmin::Removed::removed_not_yet_safe;
    if (made && queue.size() == 1) removal.cleared();
    answer(removal.executor, std::move(removal.done), came_to);
    if (came_to == RetainedAdmin::Removed::changed) return next(topic);
    finish(topic, made, why);
  }

  // The topic's front write has ended; the next one, if any, starts.
  void finish(const std::string& topic, bool done, const std::string& why) {
    if (done) {
      ++committed;
    } else {
      ++failed;
      logger.warn("the retained message on " + topic + " was not written: " + why);
    }
    next(topic);
  }

  void next(const std::string& topic) {
    auto it = queues.find(topic);
    it->second.pop_front();
    if (it->second.empty()) {
      queues.erase(it);
    } else {
      start(topic);
    }
  }

  // One try of the page at `read->from`, or of the topics missing after
  // `read->after`. The current view is the newest head
  // this node has decoded; a local read decodes every commit it has made or
  // accepted, asking no peer, so the list reads this node's view as it stands
  // now. Peers' commits, and the other side's after a heal, reach that view by
  // the node's own maintenance passes, within about a pass of their advert.
  // Where the local read fails the view may be old, so nothing is listed.
  void attempt(std::shared_ptr<Read> read) {
    if (read->wanted.expired()) return;
    read->page.clear();
    read->asked.clear();
    read->unread.clear();
    if (!space) return failed_try(read, "the space is not open on this node");
    auto self = shared_from_this();
    store.heads().read(*space, dagda::HeadRead::local, limits.read_deadline, strand, [self, read](dagda::HeadReadEvidence local) {
      if (!local.finished) return self->failed_try(read, local.why);
      if (read->walked) return self->ask(read);
      self->list(read);
    });
  }

  // A try has failed, and another follows. Whoever waits for the first page is
  // told after a few that it is still to come.
  void failed_try(std::shared_ptr<Read> read, const std::string& why) {
    if (read->wanted.expired()) return;
    ++read->failures;
    logger.debug("retained messages under " + read->filter + " are read again: " + why);
    if (read->failures == limits.read_tries && !read->warned) {
      read->warned = true;
      logger.warn("retained messages under " + read->filter + " cannot be read yet, and are sent once they can be: " + why);
    }
    if (read->failures >= limits.read_tries && !read->told) post(*read, {{}, Page::End::more});
    again(read);
  }

  void again(std::shared_ptr<Read> read) {
    auto delay = limits.read_delay;
    for (size_t i = limits.read_tries; i <= read->failures && delay < limits.read_delay_most; ++i) delay *= 2;
    std::weak_ptr<Inner> weak = weak_from_this();
    time.after(std::min(delay, limits.read_delay_most), [weak, read] {
      auto self = weak.lock();
      if (!self) return;
      boost::asio::post(self->strand, [self, read] { self->attempt(read); });
    });
  }

  void list(std::shared_ptr<Read> read) {
    auto self = shared_from_this();
    store.registers().list(*space, read->prefix, read->from, limits.page, limits.read_deadline, strand, [self, read](dagda::RegisterList listed) {
      if (!listed.finished) return self->failed_try(read, listed.why);
      if (listed.page.stopped == dannan::sched::Stop::deadline || listed.page.stopped == dannan::sched::Stop::cancelled) {
        return self->failed_try(read, "the walk stopped before its page was whole");
      }
      read->next = listed.page.next;
      read->last = listed.page.complete();
      // One more than are asked for, so none completes the page early.
      read->outstanding = 1;
      for (const auto& [topic, found] : listed.page.items) {
        if (mqtt::matches(read->filter, topic)) self->take(read, topic, found);
      }
      self->landed(read);
    });
  }

  // The next of the missing topics, as this node holds them now.
  void ask(std::shared_ptr<Read> read) {
    for (auto it = read->missing.upper_bound(read->after); it != read->missing.end() && read->asked.size() < limits.page; ++it) read->asked.push_back(*it);
    read->outstanding = read->asked.size() + 1;
    auto self = shared_from_this();
    for (const auto& topic : read->asked) {
      store.registers().get(*space, topic, limits.read_deadline, strand, [self, read, topic](dagda::RegisterRead got) {
        if (!got.finished) {
          read->unread.insert(topic);
        } else if (got.value) {
          self->take(read, topic, *got.value);
        }
        self->landed(read);
      });
    }
    landed(read);
  }

  // The topic's message joins the page, its payload read first if an object
  // holds it.
  void take(std::shared_ptr<Read> read, const std::string& topic, const dagda::heads::Register& found) {
    mqtt::Publish publish;
    try {
      publish = decode_retained(found.value);
    } catch (const dannan::net::DecodeError& error) {
      // Left out, not missing: reading it again would not help.
      logger.warn("the retained message on " + topic + " is not one this node reads: " + error.what());
      return;
    }
    if (found.expires_ns) {
      // What is left of its interval, rounded up so one still live
      // never says 0 [MQTT-3.3.2-6].
      const auto left = *found.expires_ns - store.registers().now();
      if (left <= 0) return;
      publish.properties.message_expiry_interval = static_cast<uint32_t>((left + nanoseconds_per_second - 1) / nanoseconds_per_second);
    }
    publish.topic = topic;
    publish.retain = true;
    read->page.push_back(std::move(publish));
    if (found.refs.empty()) return;
    ++read->outstanding;
    auto self = shared_from_this();
    store.objects().read(found.refs.front(), dagda::ReadOptions{}, limits.read_deadline, strand,
                         [self, read, index = read->page.size() - 1](dagda::ReadResult result) {
                           auto& message = read->page[index];
                           if (result.end == dagda::store::ReadEnd::served && result.object) {
                             message.payload = result.object->bytes;
                           } else {
                             read->unread.insert(message.topic);
                           }
                           self->landed(read);
                         });
  }

  // An answer the page waited for has come: with the last, what was read is
  // posted, and what follows is read.
  void landed(std::shared_ptr<Read> read) {
    if (--read->outstanding > 0) return;
    if (read->wanted.expired()) return;
    std::erase_if(read->page, [&](const mqtt::Publish& publish) { return read->unread.contains(publish.topic); });
    bool pass_over = false;
    if (!read->walked) {
      read->missing.insert(read->unread.begin(), read->unread.end());
      read->from = read->next;
      read->walked = read->last;
      read->failures = 0;
      pass_over = read->walked;
    } else {
      for (const auto& topic : read->asked) {
        if (read->unread.contains(topic)) continue;
        read->missing.erase(topic);
        read->resolved = true;
      }
      read->after = read->asked.back();
      pass_over = read->missing.upper_bound(read->after) == read->missing.end();
    }
    if (read->walked && read->missing.empty()) {
      if (read->warned) logger.info("the retained messages under " + read->filter + " that could not be read have been");
      return post(*read, {std::move(read->page), Page::End::done});
    }
    // An empty page of what was missing tells nobody anything.
    if (!read->told || !read->page.empty()) post(*read, {std::move(read->page), Page::End::more});
    if (!pass_over) return attempt(read);
    if (!read->warned) {
      read->warned = true;
      logger.warn("the payloads of " + std::to_string(read->missing.size()) + " retained messages under " + read->filter +
                  " cannot be read yet, and are sent once they can be; the first is on " + *read->missing.begin());
    }
    // The wait grows only while none of them can be read.
    read->failures = read->resolved ? 0 : read->failures + 1;
    read->resolved = false;
    read->after.clear();
    again(read);
  }

  // `then` once this node's own head is read, so what it reads next is this
  // node's view as it stands (attempt()); nothing when it could not be.
  void current(std::function<void(bool)> then) {
    if (!space) return then(false);
    auto self = shared_from_this();
    store.heads().read(*space, dagda::HeadRead::local, limits.read_deadline, strand, [self, then = std::move(then)](dagda::HeadReadEvidence local) {
      if (!local.finished) self->logger.warn("the retained messages were not read for an administrator: " + local.why);
      then(local.finished);
    });
  }

  // A register's message, without its payload; nothing for one that has
  // expired or that this node cannot read.
  std::optional<contract::RetainedEntry> entry_of(const std::string& topic, const dagda::heads::Register& found) {
    if (found.expires_ns && *found.expires_ns <= store.registers().now()) return std::nullopt;
    contract::RetainedEntry out;
    try {
      const auto publish = decode_retained(found.value, &out.publisher);
      out.size = payload_size(publish, !found.refs.empty());
      out.qos = static_cast<uint8_t>(publish.qos);
    } catch (const dannan::net::DecodeError& error) {
      logger.warn("the retained message on " + topic + " is not one this node reads: " + error.what());
      return std::nullopt;
    }
    out.topic = topic;
    out.written_unix_ms = found.written_ns / nanoseconds_per_millisecond;
    if (found.expires_ns) out.expires_unix_ms = *found.expires_ns / nanoseconds_per_millisecond;
    out.version = text_of(found.version());
    return out;
  }

  // The topic's register as this node sees it now: `read` false when it could
  // not be.
  void find(std::string topic, std::function<void(bool read, std::optional<dagda::heads::Register>)> then) {
    auto self = shared_from_this();
    current([self, topic = std::move(topic), then = std::move(then)](bool ready) {
      if (!ready) return then(false, std::nullopt);
      self->store.registers().get(*self->space, topic, self->limits.read_deadline, self->strand, [self, topic, then](dagda::RegisterRead got) {
        if (!got.finished) self->logger.warn("the retained message on " + topic + " was not read for an administrator: " + got.why);
        then(got.finished, std::move(got.value));
      });
    });
  }

  static void post(Read& read, Page page) {
    read.told = true;
    boost::asio::post(read.executor, [found = read.found, page = std::move(page)]() mutable { found(std::move(page)); });
  }

  dagda::Context& store;
  dannan::Time& time;
  boost::asio::strand<boost::asio::any_io_executor> strand;
  dannan::status::ScopedLogger logger;
  const Limits limits;
  std::optional<dagda::heads::SpaceId> space;
  // Each topic's writes, in the order they were made; the front one is
  // being written.
  std::map<std::string, std::deque<Write>> queues;
  std::atomic<uint64_t> committed{0};
  std::atomic<uint64_t> failed{0};
  NotYetSafe safety;
  // The payloads' objects written here with fewer copies than asked, by the
  // topic whose message names them, and whether their count is under way.
  std::map<std::string, dagda::ObjectId> owed;
  bool counting = false;
  std::atomic<uint64_t> owed_count{0};
};

RetainedSpace::RetainedSpace(dagda::Context& store, dannan::Time& time, boost::asio::any_io_executor executor, dannan::status::ScopedLogger logger,
                             Limits limits)
    : _inner(std::make_shared<Inner>(store, time, std::move(executor), std::move(logger), limits)) {}

void RetainedSpace::open(std::function<void(dagda::SpaceOpened)> done) {
  auto inner = _inner;
  inner->store.registers().open(std::string(retained_space), majority_registers(), inner->limits.deadline, inner->strand,
                                [inner, done = std::move(done)](dagda::SpaceOpened opened) {
                                  if (opened.opened) inner->space = opened.space;
                                  done(std::move(opened));
                                });
}

void RetainedSpace::retain(const mqtt::Publish& publish, std::string_view publisher) {
  Inner::Write write{publish, std::string(publisher), std::nullopt, std::nullopt};
  write.publish.retain = true;
  if (const auto interval = publish.properties.message_expiry_interval)
    write.expires_ns = _inner->store.registers().now() + static_cast<int64_t>(*interval) * nanoseconds_per_second;
  boost::asio::post(_inner->strand, [inner = _inner, write = std::move(write)]() mutable { inner->enqueue(std::move(write)); });
}

void RetainedSpace::matching(std::string filter, std::weak_ptr<const void> wanted, boost::asio::any_io_executor executor, Found found) {
  auto read = std::make_shared<Inner::Read>();
  read->prefix = interest_prefix(filter);
  read->filter = std::move(filter);
  read->wanted = std::move(wanted);
  read->executor = std::move(executor);
  read->found = std::move(found);
  boost::asio::post(_inner->strand, [inner = _inner, read] { inner->attempt(read); });
}

void RetainedSpace::page(std::string after, size_t most, boost::asio::any_io_executor executor, std::function<void(RetainedAdmin::Page)> done) {
  boost::asio::post(_inner->strand, [inner = _inner, after = std::move(after), most, executor = std::move(executor), done = std::move(done)] {
    inner->current([inner, after, most, executor, done](bool ready) {
      if (!ready) return answer(executor, done, RetainedAdmin::Page{});
      dannan::sched::Cursor<std::string> from;
      if (!after.empty()) from.after = after;
      inner->store.registers().list(*inner->space, "", from, most, inner->limits.read_deadline, inner->strand,
                                    [inner, executor, done](dagda::RegisterList listed) {
                                      RetainedAdmin::Page out;
                                      const auto stopped = listed.page.stopped;
                                      out.read = listed.finished && stopped != dannan::sched::Stop::deadline && stopped != dannan::sched::Stop::cancelled;
                                      if (!out.read) {
                                        inner->logger.warn("the retained messages were not listed for an administrator: " + listed.why);
                                        return answer(executor, done, std::move(out));
                                      }
                                      for (const auto& [topic, found] : listed.page.items)
                                        if (auto entry = inner->entry_of(topic, found)) out.entries.push_back(std::move(*entry));
                                      if (!listed.page.complete()) out.next = listed.page.next.after;
                                      answer(executor, done, std::move(out));
                                    });
    });
  });
}

void RetainedSpace::one(std::string topic, boost::asio::any_io_executor executor, std::function<void(RetainedAdmin::One)> done) {
  boost::asio::post(_inner->strand, [inner = _inner, topic = std::move(topic), executor = std::move(executor), done = std::move(done)] {
    inner->find(topic, [inner, topic, executor, done](bool read, std::optional<dagda::heads::Register> found) {
      RetainedAdmin::One out;
      out.read = read;
      if (found) out.entry = inner->entry_of(topic, *found);
      answer(executor, done, std::move(out));
    });
  });
}

void RetainedSpace::payload(std::string topic, boost::asio::any_io_executor executor, std::function<void(RetainedAdmin::Payload)> done) {
  boost::asio::post(_inner->strand, [inner = _inner, topic = std::move(topic), executor = std::move(executor), done = std::move(done)] {
    inner->find(topic, [inner, topic, executor, done](bool read, std::optional<dagda::heads::Register> found) {
      RetainedAdmin::Payload out;
      out.read = read;
      const auto entry = found ? inner->entry_of(topic, *found) : std::nullopt;
      if (!entry) return answer(executor, done, std::move(out));
      out.version = entry->version;
      if (found->refs.empty()) {
        out.payload = decode_retained(found->value).payload;
        return answer(executor, done, std::move(out));
      }
      inner->store.objects().read(found->refs.front(), dagda::ReadOptions{}, inner->limits.read_deadline, inner->strand,
                                  [inner, topic, executor, done, out = std::move(out)](dagda::ReadResult result) mutable {
                                    if (result.end == dagda::store::ReadEnd::served && result.object) {
                                      out.payload = result.object->bytes;
                                    } else {
                                      inner->logger.warn("the payload's object of " + topic + " was not found for an administrator");
                                      out = RetainedAdmin::Payload{};
                                    }
                                    answer(executor, done, std::move(out));
                                  });
    });
  });
}

void RetainedSpace::remove(std::string topic, std::optional<std::string> version, std::function<void()> cleared, boost::asio::any_io_executor executor,
                           std::function<void(RetainedAdmin::Removed)> done) {
  // Text that is no version is none the topic can be at.
  const auto at = version ? version_of(*version) : std::nullopt;
  if (version && !at) return answer(executor, std::move(done), RetainedAdmin::Removed::changed);
  Inner::Write write;
  write.publish.topic = std::move(topic);
  write.removal = Inner::Removal{at, std::move(cleared), std::move(executor), std::move(done)};
  boost::asio::post(_inner->strand, [inner = _inner, write = std::move(write)]() mutable { inner->enqueue(std::move(write)); });
}

uint64_t RetainedSpace::committed() const noexcept { return _inner->committed.load(); }
uint64_t RetainedSpace::failed() const noexcept { return _inner->failed.load(); }
uint64_t RetainedSpace::not_yet_safe() const noexcept { return _inner->safety.unsafe() + _inner->owed_count.load(); }

}  // namespace lir::broker
