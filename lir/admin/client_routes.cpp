//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "lir/admin/client_routes.h"

#include <algorithm>
#include <boost/asio/post.hpp>
#include <boost/asio/strand.hpp>
#include <memory>
#include <utility>

#include "lir/admin/etag.h"

namespace lir::admin {

namespace kit = dannan::admin;
namespace http = dannan::http;
namespace json = dannan::json;
using contract::ConnectedClient;
using contract::NodeClients;

namespace {

// The node and the connection: a client that reconnects has another id, so an
// old page cannot end a new connection. No dot: the page serves a path with one
// as a file, and the id is the last part of its own screen's path.
constexpr char id_separator = '_';
std::string id_of(const ClusterClient& item) { return item.node + id_separator + item.client.connection; }

struct Named {
  std::string id;
  std::string node;
  std::string connection;
};

// The connection an {id} names, on a node of the roster.
std::optional<Named> named(const NodeClients& clients, const std::shared_ptr<kit::Call>& call) {
  const auto& id = call->exchange()->parameters().at("id");
  for (const auto& node : clients.nodes())
    if (id.size() > node.size() + 1 && id.starts_with(node) && id[node.size()] == id_separator) return Named{id, node, id.substr(node.size() + 1)};
  return std::nullopt;
}

json::object json_of(const ClusterClient& item) {
  return {{"id", id_of(item)},
          {"client_id", item.client.client_id},
          {"node", item.node},
          {"address", item.client.address},
          {"transport", item.client.transport},
          {"protocol", item.client.protocol},
          {"connected_unix_ms", item.client.connected_unix_ms},
          {"subscriptions", static_cast<uint64_t>(item.client.subscriptions)}};
}

void refuse_missing(const std::shared_ptr<kit::Call>& call) { call->refuse(kit::Code::not_found(), "no connection has this id; it may have ended"); }
void refuse_unreachable(const std::shared_ptr<kit::Call>& call) {
  call->refuse(kit::Code::unavailable(), "the node that holds this connection did not answer");
}

// Every node's page, merged into one, for one call.
class MergedSource final : public kit::ListSource<ClusterClient>, public std::enable_shared_from_this<MergedSource> {
 public:
  MergedSource(const kit::ListSpec<ClusterClient>& spec, NodeClients& clients, NodeClients::Query raw) : _spec(spec), _clients(clients), _raw(std::move(raw)) {}

  void read(const kit::ListQuery& query, size_t most, boost::asio::any_io_executor executor,
            std::function<void(std::optional<std::vector<ClusterClient>>, std::string)> done) override {
    _query = query;
    _most = most;
    _done = [executor, done = std::move(done)](std::vector<ClusterClient> items) {
      boost::asio::post(executor, [done, items = std::move(items)]() mutable { done(std::move(items), {}); });
    };
    const auto nodes = _clients.nodes();
    _waiting = nodes.size();
    if (nodes.empty()) return tell();
    // The answers come one at a time, whatever threads the nodes' run on.
    const auto strand = boost::asio::make_strand(executor);
    for (const auto& node : nodes)
      _clients.page(node, _raw, most, strand,
                    [self = shared_from_this(), node](std::optional<std::vector<ConnectedClient>> page) { self->take(node, std::move(page)); });
  }

  // The nodes that did not answer, once `done` has been called.
  const std::vector<std::string>& unanswered() const { return _unanswered; }

 private:
  void take(const std::string& node, std::optional<std::vector<ConnectedClient>> page) {
    if (page) {
      for (auto& client : *page) _items.push_back({node, std::move(client)});
    } else {
      _unanswered.push_back(node);
    }
    if (--_waiting > 0) return;
    std::sort(_unanswered.begin(), _unanswered.end());
    std::sort(_items.begin(), _items.end(), [this](const ClusterClient& a, const ClusterClient& b) { return _spec.before(_query, a, b); });
    if (_items.size() > _most) _items.erase(_items.begin() + static_cast<std::ptrdiff_t>(_most), _items.end());
    tell();
  }
  // Lets go of `_done` first: it holds this source, which would never be freed.
  void tell() {
    const auto done = std::exchange(_done, nullptr);
    done(std::move(_items));
  }

