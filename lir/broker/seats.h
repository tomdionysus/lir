//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <atomic>
#include <cstddef>

namespace lir::broker {

// How many clients a node serves at once, whichever listener each came by:
// a link takes a seat before it is accepted, and gives it back as it closes.
// Waits on nothing; from any thread.
class Seats {
 public:
  explicit Seats(size_t limit) noexcept : _limit(limit) {}
  Seats(const Seats&) = delete;
  Seats& operator=(const Seats&) = delete;

  // False when every seat is taken.
  bool take() noexcept {
    auto taken = _taken.load();
    while (taken < _limit) {
      if (_taken.compare_exchange_weak(taken, taken + 1)) return true;
    }
    return false;
  }
  void give_back() noexcept { --_taken; }
  size_t taken() const noexcept { return _taken.load(); }

 private:
  const size_t _limit;
  std::atomic<size_t> _taken{0};
};

}  // namespace lir::broker
