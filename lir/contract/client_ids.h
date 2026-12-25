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
#include <string>

// Which connection holds a client id, cluster-wide (TODO/2026-12-02-client-ids.md).
// A node has one, on Dagda's register map (lir/broker/client_ids.h); the link
// takes it by reference, as it takes its retained messages.
namespace lir::contract {

class ClientIds {
 public:
  // What a claim came to: `claimed`, or `why` it could not be made; `busy`
  // when too many were waiting, so that it may be made again later.
  struct Claim {
    bool claimed = false;
    std::string why;
    bool busy = false;
  };

  // The longest client id that can be claimed; the link refuses a longer one.
  static constexpr size_t client_id_max_bytes = 8192;

  virtual ~ClientIds() = default;

  // Claims `client_id`, of 1 to client_id_max_bytes bytes, for a new
  // connection, after any other connection with it [MQTT-3.1.4-3]. `done` is posted to `executor`, never called
  // inline, with what it came to; once claimed, `taken` is posted to
  // `executor`, at most once, when a later connection anywhere holds the
  // client id. The token names the claim to release(). Waits on nothing.
  // Thread-safe.
  virtual uint64_t claim(std::string client_id, boost::asio::any_io_executor executor, std::function<void(Claim)> done, std::function<void()> taken) = 0;

  // The claim's connection has ended: nothing is written, and nothing more
  // is posted for the token, though one already posted may still run.
  // Waits on nothing. Thread-safe.
  virtual void release(uint64_t token) = 0;

  // As Retained::not_yet_safe(), of this node's claims.
  virtual uint64_t not_yet_safe() const noexcept = 0;
};

}  // namespace lir::contract
