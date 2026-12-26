//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "dannan/admin/sign_on.h"
#include "dannan/crypto/algorithm.h"
#include "dannan/crypto/openssl/adapters.h"
#include "dannan/storage/file_system.h"
#include "dannan/test/fixtures/sign_on_fakes.h"
#include "dannan/test/fixtures/stepped_time.h"
#include "dannan/test/fixtures/temp_dir.h"
#include "lir/edge/admin.h"
#include "lir/test/fixtures/admin_ports.h"
#include "lir/test/fixtures/admin_server.h"
#include "lir/test/fixtures/http_ask.h"
#include "lir/test/fixtures/real_time.h"
#include "lir/test/fixtures/servers.h"

#ifdef LIR_WITH_LUGH
#include "dannan/identity/signing.h"
#include "lugh/client/admin_verifier.h"
#include "lugh/client/testing.h"
#endif

// The admin listener as a node serves it (TODO/2026-12-23-admin-plugin.md):
// the kit's routes, Dannan's, Lir's, the page and the console's module.
namespace lir::edge {
namespace {

using namespace std::chrono_literals;

struct EdgeAdmin : ::testing::Test {
  EdgeAdmin() {
    settings.listener = Endpoint{"127.0.0.1", 0, std::nullopt};
    settings.api.service = "lir";
    settings.api.version = "1.2.3";
    settings.api.cors_origins = {"https://console.example"};
  }
  ~EdgeAdmin() override { stop(); }

  void SetUp() override { ASSERT_TRUE(cluster.joined); }

  void write(const std::string& name, const std::string& text) {
    const auto path = dir.path() / name;
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
  }
  // The directory the package installs, and the setting that names it.
  void with_page() {
    write("index.html", "the page");
    write("assets/index-1a.js", "its script");
    write("plugin-2b.js", "the module");
    write(".well-known/tir-admin.json", R"({"contract":1,"version":"1.2.3","entry":"/admin/plugin-2b.js"})");
    settings.ui = dir.path();
  }

  // A person who may sign on, a reader, as the root wires it. The hashing is the
  // fake's, so it runs on the cluster's own io.
  void with_password() {
    users.held = {{.username = "ada",
                   .subject = "person-1",
                   .name = "Ada",
                   .stored = passwords.hash(dannan::test::secret_of("right"), dannan::test::form_cost),
                   .scopes = {"lir:read"}}};
    // Every try here is from one address, and none is to wait for the last.
    dannan::admin::SignOnOptions options;
    options.backoff_address_ceiling = options.backoff_user_ceiling = 0ms;
    options.unknown_cost = dannan::test::form_cost;
    auto& context = cluster.nodes.node(0).context();
    sign_on = std::make_unique<dannan::admin::PasswordSignOn>(options, users, passwords, sha3_256, entropy, context.time().source(), wall,
                                                              cluster.world.io.get_executor(), context.logger("lir.test"));
    either = std::make_unique<dannan::admin::FirstOf>(
        std::vector<dannan::admin::FirstOf::Entry>{{*sign_on, std::string(dannan::admin::session_prefix)}, {verifier, {}}});
  }

  void start() {
    auto& node = cluster.nodes.node(0);
    admin = std::make_unique<Admin>(cluster.world.io, node.context(), settings, dannan::listen::TlsTuning{},
                                    AdminPorts{.verifier = either ? static_cast<dannan::admin::Verifier&>(*either) : verifier,
                                               .sign_on = sign_on.get(),
                                               .votes = [&node] { return node.votes(); },
                                               .clock_offset_bound = 500ms,
                                               .retained = retained,
                                               .clients = clients,
                                               .figures =
                                                   [this](boost::asio::any_io_executor executor, std::function<void(system::ClusterFigures)> done) {
                                                     if (hold) return held.push_back(std::move(done));
                                                     cluster.servers[0]->views().figures(std::move(executor), std::move(done));
                                                   },
                                               .wall = wall,
                                               .files = files});
    admin->start();
  }
  void stop() {
    if (!admin) return;
    for (auto& done : std::exchange(held, {})) done({});
    bool stopped = false;
    begin_stop([&] { stopped = true; });
    EXPECT_TRUE(cluster.world.run_until([&] { return stopped; }, test::max_steps));
    boost::asio::post(cluster.world.io, [this] { admin.reset(); });
    EXPECT_TRUE(cluster.world.run_until([&] { return !admin; }, test::max_steps));
  }
  // On the io, as a node's own stop is: from another thread the listener waits
  // for the io to run, which here nothing does meanwhile.
  void begin_stop(std::function<void()> done) {
    boost::asio::post(cluster.world.io, [this, done = std::move(done)]() mutable { admin->stop(cluster.world.io.get_executor(), std::move(done)); });
  }

