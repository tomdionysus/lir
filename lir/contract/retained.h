//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <boost/asio/any_io_executor.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "lir/mqtt/packet.h"

// Where a link keeps and finds retained messages (TODO/2026-11-23-retained.md).
// A node has one, on Dagda's register map (lir/broker/retained.h); the link
// takes it by reference, as it takes its authenticator, and holds none of
// its own.
namespace lir::contract {

class Retained {
 public:
  // A part of what a read found. Each message is as a subscriber is sent it:
  // the PUBLISH as its publisher sent it, with RETAIN 1 and, when it had one,
  // the Message Expiry Interval that is left [MQTT-3.3.2-6].
  struct Page {
    // `more`: another page follows, once it can be read. `done`: that was all.
    enum class End { more, done };
    std::vector<mqtt::Publish> messages;
    End end = End::done;
  };
  using Found = std::function<void(Page)>;

  virtual ~Retained() = default;

  // A PUBLISH with RETAIN 1 from `publisher`, its topic resolved: a payload
  // replaces the topic's retained message, an empty one removes it
  // [MQTT-3.3.1-5] to [MQTT-3.3.1-7]. Waits on nothing: there is nothing
  // to acknowledge at QoS 0, and a write that fails is logged and counted,
  // never retried. Thread-safe.
  virtual void retain(const mqtt::Publish& publish, std::string_view publisher) = 0;

  // The retained messages whose topics `filter` (valid, not shared)
  // matches, as this node holds them now: `found` is posted to `executor`,
  // never called inline, once for each page read, any of them possibly
  // empty, until one ends `done`. What cannot be read holds nothing else
  // back: the first page comes after a bounded number of tries, empty if it
  // must be, and what is missing is logged, tried again for as long as it
  // takes, and sent as it is when it can be read. In topic order but for
  // those. Once `wanted` has expired the read ends where it is, and `found`
  // may not be called again. Thread-safe.
  virtual void matching(std::string filter, std::weak_ptr<const void> wanted, boost::asio::any_io_executor executor, Found found) = 0;

  // This node's writes that no majority of the cluster is known to hold yet:
  // kept and served, and lost if the node goes for good first. Waits on
  // nothing. Thread-safe.
  virtual uint64_t not_yet_safe() const noexcept = 0;
};

}  // namespace lir::contract
