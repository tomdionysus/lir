//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "lir/admin/retained_routes.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "dannan/encoding/base.h"
#include "lir/admin/etag.h"

namespace lir::admin {

namespace kit = dannan::admin;
namespace http = dannan::http;
namespace json = dannan::json;
using contract::RetainedAdmin;
using contract::RetainedEntry;

namespace {

constexpr size_t topic_field = 0;

std::span<const uint8_t> bytes_of(const std::string& text) { return {reinterpret_cast<const uint8_t*>(text.data()), text.size()}; }

// A topic cannot be a path segment itself: "." and ".." are topics.
std::string id_of(const std::string& topic) { return dannan::encoding::base64url(bytes_of(topic)); }

// The topic an {id} names; nothing for one id_of() would not make.
std::optional<std::string> topic_of(const std::shared_ptr<kit::Call>& call) {
  auto topic = dannan::encoding::base64url_decode<std::string>(call->exchange()->parameters().at("id"), dannan::encoding::Padding::none,
                                                               dannan::encoding::Strictness::canonical);
  if (topic && topic->empty()) topic.reset();
  return topic;
}

json::value json_of(const RetainedEntry& entry) {
  json::value expires = nullptr;
  if (entry.expires_unix_ms) expires = *entry.expires_unix_ms;
  json::value size = nullptr;
  if (entry.size) size = *entry.size;
  return json::object{{"id", id_of(entry.topic)},
                      {"topic", entry.topic},
                      {"size", std::move(size)},
                      {"qos", static_cast<uint64_t>(entry.qos)},
                      {"publisher", entry.publisher},
                      {"written_unix_ms", entry.written_unix_ms},
                      {"expires_unix_ms", std::move(expires)}};
}

void refuse_missing(const std::shared_ptr<kit::Call>& call) { call->refuse(kit::Code::not_found(), "no retained message has this id"); }
void refuse_unread(const std::shared_ptr<kit::Call>& call) { call->refuse(kit::Code::unavailable(), "the retained messages could not be read"); }

void answer_one(RetainedAdmin& retained, const std::shared_ptr<kit::Call>& call) {
  auto topic = topic_of(call);
  if (!topic) return refuse_missing(call);
  retained.one(std::move(*topic), call->executor(), [call](RetainedAdmin::One found) {
    if (!found.read) return refuse_unread(call);
    if (!found.entry) return refuse_missing(call);
    call->respond(http::Status::ok, json_of(*found.entry), with_etag(found.entry->version));
  });
}

void answer_payload(RetainedAdmin& retained, const std::shared_ptr<kit::Call>& call) {
  auto topic = topic_of(call);
  if (!topic) return refuse_missing(call);
  retained.payload(std::move(*topic), call->executor(), [call](RetainedAdmin::Payload found) {
    if (!found.read) return refuse_unread(call);
    if (!found.version) return refuse_missing(call);
    call->respond(http::Status::ok, json::object{{"payload_base64", dannan::encoding::base64(found.payload)}}, with_etag(*found.version));
  });
}

void refuse_not_held(const std::shared_ptr<kit::Call>& call) {
  call->refuse(kit::Code::own("lir.not_held", http::Status::precondition_failed), "this node holds another version than the one named");
}

// A merged object: If-Held is checked against what this node holds, and
// without it whatever is held goes. The removal checks the version again, as
// another write may come between the read and it.
void answer_remove(RetainedAdmin& retained, const std::shared_ptr<kit::Call>& call) {
  auto topic = topic_of(call);
  if (!topic) return refuse_missing(call);
  retained.one(*topic, call->executor(), [&retained, call, topic = *topic](RetainedAdmin::One found) {
    if (!found.read) return refuse_unread(call);
    if (!found.entry) return refuse_missing(call);
    if (!call->if_held(etag_of(found.entry->version))) return;
    const auto& head = call->exchange()->head();
    auto version = head.find("If-Held") == head.end() ? std::nullopt : std::optional(found.entry->version);
    retained.remove(topic, std::move(version), call->executor(), [call](RetainedAdmin::Removed removed) {
      switch (removed) {
        case RetainedAdmin::Removed::removed:
          call->respond_empty(http::Status::no_content);
          return;
        case RetainedAdmin::Removed::removed_not_yet_safe:
          call->respond(http::Status::ok, json::object{{"not_yet_safe", true}});
          return;
        case RetainedAdmin::Removed::changed:
          refuse_not_held(call);
          return;
        case RetainedAdmin::Removed::failed:
          call->refuse(kit::Code::unavailable(), "the retained message could not be removed");
          return;
        case RetainedAdmin::Removed::unknown:
          call->refuse(kit::Code::timed_out(), "the removal was not confirmed in time; it may still be made");
          return;
      }
    });
  });
}

// One read of the list: a chain of the port's parts, each begun by the one
// before, so nothing here is used by two threads at once.
struct Scan : std::enable_shared_from_this<Scan> {
  Scan(const kit::ListSpec<RetainedEntry>& list, RetainedAdmin& port, kit::ListQuery asked, size_t count, boost::asio::any_io_executor on,
       std::function<void(std::optional<std::vector<RetainedEntry>>, std::string)> told)
      : spec(list),
        retained(port),
        query(std::move(asked)),
        most(count),
        by_topic(!query.sort.empty() && query.sort.front().field == topic_field && !query.sort.front().descending),
        executor(std::move(on)),
        done(std::move(told)) {}

