//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "lir/admin/node_client_calls.h"

#include <boost/asio/post.hpp>
#include <memory>
#include <utility>

#include "dannan/identity/node_id.h"
#include "dannan/net/codec.h"
#include "dannan/net/message.h"

namespace lir::admin {

namespace net = dannan::net;
using contract::ConnectedClient;
using contract::ConnectedClientDetail;
using contract::NodeClients;
using net::Reader;
using net::Writer;

namespace {

// Someone is waiting for the answer.
constexpr auto frame = dannan::sched::FrameType::foreground;

void write(Writer& out, const ConnectedClient& client) {
  out.string(client.connection);
  out.string(client.client_id);
  out.string(client.address);
  out.string(client.transport);
  out.string(client.protocol);
  out.i64(client.connected_unix_ms);
  out.u64(client.subscriptions);
}

ConnectedClient read_client(Reader& in) {
  ConnectedClient out;
  out.connection = in.string();
  out.client_id = in.string();
  out.address = in.string();
  out.transport = in.string();
  out.protocol = in.string();
  out.connected_unix_ms = in.i64();
  out.subscriptions = static_cast<size_t>(in.u64());
  return out;
}

net::Bytes encode_ask(const NodeClients::Query& query, size_t most) {
  Writer out;
  out.u64(most);
  out.u32(static_cast<uint32_t>(query.size()));
  for (const auto& [name, value] : query) {
    out.string(name);
    out.string(value);
  }
  return out.take();
}

std::pair<NodeClients::Query, size_t> decode_ask(const net::Bytes& payload) {
  Reader in(payload);
  std::pair<NodeClients::Query, size_t> out;
  out.second = static_cast<size_t>(in.u64());
  for (auto left = in.u32(); left > 0; --left) {
    auto name = in.string();
    out.first.emplace(std::move(name), in.string());
  }
  in.finish();
  return out;
}

net::Bytes encode_page(const std::vector<ConnectedClient>& page) {
  Writer out;
  out.u32(static_cast<uint32_t>(page.size()));
  for (const auto& client : page) write(out, client);
  return out.take();
}

std::vector<ConnectedClient> decode_page(const net::Bytes& payload) {
  Reader in(payload);
  std::vector<ConnectedClient> out;
  for (auto left = in.u32(); left > 0; --left) out.push_back(read_client(in));
  in.finish();
  return out;
}

net::Bytes encode_connection(const std::string& connection) {
  Writer out;
  out.string(connection);
  return out.take();
}

std::string decode_connection(const net::Bytes& payload) {
  Reader in(payload);
  auto out = in.string();
  in.finish();
  return out;
}

net::Bytes encode_one(const std::optional<ConnectedClientDetail>& found) {
  Writer out;
  out.u8(found ? 1 : 0);
  if (found) {
    write(out, found->client);
    out.u32(static_cast<uint32_t>(found->filters.size()));
    for (const auto& each : found->filters) {
      out.string(each.filter);
      out.u8(each.qos);
    }
  }
  return out.take();
}

std::optional<ConnectedClientDetail> decode_one(const net::Bytes& payload) {
  Reader in(payload);
  std::optional<ConnectedClientDetail> out;
  if (in.u8() != 0) {
    out.emplace();
    out->client = read_client(in);
    for (auto left = in.u32(); left > 0; --left) {
      auto filter = in.string();
      out->filters.push_back({std::move(filter), in.u8()});
    }
  }
  in.finish();
  return out;
}

net::Bytes encode_ended(bool ended) {
  Writer out;
  out.u8(ended ? 1 : 0);
  return out.take();
}

bool decode_ended(const net::Bytes& payload) {
  Reader in(payload);
  const bool out = in.u8() != 0;
  in.finish();
  return out;
}

// The reply read by `decode`; nothing when there was none, it was a refusal,
// or it cannot be read.
template <typename Decode>
auto answer_in(const net::CallOutcome& outcome, net::MessageType type, Decode decode) -> std::optional<decltype(decode(net::Bytes{}))> {
  if (!outcome.reply || outcome.reply->type != type) return std::nullopt;
  try {
    return decode(outcome.reply->payload);
  } catch (const net::DecodeError&) {
    return std::nullopt;
  }
}

// Whether the outcome proves the request was never carried out: it was not
// sent, or the node refused it before any handler ran (501, no such type here;
// 503, its queue full). Any other silence proves nothing.
bool never_ran(const net::CallOutcome& outcome) {
  if (outcome.too_large) return true;
  if (!outcome.reply) return false;
  const auto refusal = net::refusal_of(*outcome.reply);
  return refusal && (refusal->status == 501 || refusal->status == 503);
}

}  // namespace

ClientCallTypes register_client_calls(dannan::Routes& routes) {
  const auto add = [&](const char* name) {
    net::Registration registration;
    registration.name = name;
    registration.lanes = net::Lanes::data;
    registration.frames = net::Frames::not_control;
    return routes.add(std::move(registration));
  };
  ClientCallTypes out;
  out.page = add("lir/clients");
  out.page_reply = add("lir/clients-reply");
  out.one = add("lir/client");
  out.one_reply = add("lir/client-reply");
  out.end = add("lir/client-end");
  out.end_reply = add("lir/client-end-reply");
  return out;
}

NodeClientCalls::NodeClientCalls(dannan::Context& context, const ClientCallTypes& types, contract::ConnectedClients& local, std::chrono::milliseconds deadline)
    : _context(context), _types(types), _local(local), _deadline(deadline) {
  bind();
}

NodeClientCalls::~NodeClientCalls() {
  for (const auto type : {_types.page, _types.one, _types.end}) _context.routes().unbind(type);
}

// What a deferred answer is given with holds nothing of this object, which may
// have gone by then.
void NodeClientCalls::bind() {
  using net::Handled;
  auto& routes = _context.routes();
  routes.bind(_types.page, [this](const dannan::membership::NodeRecord&, dannan::sched::FrameType, const net::Message& request) {
    const auto [query, most] = decode_ask(request.payload);
    const auto page = client_page(_spec, self(), _local.all(), query, most);
    if (!page) return Handled::failed(400, "invalid", "this node cannot read the query");
    return Handled::processed({_types.page_reply, encode_page(*page), {}});
  });
  routes.bind_deferred(_types.one, [this](const dannan::membership::NodeRecord&, dannan::sched::FrameType, const net::Message& request, net::Answer& answer) {
    auto connection = decode_connection(request.payload);
    auto held = std::make_shared<net::Answer>(std::move(answer));
    _local.one(std::move(connection), _context.time().executor(),
               [held, type = _types.one_reply](const std::optional<ConnectedClientDetail>& found) { (*held)({type, encode_one(found), {}}); });
    return Handled::deferred();
  });
  routes.bind_deferred(_types.end, [this](const dannan::membership::NodeRecord&, dannan::sched::FrameType, const net::Message& request, net::Answer& answer) {
    auto connection = decode_connection(request.payload);
    auto held = std::make_shared<net::Answer>(std::move(answer));
    _local.end(std::move(connection), _context.time().executor(), [held, type = _types.end_reply](bool ended) { (*held)({type, encode_ended(ended), {}}); });
    return Handled::deferred();
  });
}

std::string NodeClientCalls::self() const { return dannan::identity::to_string(_context.nodes().self().id); }

std::optional<dannan::membership::NodeRecord> NodeClientCalls::active(const std::string& node) const {
  for (auto& record : _context.nodes().active())
    if (dannan::identity::to_string(record.id) == node) return std::move(record);
  return std::nullopt;
}

std::vector<std::string> NodeClientCalls::nodes() const {
  // The agreed roster: a node leaves it when an operator retires it, never by
  // being away.
  std::vector<std::string> out;
  for (const auto& id : _context.nodes().members()) out.push_back(dannan::identity::to_string(id));
  return out;
}

void NodeClientCalls::page(std::string node, Query query, size_t most, boost::asio::any_io_executor executor,
                           std::function<void(std::optional<std::vector<ConnectedClient>>)> done) {
  if (node == self()) {
    auto out = client_page(_spec, node, _local.all(), query, most);
    return boost::asio::post(executor, [done = std::move(done), out = std::move(out)]() mutable { done(std::move(out)); });
  }
  const auto peer = active(node);
  if (!peer) return boost::asio::post(executor, [done = std::move(done)] { done(std::nullopt); });
  _context.routes().call(*peer, _types.page, encode_ask(query, most), frame, _deadline, executor,
                         [done = std::move(done), type = _types.page_reply](const net::CallOutcome& outcome) { done(answer_in(outcome, type, decode_page)); });
}

void NodeClientCalls::one(std::string node, std::string connection, boost::asio::any_io_executor executor, std::function<void(One)> done) {
  if (node == self())
    return _local.one(std::move(connection), executor,
                      [done = std::move(done)](std::optional<ConnectedClientDetail> found) { done({true, std::move(found)}); });
  const auto peer = active(node);
  if (!peer) return boost::asio::post(executor, [done = std::move(done)] { done({}); });
  _context.routes().call(*peer, _types.one, encode_connection(connection), frame, _deadline, executor,
                         [done = std::move(done), type = _types.one_reply](const net::CallOutcome& outcome) {
                           auto found = answer_in(outcome, type, decode_one);
                           done(found ? One{true, std::move(*found)} : One{});
                         });
}

void NodeClientCalls::end(std::string node, std::string connection, boost::asio::any_io_executor executor, std::function<void(Ended)> done) {
  if (node == self()) return _local.end(std::move(connection), executor, [done = std::move(done)](bool ended) { done(ended ? Ended::ended : Ended::gone); });
  const auto peer = active(node);
  if (!peer) return boost::asio::post(executor, [done = std::move(done)] { done(Ended::unreachable); });
  _context.routes().call(*peer, _types.end, encode_connection(connection), frame, _deadline, executor,
                         [done = std::move(done), type = _types.end_reply](const net::CallOutcome& outcome) {
                           if (const auto ended = answer_in(outcome, type, decode_ended)) return done(*ended ? Ended::ended : Ended::gone);
                           done(never_ran(outcome) ? Ended::unreachable : Ended::unknown);
                         });
}

}  // namespace lir::admin
