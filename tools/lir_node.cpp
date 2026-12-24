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
// clients use is destroyed.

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

#include "dagda/context.h"
#include "dagda/domain/storage_key.h"
#include "dagda/node.h"
#include "dagda/store/local_store_files.h"
#include "dannan/contract/time_source.h"
#include "dannan/crypto/algorithm.h"
#include "dannan/crypto/openssl/adapters.h"
#include "dannan/crypto/openssl/standard.h"
#include "dannan/identity/cluster_key.h"
#include "dannan/storage/file_system.h"
#include "dannan/supervise/node_program.h"
#include "lir/auth/anonymous.h"
#include "lir/broker/client_ids.h"
#include "lir/broker/retained.h"
#include "lir/edge/server.h"
#include "lir/edge/settings.h"
#include "lir/version.h"

#ifdef LIR_WITH_LUGH
#include "lir/auth/lugh.h"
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

// How long after the drain the last client may take to go. The drain's own
// 30 s and this end within systemd's 90 s.
constexpr std::chrono::seconds stop_bound{30};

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
  spec.configure = [&](const dannan::config::Settings& read, dannan::NodeConfig& node) {
    lir::edge::require_node(read, node);
    settings = lir::edge::lir_settings(read);
    store_options = lir::edge::store_options(read, node);
    store_path = store_options.state;
    store_options.wall = &wall;
    store_options.files = &files;
    store_options.store_files = &store_files;
    storage_key = load_storage_key(files, *read.path_of("cluster.key"));
  };
  // The store is opened on the Dannan node before it starts, registering
  // Dagda's message types before the routes freeze.
  std::unique_ptr<dagda::Node> store;
  spec.prepare = [&](dannan::Node& node) { store = std::make_unique<dagda::Node>(node.context(), wrap, storage_key, std::move(store_options)); };

  std::unique_ptr<lir::contract::Authenticator> authenticator;
#ifdef LIR_WITH_LUGH
  std::unique_ptr<lugh::client::RelyingParty> relying_party;
#endif
  std::unique_ptr<lir::broker::RetainedSpace> retained;
  std::unique_ptr<lir::broker::ClientIdSpace> client_ids;
  // Guarded by `serving`: a drain step still queued when the program stops finds
  // the server gone.
  std::mutex serving;
  std::unique_ptr<lir::edge::Server> server;

  return dannan::supervise::run_node_program(argc, argv, crypto.suite(), spec, [&](dannan::supervise::Program& program) {
    auto& context = program.context();
    auto log = program.logger("lir.node");
    // In this order before the node stops: the server, whose links hold the
    // retained messages and the client ids and whose views unwatch the
    // node's roster, then those two, then the store under them. Each client's
    // link refers to the server, so it is destroyed only after them.
    program.on_stop([&, log] {
      if (server) {
        auto gone = std::make_shared<std::promise<void>>();
        {
          std::lock_guard lock(serving);
          server->stop(program.io().get_executor(), [gone] { gone->set_value(); });
        }
        if (gone->get_future().wait_for(stop_bound) != std::future_status::ready) {
          // Destroying it now would crash in one of them.
          log.error("clients are still closing after " + std::to_string(stop_bound.count()) + " s: ending without them");
          std::fflush(nullptr);
          std::_Exit(1);
        }
        std::lock_guard lock(serving);
        server.reset();
      }
      client_ids.reset();
      retained.reset();
      if (store) store->stop();
      store.reset();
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
      relying_party = std::make_unique<lugh::client::RelyingParty>(program.io(), std::move(lugh), context.time().source(), wall);
      relying_party->start();
      authenticator = std::make_unique<lir::auth::Lugh>([&party = *relying_party](std::string_view token) { return party.verify(token); }, settings.anonymous,
                                                        context.time().source(), wall);
      program.on_stop([&] { relying_party->stop(); });
    }
#endif
    if (!authenticator) authenticator = std::make_unique<lir::auth::Anonymous>(settings.anonymous);
    if (!settings.anonymous) log.info("anonymous clients are refused");

    settings.server.tls = lir::edge::tls_tuning(program.settings(), suite.tls, program.logger("lir.tls"));
    server = std::make_unique<lir::edge::Server>(program.io(), context, *retained, *client_ids, *authenticator, settings.server, context.time().source());
    server->start();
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