  void next(std::string after) {
    const auto wanted = by_topic ? std::clamp<size_t>(most - kept.size(), 1, RetainedSource::part) : RetainedSource::part;
    retained.page(std::move(after), wanted, executor, [self = shared_from_this()](RetainedAdmin::Page page) { self->take(std::move(page)); });
  }

  void take(RetainedAdmin::Page page) {
    if (!page.read) return done(std::nullopt, "the retained messages could not be read");
    for (auto& entry : page.entries)
      if (spec.passes(query, entry) && spec.after(query, entry)) kept.push_back(std::move(entry));
    std::sort(kept.begin(), kept.end(), [this](const RetainedEntry& a, const RetainedEntry& b) { return spec.before(query, a, b); });
    if (kept.size() > most) kept.erase(kept.begin() + static_cast<std::ptrdiff_t>(most), kept.end());
    // In topic order nothing later can come before what is kept.
    if (!page.next || (by_topic && kept.size() == most)) return done(std::move(kept), {});
    next(std::move(*page.next));
  }

  const kit::ListSpec<RetainedEntry>& spec;
  RetainedAdmin& retained;
  const kit::ListQuery query;
  const size_t most;
  const bool by_topic;
  const boost::asio::any_io_executor executor;
  const std::function<void(std::optional<std::vector<RetainedEntry>>, std::string)> done;
  std::vector<RetainedEntry> kept;
};

}  // namespace

kit::ListSpec<RetainedEntry> retained_spec() {
  using Kind = kit::FieldKind;
  using Value = kit::FieldValue;
  return kit::ListSpec<RetainedEntry>(
      {{{"topic", Kind::string, {}, true}, [](const RetainedEntry& e) -> Value { return e.topic; }},
       {{"size", Kind::number}, [](const RetainedEntry& e) -> Value { return e.size ? Value(*e.size) : Value(); }},
       {{"qos", Kind::number}, [](const RetainedEntry& e) -> Value { return static_cast<uint64_t>(e.qos); }},
       {{"publisher", Kind::string, {}, true}, [](const RetainedEntry& e) -> Value { return e.publisher; }},
       {{"written_unix_ms", Kind::time}, [](const RetainedEntry& e) -> Value { return e.written_unix_ms; }},
       {{"expires_unix_ms", Kind::time}, [](const RetainedEntry& e) -> Value { return e.expires_unix_ms ? Value(*e.expires_unix_ms) : Value(); }}},
      [](const RetainedEntry& e) { return id_of(e.topic); }, json_of, "topic");
}

void RetainedSource::read(const kit::ListQuery& query, size_t most, boost::asio::any_io_executor executor,
                          std::function<void(std::optional<std::vector<RetainedEntry>>, std::string)> done) {
  auto scan = std::make_shared<Scan>(_spec, _retained, query, most, std::move(executor), std::move(done));
  std::string after;
  if (scan->by_topic && query.after)
    if (const auto* topic = std::get_if<std::string>(&query.after->key.front())) after = *topic;
  scan->next(std::move(after));
}

RetainedRoutes::RetainedRoutes(kit::Api& api, RetainedAdmin& retained) : _source(_spec, retained) {
  const auto summary = [](std::string text) {
    kit::RouteOptions options;
    options.summary = std::move(text);
    return options;
  };
  kit::add_list(api, "/api/v1/retained", "lir:read", _spec, _source, summary("The retained messages, without their payloads"));
  api.add(
      http::Verb::get, "/api/v1/retained/{id}", "lir:read", [&retained](std::shared_ptr<kit::Call> call) { answer_one(retained, call); },
      summary("One retained message, without its payload"));
  api.add(
      http::Verb::get, "/api/v1/retained/{id}/payload", "lir:admin", [&retained](std::shared_ptr<kit::Call> call) { answer_payload(retained, call); },
      summary("One retained message's payload"));
  api.add(
      http::Verb::delete_, "/api/v1/retained/{id}", "lir:retained.write", [&retained](std::shared_ptr<kit::Call> call) { answer_remove(retained, call); },
      summary("Clears one retained message; with If-Held, only the version named"));
}

}  // namespace lir::admin
