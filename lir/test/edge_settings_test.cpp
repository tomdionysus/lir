//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "dannan/config/node_settings.h"
#include "dannan/crypto/suite.h"
#include "dannan/test/fixtures/cluster_key.h"
#include "dannan/test/fixtures/recording_sink.h"
#include "dannan/test/fixtures/tls_tuning.h"
#include "lir/edge/settings.h"

// lir-node's settings (Dannan's docs/config.md): its listeners named as every
// program of the stack names its own, Lir's own keys, and Lir's refusals, in
// the reader's words. The reader is built as Dannan's node-program helper
// builds it: Dannan's node settings, then Lir's.
namespace lir::edge {
namespace {

namespace config = dannan::config;

class Variables final : public config::Environment {
 public:
  std::optional<std::string> get(const std::string& name) const override {
    const auto found = values.find(name);
    return found == values.end() ? std::nullopt : std::optional<std::string>(found->second);
  }
  std::map<std::string, std::string> values;
};

config::Settings read_raw(const std::vector<std::string>& arguments, const Variables& variables = {}) {
  config::Reader reader;
  reader.environment = &variables;
  config::add_node_settings(reader, settings_prefix);
  add_settings(reader);
  return reader.read(arguments);
}

LirSettings read(std::vector<std::string> arguments, const Variables& variables = {}) { return lir_settings(read_raw(arguments, variables)); }

// The node's own settings, its cluster key read as a root reads it.
dannan::NodeConfig node_of(const config::Settings& settings) {
  static const Variables none;  // Outlives every NodeConfig made from it.
  return config::node_config(settings, none, dannan::test::cluster_key_reader());
}

// A cluster key, which Dannan's settings read: any file that is not empty.
std::string key_path() {
  const auto dir = std::filesystem::path(DANNAN_TEST_TEMP_ROOT) / "edge-settings";
  std::filesystem::create_directories(dir);
  const auto path = dir / "cluster.key";
  std::ofstream(path) << "a cluster key for the settings tests\n";
  return path.string();
}

TEST(EdgeSettings, TheDefaultsServeMqttAndRefuseAnonymousClients) {
  const auto settings = read({});
  EXPECT_EQ(settings.server.mqtt.address, "0.0.0.0");
  EXPECT_EQ(settings.server.mqtt.port, 1883);
  EXPECT_FALSE(settings.server.mqtts);
  EXPECT_FALSE(settings.server.ws);
  EXPECT_FALSE(settings.server.wss);
  EXPECT_FALSE(settings.anonymous);
}

// A listener is named as every program names its own; the flag and the
// variable are made from the key, and the flag wins.
TEST(EdgeSettings, AListenerIsNamedAsTheStacksAre) {
  Variables variables;
  variables.values["LIR_MQTT_LISTEN_PORT"] = "1884";
  variables.values["LIR_MQTT_MAXIMUM_PACKET_SIZE"] = "4096";
  EXPECT_EQ(read({}, variables).server.mqtt.port, 1884);
  EXPECT_EQ(read({}, variables).server.limits.maximum_packet_size, 4096u);
  EXPECT_EQ(read({"--mqtt-listen-port", "1885"}, variables).server.mqtt.port, 1885);
  EXPECT_EQ(read({"--mqtt-listen-address", "127.0.0.1"}).server.mqtt.address, "127.0.0.1");
}

// What one client, and all together, may take from the node.
TEST(EdgeSettings, TheClientLimitsAreSettings) {
  const auto settings = read({"--mqtt-connections", "50", "--mqtt-subscriptions", "20", "--mqtt-connect-deadline", "5"});
  EXPECT_EQ(settings.server.connections, 50u);
  EXPECT_EQ(settings.server.limits.subscriptions, 20u);
  EXPECT_EQ(settings.server.limits.connect_deadline, std::chrono::seconds(5));
  EXPECT_EQ(read({}).server.connections, default_connections);
  EXPECT_THROW(read({"--mqtt-connections", "0"}), config::ConfigError);
}

// Dannan's node settings are under cluster.*, with Lir's prefix.
TEST(EdgeSettings, TheNodesDannanSettingsAreUnderCluster) {
  Variables variables;
  variables.values["LIR_CLUSTER_LISTEN_PORT"] = "7500";
  const auto raw = read_raw({"--cluster-name", "node-a", "--cluster-state", "/var/lib/lir", "--cluster-key", key_path()}, variables);
  const auto node = node_of(raw);
  EXPECT_EQ(node.port, 7500);
  EXPECT_EQ(node.node_name, "node-a");
  EXPECT_NO_THROW(require_node(raw, node));
}

TEST(EdgeSettings, ANodeNeedsAStateAndAWayToProveItself) {
  const auto keyed = read_raw({"--cluster-key", key_path()});
  EXPECT_THROW(require_node(keyed, node_of(keyed)), config::ConfigError);
  const auto stated = read_raw({"--cluster-state", "/s"});
  EXPECT_THROW(require_node(stated, node_of(stated)), config::ConfigError);
}

// The node's Dagda store: its state under the node's, heads on, and a DATA backend only where storage.data.path names one.
TEST(EdgeSettings, TheStoreLivesUnderTheNodesState) {
  const auto raw = read_raw({"--cluster-state", "/var/lib/lir", "--cluster-key", key_path()});
  const auto store = store_options(raw, node_of(raw));
  EXPECT_EQ(store.state, std::filesystem::path("/var/lib/lir") / "dagda");
  EXPECT_TRUE(store.heads);
  EXPECT_TRUE(store.pool.backends.empty());
}

TEST(EdgeSettings, TheStoresDataBackendIsStorageData) {
  const auto raw = read_raw({"--cluster-state", "/s", "--cluster-key", key_path(), "--storage-data-path", "/data", "--storage-data-limit", "1048576",
                             "--storage-data-reserve-free", "4096"});
  const auto store = store_options(raw, node_of(raw));
  ASSERT_EQ(store.pool.backends.size(), 1u);
  EXPECT_EQ(store.pool.backends[0].path, std::filesystem::path("/data"));
  EXPECT_EQ(store.pool.backends[0].limit, 1048576u);
  EXPECT_EQ(store.pool.backends[0].reserve_free, 4096u);
}

TEST(EdgeSettings, TheStoreNeedsAClusterKeyAndADataPathItsLimit) {
  const auto unkeyed = read_raw({"--cluster-state", "/s"});
  EXPECT_THROW(store_options(unkeyed, node_of(unkeyed)), config::ConfigError);
  const auto unbounded = read_raw({"--cluster-state", "/s", "--cluster-key", key_path(), "--storage-data-path", "/data"});
  EXPECT_THROW(store_options(unbounded, node_of(unbounded)), config::ConfigError);
  const auto nowhere = read_raw({"--cluster-state", "/s", "--cluster-key", key_path(), "--storage-data-limit", "1048576"});
  EXPECT_THROW(store_options(nowhere, node_of(nowhere)), config::ConfigError);
}

// The lists a Suite gives; TlsAlgorithms' own are empty.
dannan::crypto::TlsAlgorithms suite_algorithms() {
  const auto tuning = dannan::test::suite_tuning();
  dannan::crypto::TlsAlgorithms out;
  out.groups = tuning.groups;
  out.signature_algorithms = tuning.signature_algorithms;
  return out;
}

dannan::listen::TlsTuning tuning_of(const Variables& variables) {
  return tls_tuning(read_raw({}, variables), suite_algorithms(), dannan::status::ScopedLogger(std::make_shared<dannan::test::RecordingSink>(), "lir.tls"));
}

bool names(const std::string& list, const std::string& entry) { return (":" + list + ":").find(":" + entry + ":") != std::string::npos; }

// Classical TLS towards MQTT clients is allowed until its setting refuses it,
// and the Suite's own algorithms are always listed first.
TEST(EdgeSettings, ClassicalTlsIsAllowedUnlessRefused) {
  const auto suite = suite_algorithms();
  const auto tuning = tuning_of({});
  EXPECT_EQ(tuning.signature_algorithms.rfind(suite.signature_algorithms, 0), 0u);
  // In a tuple of their own: in the Suite's, a client's first share would decide.
  EXPECT_EQ(tuning.groups, suite.groups + "/X25519:P-256");
  EXPECT_TRUE(names(tuning.signature_algorithms, "ECDSA+SHA256"));
  ASSERT_TRUE(tuning.classical.logger && tuning.classical.certificate && tuning.classical.groups && tuning.classical.peer);
  EXPECT_FALSE(tuning.classical.certificate->refuse);
  EXPECT_FALSE(tuning.classical.groups->refuse);
  EXPECT_FALSE(tuning.classical.peer->refuse);
}

TEST(EdgeSettings, RefusedClassicalGroupsAreNotListed) {
  Variables variables;
  variables.values["LIR_TLS_RELAXATIONS_MQTT_GROUPS_REFUSE"] = "true";
  const auto tuning = tuning_of(variables);
  EXPECT_TRUE(tuning.classical.groups->refuse);
  EXPECT_EQ(tuning.groups, suite_algorithms().groups);
  EXPECT_FALSE(tuning.classical.certificate->refuse);
  EXPECT_FALSE(tuning.classical.peer->refuse);
}

// One list of signatures serves the server's certificate and a client's: the
// classical ones go once both are refused.
TEST(EdgeSettings, ClassicalSignaturesAreListedWhileEitherCertificateMayBeClassical) {
  Variables variables;
  variables.values["LIR_TLS_RELAXATIONS_MQTT_CERTIFICATE_REFUSE"] = "true";
  const auto one = tuning_of(variables);
  EXPECT_TRUE(one.classical.certificate->refuse);
  EXPECT_FALSE(one.classical.peer->refuse);
  EXPECT_TRUE(names(one.signature_algorithms, "ECDSA+SHA256"));
  variables.values["LIR_TLS_RELAXATIONS_MQTT_CLIENT_CERTIFICATE_REFUSE"] = "true";
  const auto both = tuning_of(variables);
  EXPECT_TRUE(both.classical.peer->refuse);
  EXPECT_EQ(both.signature_algorithms, suite_algorithms().signature_algorithms);
}

TEST(EdgeSettings, AnonymousClientsAreHeldToTheirFilters) {
  const auto settings = read({"--anonymous-allow", "--anonymous-subscribe", "public/#", "--anonymous-publish", "public/in"});
  ASSERT_TRUE(settings.anonymous);
  EXPECT_EQ(settings.anonymous->subscribe, std::vector<std::string>{"public/#"});
  EXPECT_EQ(settings.anonymous->publish, std::vector<std::string>{"public/in"});
  // Allowed with no filters: connected, and held to nothing.
  EXPECT_TRUE(read({"--anonymous-allow"}).anonymous);
}

TEST(EdgeSettings, AnonymousFiltersWithoutAllowAreRefused) { EXPECT_THROW(read({"--anonymous-subscribe", "public/#"}), config::ConfigError); }

TEST(EdgeSettings, AnInvalidAnonymousFilterStopsTheStart) { EXPECT_THROW(read({"--anonymous-allow", "--anonymous-subscribe", "a/#/b"}), config::ConfigError); }

// A client id's register is put again hourly and lasts 3 hours past its
// last put (the maintainer, 2026-12-02), both given in seconds.
TEST(EdgeSettings, ClientIdsAreRefreshedHourlyAndExpireInThreeHours) {
  const auto defaults = read({});
  EXPECT_EQ(defaults.client_ids.refresh, std::chrono::hours(1));
  EXPECT_EQ(defaults.client_ids.expiry, std::chrono::hours(3));
  const auto given = read({"--client-ids-refresh", "600", "--client-ids-expiry", "1800"});
  EXPECT_EQ(given.client_ids.refresh, std::chrono::seconds(600));
  EXPECT_EQ(given.client_ids.expiry, std::chrono::seconds(1800));
}

TEST(EdgeSettings, AClientIdExpiryNotPastItsRefreshIsRefused) {
  EXPECT_THROW(read({"--client-ids-refresh", "600", "--client-ids-expiry", "600"}), config::ConfigError);
  EXPECT_THROW(read({"--client-ids-expiry", "3600"}), config::ConfigError);
}

// The bounds of the client ids' commits, and of the claims waiting for one
// (TODO/2026-12-11-joined-claims.md).
TEST(EdgeSettings, TheClaimsJoinedInACommitAreBounded) {
  const auto defaults = read({}).client_ids;
  EXPECT_EQ(defaults.claims_per_commit, 1000u);
  EXPECT_EQ(defaults.bytes_per_commit, 1048576u);
  EXPECT_EQ(defaults.claims_waiting, 3000u);
  EXPECT_EQ(defaults.bytes_waiting, 2097152u);
  const auto given = read({"--client-ids-claims-per-commit", "10", "--client-ids-bytes-per-commit", "20000", "--client-ids-claims-waiting", "20",
                           "--client-ids-bytes-waiting", "30000"})
                         .client_ids;
  EXPECT_EQ(given.claims_per_commit, 10u);
  EXPECT_EQ(given.bytes_per_commit, 20000u);
  EXPECT_EQ(given.claims_waiting, 20u);
  EXPECT_EQ(given.bytes_waiting, 30000u);
}

// A queue bound below its commit's, or a commit that cannot hold the longest
// client id's claim, stops the start, naming the setting.
TEST(EdgeSettings, ClaimBoundsThatCannotBeUsedAreRefused) {
  const auto refusal = [](std::vector<std::string> arguments) -> std::string {
    try {
      (void)read(std::move(arguments));
    } catch (const config::ConfigError& error) {
      return error.what();
    }
    return "not refused";
  };
  const auto names = [&](std::vector<std::string> arguments, const std::string& key) {
    const auto why = refusal(std::move(arguments));
    EXPECT_NE(why.find(key), std::string::npos) << why;
  };
  const auto longest = broker::ClientIdSpace::longest_claim_bytes;
  names({"--client-ids-claims-waiting", "999"}, "client_ids.claims_waiting");
  names({"--client-ids-bytes-waiting", "1048575"}, "client_ids.bytes_waiting");
  names({"--client-ids-bytes-per-commit", std::to_string(longest - 1)}, "client_ids.bytes_per_commit");
  names({"--client-ids-claims-per-commit", "0"}, "client_ids.claims_per_commit");
  EXPECT_EQ(read({"--client-ids-bytes-per-commit", std::to_string(longest)}).client_ids.bytes_per_commit, longest);
}

// mqtts and wss are served when given their pair, at their default ports
// unless told; mqtt and ws take none.
TEST(EdgeSettings, TlsListenersAreServedWithTheirPair) {
  const auto settings = read({"--mqtts-tls-certificate", "/c.pem", "--mqtts-tls-key", "/k.pem", "--wss-tls-certificate", "/c.pem", "--wss-tls-key", "/k.pem",
                              "--wss-listen-port", "9443", "--mqtt-client-certificates", "optional"});
  ASSERT_TRUE(settings.server.mqtts);
  ASSERT_TRUE(settings.server.mqtts->tls);
  EXPECT_EQ(settings.server.mqtts->tls->chain, "/c.pem");
  EXPECT_EQ(settings.server.mqtts->port, 8883);
  ASSERT_TRUE(settings.server.wss);
  EXPECT_EQ(settings.server.wss->port, 9443);
  EXPECT_EQ(settings.server.client_certificates, dannan::listen::ClientCertificates::optional);
  EXPECT_THROW(read({"--mqtts-tls-certificate", "/c.pem"}), config::ConfigError);
  EXPECT_THROW(read({"--mqtts-listen-port", "8884"}), config::ConfigError);
  EXPECT_THROW(read({"--mqtt-tls-certificate", "/c.pem", "--mqtt-tls-key", "/k.pem"}), config::ConfigError);
  EXPECT_THROW(read({"--mqtt-client-certificates", "sometimes"}), config::ConfigError);
}

TEST(EdgeSettings, WebSocketIsServedWhenGivenAPort) {
  EXPECT_FALSE(read({}).server.ws);
  const auto settings = read({"--ws-listen-port", "8081"});
  ASSERT_TRUE(settings.server.ws);
  EXPECT_EQ(settings.server.ws->port, 8081);
  EXPECT_THROW(read({"--ws-listen-port", "8081", "--ws-tls-certificate", "/c.pem", "--ws-tls-key", "/k.pem"}), config::ConfigError);
}

TEST(EdgeSettings, LughSettingsNeedThePluginAndAnAudience) {
#ifdef LIR_WITH_LUGH
  EXPECT_THROW(read({"--lugh-issuers", "https://lugh.example"}), config::ConfigError);
  const auto settings = read({"--lugh-issuers", "https://lugh.example", "--lugh-audience", "lir"});
  EXPECT_EQ(settings.lugh_issuers, std::vector<std::string>{"https://lugh.example"});
#else
  EXPECT_THROW(read({"--lugh-issuers", "https://lugh.example", "--lugh-audience", "lir"}), config::ConfigError);
#endif
}

}  // namespace
}  // namespace lir::edge
