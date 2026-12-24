//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "dagda/context.h"

// What Lir's register spaces ask of a commit: that a majority of the cluster's
// members hold it, those cut off or down included. One that fewer took stands
// on this node and is owed to the others; it is kept, and is not yet safe (the
// maintainer, 2026-12-24).
namespace lir::broker {

// No head records the majority, so every node opens the space with these. Of
// two writes to one key made on both sides of a split the later stands (the
// maintainer, 2026-12-24: by name, never by default).
inline dagda::heads::RegisterOptions majority_registers() {
  auto options = dagda::Context::Registers::defaults();
  options.majority = true;
  options.form.concurrent = dagda::heads::ConcurrentRule::later_write_wins;
  return options;
}

// The commit stands on this node, whether or not a majority holds it.
inline bool stands(const dagda::MutationEvidence& mutation) { return mutation.finished || mutation.short_of_majority; }

// The writes this node made to one space that are not yet safe. Told of each
// commit on one strand; unsafe() from anywhere.
class NotYetSafe {
 public:
  enum class Turned : uint8_t { no, unsafe, safe };

  // A commit of `writes` has ended. One that finished carries every earlier
  // one with it, and earlier is by version: the answers may come out of order.
  Turned ended(const dagda::RegisterEvidence& evidence, size_t writes) {
    std::optional<dagda::heads::RegisterVersion> version;
    for (const auto& [key, written] : evidence.written) version = version ? std::max(*version, written) : written;
    if (evidence.mutation.short_of_majority) {
      if (version && _finished && *version < *_finished) return Turned::no;
      if (version) _latest = _latest ? std::max(*_latest, *version) : *version;
      return _unsafe.fetch_add(writes) == 0 ? Turned::unsafe : Turned::no;
    }
    if (!evidence.mutation.finished || !version) return Turned::no;
    _finished = _finished ? std::max(*_finished, *version) : *version;
    if (_latest && *version < *_latest) return Turned::no;
    return _unsafe.exchange(0) > 0 ? Turned::safe : Turned::no;
  }
  uint64_t unsafe() const noexcept { return _unsafe.load(); }

 private:
  // The latest that was short of a majority, and the latest that was not.
  std::optional<dagda::heads::RegisterVersion> _latest;
  std::optional<dagda::heads::RegisterVersion> _finished;
  std::atomic<uint64_t> _unsafe{0};
};

}  // namespace lir::broker
