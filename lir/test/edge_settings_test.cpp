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
#include <string>
#include <vector>

#include "dannan/config/node_settings.h"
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
  const auto node = config::node_config(raw);
  EXPECT_EQ(node.port, 7500);
  EXPECT_EQ(node.node_name, "node-a");
  EXPECT_NO_THROW(require_node(raw, node));
}

TEST(EdgeSettings, ANodeNeedsAStateAndAWayToProveItself) {
  const auto keyed = read_raw({"--cluster-key", key_path()});
  EXPECT_THROW(require_node(keyed, config::node_config(keyed)), config::ConfigError);
  const auto stated = read_raw({"--cluster-state", "/s"});
  EXPECT_THROW(require_node(stated, config::node_config(stated)), config::ConfigError);
}

// The node's Dagda store: its state under the node's, heads on, a key from
// the cluster key, and a DATA backend only where storage.data.path names one.
TEST(EdgeSettings, TheStoreLivesUnderTheNodesStateWithItsKeyFromTheClusterKey) {
  const auto raw = read_raw({"--cluster-state", "/var/lib/lir", "--cluster-key", key_path()});
  const auto store = store_options(raw, config::node_config(raw));
  EXPECT_EQ(store.state, std::filesystem::path("/var/lib/lir") / "dagda");
  EXPECT_TRUE(store.key);
  EXPECT_TRUE(store.heads);
  EXPECT_TRUE(store.pool.backends.empty());
}

TEST(EdgeSettings, TheStoresDataBackendIsStorageData) {
  const auto raw = read_raw({"--cluster-state", "/s", "--cluster-key", key_path(), "--storage-data-path", "/data", "--storage-data-limit", "1048576",
                             "--storage-data-reserve-free", "4096"});
  const auto store = store_options(raw, config::node_config(raw));
  ASSERT_EQ(store.pool.backends.size(), 1u);
  EXPECT_EQ(store.pool.backends[0].path, std::filesystem::path("/data"));
  EXPECT_EQ(store.pool.backends[0].limit, 1048576u);
  EXPECT_EQ(store.pool.backends[0].reserve_free, 4096u);
}

TEST(EdgeSettings, TheStoreNeedsAClusterKeyAndADataPathItsLimit) {
  const auto unkeyed = read_raw({"--cluster-state", "/s"});
  EXPECT_THROW(store_options(unkeyed, config::node_config(unkeyed)), config::ConfigError);
  const auto unbounded = read_raw({"--cluster-state", "/s", "--cluster-key", key_path(), "--storage-data-path", "/data"});
  EXPECT_THROW(store_options(unbounded, config::node_config(unbounded)), config::ConfigError);
  const auto nowhere = read_raw({"--cluster-state", "/s", "--cluster-key", key_path(), "--storage-data-limit", "1048576"});
  EXPECT_THROW(store_options(nowhere, config::node_config(nowhere)), config::ConfigError);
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
