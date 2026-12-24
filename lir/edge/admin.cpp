//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "lir/edge/admin.h"

#include <boost/beast/http/field.hpp>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "dannan/contract/time_wait.h"
#include "dannan/identity/node_id.h"
#include "dannan/status/readiness.h"

namespace lir::edge {

namespace kit = dannan::admin;
namespace json = dannan::json;
using dannan::status::Health;

namespace {

// Where the module and the page are served.
constexpr const char* page_prefix = "/admin/";

// Where the manifest says to sign on with a password: the contract's path.
constexpr const char* sign_on_path = "/session";

// A retained message's path holds its topic, up to 65,535 bytes, in base64url,
// and a list's cursor holds the topic it stopped at. This is room for either
// beside what the head carries otherwise.
constexpr size_t head_bytes = 768 * 1024;

std::optional<dannan::http::StaticSite> site_of(const AdminSettings& settings, dannan::storage::FileSystem& files) {
  if (settings.ui.empty()) return std::nullopt;
  dannan::http::StaticSiteOptions options;
  options.root = settings.ui;
  options.immutable_prefix = "/assets/";
  options.spa_fallback = true;
  return dannan::http::StaticSite(std::move(options), files);
}

// The one the page's build wrote, which names the module by its content.
json::object manifest_of(const AdminSettings& settings, dannan::storage::FileSystem& files) {
  if (settings.ui.empty()) return {{"contract", 1}, {"version", settings.api.version}};
  const auto path = settings.ui / ".well-known" / "tir-admin.json";
  const auto read = dannan::storage::read_whole(files, path);
  if (!read) throw std::runtime_error("lir::edge::Admin: admin.ui: " + dannan::storage::describe(read.error()));
  std::string why;
  const auto parsed = json::parse(read.value(), &why);
  if (!parsed || !parsed->is_object()) throw std::runtime_error("lir::edge::Admin: admin.ui: " + path.string() + " is not a manifest: " + why);
  return parsed->as_object();
}

kit::CommonOptions common_options(const AdminSettings& settings, const dannan::Context& context, const AdminPorts& ports) {
  kit::CommonOptions out;
  out.cluster_id = settings.api.service;
  out.node_id = dannan::identity::to_string(context.nodes().self().id);
  out.version = settings.api.version;
  out.manifest = manifest_of(settings, ports.files);
  if (ports.sign_on) out.manifest["password"] = sign_on_path;
  if (!settings.ui.empty()) out.module_prefix = page_prefix;
  return out;
}

// Anyone may ask this, so it never gives a check's own reason.
kit::Readiness ready(const dannan::Context& context) {
  const auto health = context.readiness().health();
  if (health == Health::ready || health == Health::degraded) return {};
  return {false, health == Health::draining ? "The node is draining." : "The node is not ready."};
}

std::vector<kit::Check> checks(const dannan::Context& context) {
  std::vector<kit::Check> out;
  for (auto& check : context.readiness().checks()) {
    kit::Check one{check.name, check.health == Health::ready, std::nullopt};
    if (!check.reason.empty()) one.detail = std::move(check.reason);
    out.push_back(std::move(one));
  }
  return out;
}

std::shared_ptr<dannan::listen::StreamListener> listener_of(boost::asio::io_context& io, const AdminSettings& settings, dannan::listen::TlsTuning tls,
                                                            const dannan::contract::TimeSource& time) {
  dannan::listen::ListenerConfig config;
  config.name = "admin";
  config.host = settings.listener.address;
  config.port = settings.listener.port;
  if (settings.listener.tls) {
    config.certificates = std::make_shared<dannan::listen::Certificates>(*settings.listener.tls);
    config.tls.tuning = std::move(tls);
  }
  return std::make_shared<dannan::listen::StreamListener>(io, std::move(config), &time);
}

dannan::http::ServerOptions server_options(const kit::Api& api, const dannan::contract::TimeSource& time) {
  dannan::http::ServerOptions out;
  out.time = &time;
  out.error_body = api.error_body();
  out.header_bytes = head_bytes;
  return out;
}

}  // namespace

Admin::Admin(boost::asio::io_context& io, dannan::Context& context, AdminSettings settings, dannan::listen::TlsTuning tls, AdminPorts ports)
    : _io(io),
      _time(context.time().source()),
      _site(site_of(settings, ports.files)),
      _api(settings.api, ports.verifier, _time, ports.wall, io.get_executor(), context.logger("lir.admin")),
      _dannan(_api, context.nodes(), context.hlc(), _time, ports.wall, ports.votes, ports.clock_offset_bound),
      _cluster([this] { return _dannan.members(); }, [&context] { return context.nodes().snapshot().all; }, ports.figures),
      _common(
          common_options(settings, context, ports), _api, _time, [&context] { return ready(context); }, [&context] { return checks(context); }, _cluster,
          _site ? &*_site : nullptr),
      _clients(_api, ports.clients),
      _retained(_api, ports.retained),
      _nodes(_api, ports.figures),
      _listener(listener_of(io, settings, std::move(tls), _time)),
      _server(io.get_executor(), server_options(_api, _time), router(ports.sign_on), nullptr, context.logger("lir.admin")) {}

Admin::~Admin() { _listener->stop(); }

dannan::http::Router Admin::router(kit::PasswordSignOn* sign_on) {
  if (sign_on) sign_on->add_routes(_api);
  // Exact paths, not a page at the root: a catch-all there would take a missing
  // /api/ path before the kit's 404 does.
  if (_site) {
    for (const auto* path : {"/", "/admin"}) {
      _api.open(dannan::http::Verb::get, path, [](std::shared_ptr<kit::Call> call) {
        dannan::http::Headers headers;
        headers.set(boost::beast::http::field::location, page_prefix);
        call->respond_empty(dannan::http::Status::found, std::move(headers));
      });
    }
  }
  dannan::http::Router out;
  _api.install(out);
  _common.install(out);
  return out;
}

void Admin::start() { _server.serve(*_listener); }

void Admin::stop(boost::asio::any_io_executor executor, std::function<void()> done) {
  // The server waits for each answer to be taken; this ends the wait for a
  // client that takes none.
  const auto cut = dannan::contract::TimeWait::start(_io.get_executor(), _time, _time.now() + stop_bound, [listener = _listener] { listener->close_all(); });
  _server.stop([cut, listener = _listener, executor = std::move(executor), done = std::move(done)]() mutable {
    cut->cancel();
    listener->close_all(std::move(executor), std::move(done));
  });
}

}  // namespace lir::edge
