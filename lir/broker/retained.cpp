//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "lir/broker/retained.h"

#include <boost/asio/post.hpp>
#include <boost/asio/strand.hpp>
#include <deque>
#include <map>
#include <optional>
#include <stdexcept>
#include <utility>
#include <variant>
#include <vector>

#include "dannan/net/codec.h"
#include "lir/broker/delivery.h"
#include "lir/mqtt/topic.h"
#include "lir/mqtt/wire.h"

namespace lir::broker {

namespace {

constexpr int64_t nanoseconds_per_second = 1'000'000'000;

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
  // One write waiting its turn on its topic.
  struct Write {
    mqtt::Publish publish;
    std::string publisher;
    std::optional<int64_t> expires_ns;
  };
  // One read in progress: the page being resolved, and where it goes.
  struct Read {
    std::string filter;
    std::string prefix;
    boost::asio::any_io_executor executor;
    Found found;
    std::vector<mqtt::Publish> page;
    // Messages of the page whose payload is an object still being read.
    size_t fetching = 0;
    dannan::sched::Cursor<std::string> next;
    bool last = false;
  };

  Inner(dagda::Context& context, boost::asio::any_io_executor executor, dannan::status::ScopedLogger scoped, Limits given)
      : store(context), strand(boost::asio::make_strand(std::move(executor))), logger(std::move(scoped)), limits(given) {}

