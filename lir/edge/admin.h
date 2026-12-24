//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <boost/asio/any_io_executor.hpp>
#include <boost/asio/io_context.hpp>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

#include "dannan/admin/api.h"
#include "dannan/admin/common.h"
#include "dannan/admin/dannan_routes.h"
#include "dannan/admin/sign_on.h"
#include "dannan/context.h"
#include "dannan/contract/time_source.h"
#include "dannan/http/server.h"
#include "dannan/http/static_site.h"
#include "dannan/json/json.h"
#include "dannan/listen/listener.h"
#include "dannan/storage/file_system.h"
#include "lir/admin/client_routes.h"
#include "lir/admin/cluster_source.h"
#include "lir/admin/node_routes.h"
#include "lir/admin/retained_routes.h"
#include "lir/contract/node_clients.h"
#include "lir/contract/retained_admin.h"
#include "lir/edge/settings.h"

// A node's admin listener (TODO/2026-12-23-admin-plugin.md, "Code").
namespace lir::edge {

// What the routes read and act through. Each outlives the Admin.
struct AdminPorts {
  dannan::admin::Verifier& verifier;
  // Null: no password is taken. Its sessions are `verifier`'s to know.
  dannan::admin::PasswordSignOn* sign_on = nullptr;
  // Node::votes, and the node's NodeConfig::clock_offset_bound.
  dannan::admin::DannanRoutes::Votes votes;
  std::chrono::milliseconds clock_offset_bound;
  contract::RetainedAdmin& retained;
  contract::NodeClients& clients;
  // Views::figures.
  admin::NodeRoutes::Read figures;
  const dannan::contract::WallClock& wall;
  dannan::storage::FileSystem& files;
};

// The API on a listener of its own, and with settings.ui the page and the
// console's module, both under /admin/.
//
// A request being answered refers to this, so it is destroyed only once a
// stop() is done, or before start(). Thread-safe but for start().
class Admin {
 public:
  // `io` and `context` outlive it. Throws std::runtime_error for a page that
  // cannot be listed or whose manifest cannot be read, and for a certificate
  // that cannot.
  Admin(boost::asio::io_context& io, dannan::Context& context, AdminSettings settings, dannan::listen::TlsTuning tls, AdminPorts ports);
  ~Admin();
  Admin(const Admin&) = delete;
  Admin& operator=(const Admin&) = delete;

  // Throws as dannan::listen::StreamListener::start does. Once.
  void start();
  uint16_t port() const noexcept { return _listener->port(); }

  // Accepts nothing more; `done` is posted to `executor` once every request is
  // answered and every connection closed. A client that has not taken its
  // answer within stop_bound is cut. May be asked again: each is told.
  void stop(boost::asio::any_io_executor executor, std::function<void()> done);

  static constexpr std::chrono::seconds stop_bound{5};

 private:
  dannan::http::Router router(dannan::admin::PasswordSignOn* sign_on);

  boost::asio::io_context& _io;
  const dannan::contract::TimeSource& _time;
  std::optional<dannan::http::StaticSite> _site;
  dannan::admin::Api _api;
  dannan::admin::DannanRoutes _dannan;
  admin::ClusterSource _cluster;
  dannan::admin::Common _common;
  admin::ClientRoutes _clients;
  admin::RetainedRoutes _retained;
  admin::NodeRoutes _nodes;
  // Shared with a stop's wait, which may still be running as this goes.
  std::shared_ptr<dannan::listen::StreamListener> _listener;
  dannan::http::Server _server;
};

}  // namespace lir::edge
