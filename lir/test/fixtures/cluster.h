//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <algorithm>
#include <atomic>
#include <boost/asio/post.hpp>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "dannan/test/fixtures/sim/nodes.h"
#include "lir/broker/delivery.h"
#include "lir/contract/client_ids.h"
#include "lir/contract/retained.h"

// A cluster of Dannan's simulated nodes in one world, each with its Delivery,
// joined: what every test of Lir past the codec runs on. One node is a cluster
// of one, never a mode.
namespace lir::test {

inline constexpr uint64_t max_steps = 2'000'000;

inline bool everyone_knows_everyone(dannan::test::sim::SimNodes& nodes) {
  for (size_t i = 0; i < nodes.size(); ++i) {
    const auto roster = nodes.node(i).context().nodes().active();
    for (size_t j = 0; j < nodes.size(); ++j)
      if (std::none_of(roster.begin(), roster.end(), [&](const auto& record) { return record.id == nodes.id(j); })) return false;
  }
  return true;
}

inline mqtt::Publish publish_of(std::string topic, std::string payload) {
  mqtt::Publish publish;
  publish.topic = std::move(topic);
  publish.payload = mqtt::Bytes(payload.begin(), payload.end());
  return publish;
}

// Runs the world no faster than real time, for what keeps real time itself (a
// client in a process of its own, a timer on the world's io), until `done`
// holds or `patience` of real time has passed: real sockets and timers are
// served whenever the world's io is polled.
template <class Done>
bool run_in_real_time(dannan::test::sim::World& world, Done&& done, std::chrono::milliseconds patience) {
  using std::chrono::steady_clock;
  const auto start = steady_clock::now();
  const auto simulated = world.now_ms();
  while (steady_clock::now() - start < patience) {
    if (done()) return true;
    const auto real = std::chrono::duration_cast<std::chrono::milliseconds>(steady_clock::now() - start).count();
    if (world.now_ms() - simulated <= static_cast<uint64_t>(real) && world.step()) continue;
    world.io.restart();
    if (world.io.poll() == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return done();
}

// Keeps nothing and finds nothing: the retained messages of a cluster run
// with no store, for the tests that are not about them. Those that are run
// Dagda's on every node (store_cluster.h).
class NothingRetained final : public contract::Retained {
 public:
  void retain(const mqtt::Publish&, std::string_view) override {}
  void matching(std::string, std::weak_ptr<const void>, boost::asio::any_io_executor executor, Found found) override {
    boost::asio::post(executor, [found = std::move(found)] { found({}); });
  }
  uint64_t not_yet_safe() const noexcept override { return unsafe; }

  std::atomic<uint64_t> unsafe{0};
};

// Claims every client id and never ends a connection for a later one: the
// client ids of a cluster run with no store, for the tests that are not
// about them. Those that are run Dagda's on every node (store_cluster.h).
class AnyClientId final : public contract::ClientIds {
 public:
  uint64_t claim(std::string, boost::asio::any_io_executor executor, std::function<void(Claim)> done, std::function<void()>) override {
    boost::asio::post(executor, [done = std::move(done)] { done({true, {}}); });
    return ++_next;
  }
  void release(uint64_t) override {}
  uint64_t not_yet_safe() const noexcept override { return unsafe; }

  std::atomic<uint64_t> unsafe{0};

 private:
  std::atomic<uint64_t> _next{0};
};

// Delay but no loss, and links that delay without overtaking, as one
// Dannan session does (Dannan 0.11.1): Lir's channel is at most once and in
// order per origin, and the tests on it are about where a publish goes, not
// about loss. A test of what overtaking does passes its own faults.
struct Cluster {
  explicit Cluster(size_t size, uint64_t seed = 1, dannan::test::sim::NetworkFaults network = faults())
      : world(seed), nodes(world, size, network, 0, 0, false) {
    nodes.host = [this](size_t i, dannan::Node& node, bool) {
      if (deliveries.size() <= i) deliveries.resize(i + 1);
      deliveries[i] = std::make_unique<broker::Delivery>(node.context().channels());
    };
    nodes.start_all();
    joined = world.run_until([&] { return everyone_knows_everyone(nodes); }, max_steps);
  }
  static dannan::test::sim::NetworkFaults faults() {
    dannan::test::sim::NetworkFaults out;
    out.max_delay_ms = 20;
    out.in_order = true;
    return out;
  }

  // Runs the world until nothing is in flight.
  void settle() {
    world.run_until([] { return false; }, 200'000);
  }

  dannan::test::sim::World world;
  dannan::test::sim::SimNodes nodes;
  std::vector<std::unique_ptr<broker::Delivery>> deliveries;
  NothingRetained retained;
  AnyClientId client_ids;
  bool joined = false;
};

}  // namespace lir::test
