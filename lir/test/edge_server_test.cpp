//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "dannan/config/node_settings.h"
#include "dannan/crypto/suite.h"
#include "dannan/test/fixtures/child_process.h"
#include "dannan/test/fixtures/environment.h"
#include "dannan/test/fixtures/recording_sink.h"
#include "dannan/test/fixtures/sim/nodes.h"
#include "dannan/test/fixtures/sim/world.h"
#include "dannan/test/fixtures/temp_dir.h"
#include "dannan/test/fixtures/tls_tuning.h"
#include "lir/client/roster.h"
#include "lir/edge/server.h"
#include "lir/edge/settings.h"
#include "lir/test/fixtures/cluster.h"
#include "lir/test/fixtures/real_time.h"
#include "lir/test/fixtures/servers.h"
#include "lir/test/fixtures/stream_client.h"

// Lir on each node of a cluster (the rewrite's step 2): every node runs the
// same server, and says where it serves in Dannan's roster, which is the one
// list a client or another node finds Lir in. None is special.
namespace lir::edge {
namespace {

using std::chrono::steady_clock;
using test::max_steps;
using test::run_in_real_time;
using namespace std::chrono_literals;

struct Cluster : test::Servers {
  using Servers::Servers;

  // What node `from` reads in its roster: where each Lir node serves.
  std::vector<client::Address> addresses(size_t from) { return client::lir_addresses(nodes.node(from).context().nodes().active(), "tcp"); }
  bool sees(size_t from, std::vector<uint16_t> ports) {
    std::vector<uint16_t> seen;
    for (const auto& address : addresses(from)) seen.push_back(address.port);
    std::sort(seen.begin(), seen.end());
    std::sort(ports.begin(), ports.end());
    return seen == ports;
  }
};

TEST(EdgeServer, EveryNodeSaysWhereItServes) {
  Cluster cluster(3);
  ASSERT_TRUE(cluster.joined);
  std::vector<uint16_t> ports;
  for (const auto& server : cluster.servers) ports.push_back(server->port());
  for (size_t i = 0; i < 3; ++i) EXPECT_TRUE(cluster.world.run_until([&] { return cluster.sees(i, ports); }, max_steps)) << "node " << i;
  for (const auto& address : cluster.addresses(0)) EXPECT_EQ(address.host, "127.0.0.1");
}

// A node that stops serving withdraws its adverts first, so no client is sent
// to it; the others keep theirs.
TEST(EdgeServer, AStoppedServerIsNoLongerFound) {
  Cluster cluster(3);
  ASSERT_TRUE(cluster.joined);
  const auto kept = std::vector<uint16_t>{cluster.servers[0]->port(), cluster.servers[2]->port()};
  cluster.stop_server(1);
  for (const size_t i : {size_t{0}, size_t{2}}) EXPECT_TRUE(cluster.world.run_until([&] { return cluster.sees(i, kept); }, max_steps)) << "node " << i;
}

// A server's stop is done once no link is left: each refers to the server's
// Delivery and views, which whoever stopped it destroys next.
TEST(EdgeServer, AStopIsDoneOnceNoLinkIsLeft) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  std::vector<std::unique_ptr<test::StreamClient>> clients;
  for (size_t i = 0; i < 50; ++i) {
    clients.push_back(std::make_unique<test::StreamClient>(cluster.world, cluster.servers[0]->listener()));
    mqtt::Connect connect;
    connect.client_id = "client-" + std::to_string(i);
    ASSERT_EQ(clients.back()->connect(connect).reason, mqtt::reason::success);
  }
  ASSERT_EQ(cluster.authenticator.held(), 50u);
  std::optional<size_t> held;
  cluster.servers[0]->stop(cluster.world.io.get_executor(), [&] { held = cluster.authenticator.held(); });
  ASSERT_TRUE(cluster.world.run_until([&] { return held.has_value(); }, max_steps));
  EXPECT_EQ(*held, 0u);
}

// A node whose drain ran out of time, or was cut short by a second signal,
// asks again before it destroys the server: it is told no sooner.
TEST(EdgeServer, AStopAskedForAgainIsDoneNoSooner) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  test::StreamClient client(cluster.world, cluster.servers[0]->listener());
  mqtt::Connect connect;
  connect.client_id = "client";
  ASSERT_EQ(client.connect(connect).reason, mqtt::reason::success);
  std::vector<size_t> held;
  const auto done = [&] { held.push_back(cluster.authenticator.held()); };
  cluster.servers[0]->stop(cluster.world.io.get_executor(), done);
  cluster.servers[0]->stop(cluster.world.io.get_executor(), done);
  ASSERT_TRUE(cluster.world.run_until([&] { return held.size() == 2; }, max_steps));
  EXPECT_EQ(held, (std::vector<size_t>{0, 0}));
}

