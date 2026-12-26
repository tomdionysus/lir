//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// lir-node: one node of Lir, a Dannan node serving MQTT, with its Dagda
// store. Every node is the same; there is no node of any other kind. Its main
// is Dannan's node-program helper: the settings (cluster.*, log.*, node.* and
// Lir's own, lir/edge/settings.h; `lir-node --help` lists them), the node,
// signals and the drain. On SIGTERM or SIGINT it drains: it withdraws its
// adverts and closes its clients within the close bound, then closes its
// store and leaves the cluster. A drain that runs out of time, or is cut short
// by a second signal, is still waited for, up to stop_bound, before what the
// clients use is destroyed. With an admin listener configured it serves the
// admin API too, stopped before the rest; SIGHUP reads its
// tokens, and the people who may sign on to it, again.

#include <algorithm>
#include <boost/asio/thread_pool.hpp>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "dagda/context.h"
#include "dagda/domain/storage_key.h"
#include "dagda/node.h"
#include "dagda/store/local_store_files.h"
#include "dannan/admin/sign_on.h"
#include "dannan/admin/tokens.h"
#include "dannan/config/config.h"
#include "dannan/contract/time_source.h"
#include "dannan/crypto/algorithm.h"
#include "dannan/crypto/openssl/adapters.h"
#include "dannan/crypto/openssl/standard.h"
#include "dannan/identity/cluster_key.h"
#include "dannan/storage/file_system.h"
#include "dannan/supervise/node_program.h"
#include "lir/admin/node_client_calls.h"
#include "lir/auth/anonymous.h"
#include "lir/broker/client_ids.h"
#include "lir/broker/retained.h"
#include "lir/broker/retained_admin.h"
#include "lir/edge/admin.h"
#include "lir/edge/server.h"
#include "lir/edge/settings.h"
#include "lir/version.h"

#ifdef LIR_WITH_LUGH
#include "lir/auth/lugh.h"
#include "lugh/client/admin_verifier.h"
#include "lugh/client/relying_party.h"
#endif

namespace {

// A space opened before the node serves. The store answers within the
// deadline each space passes it (ten seconds); a wait past `bound` is a
// fault, and the start stops naming it. The promise is shared, so an answer
// that comes after the bound finds it alive.
void open_within(const std::string& what, const std::function<void(std::function<void(dagda::SpaceOpened)>)>& open, std::chrono::milliseconds bound) {
  auto answer = std::make_shared<std::promise<dagda::SpaceOpened>>();
  open([answer](dagda::SpaceOpened opened) { answer->set_value(std::move(opened)); });
  auto future = answer->get_future();
  if (future.wait_for(bound) != std::future_status::ready) throw std::runtime_error(what + " did not answer within its bound");
  if (const auto opened = future.get(); !opened.opened) throw std::runtime_error(what + " did not open: " + opened.why);
}

constexpr std::chrono::milliseconds open_bound{30000};

// How long after the drain the last client and admin request may take to go,
// both together. The drain's own 30 s and this end within systemd's 90 s.
constexpr std::chrono::seconds stop_bound{30};

// How long another node may take to answer for its clients: never more than
// half of an admin call's own deadline, so one that says nothing is named as
// unanswered before the whole answer is late.
std::chrono::milliseconds client_call_deadline(const lir::edge::LirSettings& settings) {
  constexpr std::chrono::milliseconds most{5000};
  if (!settings.admin) return most;
  return std::clamp<std::chrono::milliseconds>(settings.admin->api.deadline / 2, std::chrono::milliseconds{1}, most);
}

// The configuration as it now is, read as the program reads it at the start.
class Configuration final {
 public:
  // `environment` outlives it.
  Configuration(const dannan::config::Environment& environment, std::vector<std::string> arguments, const std::string& default_config)
      : _arguments(std::move(arguments)) {
    const std::string prefix(lir::edge::settings_prefix);
    _reader.environment = &environment;
    dannan::supervise::add_program_settings(_reader, prefix);
    lir::edge::add_settings(_reader);
    _reader.config_variable = prefix + "_CONFIG";
    _reader.default_path = default_config;
  }
  dannan::config::Settings read() { return _reader.read(_arguments); }

 private:
  dannan::config::Reader _reader;
  const std::vector<std::string> _arguments;
};

class ConfiguredTokens final : public dannan::admin::TokenStore {
 public:
  explicit ConfiguredTokens(Configuration& configuration) : _configuration(configuration) {}
  std::vector<dannan::admin::Token> tokens() override { return lir::edge::admin_tokens(_configuration.read()); }