  test::HttpAnswer ask(const std::string& method, const std::string& target, std::map<std::string, std::string> fields = {}, const std::string& body = {}) {
    return test::http_ask(
        cluster.world.io, admin->port(), method, target, fields, [this](const auto& done) { return test::run_in_real_time(cluster.world, done, 10s); }, body);
  }
  test::HttpAnswer read(const std::string& target) { return ask("GET", target, {{"Authorization", "Bearer reader"}}); }
  test::HttpAnswer sign(const std::string& username, const std::string& password) {
    return ask("POST", "/session", {{"Content-Type", "application/json"}}, R"({"username":")" + username + R"(","password":")" + password + "\"}");
  }

  dannan::test::TempDir dir;
  test::Servers cluster{1};
  test::FakeVerifier verifier;
  test::FakeRetainedAdmin retained;
  test::FakeNodeClients clients;
  dannan::test::SteppedWall wall{1793700000000ull};
  dannan::storage::PosixFileSystem files;
  AdminSettings settings;
  dannan::test::HeldUsers users;
  dannan::test::FormHash passwords;
  dannan::crypto::openssl::EvpHash sha3_256{dannan::crypto::algorithm::sha3_256};
  dannan::crypto::openssl::SystemEntropy entropy;
  std::unique_ptr<dannan::admin::PasswordSignOn> sign_on;
  std::unique_ptr<dannan::admin::FirstOf> either;
  // While set, a read of the figures is not answered.
  bool hold = false;
  std::vector<std::function<void(system::ClusterFigures)>> held;
  std::unique_ptr<Admin> admin;
};

TEST_F(EdgeAdmin, EveryRouteIsServedToAReader) {
  start();
  for (const auto* path : {"/api/v1/whoami", "/api/v1/cluster", "/api/v1/node", "/api/v1/dannan/members", "/api/v1/dannan/peers", "/api/v1/dannan/partition",
                           "/api/v1/dannan/clock", "/api/v1/clients", "/api/v1/retained", "/api/v1/nodes", "/api/v1/openapi.json"}) {
    EXPECT_EQ(read(path).status, 200u) << path;
    EXPECT_EQ(ask("GET", path).status, 401u) << path;
  }
}

// The cluster is Lir's, and this node is named in it as Dannan names it.
TEST_F(EdgeAdmin, TheClusterAndTheNodeAreNamed) {
  start();
  const auto listed = read("/api/v1/cluster").object();
  EXPECT_EQ(listed.at("id").as_string(), "lir");
  const auto node = read("/api/v1/node").object();
  EXPECT_EQ(node.at("id").as_string(), cluster.id(0));
  EXPECT_EQ(node.at("version").as_string(), "1.2.3");
}

// Every topic MQTT allows can be listed past, opened and shown on the page:
// a control character is the longest once escaped in a cursor.
TEST_F(EdgeAdmin, TheLongestTopicCanBeOpened) {
  with_page();
  for (const char first : {'a', 'b'}) {
    contract::RetainedEntry entry;
    entry.topic = first + std::string(65534, '\x01');
    retained.put(std::move(entry), {'x'});
  }
  start();
  const auto page = read("/api/v1/retained?limit=1").object();
  const auto next = read("/api/v1/retained?limit=1&cursor=" + std::string(page.at("next").as_string()));
  ASSERT_EQ(next.status, 200u) << next.body.substr(0, 200);
  const auto id = std::string(next.object().at("items").as_array().at(0).as_object().at("id").as_string());
  EXPECT_EQ(read("/api/v1/retained/" + id).status, 200u);
  EXPECT_EQ(ask("GET", "/admin/retained/" + id).body, "the page");
}

// Anyone may ask whether the node is ready; only a reader is told why not.
TEST_F(EdgeAdmin, AReasonIsForAReaderOnly) {
  start();
  EXPECT_EQ(ask("GET", "/health").status, 200u);
  EXPECT_EQ(ask("GET", "/ready").status, 200u);
  auto& readiness = cluster.nodes.node(0).context().readiness();
  readiness.set("lir.test", dannan::status::Health::degraded, "the path /secret");
  EXPECT_EQ(ask("GET", "/ready").status, 200u);
  readiness.set("lir.test", dannan::status::Health::not_ready, "the path /secret");
  const auto open = ask("GET", "/ready");
  EXPECT_EQ(open.status, 503u);
  EXPECT_EQ(open.body.find("/secret"), std::string::npos) << open.body;
  const auto node = read("/api/v1/node");
  EXPECT_NE(node.body.find("the path /secret"), std::string::npos) << node.body;
}

// The page's own paths are the page, one connection's screen among them; its
// files are themselves; and what is missing under /api/ is the kit's to say.
TEST_F(EdgeAdmin, ThePageIsServedBesideTheApi) {
  with_page();
  start();
  const auto screen = "/admin/clients/" + cluster.id(0) + "_0123456789abcdef";
  for (const auto& path : {std::string("/admin/"), std::string("/admin/retained"), screen}) {
    const auto page = ask("GET", path);
    EXPECT_EQ(page.status, 200u) << path;
    EXPECT_EQ(page.body, "the page") << path;
  }
  const auto script = ask("GET", "/admin/assets/index-1a.js");
  EXPECT_EQ(script.body, "its script");
  EXPECT_NE(script.field("Cache-Control").find("immutable"), std::string::npos);
  const auto missing = ask("GET", "/api/v1/missing");
  EXPECT_EQ(missing.status, 404u);
  EXPECT_EQ(missing.code(), "not_found");
}

// The router's own root path is /admin, with no last slash.
TEST_F(EdgeAdmin, TheRootLeadsToThePage) {
  with_page();
  start();
  for (const auto* path : {"/", "/admin"}) {
    const auto answer = ask("GET", path);
    EXPECT_EQ(answer.status, 302u) << path;
    EXPECT_EQ(answer.field("Location"), "/admin/") << path;
  }
}

// The console is on another origin: it reads the manifest, then the module the
// manifest names.
TEST_F(EdgeAdmin, TheConsoleFindsTheModule) {
  with_page();
  start();
  const std::map<std::string, std::string> console{{"Origin", "https://console.example"}};
  const auto manifest = ask("GET", "/.well-known/tir-admin.json", console);
  ASSERT_EQ(manifest.status, 200u);
  EXPECT_EQ(manifest.field("Access-Control-Allow-Origin"), "https://console.example");
  const auto module = ask("GET", std::string(manifest.object().at("entry").as_string()), console);
  EXPECT_EQ(module.body, "the module");
  EXPECT_EQ(module.field("Access-Control-Allow-Origin"), "https://console.example");
  EXPECT_EQ(ask("GET", "/admin/plugin-2b.js", {{"Origin", "https://other.example"}}).field("Access-Control-Allow-Origin"), "");
}

TEST_F(EdgeAdmin, WithoutAPageTheApiIsServedAlone) {
  start();
  EXPECT_EQ(read("/api/v1/nodes").status, 200u);
  const auto manifest = ask("GET", "/.well-known/tir-admin.json").object();
  EXPECT_EQ(manifest, (dannan::json::object{{"contract", 1}, {"version", "1.2.3"}}));
  for (const auto* path : {"/", "/admin", "/admin/"}) EXPECT_EQ(ask("GET", path).status, 404u) << path;
}

// The page asks for a password only where the manifest says one is taken.
TEST_F(EdgeAdmin, TheManifestSaysWhereToSignOn) {
  with_page();
  with_password();
  start();
  const auto manifest = ask("GET", "/.well-known/tir-admin.json").object();
  ASSERT_TRUE(manifest.contains("password"));
  EXPECT_EQ(manifest.at("password").as_string(), "/session");
  EXPECT_EQ(manifest.at("entry").as_string(), "/admin/plugin-2b.js");
}

// A password gives a token that is taken as any other is, until it is given up;
// a configured token still serves beside it.
TEST_F(EdgeAdmin, APasswordGivesATokenUntilItIsGivenUp) {
  with_password();
  start();
  const auto signed_on = sign("ada", "right");
  ASSERT_EQ(signed_on.status, 200u) << signed_on.body;
  const std::map<std::string, std::string> bearer{{"Authorization", "Bearer " + std::string(signed_on.object().at("token").as_string())}};
  const auto who = ask("GET", "/api/v1/whoami", bearer);
  ASSERT_EQ(who.status, 200u) << who.body;
  EXPECT_EQ(who.object().at("subject").as_string(), "person-1");
  EXPECT_EQ(ask("GET", "/api/v1/nodes", bearer).status, 200u);
  EXPECT_EQ(read("/api/v1/nodes").status, 200u);
  EXPECT_EQ(ask("DELETE", "/session", bearer).status, 204u);
  EXPECT_EQ(ask("GET", "/api/v1/nodes", bearer).status, 401u);
}

// Which of the two was wrong is not said.
TEST_F(EdgeAdmin, AWrongPasswordAndAnUnknownUserAreAnsweredAlike) {
  with_password();
  start();
  const auto wrong = sign("ada", "wrong");
  const auto unknown = sign("eve", "right");
  EXPECT_EQ(wrong.status, 401u);
  EXPECT_EQ(unknown.status, 401u);
  EXPECT_EQ(wrong.body, unknown.body);
  EXPECT_EQ(sign_on->session_count(), 0u);
}

TEST_F(EdgeAdmin, WithNobodyToSignOnThereIsNoSignOn) {
  start();
  EXPECT_EQ(sign("ada", "right").status, 404u);
}

#ifdef LIR_WITH_LUGH
// A person signed on at Lugh, beside a configured token, as the root wires
// them: the names Lugh gives the scopes are the ones Lir's routes ask for.
struct EdgeAdminLugh : EdgeAdmin {
  static constexpr const char* issuer = "https://lugh.example";