// What an administrator is shown and may end: the clients of this server.
TEST(EdgeServer, ItsClientsAreListedAndCanBeEnded) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  auto& server = *cluster.servers[0];
  test::StreamClient client(cluster.world, server.listener());
  mqtt::Connect connect;
  connect.client_id = "client";
  ASSERT_EQ(client.connect(connect).reason, mqtt::reason::success);
  const auto listed = server.clients().all();
  ASSERT_EQ(listed.size(), 1u);
  EXPECT_EQ(listed[0].client_id, "client");
  std::optional<bool> ended;
  server.clients().end(listed[0].connection, cluster.world.io.get_executor(), [&](bool out) { ended = out; });
  ASSERT_TRUE(cluster.world.run_until([&] { return ended.has_value(); }, max_steps));
  EXPECT_TRUE(*ended);
  EXPECT_TRUE(server.clients().all().empty());
}

// A node that leaves the cluster leaves the list with it, and one that comes
// back is found again at its new port.
TEST(EdgeServer, ARestartedNodeIsFoundAgain) {
  Cluster cluster(3);
  ASSERT_TRUE(cluster.joined);
  cluster.nodes.restart(2);
  ASSERT_TRUE(cluster.servers[2]);
  const auto ports = std::vector<uint16_t>{cluster.servers[0]->port(), cluster.servers[1]->port(), cluster.servers[2]->port()};
  EXPECT_TRUE(cluster.world.run_until([&] { return cluster.sees(0, ports); }, max_steps));
}

// wss is WebSocket on TLS: without its pair there is no wss to serve. A
// transport not served has no listener and no port.
TEST(EdgeServer, WssWithoutTlsIsRefusedAndAnUnservedTransportHasNoListener) {
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  ServerConfig wss_alone;
  wss_alone.wss = Endpoint{"127.0.0.1", 0, std::nullopt};
  EXPECT_THROW(Server(cluster.world.io, cluster.nodes.node(0).context(), cluster.retained, cluster.client_ids, cluster.authenticator, wss_alone, cluster.time),
               std::invalid_argument);
  EXPECT_EQ(cluster.servers[0]->listener_of("ws"), nullptr);
  EXPECT_EQ(cluster.servers[0]->port_of("wss"), 0);
  EXPECT_EQ(cluster.servers[0]->tls_port(), 0);
}

// An ECDSA P-256 certificate and its key, made in `dir`; none if openssl fails.
std::optional<dannan::listen::CertificatePaths> classical_pair(const std::filesystem::path& dir) {
  const auto key = dir / "key.pem";
  const auto certificate = dir / "certificate.pem";
  const std::string command = "openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -days 1 -subj /CN=localhost -keyout " + key.string() +
                              " -out " + certificate.string() + " >/dev/null 2>&1";
  if (std::system(command.c_str()) != 0) return std::nullopt;
  return dannan::listen::CertificatePaths{certificate, key, {}};
}

// A classical certificate of the node's own is served while its relaxation
// allows it, and stops the start once refused: never served in silence.
TEST(EdgeServer, ARefusedClassicalCertificateStopsTheStart) {
  dannan::test::TempDir dir;
  const auto pair = classical_pair(dir.path());
  ASSERT_TRUE(pair);
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  // A node hosts one server in its life, so each starts on a node just restarted.
  cluster.nodes.host = [](size_t, dannan::Node&, bool) {};
  ServerConfig config;
  config.mqtt = Endpoint{"127.0.0.1", 0, std::nullopt};
  config.mqtts = Endpoint{"127.0.0.1", 0, *pair};
  config.tls = dannan::test::classical_tuning();
  const auto start = [&] {
    cluster.nodes.restart(0);
    cluster.servers[0] = std::make_unique<Server>(cluster.world.io, cluster.nodes.node(0).context(), cluster.retained, cluster.client_ids,
                                                  cluster.authenticator, config, cluster.time);
    cluster.servers[0]->start();
  };
  config.tls.classical.certificate->refuse = true;
  EXPECT_THROW(start(), std::runtime_error);
  config.tls.classical.certificate->refuse = false;
  ASSERT_NO_THROW(start());
  EXPECT_NE(cluster.servers[0]->tls_port(), 0);
}

// On a terminal, a client writes each line as it goes; into a pipe it holds
// them until it exits.
dannan::test::ChildOptions terminal() {
  dannan::test::ChildOptions out;
  out.terminal = true;
  return out;
}

std::filesystem::path log_for(const std::string& name) {
  const auto dir = std::filesystem::path(DANNAN_TEST_TEMP_ROOT) / "edge-server";
  std::filesystem::create_directories(dir);
  return dir / (name + ".log");
}

