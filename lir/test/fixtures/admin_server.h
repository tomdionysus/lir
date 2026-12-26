//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <gtest/gtest.h>

#include <boost/asio/io_context.hpp>
#include <boost/asio/post.hpp>
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "dannan/admin/api.h"
#include "dannan/http/server.h"
#include "dannan/listen/listener.h"
#include "dannan/test/fixtures/stepped_time.h"
#include "lir/test/fixtures/http_ask.h"

namespace lir::test {

// Credentials by their text, each with its scopes.
class FakeVerifier final : public dannan::admin::Verifier {
 public:
  void verify(std::string credential, boost::asio::any_io_executor executor, std::function<void(dannan::admin::Verdict)> done) override {
    dannan::admin::Verdict verdict;
    if (const auto at = scopes.find(credential); at != scopes.end()) {
      verdict.kind = dannan::admin::Verdict::Kind::resolved;
      verdict.principal.subject = credential;
      verdict.principal.scopes = at->second;
    }
    boost::asio::post(executor, [done = std::move(done), verdict = std::move(verdict)] { done(verdict); });
  }

  std::map<std::string, std::vector<std::string>> scopes{{"reader", {"lir:read"}},
                                                         {"clearer", {"lir:read", "lir:retained.write"}},
                                                         {"ender", {"lir:read", "lir:clients.write"}},
                                                         {"admin", {"lir:admin"}},
                                                         {"other", {"dagda:admin"}}};
};

// The admin API on a listener of its own on the loopback. The test's thread
// runs the server and its client alike, inside ask(), so what a route reaches
// needs no lock.
class AdminServer {
 public:
  using Answer = HttpAnswer;

  explicit AdminServer(const std::function<void(dannan::admin::Api&)>& routes) {
    dannan::admin::ApiOptions options;
    options.service = "lir";
    const dannan::status::ScopedLogger logger(std::make_shared<dannan::status::NullSink>(), "admin");
    _api = std::make_unique<dannan::admin::Api>(options, verifier, time, wall, io.get_executor(), logger);
    routes(*_api);
    dannan::http::Router router;
    _api->install(router);
    dannan::http::ServerOptions server_options;
    server_options.time = &time;
    server_options.error_body = _api->error_body();
    _server = std::make_unique<dannan::http::Server>(io.get_executor(), std::move(server_options), std::move(router), nullptr, logger);
    _server->serve(_listener);
  }
  ~AdminServer() {
    bool stopped = false;
    // On the io, or the listener waits for it to run, which nothing does here.
    boost::asio::post(io, [&] {
      _server->stop([&] { stopped = true; });
      _listener.stop();
    });
    EXPECT_TRUE(run([&] { return stopped; })) << "a request was never let go";
  }
  AdminServer(const AdminServer&) = delete;
  AdminServer& operator=(const AdminServer&) = delete;

  // One request on a connection of its own; `token` empty for no credential,
  // `tag` for no guard. `guard` is the header the tag goes in.
  Answer ask(const std::string& method, const std::string& target, const std::string& token, const std::string& tag = {},
             const std::string& guard = "If-Match") {
    std::map<std::string, std::string> fields;
    if (!token.empty()) fields["Authorization"] = "Bearer " + token;
    if (!tag.empty()) fields[guard] = tag;
    return http_ask(io, _listener.port(), method, target, fields, [this](const std::function<bool()>& done) { return run(done); });
  }

  dannan::test::SteppedTime time;
  dannan::test::SteppedWall wall{1793700000000ull};
  FakeVerifier verifier;
  boost::asio::io_context io;

 private:
  // Runs the context until `done`. The ten seconds bound a hang, and prove
  // nothing.
  bool run(const std::function<bool()>& done) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!done()) {
      io.restart();
      if (io.run_one_until(until) == 0 && std::chrono::steady_clock::now() >= until) return done();
    }
    return true;
  }
  static dannan::listen::ListenerConfig loopback() {
    dannan::listen::ListenerConfig config;
    config.name = "admin";
    config.host = "127.0.0.1";
    return config;
  }

  std::unique_ptr<dannan::admin::Api> _api;
  dannan::listen::StreamListener _listener{io, loopback(), &time};
  std::unique_ptr<dannan::http::Server> _server;
};

}  // namespace lir::test
