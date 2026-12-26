//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <boost/asio/any_io_executor.hpp>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "lir/mqtt/wire.h"

// The retained messages as an administrator reads and removes them
// (TODO/2026-12-23-admin-plugin.md). A node has one, over the space its
// links retain in (lir/contract/retained.h).
namespace lir::contract {

// A retained message without its payload.
struct RetainedEntry {
  std::string topic;
  // The payload's bytes; nothing when the write did not record them.
  std::optional<uint64_t> size;
  uint8_t qos = 0;
  std::string publisher;
  int64_t written_unix_ms = 0;
  std::optional<int64_t> expires_unix_ms;
  // Which write this is, opaque: every write of the topic has another.
  std::string version;
  bool operator==(const RetainedEntry&) const = default;
};

class RetainedAdmin {
 public:
  // A part of the list, in topic order (by bytes).
  struct Page {
    // False when it could not be read, and then `entries` is empty.
    bool read = false;
    std::vector<RetainedEntry> entries;
    // What the next part comes after; nothing when that was all.
    std::optional<std::string> next;
  };
  struct One {
    bool read = false;
    // Nothing when the topic has no retained message.
    std::optional<RetainedEntry> entry;
  };
  struct Payload {
    bool read = false;
    // The version `payload` was read at; nothing as One::entry.
    std::optional<std::string> version;
    mqtt::Bytes payload;
  };
  // What a removal came to. `removed_not_yet_safe`: it stands on this node,
  // and no majority of the cluster is known to hold it yet; if this node goes
  // for good first, the message is back. `changed`: this node does not hold
  // the version named, and nothing was removed. `unknown`: whether it was removed could not be told in time.
  enum class Removed { removed, removed_not_yet_safe, changed, failed, unknown };

  virtual ~RetainedAdmin() = default;

  // Up to `most` messages (one at least) after the topic `after` (empty: from
  // the start), those that are gone left out, so a part may be empty and still
  // have a next. Every `done` here is posted to `executor`, never called
  // inline, each call into the store within the space's own read deadline.
  // Thread-safe, as is every member.
  virtual void page(std::string after, size_t most, boost::asio::any_io_executor executor, std::function<void(Page)> done) = 0;
  virtual void one(std::string topic, boost::asio::any_io_executor executor, std::function<void(One)> done) = 0;
  virtual void payload(std::string topic, boost::asio::any_io_executor executor, std::function<void(Payload)> done) = 0;

  // Removes the topic's retained message, if `version` is still what this
  // node holds, or whichever it holds when none is named; and tells the subscribers connected now with an empty
  // message, as a client's own removal does, unless a later write of the topic
  // on this node already waits. `done` as above, within the space's commit
  // deadline of its turn: writes to one topic wait on one another.
  virtual void remove(std::string topic, std::optional<std::string> version, boost::asio::any_io_executor executor, std::function<void(Removed)> done) = 0;
};

}  // namespace lir::contract
