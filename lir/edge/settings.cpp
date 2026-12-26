//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "lir/edge/settings.h"

#include <algorithm>
#include <boost/asio/ip/address.hpp>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>

#include "dannan/supervise/node_program.h"

namespace lir::edge {

namespace config = dannan::config;
namespace supervise = dannan::supervise;
using Kind = config::Setting::Kind;

namespace {

inline constexpr uint16_t mqtt_port = 1883;
inline constexpr uint16_t mqtts_port = 8883;
inline constexpr uint16_t ws_port = 8080;
inline constexpr uint16_t wss_port = 8443;
inline constexpr uint16_t admin_port = 9443;

// The classical TLS lir-node may relax to (P0): MQTT clients in the field, and
// the certificates operators hold, are external systems Lir cannot change.
struct RelaxationName {
  const char* name;
  const char* allows;
};
inline constexpr RelaxationName own_certificate{"mqtt.certificate", "a classical certificate of mqtts and wss"};
inline constexpr RelaxationName classical_groups{"mqtt.groups", "classical key exchange with a client of mqtts or wss"};
inline constexpr RelaxationName client_certificate{"mqtt.client_certificate", "a client's classical certificate on mqtts or wss"};
// The admin listener's own: browsers do not take a post-quantum certificate yet.
inline constexpr RelaxationName admin_certificate{"admin.certificate", "a classical certificate of the admin listener, for browsers"};

// The calls to Lugh's issuers: what stands before one is the operator's choice.
inline constexpr RelaxationName issuer_certificate{"lugh.certificate", "a Lugh issuer's classical certificate"};
inline constexpr RelaxationName issuer_groups{"lugh.groups", "classical key exchange with a Lugh issuer"};

// Listed after the Suite's own. The groups are a tuple of their own ("/"): a
// client that has both is asked for the Suite's, whichever share it sent first.
inline constexpr const char* classical_group_list = "/X25519:P-256";
inline constexpr const char* classical_signature_list = ":ECDSA+SHA256:ECDSA+SHA384:ed25519";

// The flag and the variable made from the key, by docs/config.md's rule.
config::Setting setting(std::string key, Kind kind, std::string what) {
  std::string flag = "--";
  std::string variable = std::string(settings_prefix) + "_";
  for (const char c : key) {
    flag += (c == '.' || c == '_') ? '-' : c;
    variable += (c == '.' || c == '-') ? '_' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  }
  return {std::move(key), kind, std::move(flag), std::move(variable), std::move(what)};
}

Endpoint endpoint_of(const supervise::ListenerSettings& listener) {
  Endpoint out;
  if (!listener.address.empty()) out.address = listener.address;
  out.port = listener.port;
  out.tls = listener.tls;
  return out;
}

bool loopback(const std::string& address) {
  boost::system::error_code error;
  const auto parsed = boost::asio::ip::make_address(address, error);
  return !error && parsed.is_loopback();
}

// As a browser sends one: scheme://host[:port], in lower case, with no path.
bool is_origin(std::string_view text) {
  for (const std::string_view scheme : {"https://", "http://"}) {
    if (!text.starts_with(scheme)) continue;
    const auto host = text.substr(scheme.size());
    return !host.empty() && std::all_of(host.begin(), host.end(), [](unsigned char c) {
      return std::islower(c) || std::isdigit(c) || c == '.' || c == '-' || c == ':' || c == '[' || c == ']';
    });
  }
  return false;
}

std::optional<AdminSettings> admin_settings(const config::Settings& settings) {
  // Read whether or not the listener is given, so a value that cannot be used
  // is found when it is written and not when the listener is turned on.
  (void)admin_tokens(settings);
  (void)admin_users(settings);
  AdminSettings out;
  auto& api = out.api;
  api.service = "lir";
  // A day: past any call or stream worth holding, and far from overflow.
  constexpr uint64_t day_ms = 86400000;
  if (const auto given = settings.number("admin.deadline_ms", 1, day_ms)) api.deadline = std::chrono::milliseconds(*given);
  if (const auto given = settings.number("admin.transfer_ms", 1, day_ms)) api.transfer = std::chrono::milliseconds(*given);
  if (const auto given = settings.number("admin.stream_idle_ms", 1, day_ms)) api.stream_idle = std::chrono::milliseconds(*given);
  if (const auto given = settings.number("admin.stream_total_ms", 0, day_ms); given && *given > 0) api.stream_total = std::chrono::milliseconds(*given);
  constexpr uint64_t most_body = uint64_t{1} << 30;
  if (const auto given = settings.number("admin.body_bytes", 1, most_body)) api.body_bytes = *given;
  constexpr uint64_t most_page = 1000000;
  if (const auto given = settings.number("admin.page_ceiling", 1, most_page)) api.page_ceiling = static_cast<size_t>(*given);
  if (const auto given = settings.number("admin.page_default", 1, most_page)) api.page_default = static_cast<size_t>(*given);
  if (api.page_default > api.page_ceiling) {
    if (settings.find("admin.page_default")) throw settings.refuse("admin.page_default", "at most admin.page_ceiling");
    throw settings.refuse("admin.page_ceiling", "at least admin.page_default, " + std::to_string(api.page_default) + " unless given");
  }
  api.cors_origins = settings.list("admin.cors.origins");
  for (const auto& origin : api.cors_origins)
    if (!is_origin(origin)) throw settings.refuse("admin.cors.origins", "origins as a browser sends them: scheme://host[:port], in lower case, with no path");
  out.ui = settings.path_of("admin.ui").value_or("");

  const auto listener = supervise::listener_settings(settings, "admin", admin_port);
  if (!listener.tls && !settings.find("admin.listen.port") && !settings.find("admin.listen.address")) return std::nullopt;
  out.listener = endpoint_of(listener);
  if (!listener.tls) {
    if (listener.address.empty()) out.listener.address = "127.0.0.1";
    if (!loopback(out.listener.address))
      throw settings.refuse("admin.listen.address", "a loopback address unless admin.tls.certificate and admin.tls.key are given");
  }
  return out;
}

}  // namespace

void add_settings(config::Reader& reader) {
  const std::string prefix(settings_prefix);
  supervise::add_listener_settings(reader, prefix, "mqtt", mqtt_port);
  supervise::add_listener_settings(reader, prefix, "mqtts", mqtts_port);
  supervise::add_listener_settings(reader, prefix, "ws", ws_port);
  supervise::add_listener_settings(reader, prefix, "wss", wss_port);
  supervise::add_listener_settings(reader, prefix, "admin", admin_port);
  // Lists of maps: from the file and secrets.yaml, with no flag or variable.
  reader.settings.push_back({"admin.tokens", Kind::node, "", "", "the admin API's tokens: [{subject, name, sha3_256, scopes}]"});
  reader.settings.push_back({"admin.users", Kind::node, "", "", "who may sign on to the admin API: [{username, argon2id, scopes, subject, name}]"});
  for (auto s : {
           setting("mqtt.advertise", Kind::value, "the host clients dial"),
           setting("mqtt.client_certificates", Kind::value, "never, optional or required, on mqtts and wss"),
           setting("mqtt.maximum_packet_size", Kind::value, "bytes, 128 to 268435455"),
           setting("mqtt.topic_alias_maximum", Kind::value, "the most topic aliases a client may set, 0 to 65535"),
           setting("anonymous.allow", Kind::toggle, "whether clients with no credential are served"),
           setting("anonymous.publish", Kind::list, "topic filters an anonymous client may publish to"),
           setting("anonymous.retain", Kind::list, "topic filters an anonymous client may retain on"),
           setting("anonymous.subscribe", Kind::list, "topic filters an anonymous client may subscribe to"),
           setting("lugh.issuers", Kind::list, "the Lugh issuers whose tokens are taken"),
           setting("lugh.audience", Kind::value, "the audience a token must name"),
           setting("lugh.ca", Kind::value, "the roots the issuers' HTTPS chains to, PEM"),
           setting("storage.data.path", Kind::value, "the store's DATA directory, for retained payloads past a register's 64 KiB"),
           setting("storage.data.limit", Kind::value, "the most bytes the DATA directory holds"),
           setting("storage.data.reserve_free", Kind::value, "free bytes the DATA directory's filesystem keeps"),
           setting("client_ids.refresh", Kind::value, "seconds between a node's puts of its live connections' client ids"),
           setting("client_ids.expiry", Kind::value, "seconds a client id's register lasts past its last put, more than the refresh"),
           setting("client_ids.claims_per_commit", Kind::value, "the most client ids claimed or refreshed in one commit"),
           setting("client_ids.bytes_per_commit", Kind::value, "the most bytes of client ids and their owners in one commit, at least 8224"),
           setting("client_ids.claims_waiting", Kind::value, "the most claims waiting for a commit, past which a CONNECT is told the server is busy"),
           setting("client_ids.bytes_waiting", Kind::value, "the most bytes of the claims waiting, past which the same"),
           setting("admin.cors.origins", Kind::list, "the other origins whose pages may call the admin API"),
           setting("admin.ui", Kind::value, "the directory of the admin page and the console's module"),
           setting("admin.deadline_ms", Kind::value, "how long an admin call may take to answer, 1 to 86400000"),
           setting("admin.transfer_ms", Kind::value, "how long an admin call's body and answer may take on the wire, 1 to 86400000"),
           setting("admin.stream_idle_ms", Kind::value, "how long an event stream waits for a client that takes nothing, 1 to 86400000"),
           setting("admin.stream_total_ms", Kind::value, "the most an event stream lasts, 0 for no bound"),
           setting("admin.body_bytes", Kind::value, "the most bytes of an admin call's body"),
           setting("admin.page_ceiling", Kind::value, "the most items one page of a list holds"),
           setting("admin.page_default", Kind::value, "the items of a page when the call names no limit, at most the ceiling"),
       })
    reader.settings.push_back(std::move(s));
  for (const auto& relaxation : {own_certificate, classical_groups, client_certificate, admin_certificate, issuer_certificate, issuer_groups})
    supervise::add_relaxation_setting(reader, prefix, relaxation.name, relaxation.allows);
}

void require_node(const config::Settings& settings, const dannan::NodeConfig& node) {
  if (node.state_path.empty()) throw config::ConfigError("cluster.state is required: the node's state directory");
  if (!settings.find("cluster.key") && !settings.toggle("cluster.identity.no_cluster_key").value_or(false))
    throw config::ConfigError("cluster.key is required, unless the node runs by certificate alone (cluster.identity.no_cluster_key)");
}

LirSettings lir_settings(const config::Settings& settings) {
  LirSettings out;
  auto& server = out.server;

  // The listeners: mqtt and ws plaintext, mqtts and wss TLS.
  server.mqtt = endpoint_of(supervise::listener_settings(settings, "mqtt", mqtt_port));
  if (server.mqtt.tls) throw settings.refuse("mqtt.tls.certificate", "not given: mqtt is plaintext, and MQTT over TLS is mqtts");
  if (const auto mqtts = supervise::listener_settings(settings, "mqtts", mqtts_port); mqtts.tls) {
    server.mqtts = endpoint_of(mqtts);
  } else if (const auto* given = settings.find("mqtts.listen.port")      ? "mqtts.listen.port"
                                 : settings.find("mqtts.listen.address") ? "mqtts.listen.address"
                                                                         : nullptr) {
    throw settings.refuse(given, "given with mqtts.tls.certificate and mqtts.tls.key");
  }
  if (settings.find("ws.listen.port") || settings.find("ws.listen.address")) {
    server.ws = endpoint_of(supervise::listener_settings(settings, "ws", ws_port));
    if (server.ws->tls) throw settings.refuse("ws.tls.certificate", "not given: ws is plaintext, and WebSocket on TLS is wss");
  }
  if (const auto wss = supervise::listener_settings(settings, "wss", wss_port); wss.tls) {
    server.wss = endpoint_of(wss);
  } else if (const auto* given = settings.find("wss.listen.port") ? "wss.listen.port" : settings.find("wss.listen.address") ? "wss.listen.address" : nullptr) {
    throw settings.refuse(given, "given with wss.tls.certificate and wss.tls.key");
  }
  server.advertise = settings.text("mqtt.advertise").value_or("");
  if (const auto mode = settings.choice("mqtt.client_certificates", {"never", "optional", "required"})) {
    using dannan::listen::ClientCertificates;
    server.client_certificates = *mode == "never"      ? ClientCertificates::never
                                 : *mode == "optional" ? ClientCertificates::optional
                                                       : ClientCertificates::required;
  }
  server.limits.maximum_packet_size =
      static_cast<uint32_t>(settings.number("mqtt.maximum_packet_size", 128, 268435455).value_or(server.limits.maximum_packet_size));
  server.limits.topic_alias_maximum = static_cast<uint16_t>(settings.number("mqtt.topic_alias_maximum", 0, 65535).value_or(server.limits.topic_alias_maximum));

  auth::Filters filters;
  filters.publish = settings.list("anonymous.publish");
  filters.retain = settings.list("anonymous.retain");
  filters.subscribe = settings.list("anonymous.subscribe");
  if (settings.toggle("anonymous.allow").value_or(false)) {
    try {
      // Checked now, so a bad filter stops the start, naming it.
      (void)auth::FilterGrant(filters);
    } catch (const std::invalid_argument& error) {
      throw config::ConfigError(std::string("anonymous: ") + error.what());
    }
    out.anonymous = std::move(filters);
  } else if (!filters.publish.empty() || !filters.retain.empty() || !filters.subscribe.empty()) {
    throw config::ConfigError("anonymous.publish, anonymous.retain and anonymous.subscribe are set, but anonymous.allow is not");
  }

  out.lugh_issuers = settings.list("lugh.issuers");
  out.lugh_audience = settings.text("lugh.audience").value_or("");
  out.lugh_ca = settings.path_of("lugh.ca").value_or("");
#ifndef LIR_WITH_LUGH
  if (!out.lugh_issuers.empty()) throw settings.refuse("lugh.issuers", "set only in a lir-node built with the Lugh plugin");
#endif
  if (!out.lugh_issuers.empty() && out.lugh_audience.empty()) throw config::ConfigError("lugh.audience is required with lugh.issuers");

  // A day at most between refreshes, a week at most of expiry: a stale
  // register is harmless, and an unbounded one only fills the space.
  constexpr int64_t day = 86400;
  auto& ids = out.client_ids;
  if (const auto refresh = settings.number("client_ids.refresh", 1, day)) ids.refresh = std::chrono::seconds(*refresh);
  if (const auto expiry = settings.number("client_ids.expiry", 2, 7 * day)) ids.expiry = std::chrono::seconds(*expiry);
  if (ids.expiry <= ids.refresh) throw settings.refuse("client_ids.expiry", "not more than client_ids.refresh");
  // A commit holds at least one claim, the longest there can be, and as many
  // may wait as one commit takes.
  constexpr int64_t most = std::numeric_limits<int64_t>::max();
  const auto bound = [&](const char* key, size_t least, size_t& value) {
    if (const auto given = settings.number(key, static_cast<int64_t>(least), most)) value = static_cast<size_t>(*given);
  };
  bound("client_ids.claims_per_commit", 1, ids.claims_per_commit);
  bound("client_ids.bytes_per_commit", broker::ClientIdSpace::longest_claim_bytes, ids.bytes_per_commit);
  bound("client_ids.claims_waiting", 1, ids.claims_waiting);
  bound("client_ids.bytes_waiting", 1, ids.bytes_waiting);
  if (ids.claims_waiting < ids.claims_per_commit) throw settings.refuse("client_ids.claims_waiting", "fewer than client_ids.claims_per_commit");
  if (ids.bytes_waiting < ids.bytes_per_commit) throw settings.refuse("client_ids.bytes_waiting", "fewer than client_ids.bytes_per_commit");

  out.admin = admin_settings(settings);
  return out;
}

dannan::listen::TlsTuning tls_tuning(const config::Settings& settings, const dannan::crypto::TlsAlgorithms& suite, dannan::status::ScopedLogger logger) {
  dannan::listen::TlsTuning out;
  out.groups = suite.groups;
  out.signature_algorithms = suite.signature_algorithms;
  out.classical.logger = std::move(logger);
  out.classical.certificate = supervise::relaxation_setting(settings, own_certificate.name, own_certificate.allows);
  out.classical.groups = supervise::relaxation_setting(settings, classical_groups.name, classical_groups.allows);
  out.classical.peer = supervise::relaxation_setting(settings, client_certificate.name, client_certificate.allows);
  // A refused group that is listed fails the listener's start. One list of
  // signatures serves both certificates, and Dannan judges each by itself.
  if (!out.classical.groups->refuse) out.groups += classical_group_list;
  if (!out.classical.certificate->refuse || !out.classical.peer->refuse) out.signature_algorithms += classical_signature_list;
  return out;
}

dannan::listen::TlsTuning admin_tls_tuning(const config::Settings& settings, const dannan::crypto::TlsAlgorithms& suite, dannan::status::ScopedLogger logger) {
  dannan::listen::TlsTuning out;
  out.groups = suite.groups;
  out.signature_algorithms = suite.signature_algorithms;
  out.classical.logger = std::move(logger);
  out.classical.certificate = supervise::relaxation_setting(settings, admin_certificate.name, admin_certificate.allows);
  if (!out.classical.certificate->refuse) out.signature_algorithms += classical_signature_list;
  return out;
}

dannan::listen::TlsTuning lugh_tls_tuning(const config::Settings& settings, const dannan::crypto::TlsAlgorithms& suite, dannan::status::ScopedLogger logger) {
  dannan::listen::TlsTuning out;
  out.groups = suite.groups;
  out.signature_algorithms = suite.signature_algorithms;
  out.classical.logger = std::move(logger);
  out.classical.peer = supervise::relaxation_setting(settings, issuer_certificate.name, issuer_certificate.allows);
  out.classical.groups = supervise::relaxation_setting(settings, issuer_groups.name, issuer_groups.allows);
  if (!out.classical.groups->refuse) out.groups += classical_group_list;
  if (!out.classical.peer->refuse) out.signature_algorithms += classical_signature_list;
  return out;
}

std::vector<dannan::admin::Token> admin_tokens(const config::Settings& settings) {
  try {
    return dannan::admin::tokens_from(settings.node("admin.tokens"));
  } catch (const std::exception& error) {
    throw config::ConfigError(std::string("admin.tokens: ") + error.what());
  }
}

std::vector<dannan::admin::User> admin_users(const config::Settings& settings) {
  try {
    return dannan::admin::users_from(settings.node("admin.users"));
  } catch (const std::exception& error) {
    throw config::ConfigError(std::string("admin.users: ") + error.what());
  }
}

dagda::NodeOptions store_options(const config::Settings& settings, const dannan::NodeConfig& node) {
  if (!settings.find("cluster.key")) throw config::ConfigError("cluster.key is required: the store's key is derived from it");
  dagda::NodeOptions out;
  out.state = node.state_path / "dagda";
  out.heads = true;
  constexpr int64_t most = std::numeric_limits<int64_t>::max();
  const auto path = settings.path_of("storage.data.path");
  const auto limit = settings.number("storage.data.limit", 1, most);
  const auto reserve = settings.number("storage.data.reserve_free", 0, most);
  if (path) {
    if (!limit) throw config::ConfigError("storage.data.limit is required with storage.data.path");
    out.pool.backends.push_back({*path, static_cast<uint64_t>(*limit), static_cast<uint64_t>(reserve.value_or(0))});
  } else if (limit) {
    throw settings.refuse("storage.data.limit", "given without storage.data.path");
  } else if (reserve) {
    throw settings.refuse("storage.data.reserve_free", "given without storage.data.path");
  }
  return out;
}

}  // namespace lir::edge