  EdgeAdminLugh() { either = std::make_unique<dannan::admin::FirstOf>(std::vector<dannan::admin::FirstOf::Entry>{{verifier, {}}, {people, {}}}); }
  std::string token(const std::string& audience, const std::string& scope) const {
    return lugh::client::testing::sign_access_token(key, "k1",
                                                    {{"iss", issuer},
                                                     {"sub", "person-7"},
                                                     {"aud", audience},
                                                     {"client_id", "console"},
                                                     {"exp", wall.unix_ms() / 1000 + 300},
                                                     {"jti", "j1"},
                                                     {"scope", scope}});
  }
  test::HttpAnswer with(const std::string& token, const std::string& target) { return ask("GET", target, {{"Authorization", "Bearer " + token}}); }

  const dannan::identity::SigningKey key = dannan::identity::SigningKey::generate(dannan::identity::SigningAlgorithm::es256);
  lugh::client::Verifier issued{{issuer}, wall};
  lugh::client::AdminVerifier people{issued, "lir"};
};

TEST_F(EdgeAdminLugh, APersonSignedOnAtLughIsHeldToTheirScopes) {
  issued.set_keys(issuer, lugh::client::testing::jwks(key, "k1"));
  start();
  const auto who = with(token("lir", "openid lir:read"), "/api/v1/whoami");
  ASSERT_EQ(who.status, 200u) << who.body;
  EXPECT_EQ(who.object().at("subject").as_string(), "person-7");
  EXPECT_EQ(with(token("lir", "lir:read"), "/api/v1/nodes").status, 200u);
  EXPECT_EQ(with(token("lir", "lir:admin"), "/api/v1/retained").status, 200u);
  // Lugh knows the person, and has granted them nothing here.
  EXPECT_EQ(with(token("lir", "openid"), "/api/v1/nodes").status, 403u);
  EXPECT_EQ(with(token("hearth", "lir:read"), "/api/v1/nodes").status, 401u);
  EXPECT_EQ(read("/api/v1/nodes").status, 200u);
}

// A console that is told 401 sends everyone to sign on again, for nothing.
TEST_F(EdgeAdminLugh, BeforeTheIssuersKeysComeOnlyItsTokensWait) {
  start();
  EXPECT_EQ(with(token("lir", "lir:read"), "/api/v1/nodes").status, 503u);
  EXPECT_EQ(read("/api/v1/nodes").status, 200u);
}
#endif

// A page installed in part is found at the start, not by whoever opens it.
TEST_F(EdgeAdmin, AManifestThatCannotBeReadStopsTheStart) {
  with_page();
  write(".well-known/tir-admin.json", "{");
  EXPECT_THROW(start(), std::runtime_error);
  std::filesystem::remove(dir.path() / ".well-known/tir-admin.json");
  EXPECT_THROW(start(), std::runtime_error);
}

// What answers a request may still use what whoever stopped this destroys
// next, so the stop is not done before it.
TEST_F(EdgeAdmin, AStopWaitsForARequestStillHeld) {
  start();
  hold = true;
  auto socket = test::http_send(cluster.world.io, admin->port(), "GET", "/api/v1/nodes", {{"Authorization", "Bearer reader"}});
  ASSERT_TRUE(test::run_in_real_time(cluster.world, [&] { return !held.empty(); }, 10s));
  size_t stopped = 0;
  begin_stop([&] { ++stopped; });
  begin_stop([&] { ++stopped; });
  const auto from = cluster.world.now_ms();
  cluster.world.run_until([&] { return cluster.world.now_ms() - from > 10000; }, test::max_steps);
  EXPECT_EQ(stopped, 0u);
  held.front()({});
  held.clear();
  EXPECT_TRUE(cluster.world.run_until([&] { return stopped == 2; }, test::max_steps));
}

// One who takes none of a long answer is cut, well within the route's own
// bound, and does not hold the node's stop.
TEST_F(EdgeAdmin, AStopCutsAClientThatTakesNothing) {
  with_page();
  write("large.bin", std::string(size_t{48} << 20, 'x'));
  start();
  auto socket = test::http_send(cluster.world.io, admin->port(), "GET", "/admin/large.bin");
  ASSERT_TRUE(test::run_in_real_time(cluster.world, [&] { return socket.available() > 0; }, 10s));
  bool stopped = false;
  const auto from = cluster.world.now_ms();
  begin_stop([&] { stopped = true; });
  EXPECT_TRUE(cluster.world.run_until([&] { return stopped; }, test::max_steps));
  EXPECT_LT(cluster.world.now_ms() - from, 15000u);
}

}  // namespace
}  // namespace lir::edge
