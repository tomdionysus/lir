//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <gtest/gtest.h>

#include <boost/asio/buffer.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/write.hpp>
#include <boost/beast/core/flat_buffer.hpp>
#include <boost/beast/http.hpp>
#include <cstdint>
#include <map>
#include <optional>
#include <string>

#include "dannan/json/json.h"

namespace lir::test {

struct HttpAnswer {
  unsigned status = 0;
  std::string etag;
  std::string body;
  boost::beast::http::fields fields{};

  std::string field(const std::string& name) const { return std::string(fields[name]); }
  dannan::json::object object() const {
    const auto parsed = dannan::json::parse(body);
    if (parsed && parsed->is_object()) return parsed->as_object();
    ADD_FAILURE() << "not a JSON object: " << body;
    return {};
  }
  std::string code() const {
    const auto out = object();
    const auto* error = out.if_contains("error");
    return error ? std::string(error->as_object().at("code").as_string()) : std::string();
  }
};

// A connection of its own to the loopback, with one request sent on it.
inline boost::asio::ip::tcp::socket http_send(boost::asio::io_context& io, uint16_t port, const std::string& method, const std::string& target,
                                              const std::map<std::string, std::string>& fields = {}, const std::string& body = {}) {
  std::string text = method + " " + target + " HTTP/1.1\r\nHost: x\r\nConnection: close\r\n";
  for (const auto& [name, value] : fields) text += name + ": " + value + "\r\n";
  if (!body.empty()) text += "Content-Length: " + std::to_string(body.size()) + "\r\n";
  text += "\r\n" + body;
  boost::asio::ip::tcp::socket socket(io);
  socket.connect({boost::asio::ip::make_address("127.0.0.1"), port});
  boost::asio::write(socket, boost::asio::buffer(text));
  return socket;
}

// One request and its answer. `run(done)` runs the io until done() holds, and
// says whether it came to.
template <class Run>
HttpAnswer http_ask(boost::asio::io_context& io, uint16_t port, const std::string& method, const std::string& target,
                    const std::map<std::string, std::string>& fields, Run&& run, const std::string& body = {}) {
  auto socket = http_send(io, port, method, target, fields, body);
  boost::beast::flat_buffer buffer;
  boost::beast::http::response_parser<boost::beast::http::string_body> parser;
  parser.skip(method == "HEAD");
  std::optional<boost::system::error_code> got;
  boost::beast::http::async_read(socket, buffer, parser, [&](boost::system::error_code error, size_t) { got = error; });
  if (!run([&] { return got.has_value(); })) {
    ADD_FAILURE() << "no answer to " << method << " " << target;
    socket.close();
    run([&] { return got.has_value(); });
    return {};
  }
  EXPECT_FALSE(*got) << got->message();
  const auto& response = parser.get();
  return {response.result_int(), std::string(response["ETag"]), response.body(), response.base()};
}

}  // namespace lir::test
