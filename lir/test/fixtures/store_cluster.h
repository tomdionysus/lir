//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <boost/asio/executor_work_guard.hpp>
#include <boost/asio/io_context.hpp>
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "dagda/test/fixtures/sim_nodes.h"
#include "dannan/test/fixtures/sim/nodes.h"
#include "lir/broker/client_ids.h"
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
  // What a node's client ids commit by, given the store's own.
  using Commits = std::function<broker::ClientIdSpace::Commit(broker::ClientIdSpace::Commit store, dannan::Time& time)>;

  explicit StoreCluster(size_t size, dagda::test::SimStoreOptions options = {}, uint64_t seed = 1, dannan::test::sim::NetworkFaults network = Cluster::faults(),
                        broker::ClientIdSpace::Limits client_id_limits = {}, std::optional<size_t> slow_node = {}, Commits commits = {})
      : world(seed), nodes(world, size, network, 0, 0, false) {
    // Each store runs its maintenance passes, as a real node does
    // (MaintenanceOptions::automatic): they take peers' commits, and the
    // other side's after a heal, with nothing on the node reading.
    options.maintenance = true;
    deliveries.resize(size);
    retained.resize(size);
    client_ids.resize(size);
    opened.assign(size, false);
    claiming.assign(size, false);
    // Set before the stores hook in, so a store is open before Lir's host
    // runs on it, and Lir's part is gone before the store closes.
    nodes.host = [this, client_id_limits, slow_node, commits = std::move(commits)](size_t i, dannan::Node& node, bool) {
      deliveries[i] = std::make_unique<broker::Delivery>(node.context().channels());
      retained[i] = std::make_unique<broker::RetainedSpace>(stores->api(i), node.context().time(), world.io.get_executor(),
                                                            node.context().logger("lir.retained"), retained_limits);
      if (opens_retained) open_retained(i);
      auto commit = broker::ClientIdSpace::commits_of(stores->api(i));
      if (commits) commit = commits(std::move(commit), node.context().time());
      client_ids[i] = std::make_unique<broker::ClientIdSpace>(stores->api(i), std::move(commit), node.context().nodes().self().id, node.context().time(),
                                                              i == slow_node ? slow.get_executor() : world.io.get_executor(),
                                                              node.context().logger("lir.clients"), client_id_limits);
      client_ids[i]->open([this, i](dagda::SpaceOpened space) { claiming[i] = space.opened; });
    };
    nodes.stopping.push_back([this](size_t i) {
      opened[i] = false;
      claiming[i] = false;
      client_ids[i].reset();
      retained[i].reset();
      deliveries[i].reset();
    });
    stores = std::make_unique<dagda::test::SimStore>(nodes, std::move(options));
    nodes.start_all();
    joined = run([&] { return everyone_knows_everyone(nodes); }) && run([&] {
               for (size_t i = 0; i < opened.size(); ++i)
                 if (!opened[i] || !claiming[i]) return false;
               return true;
             });
  }
  // What is in flight runs out first; then Lir's part goes, the stores
  // close, and the nodes after them reach back for nothing.
  ~StoreCluster() {
    slow_held = false;
    settle();
    client_ids.clear();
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
    retained[i]->open([this, i](dagda::SpaceOpened space) {
      opened[i] = space.opened;
      if (space.opened) retained_ids.insert_or_assign(i, space.space);
    });
  }

  // Steps the world, paced, until `done` holds or `bound` of real time
  // passes.
  bool run(const std::function<bool()>& done, std::chrono::milliseconds bound = std::chrono::seconds(60)) {
    return dagda::test::run_paced(
        world,
        [&] {
          if (!slow_held) slow.poll();
          return done();
        },
        bound);
  }
  // Steps the world, paced, for a while: what is in flight lands.
  void settle(std::chrono::milliseconds bound = std::chrono::milliseconds(500)) {
    (void)run([] { return false; }, bound);
  }
  Stepper stepper() {
    return {[this](std::function<bool()> done) { return run(done); }, [this] { settle(); }};
  }

  // What the slow node's client ids run on: while held, nothing they asked
  // for or are told of is read.
  boost::asio::io_context slow;
  boost::asio::executor_work_guard<boost::asio::io_context::executor_type> slow_work = boost::asio::make_work_guard(slow);
  bool slow_held = false;
  dannan::test::sim::World world;
  dannan::test::sim::SimNodes nodes;
  std::vector<std::unique_ptr<broker::Delivery>> deliveries;
  std::vector<std::unique_ptr<broker::RetainedSpace>> retained;
  std::vector<std::unique_ptr<broker::ClientIdSpace>> client_ids;
  std::vector<bool> opened;
  // Each node's retained space, once open: Dagda opens it once in a node's run.
  std::map<size_t, dagda::heads::SpaceId> retained_ids;
  bool opens_retained = true;
  broker::RetainedSpace::Limits retained_limits;
  // Each node's client ids' space is open.
  std::vector<bool> claiming;
  std::unique_ptr<dagda::test::SimStore> stores;
  bool joined = false;
};

}  // namespace lir::test
