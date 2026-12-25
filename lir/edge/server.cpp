//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "lir/edge/server.h"

#include <algorithm>
#include <boost/asio/ip/address.hpp>
#include <stdexcept>
#include <utility>

#include "dannan/json/json.h"
#include "lir/contract/endpoints.h"
#include "lir/version.h"

namespace lir::edge {

namespace {

// A slow reader is closed past the design's 4 MiB a client.
constexpr size_t outbound_bound = 4u << 20;

dannan::listen::ListenerConfig listener_config(const ServerConfig& config, std::string name, const Endpoint& endpoint) {
  dannan::listen::ListenerConfig out;
  out.name = std::move(name);
  out.host = endpoint.address;
  out.port = endpoint.port;
  out.close_bound = config.close_bound;
  out.outbound_bound = outbound_bound;
  // Above the clients served, so one too many is still told why; past it a
  // connection is closed unread, as those that never send a CONNECT must be.
  out.max_connections = config.connections + std::max<size_t>(config.connections / 10, 64);
  return out;
}

// Refused before anything is opened on the node.
ServerConfig checked(ServerConfig config) {
  if (config.mqtt.tls) throw std::invalid_argument("lir::edge::Server: mqtt is plaintext; TLS is mqtts");
  if (config.ws && config.ws->tls) throw std::invalid_argument("lir::edge::Server: ws is plaintext; TLS is wss");
  if (config.mqtts && !config.mqtts->tls) throw std::invalid_argument("lir::edge::Server: mqtts needs its TLS pair");
  if (config.wss && !config.wss->tls) throw std::invalid_argument("lir::edge::Server: wss needs its TLS pair");
  if ((config.mqtts || config.wss) && (config.tls.groups.empty() || config.tls.signature_algorithms.empty()))
    throw std::invalid_argument("lir::edge::Server: mqtts and wss need the TLS groups and signature algorithms");
  return config;
}

bool wildcard(const std::string& address) {
  boost::system::error_code error;
  const auto parsed = boost::asio::ip::make_address(address, error);
  return !error && parsed.is_unspecified();
}

}  // namespace

Server::Server(boost::asio::io_context& io, dannan::Context& context, contract::Retained& retained, contract::ClientIds& client_ids,
               contract::Authenticator& authenticator, ServerConfig config, const dannan::contract::TimeSource& time)
    : _io(io),
      _context(context),
      _config(checked(std::move(config))),
      _retained(retained),
      _client_ids(client_ids),
      _delivery(context.channels()),
      _views(context, _config.figures_every),
      _edge(_delivery, retained, client_ids, authenticator, context.time(), context.logger("lir.link"), _config.limits, &_views, _config.connections,
            &_clients),
      _ticker(std::make_shared<Ticker>()) {
  _ticker->server = this;
  const auto add = [&](std::string transport, std::string name, const Endpoint& endpoint) {
    auto listener = listener_config(_config, std::move(name), endpoint);
    if (endpoint.tls) {
      listener.certificates = std::make_shared<dannan::listen::Certificates>(*endpoint.tls);
      listener.tls.client_certificates = _config.client_certificates;
      listener.tls.tuning = _config.tls;
    }
    _listeners[std::move(transport)] = std::make_unique<dannan::listen::StreamListener>(io, std::move(listener), &time);
  };
  add("tcp", "mqtt", _config.mqtt);
  if (_config.mqtts) add("tls", "mqtts", *_config.mqtts);
  if (_config.ws) add("ws", "ws", *_config.ws);
  if (_config.wss) add("wss", "wss", *_config.wss);
}

Server::~Server() {
  {
    std::lock_guard lock(_ticker->mutex);
    _ticker->stopped = true;
  }
  for (auto& [transport, listener] : _listeners) listener->stop();
}

void Server::start() {
  contract::Endpoints endpoints;
  const auto host = advertised_host();
  for (auto& [transport, listener] : _listeners) {
    const bool websocket = transport == "ws" || transport == "wss";
    listener->start(_io.get_executor(),
                    websocket ? _edge.accepted_websocket({_config.limits.connect_deadline, _config.close_bound, outbound_bound}) : _edge.accepted());
    endpoints[transport] = contract::host_port(host, listener->port());
  }
  _started = true;
  const auto text = contract::endpoints_advert(endpoints);
  _context.nodes().advertise(std::string(contract::endpoints_advert_key), dannan::net::Bytes(text.begin(), text.end()));
  _context.nodes().advertise(std::string(contract::lir_advert), {});
  tick();
}

void Server::tick() {
  dannan::json::object limits;
  limits["maximum_packet_size"] = static_cast<uint64_t>(_config.limits.maximum_packet_size);
  limits["connections"] = static_cast<uint64_t>(_config.connections);
  limits["subscriptions"] = static_cast<uint64_t>(_config.limits.subscriptions);
  limits["maximum_qos"] = static_cast<uint64_t>(0);
  limits["retain_available"] = true;
  limits["session_expiry"] = static_cast<uint64_t>(0);
  const auto published = _views.published_count();
  const auto seconds = std::chrono::duration<double>(_config.figures_every).count();
  dannan::json::object figures;
  uint64_t connections = 0;
  for (const auto& [transport, listener] : _listeners) connections += listener->counters().open;
  figures["connections"] = connections;
  figures["published_per_second"] = seconds > 0 ? static_cast<double>(published - _ticker->published) / seconds : 0.0;
  figures["retained_not_yet_safe"] = _retained.not_yet_safe();
  figures["client_ids_not_yet_safe"] = _client_ids.not_yet_safe();
  figures["limits"] = std::move(limits);
  figures["version"] = std::string(kVersion);
  _ticker->published = published;
  const auto bytes = dannan::json::to_bytes(figures);
  if (std::string text(bytes.begin(), bytes.end()); text != _ticker->last) {
    _ticker->last = std::move(text);
    _context.nodes().advertise(std::string(system::figures_advert), dannan::net::Bytes(bytes.begin(), bytes.end()));
    _views.own_figures(mqtt::Bytes(bytes.begin(), bytes.end()));
  }
  _context.time().after(_config.figures_every, [weak = std::weak_ptr<Ticker>(_ticker)] {
    auto ticker = weak.lock();
    if (!ticker) return;
    std::lock_guard lock(ticker->mutex);
    if (!ticker->stopped) ticker->server->tick();
  });
}

void Server::stop(boost::asio::any_io_executor executor, std::function<void()> done) {
  if (_stopped || !_started) {
    _stopped = true;
    return _edge.when_idle(std::move(executor), std::move(done));
  }
  _stopped = true;
  {
    std::lock_guard lock(_ticker->mutex);
    _ticker->stopped = true;
  }
  // Withdrawn first: no client or node is sent here once it is going.
  _context.nodes().withdraw(std::string(system::figures_advert));
  _views.own_figures(std::nullopt);
  _context.nodes().withdraw(std::string(contract::lir_advert));
  _context.nodes().withdraw(std::string(contract::endpoints_advert_key));
  for (auto& [transport, listener] : _listeners) listener->stop_accepting();
  const auto serving = _edge.serving();
  // Each listener's clients closed, and counted as served until it says so:
  // done once every listener has and every link is gone.
  _edge.when_idle(executor, std::move(done));
  for (auto& [transport, listener] : _listeners) listener->close_all(executor, [serving = serving] {});
}

uint16_t Server::port_of(std::string_view transport) const noexcept {
  const auto found = _listeners.find(transport);
  return found == _listeners.end() ? 0 : found->second->port();
}

dannan::listen::StreamListener* Server::listener_of(std::string_view transport) noexcept {
  const auto found = _listeners.find(transport);
  return found == _listeners.end() ? nullptr : found->second.get();
}

std::string Server::advertised_host() const {
  if (!_config.advertise.empty()) return _config.advertise;
  if (wildcard(_config.mqtt.address)) return _context.nodes().self().host;
  return _config.mqtt.address;
}

}  // namespace lir::edge