// Real MQTT clients (the maintainer, 2026-11-20: "You will test with a real
// MQTT client"): mosquitto_sub on one node, connected over TCP to the port its
// roster advert names, receives what mosquitto_pub sends to another node. The
// publisher repeats until the subscriber has one: at QoS 0 nothing tells a
// publisher when the subscription is held across the cluster.
TEST(EdgeServer, RealClientsOnDifferentNodesReachEachOther) {
  Cluster cluster(3);
  ASSERT_TRUE(cluster.joined);
  for (const std::string version : {"5", "311"}) {
    SCOPED_TRACE("MQTT " + version);
    // Both with -d: their account of each packet, shown if the test fails.
    dannan::test::ChildProcess subscriber({LIR_MOSQUITTO_SUB, "-d", "-h", "127.0.0.1", "-p", std::to_string(cluster.servers[0]->port()), "-V", version, "-i",
                                           "lir-sub-" + version, "-t", "sensors/#", "-C", "1", "-W", "30"},
                                          log_for("sub-" + version), terminal());
    std::optional<dannan::test::ChildProcess> publisher;
    std::vector<std::string> said;
    std::string published;
    bool received = false;
    auto next_publish = steady_clock::now();
    auto next_look = steady_clock::now();
    run_in_real_time(
        cluster.world,
        [&] {
          // Lines are looked for every 50 ms, with 2 ms to arrive in: a read
          // counts whole milliseconds left, and with none does not look.
          if (steady_clock::now() >= next_look) {
            while (const auto line = subscriber.line(steady_clock::now() + 2ms)) {
              said.push_back(*line);
              received = received || *line == "21";
            }
            next_look = steady_clock::now() + 50ms;
          }
          if (received) return true;
          if ((!publisher || publisher->wait(steady_clock::now())) && steady_clock::now() >= next_publish) {
            if (publisher) published = publisher->read_all(steady_clock::now() + 2ms);
            publisher.reset();
            publisher.emplace(std::vector<std::string>{LIR_MOSQUITTO_PUB, "-d", "-h", "127.0.0.1", "-p", std::to_string(cluster.servers[2]->port()), "-V",
                                                       version, "-i", "lir-pub-" + version, "-t", "sensors/kitchen", "-m", "21"},
                              log_for("pub-" + version), terminal());
            next_publish = steady_clock::now() + 500ms;
          }
          return false;
        },
        30s);
    std::string account;
    for (const auto& line : said) account += line + "\n";
    EXPECT_TRUE(received) << "mosquitto_sub said:\n" << account << "the last mosquitto_pub said:\n" << published;
    EXPECT_EQ(subscriber.wait(steady_clock::now() + 5s), 0);
  }
}

// The TLS a node serves with no setting given.
dannan::listen::TlsTuning default_tls() {
  const dannan::test::GivenEnvironment none{{}};
  dannan::config::Reader reader;
  reader.environment = &none;
  dannan::config::add_node_settings(reader, settings_prefix);
  add_settings(reader);
  const auto suite = dannan::test::suite_tuning();
  dannan::crypto::TlsAlgorithms algorithms;
  algorithms.groups = suite.groups;
  algorithms.signature_algorithms = suite.signature_algorithms;
  return tls_tuning(reader.read({}), algorithms, dannan::status::ScopedLogger(std::make_shared<dannan::test::RecordingSink>(), "lir.tls"));
}

// A client that can do the post-quantum hybrid ends on it, whichever group it
// sends a share of first; one that cannot is still served.
TEST(EdgeServer, AClientThatCanDoTheHybridEndsOnIt) {
  dannan::test::TempDir dir;
  const auto pair = classical_pair(dir.path());
  ASSERT_TRUE(pair);
  Cluster cluster(1);
  ASSERT_TRUE(cluster.joined);
  // A node hosts one server in its life, so this one starts on a node just restarted.
  cluster.nodes.host = [](size_t, dannan::Node&, bool) {};
  cluster.nodes.restart(0);
  ServerConfig config;
  config.mqtt = Endpoint{"127.0.0.1", 0, std::nullopt};
  config.mqtts = Endpoint{"127.0.0.1", 0, *pair};
  config.tls = default_tls();
  cluster.servers[0] = std::make_unique<Server>(cluster.world.io, cluster.nodes.node(0).context(), cluster.retained, cluster.client_ids, cluster.authenticator,
                                                config, cluster.time);
  cluster.servers[0]->start();
  struct Case {
    const char* offered;
    const char* agreed;  // What openssl says of it.
  };
  constexpr const char* hybrid = "Negotiated TLS1.3 group: X25519MLKEM768";
  for (const auto& [offered, agreed] : {Case{"X25519MLKEM768:X25519", hybrid}, Case{"X25519:X25519MLKEM768", hybrid},
                                        Case{"X25519", "Peer Temp Key: X25519, 253 bits"}, Case{"P-256", "Peer Temp Key: ECDH, prime256v1, 256 bits"}}) {
    SCOPED_TRACE(std::string("offering ") + offered);
    dannan::test::ChildProcess client(
        {"/usr/bin/env", "openssl", "s_client", "-connect", "127.0.0.1:" + std::to_string(cluster.servers[0]->tls_port()), "-tls1_3", "-groups", offered},
        log_for("s_client"), terminal());
    std::string said;
    run_in_real_time(
        cluster.world,
        [&] {
          while (const auto line = client.line(steady_clock::now() + 2ms)) said += *line + "\n";
          return said.find(agreed) != std::string::npos || client.wait(steady_clock::now()).has_value();
        },
        10s);
    EXPECT_NE(said.find(agreed), std::string::npos) << said;
  }
}

}  // namespace
}  // namespace lir::edge
