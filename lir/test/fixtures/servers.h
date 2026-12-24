//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <algorithm>
#include <boost/asio/post.hpp>
#include <memory>
#include <string>
#include <vector>

#include "dannan/test/fixtures/sim/nodes.h"
#include "dannan/test/fixtures/sim/world.h"
#include "lir/contract/authenticator.h"
#include "lir/edge/server.h"
#include "lir/test/fixtures/cluster.h"

// A cluster of Dannan's simulated nodes, each running Lir's server as a
// lir-node does, joined: started with its node, and stopped before it.
namespace lir::test {

// Accepts everyone, and knows how many connections still hold what it granted:
// a link holds its grant until it is destroyed.
class Counting final : public contract::Authenticator {
 public:
  contract::AuthDecision connect(const mqtt::Connect& connect, const contract::Peer& peer) override {
    auto decision = _allow.connect(connect, peer);
    _grants.push_back(decision.grant);
    return decision;
  }
  contract::AuthDecision auth(const std::string& id, const std::string& method, const mqtt::Bytes& data, const contract::Peer& peer) override {
    return _allow.auth(id, method, data, peer);
  }
  size_t held() const {
    return static_cast<size_t>(std::count_if(_grants.begin(), _grants.end(), [](const auto& grant) { return !grant.expired(); }));
  }

 private:
  contract::AllowAll _allow;
  std::vector<std::weak_ptr<const contract::Grant>> _grants;
};

struct Servers {
  // `configure` adjusts each node's server before it starts.
  explicit Servers(size_t size, uint64_t seed = 1, std::function<void(edge::ServerConfig&)> configure = {})
      : world(seed), time(world), nodes(world, size, Cluster::faults(), 0, 0, false) {
    servers.resize(size);
    nodes.host = [this, configure](size_t i, dannan::Node& node, bool) {
      edge::ServerConfig config;
      config.mqtt = edge::Endpoint{"127.0.0.1", 0, std::nullopt};
      if (configure) configure(config);
      servers[i] = std::make_unique<edge::Server>(world.io, node.context(), retained, client_ids, authenticator, config, time);
      servers[i]->start();
    };
    nodes.stopping.push_back([this](size_t i) { stop_server(i); });
    nodes.start_all();
    joined = world.run_until([&] { return everyone_knows_everyone(nodes); }, max_steps);
  }
  // The nodes go after the servers, and must not reach back for them.
  ~Servers() {
    for (size_t i = 0; i < servers.size(); ++i) stop_server(i);
    nodes.stopping.clear();
  }

  void stop_server(size_t i) {
    if (!servers[i]) return;
    bool done = false;
    // On the io, as a node's own stop is: from outside it the listener waits for
    // the io to run, which here nothing does meanwhile.
    boost::asio::post(world.io, [&] { servers[i]->stop(world.io.get_executor(), [&] { done = true; }); });
    world.run_until([&] { return done; }, max_steps);
    servers[i].reset();
  }
  std::string id(size_t i) { return dannan::identity::to_string(nodes.id(i)); }

  dannan::test::sim::World world;
  dannan::test::sim::Time time;
  dannan::test::sim::SimNodes nodes;
  NothingRetained retained;
  AnyClientId client_ids;
  Counting authenticator;
  std::vector<std::unique_ptr<edge::Server>> servers;
  bool joined = false;
};

}  // namespace lir::test
