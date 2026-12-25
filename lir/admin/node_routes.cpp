//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "lir/admin/node_routes.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace lir::admin {

namespace kit = dannan::admin;
namespace http = dannan::http;
namespace json = dannan::json;
using system::ClusterFigures;
using system::NodeFigures;

namespace {

// The kit's page() with `limits_agree` beside its items: said of every node,
// whatever the page or its filter shows.
void answer(const kit::ListSpec<NodeFigures>& spec, const NodeRoutes::Read& read, const std::shared_ptr<kit::Call>& call) {
  std::string why;
  auto query = kit::list_query(spec.schema(), call->exchange()->query(), call->paging(), &why);
  if (!query) {
    call->refuse(kit::Code::invalid(), why);
    return;
  }
  read(call->executor(), [&spec, call, query = std::move(*query)](ClusterFigures figures) mutable {
    const bool agree = figures.limits_agree;
    const auto source = std::make_shared<kit::VectorSource<NodeFigures>>(spec, [nodes = std::move(figures.nodes)] { return nodes; });
    kit::read_page<NodeFigures>(spec, *source, std::move(query), call->executor(), [call, source, agree](std::optional<json::object> page, std::string) {
      if (!page) {
        call->refuse(kit::Code::unavailable(), "the nodes could not be read");
        return;
      }
      (*page)["limits_agree"] = agree;
      call->respond(http::Status::ok, *page);
    });
  });
}

}  // namespace

kit::ListSpec<NodeFigures> node_spec() {
  using Kind = kit::FieldKind;
  using Value = kit::FieldValue;
  return kit::ListSpec<NodeFigures>(
      {{{"id", Kind::string, {}, true}, [](const NodeFigures& n) -> Value { return n.node; }},
       {{"connections", Kind::number}, [](const NodeFigures& n) -> Value { return n.connections; }},
       {{"published_per_second", Kind::number}, [](const NodeFigures& n) -> Value { return n.published_per_second; }},
       {{"retained_not_yet_safe", Kind::number},
        [](const NodeFigures& n) -> Value { return n.retained_not_yet_safe ? Value(*n.retained_not_yet_safe) : Value(); }},
       {{"client_ids_not_yet_safe", Kind::number},
        [](const NodeFigures& n) -> Value { return n.client_ids_not_yet_safe ? Value(*n.client_ids_not_yet_safe) : Value(); }}},
      [](const NodeFigures& n) { return n.node; },
      [](const NodeFigures& n) -> json::value {
        const auto or_null = [](const std::optional<uint64_t>& count) { return count ? json::value(*count) : json::value(nullptr); };
        return json::object{{"id", n.node},
                            {"connections", n.connections},
                            {"published_per_second", n.published_per_second},
                            {"retained_not_yet_safe", or_null(n.retained_not_yet_safe)},
                            {"client_ids_not_yet_safe", or_null(n.client_ids_not_yet_safe)},
                            {"limits", n.limits}};
      },
      "id");
}

NodeRoutes::NodeRoutes(kit::Api& api, Read read) : _read(std::move(read)) {
  kit::RouteOptions options;
  options.summary = "Each node's figures and limits, and whether the limits agree";
  options.list = _spec.schema();
  api.add(http::Verb::get, "/api/v1/nodes", "lir:read", [this](std::shared_ptr<kit::Call> call) { answer(_spec, _read, call); }, std::move(options));
}

}  // namespace lir::admin