  const kit::ListSpec<ClusterClient>& _spec;
  NodeClients& _clients;
  const NodeClients::Query _raw;
  // Set by read(), then used on its strand only.
  kit::ListQuery _query;
  size_t _most = 0;
  size_t _waiting = 0;
  std::vector<ClusterClient> _items;
  std::vector<std::string> _unanswered;
  std::function<void(std::vector<ClusterClient>)> _done;
};

// The kit's page() with `unanswered` beside its items.
void answer_list(const kit::ListSpec<ClusterClient>& spec, NodeClients& clients, const std::shared_ptr<kit::Call>& call) {
  const auto& raw = call->exchange()->query();
  std::string why;
  auto query = kit::list_query(spec.schema(), raw, call->paging(), &why);
  if (!query) {
    call->refuse(kit::Code::invalid(), why);
    return;
  }
  const auto source = std::make_shared<MergedSource>(spec, clients, raw);
  kit::read_page<ClusterClient>(spec, *source, std::move(*query), call->executor(), [call, source](std::optional<json::object> page, std::string) {
    if (!page) {
      call->refuse(kit::Code::unavailable(), "the clients could not be read");
      return;
    }
    json::array unanswered;
    for (const auto& node : source->unanswered()) unanswered.emplace_back(json::string(node));
    (*page)["unanswered"] = std::move(unanswered);
    call->respond(http::Status::ok, *page);
  });
}

void answer_one(NodeClients& clients, const std::shared_ptr<kit::Call>& call) {
  const auto at = named(clients, call);
  if (!at) return refuse_missing(call);
  clients.one(at->node, at->connection, call->executor(), [call, at = *at](NodeClients::One found) {
    if (!found.answered) return refuse_unreachable(call);
    if (!found.client) return refuse_missing(call);
    auto out = json_of({at.node, found.client->client});
    json::array filters;
    for (const auto& each : found.client->filters) filters.emplace_back(json::object{{"filter", each.filter}, {"qos", static_cast<uint64_t>(each.qos)}});
    out["filters"] = std::move(filters);
    call->respond(http::Status::ok, out, with_etag(at.id));
  });
}

// The tag is the id, as a connection is never another: what changes about it
// (its subscriptions) is no reason to refuse to end it.
void answer_end(NodeClients& clients, const std::shared_ptr<kit::Call>& call) {
  const auto at = named(clients, call);
  if (!at) return refuse_missing(call);
  if (!call->if_match(etag_of(at->id))) return;
  clients.end(at->node, at->connection, call->executor(), [call](NodeClients::Ended ended) {
    switch (ended) {
      case NodeClients::Ended::ended:
        call->respond_empty(http::Status::no_content);
        return;
      case NodeClients::Ended::gone:
        refuse_missing(call);
        return;
      case NodeClients::Ended::unreachable:
        refuse_unreachable(call);
        return;
      case NodeClients::Ended::unknown:
        call->refuse(kit::Code::timed_out(), "the node did not confirm in time; the connection may still be ended");
        return;
    }
  });
}

}  // namespace

kit::ListSpec<ClusterClient> client_spec() {
  using Kind = kit::FieldKind;
  using Value = kit::FieldValue;
  return kit::ListSpec<ClusterClient>(
      {{{"client_id", Kind::string, {}, true}, [](const ClusterClient& c) -> Value { return c.client.client_id; }},
       {{"node", Kind::string}, [](const ClusterClient& c) -> Value { return c.node; }},
       {{"address", Kind::string, {}, true}, [](const ClusterClient& c) -> Value { return c.client.address; }},
       {{"transport", Kind::string}, [](const ClusterClient& c) -> Value { return c.client.transport; }},
       {{"protocol", Kind::enumeration, {"3.1", "3.1.1", "5.0"}}, [](const ClusterClient& c) -> Value { return c.client.protocol; }},
       {{"connected_unix_ms", Kind::time}, [](const ClusterClient& c) -> Value { return c.client.connected_unix_ms; }},
       {{"subscriptions", Kind::number}, [](const ClusterClient& c) -> Value { return static_cast<uint64_t>(c.client.subscriptions); }}},
      id_of, [](const ClusterClient& c) -> json::value { return json_of(c); }, "client_id");
}

std::optional<std::vector<ConnectedClient>> client_page(const kit::ListSpec<ClusterClient>& spec, const std::string& node, std::vector<ConnectedClient> clients,
                                                        const NodeClients::Query& query, size_t most) {
  const auto asked = kit::list_query(spec.schema(), query, kit::Paging{});
  if (!asked) return std::nullopt;
  std::vector<ClusterClient> kept;
  for (auto& client : clients) {
    ClusterClient item{node, std::move(client)};
    if (spec.passes(*asked, item) && spec.after(*asked, item)) kept.push_back(std::move(item));
  }
  std::sort(kept.begin(), kept.end(), [&](const ClusterClient& a, const ClusterClient& b) { return spec.before(*asked, a, b); });
  std::vector<ConnectedClient> out;
  for (size_t i = 0; i < std::min(most, kept.size()); ++i) out.push_back(std::move(kept[i].client));
  return out;
}

ClientRoutes::ClientRoutes(kit::Api& api, NodeClients& clients) {
  const auto summary = [](std::string text) {
    kit::RouteOptions options;
    options.summary = std::move(text);
    return options;
  };
  auto list = summary("The clients connected now, on every node that answers");
  list.list = _spec.schema();
  api.add(
      http::Verb::get, "/api/v1/clients", "lir:read", [this, &clients](std::shared_ptr<kit::Call> call) { answer_list(_spec, clients, call); },
      std::move(list));
  api.add(
      http::Verb::get, "/api/v1/clients/{id}", "lir:read", [&clients](std::shared_ptr<kit::Call> call) { answer_one(clients, call); },
      summary("One connection, with its subscriptions"));
  api.add(
      http::Verb::delete_, "/api/v1/clients/{id}", "lir:clients.write", [&clients](std::shared_ptr<kit::Call> call) { answer_end(clients, call); },
      summary("Ends one connection; the client may connect again"));
}

}  // namespace lir::admin