  void start(const std::string& topic) {
    auto& write = queues.at(topic).front();
    if (!space) return finish(topic, false, "the space is not open on this node");
    try {
      if (write.publish.payload.empty()) return commit(topic, {dagda::heads::RegisterOp::remove(topic)});
      auto value = encode_retained(write.publish, write.publisher);
      if (value.size() <= dagda::heads::RegisterMap::value_max_bytes) {
        return commit(topic, {dagda::heads::RegisterOp::put(topic, std::move(value), {}, write.expires_ns)});
      }
      // The register that would name the payload's object must fit before
      // the object is written: an object no commit claims is never freed.
      auto bare = write.publish;
      bare.payload.clear();
      if (encode_retained(bare, write.publisher).size() > dagda::heads::RegisterMap::value_max_bytes)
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
        if (!evidence.met) return self->finish(topic, false, "its payload's object was not written");
        auto& pending = self->queues.at(topic).front();
        auto bare = pending.publish;
        bare.payload.clear();
        try {
          self->commit(topic, {dagda::heads::RegisterOp::put(topic, encode_retained(bare, pending.publisher), {evidence.id}, pending.expires_ns)});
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

  void commit(const std::string& topic, std::vector<dagda::heads::RegisterOp> ops) {
    auto self = shared_from_this();
    store.registers().commit(*space, std::move(ops), limits.deadline, strand,
                             [self, topic](dagda::RegisterEvidence evidence) { self->finish(topic, evidence.mutation.finished, evidence.mutation.why); });
  }

  // The topic's front write has ended; the next one, if any, starts.
  void finish(const std::string& topic, bool done, const std::string& why) {
    if (done) {
      ++committed;
    } else {
      ++failed;
      logger.warn("the retained message on " + topic + " was not written: " + why);
    }
    auto it = queues.find(topic);
    it->second.pop_front();
    if (it->second.empty()) {
      queues.erase(it);
    } else {
      start(topic);
    }
  }

  void list(std::shared_ptr<Read> read) {
    auto self = shared_from_this();
    store.registers().list(*space, read->prefix, read->next, limits.page, limits.deadline, strand, [self, read](dagda::RegisterList listed) {
      if (!listed.finished) {
        self->logger.warn("retained messages under " + read->filter + " were not read: " + listed.why);
        return self->deliver(read, true);
      }
      read->next = listed.page.next;
      read->last = listed.page.complete();
      if (listed.page.stopped == dannan::sched::Stop::deadline || listed.page.stopped == dannan::sched::Stop::cancelled) {
        self->logger.warn("retained messages under " + read->filter + " read only in part: the walk stopped");
        read->last = true;
      }
      const auto now = self->store.registers().now();
      for (auto& [topic, found] : listed.page.items) {
        if (!mqtt::matches(read->filter, topic)) continue;
        mqtt::Publish publish;
        try {
          publish = decode_retained(found.value);
        } catch (const dannan::net::DecodeError& error) {
          self->logger.warn("the retained message on " + topic + " is not one this node reads: " + error.what());
          continue;
        }
        if (found.expires_ns) {
          // What is left of its interval, rounded up so one still live
          // never says 0 [MQTT-3.3.2-6].
          const auto left = *found.expires_ns - now;
          if (left <= 0) continue;
          publish.properties.message_expiry_interval = static_cast<uint32_t>((left + nanoseconds_per_second - 1) / nanoseconds_per_second);
        }
        publish.topic = topic;
        publish.retain = true;
        read->page.push_back(std::move(publish));
        if (!found.refs.empty()) self->fetch(read, read->page.size() - 1, found.refs.front());
      }
      if (read->fetching == 0) self->deliver(read, read->last);
    });
  }

  void fetch(std::shared_ptr<Read> read, size_t index, const dagda::ObjectId& id) {
    ++read->fetching;
    auto self = shared_from_this();
    store.objects().read(id, dagda::ReadOptions{}, limits.deadline, strand, [self, read, index](dagda::ReadResult result) {
      auto& publish = read->page[index];
      if (result.end == dagda::store::ReadEnd::served && result.object) {
        publish.payload = result.object->bytes;
      } else {
        // An empty payload marks it to be left out: a retained message
        // never has one.
        self->logger.warn("the retained message on " + publish.topic + " was not read: its payload's object was not found");
        publish.payload.clear();
      }
      if (--read->fetching == 0) self->deliver(read, read->last);
    });
  }

  // The page resolved: what is whole is posted, and the next page read.
  void deliver(std::shared_ptr<Read> read, bool last) {
    std::vector<mqtt::Publish> out;
    out.reserve(read->page.size());
    for (auto& publish : read->page)
      if (!publish.payload.empty()) out.push_back(std::move(publish));
    read->page.clear();
    if (!out.empty() || last) boost::asio::post(read->executor, [found = read->found, out = std::move(out)]() mutable { found(std::move(out)); });
    if (!last) list(read);
  }

  dagda::Context& store;
  boost::asio::strand<boost::asio::any_io_executor> strand;
  dannan::status::ScopedLogger logger;
  const Limits limits;
  std::optional<dagda::heads::SpaceId> space;
  // Each topic's writes, in the order they were made; the front one is
  // being written.
  std::map<std::string, std::deque<Write>> queues;
  std::atomic<uint64_t> committed{0};
  std::atomic<uint64_t> failed{0};
};

RetainedSpace::RetainedSpace(dagda::Context& store, boost::asio::any_io_executor executor, dannan::status::ScopedLogger logger, Limits limits)
    : _inner(std::make_shared<Inner>(store, std::move(executor), std::move(logger), limits)) {}

void RetainedSpace::open(std::function<void(dagda::SpaceOpened)> done) {
  auto inner = _inner;
  inner->store.registers().open(std::string(retained_space), dagda::Context::Registers::defaults(), inner->limits.deadline, inner->strand,
                                [inner, done = std::move(done)](dagda::SpaceOpened opened) {
                                  if (opened.opened) {
                                    inner->space = opened.space;
                                  } else {
                                    inner->logger.error("the retained messages' space did not open: " + opened.why);
                                  }
                                  done(std::move(opened));
                                });
}

void RetainedSpace::retain(const mqtt::Publish& publish, std::string_view publisher) {
  Inner::Write write{publish, std::string(publisher), std::nullopt};
  write.publish.retain = true;
  if (const auto interval = publish.properties.message_expiry_interval)
    write.expires_ns = _inner->store.registers().now() + static_cast<int64_t>(*interval) * nanoseconds_per_second;
  boost::asio::post(_inner->strand, [inner = _inner, write = std::move(write)]() mutable {
    const auto topic = write.publish.topic;
    auto& queue = inner->queues[topic];
    queue.push_back(std::move(write));
    if (queue.size() == 1) inner->start(topic);
  });
}

void RetainedSpace::matching(std::string filter, boost::asio::any_io_executor executor, Found found) {
  auto read = std::make_shared<Inner::Read>();
  read->prefix = interest_prefix(filter);
  read->filter = std::move(filter);
  read->executor = std::move(executor);
  read->found = std::move(found);
  boost::asio::post(_inner->strand, [inner = _inner, read] {
    if (!inner->space) {
      inner->logger.warn("retained messages under " + read->filter + " were not read: the space is not open on this node");
      return inner->deliver(read, true);
    }
    // The current view is the newest head this node has decoded; a local
    // read decodes every commit it has made or accepted, asking no peer, so
    // the list reads this node's view as it stands now. Peers' commits, and
    // the other side's after a heal, reach that view by the node's own
    // maintenance passes, within about a pass of their advert.
    inner->store.heads().read(*inner->space, dagda::HeadRead::local, inner->limits.deadline, inner->strand, [inner, read](dagda::HeadReadEvidence local) {
      if (!local.finished) inner->logger.debug("retained messages under " + read->filter + " read at the last decoded head: " + local.why);
      inner->list(read);
    });
  });
}

uint64_t RetainedSpace::committed() const noexcept { return _inner->committed.load(); }
uint64_t RetainedSpace::failed() const noexcept { return _inner->failed.load(); }

}  // namespace lir::broker
