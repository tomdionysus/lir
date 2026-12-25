//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <chrono>
#include <cstdint>
#include <thread>

#include "dannan/test/fixtures/sim/world.h"

namespace lir::test {

// Runs the world no faster than real time, for what keeps real time itself (a
// client in a process of its own, a timer on the world's io), until `done`
// holds or `patience` of real time has passed: real sockets and timers are
// served whenever the world's io is polled.
template <class Done>
bool run_in_real_time(dannan::test::sim::World& world, Done&& done, std::chrono::milliseconds patience) {
  const auto start = std::chrono::steady_clock::now();
  const auto simulated = world.now_ms();
  while (std::chrono::steady_clock::now() - start < patience) {
    if (done()) return true;
    const auto real = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    if (world.now_ms() - simulated <= static_cast<uint64_t>(real) && world.step()) continue;
    world.io.restart();
    if (world.io.poll() == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return done();
}

}  // namespace lir::test
