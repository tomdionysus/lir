//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <atomic>
#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include "dagda/context.h"
#include "dannan/context.h"
#include "dannan/status/log.h"
#include "lir/contract/retained.h"
#include "lir/contract/retained_admin.h"
#include "lir/mqtt/packet.h"

// Retained messages on Dagda's register map (TODO/2026-11-23-retained.md):
// one register space, `retained_space`, opened by every node, a topic's
// retained message its register. The order of two writes to one topic,
// across nodes and across a split, is D6's (hlc stamp, node id); a removal
// is a tombstone; Message Expiry is the register's expiry; a payload too
// large for a register is a Dagda object the register names. Nothing here
// is stored, replicated or merged by Lir.
namespace lir::broker {

inline constexpr std::string_view retained_space = "lir/retained";

// A register's value: the publisher's client id as an MQTT string, then the
// 5.0 PUBLISH it sent. With a ref, the payload is that object's bytes, and the
// PUBLISH carries their count in its place, eight bytes big-endian, or nothing
// (written before sizes were recorded). Throws dannan::net::DecodeError for bytes that are
// not one.
mqtt::Bytes encode_retained(const mqtt::Publish& publish, std::string_view publisher);
mqtt::Publish decode_retained(std::span<const uint8_t> value, std::string* publisher = nullptr);

class RetainedSpace final : public contract::Retained {
 public:
  struct Limits {
    // Each call into the store.
    std::chrono::milliseconds deadline{10000};
    // Keys one list call visits, a page at a time.
    size_t page = 256;
    // A read: the tries that may fail before its first page is posted empty,
    // each call into the store within `read_deadline`, and the wait between
    // two tries, which doubles after those up to `read_delay_most`. A SUBACK
    // waits for the first page, so these are shorter than a write's.
    size_t read_tries = 3;
    std::chrono::milliseconds read_deadline{5000};
    std::chrono::milliseconds read_delay{500};
    std::chrono::milliseconds read_delay_most{30000};
    // Between two counts of the copies of payloads that are short of them.
    std::chrono::milliseconds copies_delay{5000};
  };

  // `store` and `time` outlive it, and `executor`'s context, where every
  // completion runs, outlives the store's work. Opens nothing: open() does.
  RetainedSpace(dagda::Context& store, dannan::Time& time, boost::asio::any_io_executor executor, dannan::status::ScopedLogger logger, Limits limits);
  RetainedSpace(dagda::Context& store, dannan::Time& time, boost::asio::any_io_executor executor, dannan::status::ScopedLogger logger)
      : RetainedSpace(store, time, std::move(executor), std::move(logger), Limits{}) {}
  RetainedSpace(const RetainedSpace&) = delete;
  RetainedSpace& operator=(const RetainedSpace&) = delete;

  // Opens or joins the space on this node, with Dagda's defaults (HLC
  // stamps, the tombstone window, every node) and a majority asked of each
  // commit (majority.h), and posts what it came to to the executor. One that
  // did not open may be opened again. Until it has opened, a write fails and
  // so does each try of a read, all logged.
  void open(std::function<void(dagda::SpaceOpened)> done);

  // Writes to one topic are committed in the order they were made on this
  // node, so each takes a later stamp than the one before it; writes to
  // different topics do not wait on one another.
  void retain(const mqtt::Publish& publish, std::string_view publisher) override;
  void matching(std::string filter, std::weak_ptr<const void> wanted, boost::asio::any_io_executor executor, Found found) override;

  // What contract::RetainedAdmin's reads do, each tried once.
  void page(std::string after, size_t most, boost::asio::any_io_executor executor, std::function<void(contract::RetainedAdmin::Page)> done);
  void one(std::string topic, boost::asio::any_io_executor executor, std::function<void(contract::RetainedAdmin::One)> done);
  void payload(std::string topic, boost::asio::any_io_executor executor, std::function<void(contract::RetainedAdmin::Payload)> done);

  // Removes the topic's message if `version` (none: whichever is held) stands
  // when its turn comes among this node's writes to the topic. Once that is committed, and before the
  // topic's next write starts, `cleared` runs on the space's executor, unless
  // such a write waits: its publish has gone to the subscribers already.
  void remove(std::string topic, std::optional<std::string> version, std::function<void()> cleared, boost::asio::any_io_executor executor,
              std::function<void(contract::RetainedAdmin::Removed)> done);

  // Writes that stand on this node, and writes that failed (logged), since it
  // was made; and of the first, those no majority is known to hold yet: kept
  // and served here, and lost if this node goes for good before the others
  // fetch them. A payload kept as an object counts apart from its register,
  // until Dagda says a majority of its set holds it and no copy is owed. The
  // count starts again from 0 with the node. Waits on nothing.
  uint64_t committed() const noexcept;
  uint64_t failed() const noexcept;
  uint64_t not_yet_safe() const noexcept override;

 private:
  struct Inner;
  std::shared_ptr<Inner> _inner;
};

}  // namespace lir::broker
