//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <algorithm>
#include <boost/asio/post.hpp>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "lir/admin/client_routes.h"
#include "lir/contract/connected_clients.h"
#include "lir/contract/node_clients.h"
#include "lir/contract/retained_admin.h"

// The admin API's ports, held in memory. Used from one thread.
namespace lir::test {

class FakeConnectedClients final : public contract::ConnectedClients {
 public:
  std::vector<contract::ConnectedClient> all() const override {
    std::vector<contract::ConnectedClient> out;
    for (const auto& [connection, held] : clients) out.push_back(held.client);
    return out;
  }
  void one(std::string connection, boost::asio::any_io_executor executor, std::function<void(std::optional<contract::ConnectedClientDetail>)> done) override {
    std::optional<contract::ConnectedClientDetail> out;
    if (const auto at = clients.find(connection); at != clients.end()) out = at->second;
    boost::asio::post(executor, [done = std::move(done), out = std::move(out)] { done(out); });
  }
  void end(std::string connection, boost::asio::any_io_executor executor, std::function<void(bool)> done) override {
    const bool ended = clients.erase(connection) > 0;
    boost::asio::post(executor, [done = std::move(done), ended] { done(ended); });
  }

  void add(contract::ConnectedClientDetail client) {
    client.client.subscriptions = client.filters.size();
    clients[client.client.connection] = std::move(client);
  }

  std::map<std::string, contract::ConnectedClientDetail> clients;
};

// Several nodes' clients, each node answering as a real one does.
class FakeNodeClients final : public contract::NodeClients {
 public:
  std::vector<std::string> nodes() const override {
    std::vector<std::string> out;
    for (const auto& [node, clients] : held) out.push_back(node);
    return out;
  }
  void page(std::string node, Query query, size_t most, boost::asio::any_io_executor executor,
            std::function<void(std::optional<std::vector<contract::ConnectedClient>>)> done) override {
    std::optional<std::vector<contract::ConnectedClient>> out;
    largest_page = std::max(largest_page, most);
    if (!silent.contains(node)) out = admin::client_page(_spec, node, held.at(node).all(), query, most);
    boost::asio::post(executor, [done = std::move(done), out = std::move(out)] { done(out); });
  }
  void one(std::string node, std::string connection, boost::asio::any_io_executor executor, std::function<void(One)> done) override {
    if (silent.contains(node)) return boost::asio::post(executor, [done = std::move(done)] { done({}); });
    held.at(node).one(std::move(connection), executor,
                      [done = std::move(done)](std::optional<contract::ConnectedClientDetail> client) { done({true, std::move(client)}); });
  }
  void end(std::string node, std::string connection, boost::asio::any_io_executor executor, std::function<void(Ended)> done) override {
    if (silent.contains(node)) return boost::asio::post(executor, [done = std::move(done), out = when_silent] { done(out); });
    held.at(node).end(std::move(connection), executor, [done = std::move(done)](bool ended) { done(ended ? Ended::ended : Ended::gone); });
  }

  std::map<std::string, FakeConnectedClients> held;
  // The nodes that do not answer, and what ending a connection there comes to.
  std::set<std::string> silent;
  Ended when_silent = Ended::unreachable;
  size_t largest_page = 0;

 private:
  const dannan::admin::ListSpec<admin::ClusterClient> _spec = admin::client_spec();
};

class FakeRetainedAdmin final : public contract::RetainedAdmin {
 public:
  void page(std::string after, size_t most, boost::asio::any_io_executor executor, std::function<void(Page)> done) override {
    Page out;
    out.read = readable;
    largest_page = std::max(largest_page, most);
    ++pages;
    if (readable) {
      auto at = messages.upper_bound(after);
      for (; at != messages.end() && out.entries.size() < most; ++at) out.entries.push_back(at->second.first);
      if (at != messages.end() && !out.entries.empty()) out.next = out.entries.back().topic;
    }
    boost::asio::post(executor, [done = std::move(done), out = std::move(out)] { done(out); });
  }
  void one(std::string topic, boost::asio::any_io_executor executor, std::function<void(One)> done) override {
    One out;
    out.read = readable;
    if (const auto at = messages.find(topic); readable && at != messages.end()) out.entry = at->second.first;
    boost::asio::post(executor, [done = std::move(done), out = std::move(out)] { done(out); });
  }
  void payload(std::string topic, boost::asio::any_io_executor executor, std::function<void(Payload)> done) override {
    Payload out;
    out.read = readable;
    if (const auto at = messages.find(topic); readable && at != messages.end()) {
      out.version = at->second.first.version;
      out.payload = at->second.second;
    }
    boost::asio::post(executor, [done = std::move(done), out = std::move(out)] { done(out); });
  }
  void remove(std::string topic, std::optional<std::string> version, boost::asio::any_io_executor executor, std::function<void(Removed)> done) override {
    if (before_removal) before_removal();
    auto out = removal;
    if (out == Removed::removed || out == Removed::removed_not_yet_safe) {
      const auto at = messages.find(topic);
      if (version && (at == messages.end() || at->second.first.version != *version)) {
        out = Removed::changed;
      } else if (at != messages.end()) {
        messages.erase(at);
      }
    }
    boost::asio::post(executor, [done = std::move(done), out] { done(out); });
  }

  // Writes a message: another version each time.
  void put(contract::RetainedEntry entry, mqtt::Bytes payload) {
    entry.size = payload.size();
    entry.version = std::to_string(++_writes);
    const auto topic = entry.topic;
    messages[topic] = {std::move(entry), std::move(payload)};
  }

  std::map<std::string, std::pair<contract::RetainedEntry, mqtt::Bytes>> messages;
  bool readable = true;
  // What a removal comes to when the version stands.
  Removed removal = Removed::removed;
  // Runs as a removal comes in, after the route's own read.
  std::function<void()> before_removal;
  size_t pages = 0;
  size_t largest_page = 0;

 private:
  uint64_t _writes = 0;
};

}  // namespace lir::test
