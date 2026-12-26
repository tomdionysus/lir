//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "dagda/node.h"
#include "dannan/admin/api.h"
#include "dannan/admin/sign_on.h"
#include "dannan/admin/tokens.h"
#include "dannan/config/config.h"
#include "dannan/crypto/suite.h"
#include "dannan/listen/certificates.h"
#include "dannan/node.h"
#include "dannan/status/log.h"
#include "lir/auth/anonymous.h"
#include "lir/broker/client_ids.h"
#include "lir/edge/server.h"

// lir-node's own settings. Its main is Dannan's node-program helper, which
// reads cluster.*, log.* and node.* for every node program of the stack, in
// the stack's pattern (Dannan's docs/config.md): defaults, the YAML file
// (--config, $LIR_CONFIG, else /etc/lir/config.yaml if it exists),
// secrets.yaml beside it, LIR_* variables, then flags. Lir adds:
//
//   mqtt, mqtts, ws, wss: each listener named as every program names its
//     own (Dannan's add_listener_settings): <name>.listen.address,
//     <name>.listen.port, <name>.tls.certificate, <name>.tls.key,
//     <name>.tls.ca. mqtt is always served (1883); mqtts (8883) and wss
//     (8443) when given their pair; ws (8080) when given a port.
//   mqtt.advertise, mqtt.client_certificates (never, optional, required),
//     mqtt.maximum_packet_size, mqtt.topic_alias_maximum
//   tls.relaxations.<name>.refuse, for mqtt.certificate, mqtt.groups and
//     mqtt.client_certificate: refuses classical TLS on mqtts and wss, in the
//     server's certificate, the key exchange and a client's certificate. Each
//     is allowed by default, with a warning logged at each use.
//   anonymous.allow, anonymous.publish, anonymous.retain, anonymous.subscribe
//   lugh.issuers, lugh.audience, lugh.ca (with the Lugh plugin). The issuers'
//     tokens sign MQTT clients in, by lugh.audience, and people on to the admin
//     API, by its own name there, "lir".
//   tls.relaxations.<name>.refuse, for lugh.certificate and lugh.groups:
//     refuses classical TLS on the calls to an issuer, likewise.
//   storage.data.path, storage.data.limit, storage.data.reserve_free: the
//     node's Dagda store's one DATA backend, where a retained payload too
//     large for a register is kept; without a path the store keeps heads
//     and registers only.
//   client_ids.refresh, client_ids.expiry: seconds; how often a node puts
//     its live connections' client ids again (3600) and how long one lasts
//     past its last put (10800), the expiry longer than the refresh.
//   client_ids.claims_per_commit (1000), client_ids.bytes_per_commit
//     (1048576): the most client ids one commit claims or refreshes, and the
//     most bytes of them, a client id's counted with the 32 of its owner.
//   client_ids.claims_waiting (3000), client_ids.bytes_waiting (2097152): the
//     same of the claims waiting for a commit, past which a CONNECT is told
//     the server is busy; neither less than its commit's.
//   admin: the admin API's listener, named as the others are and served when
//     given a port, an address or a pair (9443). Without a pair it is heard on
//     a loopback address only (127.0.0.1): its credential is a bearer token.
//   tls.relaxations.admin.certificate.refuse: refuses a classical certificate
//     on it, which browsers still need.
//   admin.tokens: [{subject, name, sha3_256, scopes}], from the file and
//     secrets.yaml only; read again on a reload.
//   admin.users: [{username, argon2id, scopes, subject, name}], who may sign
//     on with a password, from the same two and read again likewise. An entry
//     is made by `dannan-admin user`, and is a secret.
//   admin.cors.origins: the other origins whose pages may call it (none).
//   admin.ui: the directory of the page and the console's module; none: the
//     API alone.
//   admin.deadline_ms, admin.transfer_ms, admin.stream_idle_ms,
//     admin.stream_total_ms (0: none), admin.body_bytes, admin.page_ceiling,
//     admin.page_default: the kit's bounds, at the kit's defaults
//     (dannan::admin::ApiOptions).
namespace lir::edge {

inline constexpr std::string_view settings_prefix = "LIR";

struct AdminSettings {
  Endpoint listener;
  // `version` is the root's to set.
  dannan::admin::ApiOptions api;
  // Empty: no page and no module are served.
  std::filesystem::path ui;
};

struct LirSettings {
  ServerConfig server;
  // Nothing: anonymous clients are refused (the design's section 1).
  std::optional<auth::Filters> anonymous;
  // The Lugh plugin's trusted issuers; none: no tokens are taken.
  std::vector<std::string> lugh_issuers;
  std::string lugh_audience;
  std::string lugh_ca;
  broker::ClientIdSpace::Limits client_ids;
  // Nothing: no admin listener is served.
  std::optional<AdminSettings> admin;
};

// Adds Lir's own settings to the helper's reader.
void add_settings(dannan::config::Reader& reader);

// Lir's rule for a node, after Dannan's: a place to keep its identity, and
// a way to prove it to the cluster. Throws dannan::config::ConfigError.
void require_node(const dannan::config::Settings& settings, const dannan::NodeConfig& node);

// Lir's settings, checked. Throws dannan::config::ConfigError naming the
// key and the layer that gave it: a value that cannot be used, TLS on a
// plaintext listener, anonymous filters given while anonymous clients are
// not allowed, Lugh settings without the plugin or without an audience, or
// a plaintext admin listener off the loopback.
LirSettings lir_settings(const dannan::config::Settings& settings);

// The TLS of mqtts and wss: the Suite's algorithms, then the classical ones
// that no relaxation refuses, each use of those logged through `logger`.
// `server.tls` is the root's to set from it.
dannan::listen::TlsTuning tls_tuning(const dannan::config::Settings& settings, const dannan::crypto::TlsAlgorithms& suite, dannan::status::ScopedLogger logger);

// The admin listener's, by the admin contract: the Suite's key exchange alone,
// and a classical certificate unless its relaxation refuses it.
dannan::listen::TlsTuning admin_tls_tuning(const dannan::config::Settings& settings, const dannan::crypto::TlsAlgorithms& suite,
                                           dannan::status::ScopedLogger logger);

// The calls to Lugh's issuers: the Suite's algorithms, then the classical ones
// that no relaxation refuses. They present no certificate.
dannan::listen::TlsTuning lugh_tls_tuning(const dannan::config::Settings& settings, const dannan::crypto::TlsAlgorithms& suite,
                                          dannan::status::ScopedLogger logger);

// admin.tokens, none when not given. Throws dannan::config::ConfigError naming
// the entry that cannot be used.
std::vector<dannan::admin::Token> admin_tokens(const dannan::config::Settings& settings);

// admin.users, likewise.
std::vector<dannan::admin::User> admin_users(const dannan::config::Settings& settings);

// The node's Dagda store (TODO/2026-11-23-retained.md, "Settled since"): its
// state in "dagda" under the node's state directory, heads on, and
// the DATA backend storage.data.* names; everything else Dagda's defaults.
// The clock, the files and the storage key are the root's to give. Throws
// dannan::config::ConfigError without a cluster key, which the storage key is
// derived from, for a DATA path without its limit, or a limit or reserve
// without a path.
dagda::NodeOptions store_options(const dannan::config::Settings& settings, const dannan::NodeConfig& node);

}  // namespace lir::edge
