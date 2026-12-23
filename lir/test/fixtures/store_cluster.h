//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "dagda/test/fixtures/sim_nodes.h"
#include "dannan/test/fixtures/sim/nodes.h"
#include "lir/broker/delivery.h"
#include "lir/broker/retained.h"
#include "lir/test/fixtures/cluster.h"
#include "lir/test/fixtures/link_client.h"

// A cluster of Dannan's simulated nodes, each with its Dagda store (Dagda's
// SimStore), its Delivery and its retained messages on that store, joined
// and the space open everywhere: what the tests of anything Lir keeps run on.
// Dagda's own threads run in real time, so the world is stepped paced to it
// (dagda::test::run_paced), never freely, and a wait is bounded in real time.
namespace lir::test {

struct StoreCluster {
  explicit StoreCluster(size_t size, dagda::test::SimStoreOptions options = {}, uint64_t seed = 1, dannan::test::sim::NetworkFaults network = Cluster::faults())
      : world(seed), nodes(world, size, network, 0, 0, false) {
    // Each store runs its maintenance passes, as a real node does
    // (MaintenanceOptions::automatic): they take peers' commits, and the
    // other side's after a heal, with nothing on the node reading.
    options.maintenance = true;
    deliveries.resize(size);
    retained.resize(size);
    opened.assign(size, false);
    // Set before the stores hook in, so a store is open before Lir's host
    // runs on it, and Lir's part is gone before the store closes.
    nodes.host = [this](size_t i, dannan::Node& node, bool) {
      deliveries[i] = std::make_unique<broker::Delivery>(node.context().channels());
      retained[i] = std::make_unique<broker::RetainedSpace>(stores->api(i), node.context().time(), world.io.get_executor(),
                                                            node.context().logger("lir.retained"), retained_limits);
      if (opens_retained) open_retained(i);
    };
    nodes.stopping.push_back([this](size_t i) {
      opened[i] = false;
      retained[i].reset();
      deliveries[i].reset();
    });
    stores = std::make_unique<dagda::test::SimStore>(nodes, std::move(options));
    nodes.start_all();
    joined = run([&] { return everyone_knows_everyone(nodes); }) && run([&] {
               for (size_t i = 0; i < opened.size(); ++i)
                 if (!opened[i]) return false;
               return true;
             });
  }
  // What is in flight runs out first; then Lir's part goes, the stores
  // close, and the nodes after them reach back for nothing.
  ~StoreCluster() {
    settle();
    retained.clear();
    deliveries.clear();
    stores.reset();
    nodes.stopping.clear();
  }
  StoreCluster(const StoreCluster&) = delete;
  StoreCluster& operator=(const StoreCluster&) = delete;

  // Opens node `i`'s retained space, as its start does unless told not to.
  // Dagda opens a space once in a node's run and never closes it, so a test
  // that needs one not open, or other limits, sets these and restarts a node.
  void open_retained(size_t i) {
    retained[i]->open([this, i](dagda::SpaceOpened space) { opened[i] = space.opened; });
  }

  // Steps the world, paced, until `done` holds or `bound` of real time
  // passes.
  bool run(const std::function<bool()>& done, std::chrono::milliseconds bound = std::chrono::seconds(60)) { return dagda::test::run_paced(world, done, bound); }
  // Steps the world, paced, for a while: what is in flight lands.
  void settle(std::chrono::milliseconds bound = std::chrono::milliseconds(500)) {
    (void)run([] { return false; }, bound);
  }
  Stepper stepper() {
    return {[this](std::function<bool()> done) { return run(done); }, [this] { settle(); }};
  }

  dannan::test::sim::World world;
  dannan::test::sim::SimNodes nodes;
  std::vector<std::unique_ptr<broker::Delivery>> deliveries;
  std::vector<std::unique_ptr<broker::RetainedSpace>> retained;
  std::vector<bool> opened;
  bool opens_retained = true;
  broker::RetainedSpace::Limits retained_limits;
  std::unique_ptr<dagda::test::SimStore> stores;
  bool joined = false;
};

}  // namespace lir::test