 private:
  Configuration& _configuration;
};

class ConfiguredUsers final : public dannan::admin::UserStore {
 public:
  explicit ConfiguredUsers(Configuration& configuration) : _configuration(configuration) {}
  std::vector<dannan::admin::User> users() override { return lir::edge::admin_users(_configuration.read()); }

 private:
  Configuration& _configuration;
};

// The store's key as every Lir store has been sealed under it: from the
// cluster key's first version, whatever version the cluster itself runs on.
std::shared_ptr<const dagda::domain::StorageKey> load_storage_key(dannan::storage::FileSystem& files, const std::filesystem::path& path) {
  namespace crypto = dannan::crypto;
  const crypto::openssl::EvpHash sha256(crypto::algorithm::sha256);
  const auto key = dannan::identity::load_cluster_key(files, path, sha256, std::make_shared<const crypto::openssl::EvpHkdf>(crypto::algorithm::sha256),
                                                      dannan::identity::cluster_key_v1);
  return std::make_shared<const dagda::domain::StorageKey>(key.derive(dagda::domain::storage_key_label_v1, 32));
}

}  // namespace

int main(int argc, char** argv) {
  // The real adapters, made before everything they are lent to.
  const dannan::crypto::openssl::StandardSuite crypto;
  const auto& suite = crypto.suite();
  const dannan::contract::SystemWallClock wall;
  dannan::storage::PosixFileSystem files;
  dagda::store::PosixLocalStoreFiles store_files;
  const dannan::crypto::openssl::EvpHash sha3_256(dannan::crypto::algorithm::sha3_256);
  const dannan::crypto::openssl::Argon2id argon2id(suite.entropy);
  const dannan::config::ProcessEnvironment environment;
  const dagda::domain::WrapSuite wrap{suite.exchange, suite.kdf, suite.frames, suite.entropy, suite.verifier, suite.hash};

  dannan::supervise::ProgramSpec spec;
  spec.name = "lir-node";
  spec.prefix = std::string(lir::edge::settings_prefix);
  spec.version = lir::kVersion;
  spec.default_config = "/etc/lir/config.yaml";
  spec.settings = [](dannan::config::Reader& reader) { lir::edge::add_settings(reader); };

  // Read and checked before any node is built, so a setting that cannot be
  // used stops the start (exit 2), naming it.
  lir::edge::LirSettings settings;
  dagda::NodeOptions store_options;
  std::filesystem::path store_path;
  std::shared_ptr<const dagda::domain::StorageKey> storage_key;
  std::chrono::milliseconds clock_offset_bound{};
  spec.configure = [&](const dannan::config::Settings& read, dannan::NodeConfig& node) {
    lir::edge::require_node(read, node);
    settings = lir::edge::lir_settings(read);
    if (settings.admin) settings.admin->api.version = lir::kVersion;
    clock_offset_bound = node.clock_offset_bound;
    store_options = lir::edge::store_options(read, node);
    store_path = store_options.state;
    store_options.wall = &wall;
    store_options.files = &files;
    store_options.store_files = &store_files;
    storage_key = load_storage_key(files, *read.path_of("cluster.key"));
  };
  // Before the node starts, as its routes freeze then: the store, which
  // registers Dagda's message types, and Lir's own.
  std::unique_ptr<dagda::Node> store;
  std::optional<lir::admin::ClientCallTypes> client_call_types;
  spec.prepare = [&](dannan::Node& node) {
    store = std::make_unique<dagda::Node>(node.context(), wrap, storage_key, std::move(store_options));
    client_call_types = lir::admin::register_client_calls(node.context().routes());
  };
  // Nothing built on the node's context outlives it.
  const auto close_store = [&] {
    if (store) store->stop();
    store.reset();
  };
  spec.unprepare = close_store;

  std::unique_ptr<lir::contract::Authenticator> authenticator;
#ifdef LIR_WITH_LUGH
  std::unique_ptr<lugh::client::RelyingParty> relying_party;
  std::unique_ptr<lugh::client::AdminVerifier> lugh_people;
#endif
  std::unique_ptr<lir::broker::RetainedSpace> retained;
  std::unique_ptr<lir::broker::ClientIdSpace> client_ids;
  // Guarded by `serving`: a drain step still queued when the program stops finds
  // the server gone.
  std::mutex serving;
  std::unique_ptr<lir::edge::Server> server;
  // What the admin listener reads and acts through. The tokens and
  // the users are read again on a reload, which may come as the program stops,
  // so these last as long as this.
  Configuration configuration(environment, {argv + 1, argv + argc}, spec.default_config);
  ConfiguredTokens tokens(configuration);
  ConfiguredUsers users(configuration);
  std::unique_ptr<dannan::admin::TokenVerifier> verifier;
  // Both none where nobody is configured to sign on with a password. A hash
  // refers to the sign-on, so its thread goes first.
  std::unique_ptr<dannan::admin::PasswordSignOn> sign_on;
  std::unique_ptr<boost::asio::thread_pool> hashing;
  std::unique_ptr<dannan::admin::FirstOf> credentials;
  std::unique_ptr<lir::admin::NodeClientCalls> client_calls;
  std::unique_ptr<lir::broker::RetainedAdministration> retained_admin;
  std::unique_ptr<lir::edge::Admin> admin;

  return dannan::supervise::run_node_program(argc, argv, crypto.suite(), spec, [&](dannan::supervise::Program& program) {
    auto& context = program.context();
    auto log = program.logger("lir.node");
    // In this order before the node stops: the admin listener, whose requests
    // use all the rest; the thread that hashes passwords, whose last hash still
    // reads the node's clock; the retained messages' side, after which a removal
    // still under way tells no subscriber; the calls that answer other nodes for the server's
    // clients; the server, whose links hold the retained messages and the
    // client ids and whose views unwatch the node's roster; then those two,
    // then the store under them. Requests and links refer to what serves them,
    // so each is destroyed only after them.
    program.on_stop([&, log] {
      const auto until = std::chrono::steady_clock::now() + stop_bound;
      const auto stopped = [&](const char* what, const std::function<void(std::function<void()>)>& stop) {
        auto gone = std::make_shared<std::promise<void>>();
        stop([gone] { gone->set_value(); });
        if (gone->get_future().wait_until(until) == std::future_status::ready) return;
        // Destroying what they use now would crash in one of them.
        log.error(std::string(what) + " are still closing after " + std::to_string(stop_bound.count()) + " s: ending without them");
        std::fflush(nullptr);
        std::_Exit(1);
      };
      if (admin) stopped("admin requests", [&](auto done) { admin->stop(program.io().get_executor(), std::move(done)); });
      admin.reset();
      if (hashing) hashing->join();
      retained_admin.reset();
      client_calls.reset();
      if (server) {
        stopped("clients", [&](auto done) {
          std::lock_guard lock(serving);
          server->stop(program.io().get_executor(), std::move(done));
        });
        std::lock_guard lock(serving);
        server.reset();
      }
      client_ids.reset();
      retained.reset();
      close_store();
    });
    log.warn("the store " + store_path.string() + " is sealed under a key derived from version 1 of the cluster key");
    store->context().require_version(dagda::context_version);
    // Every node opens the one space before it serves, so a retained publish
    // it takes is always kept.
    retained = std::make_unique<lir::broker::RetainedSpace>(store->context(), context.time(), program.io().get_executor(), program.logger("lir.retained"));
    open_within("the retained messages' space", [&](auto done) { retained->open(std::move(done)); }, open_bound);
    // And the client ids' space, so every CONNECT it takes can be claimed.
    client_ids = std::make_unique<lir::broker::ClientIdSpace>(store->context(), lir::broker::ClientIdSpace::commits_of(store->context()), context.time(),
                                                              program.io().get_executor(), program.logger("lir.clients"), settings.client_ids);
    open_within("the client ids' space", [&](auto done) { client_ids->open(std::move(done)); }, open_bound);
#ifdef LIR_WITH_LUGH
    if (!settings.lugh_issuers.empty()) {
      lugh::client::RelyingParty::Settings lugh;
      lugh.issuers = settings.lugh_issuers;
      lugh.audience = settings.lugh_audience;
      lugh.ca_path = settings.lugh_ca;
      lugh.tls = lir::edge::lugh_tls_tuning(program.settings(), suite.tls, program.logger("lir.lugh.tls"));
      lugh.keys.logger.emplace(program.logger("lir.lugh"));
      relying_party = std::make_unique<lugh::client::RelyingParty>(program.io(), std::move(lugh), context.time().source(), wall, environment);
      relying_party->start();
      authenticator = std::make_unique<lir::auth::Lugh>([&party = *relying_party](std::string_view token) { return party.verify(token); }, settings.anonymous,
                                                        context.time().source(), wall);
      // After the listeners above, and while the io context and the node's clock
      // it holds are still there: they end with run_node_program.
      program.on_stop([&] {
        relying_party->stop();
        credentials.reset();
        lugh_people.reset();
        authenticator.reset();
        relying_party.reset();
      });
    }
#endif
    if (!authenticator) authenticator = std::make_unique<lir::auth::Anonymous>(settings.anonymous);
    if (!settings.anonymous) log.info("anonymous clients are refused");

    settings.server.tls = lir::edge::tls_tuning(program.settings(), suite.tls, program.logger("lir.tls"));
    server = std::make_unique<lir::edge::Server>(program.io(), context, *retained, *client_ids, *authenticator, settings.server, context.time().source());
    // Every node answers for its own clients, whether or not it serves
    // administrators itself.
    client_calls = std::make_unique<lir::admin::NodeClientCalls>(context, *client_call_types, server->clients(), client_call_deadline(settings));
    if (settings.admin) {
      verifier = std::make_unique<dannan::admin::TokenVerifier>(tokens, sha3_256);
      std::vector<dannan::admin::FirstOf::Entry> kinds;
      if (!users.users().empty()) {
        // One thread, as the sign-on hashes one password at a time.
        hashing = std::make_unique<boost::asio::thread_pool>(1);
        sign_on = std::make_unique<dannan::admin::PasswordSignOn>(dannan::admin::SignOnOptions{}, users, argon2id, sha3_256, suite.entropy,
                                                                  context.time().source(), wall, hashing->get_executor(), program.logger("lir.admin.sign-on"));
        kinds.push_back({*sign_on, std::string(dannan::admin::session_prefix)});
      }
      kinds.push_back({*verifier, {}});
#ifdef LIR_WITH_LUGH
      // After the configured tokens, so those are taken while no issuer answers.
      if (relying_party) {
        lugh_people = std::make_unique<lugh::client::AdminVerifier>(relying_party->verifier(), settings.admin->api.service);
        kinds.push_back({*lugh_people, {}});
      }
#endif
      credentials = std::make_unique<dannan::admin::FirstOf>(std::move(kinds));
      // Each by itself: one that cannot be read does not hold back the other.
      program.on_reload([&, log] {
        try {
          verifier->reload();
          log.info("the admin tokens were read again: " + std::to_string(verifier->size()) + " in force");
        } catch (const std::exception& error) {
          log.error(std::string("the admin tokens in force are kept: ") + error.what());
        }
        try {
          if (sign_on) {
            sign_on->reload();
            log.info("the admin users were read again");
          } else if (!users.users().empty()) {
            log.warn("admin.users had nobody when this node started: a restart is needed before anyone can sign on with a password");
          }
        } catch (const std::exception& error) {
          log.error(std::string("the admin users in force are kept: ") + error.what());
        }
      });
      retained_admin = std::make_unique<lir::broker::RetainedAdministration>(*retained, server->delivery());
      // Made before any client is served, so a page that cannot be read stops
      // the start.
      admin = std::make_unique<lir::edge::Admin>(
          program.io(), context, *settings.admin, lir::edge::admin_tls_tuning(program.settings(), suite.tls, program.logger("lir.admin.tls")),
          lir::edge::AdminPorts{
              .verifier = *credentials,
              .sign_on = sign_on.get(),
              .votes = [&node = program.node()] { return node.votes(); },
              .clock_offset_bound = clock_offset_bound,
              .retained = *retained_admin,
              .clients = *client_calls,
              .figures = [&](boost::asio::any_io_executor executor, auto done) { server->views().figures(std::move(executor), std::move(done)); },
              .wall = wall,
              .files = files});
      if (verifier->size() == 0 && !sign_on && settings.lugh_issuers.empty())
        log.warn("the admin API has no token, user or Lugh issuer configured, so every call to it is refused");
    }
    server->start();
    if (admin) {
      admin->start();
      log.info("serving the admin API on " + settings.admin->listener.address + " port " + std::to_string(admin->port()));
    }
    context.readiness().set("lir.serving", dannan::status::Health::ready);
    log.info("serving MQTT on port " + std::to_string(server->port()) +
             (server->tls_port() ? ", TLS on " + std::to_string(server->tls_port()) : std::string()));

    // The drain: the adverts withdrawn first, then every client closed within
    // the close bound.
    program.on_drain([&](dannan::contract::Deadline, std::function<void()> done) {
      std::lock_guard lock(serving);
      if (!server) return;
      context.readiness().set("lir.serving", dannan::status::Health::draining, "stopping");
      server->stop(program.io().get_executor(), std::move(done));
    });
  });
}
