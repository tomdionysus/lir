//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#include "lir/broker/client_registry.h"

#include <boost/asio/post.hpp>
#include <utility>

#include "dannan/identity/random_id.h"
#include "lir/broker/link.h"

namespace lir::broker {

namespace {

struct ConnectionTag {};

}  // namespace

std::vector<contract::ConnectedClient> ClientRegistry::all() const {
  std::lock_guard lock(_mutex);
  std::vector<contract::ConnectedClient> out;
  out.reserve(_entries.size());
  for (const auto& [connection, entry] : _entries) out.push_back(entry.client);
  return out;
}

void ClientRegistry::one(std::string connection, boost::asio::any_io_executor executor,
                         std::function<void(std::optional<contract::ConnectedClientDetail>)> done) {
  auto entry = find(connection);
  if (!entry) return boost::asio::post(executor, [done = std::move(done)] { done(std::nullopt); });
  auto strand = entry->strand;
  boost::asio::post(strand, [entry = std::move(*entry), executor = std::move(executor), done = std::move(done)]() mutable {
    std::optional<contract::ConnectedClientDetail> out;
    if (auto link = entry.link.lock(); link && link->connected()) {
      out.emplace(contract::ConnectedClientDetail{std::move(entry.client), link->subscriptions()});
      // As they are now, not as they were when it was asked for.
      out->client.subscriptions = out->filters.size();
    }
    boost::asio::post(executor, [done = std::move(done), out = std::move(out)]() mutable { done(std::move(out)); });
  });
}

void ClientRegistry::end(std::string connection, boost::asio::any_io_executor executor, std::function<void(bool)> done) {
  auto entry = find(connection);
  if (!entry) return boost::asio::post(executor, [done = std::move(done)] { done(false); });
  auto strand = entry->strand;
  boost::asio::post(strand, [link = std::move(entry->link), executor = std::move(executor), done = std::move(done)]() mutable {
    auto held = link.lock();
    const bool ended = held && held->end(mqtt::reason::administrative_action, "an administrator ended it");
    boost::asio::post(executor, [done = std::move(done), ended] { done(ended); });
  });
}

std::string ClientRegistry::joined(contract::ConnectedClient client, std::weak_ptr<Link> link, boost::asio::any_io_executor strand) {
  auto connection = dannan::identity::to_string(dannan::identity::RandomId<ConnectionTag>::random());
  client.connection = connection;
  std::lock_guard lock(_mutex);
  _entries.insert_or_assign(connection, Entry{std::move(client), std::move(link), std::move(strand)});
  return connection;
}

void ClientRegistry::subscriptions(const std::string& connection, size_t count) {
  std::lock_guard lock(_mutex);
  if (auto it = _entries.find(connection); it != _entries.end()) it->second.client.subscriptions = count;
}

void ClientRegistry::left(const std::string& connection) {
  std::lock_guard lock(_mutex);
  _entries.erase(connection);
}

std::optional<ClientRegistry::Entry> ClientRegistry::find(const std::string& connection) const {
  std::lock_guard lock(_mutex);
  const auto it = _entries.find(connection);
  if (it == _entries.end()) return std::nullopt;
  return it->second;
}

}  // namespace lir::broker
