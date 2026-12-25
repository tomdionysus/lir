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
#include <boost/asio/strand.hpp>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "dannan/context.h"
#include "lir/broker/link.h"

// One client's link on a node, reached through a fake transport: what the
// tests of the protocol drive. The world is moved as the test's cluster moves
// it (Stepper): freely on Dannan's alone, paced to real time with a store.
namespace lir::test {

class FakeConnection final : public contract::Connection {
 public:
  void send(mqtt::Bytes bytes) override {
    if (!closed) sent.push_back(std::move(bytes));
  }
  void close() override { closed = true; }
  std::string peer() const override { return "198.51.100.7:50000"; }
  std::optional<contract::ClientCertificate> certificate() const override { return presented; }

  std::vector<mqtt::Bytes> sent;
  bool closed = false;
  std::optional<contract::ClientCertificate> presented;
};

// How a test moves its world: until a condition holds (false if it never
// did), and until nothing more is in flight.
struct Stepper {
  std::function<bool(std::function<bool()>)> until;
  std::function<void()> settle;
};

// What a client sends goes to its link on the link's strand; what the link
// sent back is read in order.
class LinkClient {
 public:
  LinkClient(boost::asio::io_context& io, Stepper stepper, broker::Delivery& delivery, contract::Retained& retained, contract::ClientIds& client_ids,
             contract::Authenticator& authenticator, dannan::Context& context, mqtt::Version version = mqtt::Version::v5, broker::Link::Limits limits = {},
             std::optional<contract::ClientCertificate> certificate = std::nullopt, broker::ClientRegistry* clients = nullptr)
      : _stepper(std::move(stepper)), _version(version), _strand(boost::asio::make_strand(io)), connection(std::make_shared<FakeConnection>()) {
    connection->presented = std::move(certificate);
    link = broker::Link::create(_strand, delivery, retained, client_ids, _seats, authenticator, context.time(), connection, context.logger("lir.link"), limits,
                                nullptr, clients);
  }

  void raw(mqtt::Bytes bytes) {
    boost::asio::post(_strand, [link = link, bytes = std::move(bytes)] { link->receive(bytes); });
  }
  void send(const mqtt::Packet& packet) { raw(mqtt::encode(packet, _version)); }

  // The next packet the link sent, moving the world until there is one.
  std::optional<mqtt::Packet> next() {
    if (!_stepper.until([&] { return connection->sent.size() > _read; })) return std::nullopt;
    return mqtt::decode(connection->sent[_read++], _version);
  }
  template <class T>
  T expect() {
    auto packet = next();
    EXPECT_TRUE(packet.has_value());
    if (!packet) return T{};
    const auto* out = std::get_if<T>(&*packet);
    EXPECT_NE(out, nullptr) << "packet type " << static_cast<int>(mqtt::type_of(*packet));
    return out ? *out : T{};
  }
  bool closes() {
    return _stepper.until([&] { return connection->closed; });
  }
  // Nothing more was sent once the world settles.
  bool quiet() {
    _stepper.settle();
    return connection->sent.size() == _read;
  }

  mqtt::Connack connect(mqtt::Connect connect = {}) {
    connect.version = _version;
    if (connect.client_id.empty() && _version == mqtt::Version::v3_1) connect.client_id = "c";
    send(connect);
    return expect<mqtt::Connack>();
  }
  mqtt::Suback subscribe(std::vector<std::string> filters, uint16_t packet_id = 1) {
    mqtt::Subscribe subscribe;
    subscribe.packet_id = packet_id;
    for (auto& filter : filters) subscribe.subscriptions.push_back({std::move(filter)});
    send(subscribe);
    return expect_suback();
  }
  // The SUBACK, after any PUBLISH the subscription matched first, which the
  // server may send before it (MQTT 5.0, 3.8.4); those are kept for
  // publishes().
  mqtt::Suback expect_suback() {
    for (;;) {
      auto packet = next();
      EXPECT_TRUE(packet.has_value());
      if (!packet) return {};
      if (auto* publish = std::get_if<mqtt::Publish>(&*packet)) {
        _early.push_back(std::move(*publish));
        continue;
      }
      const auto* out = std::get_if<mqtt::Suback>(&*packet);
      EXPECT_NE(out, nullptr) << "packet type " << static_cast<int>(mqtt::type_of(*packet));
      return out ? *out : mqtt::Suback{};
    }
  }
  // Each PUBLISH that arrives while the world settles.
  std::vector<mqtt::Publish> publishes() {
    _stepper.settle();
    std::vector<mqtt::Publish> out = std::move(_early);
    _early.clear();
    while (connection->sent.size() > _read) {
      auto packet = mqtt::decode(connection->sent[_read++], _version);
      if (auto* publish = std::get_if<mqtt::Publish>(&packet)) out.push_back(*publish);
    }
    return out;
  }

 private:
  Stepper _stepper;
  mqtt::Version _version;
  broker::Seats _seats{1};
  boost::asio::strand<boost::asio::io_context::executor_type> _strand;
  size_t _read = 0;
  std::vector<mqtt::Publish> _early;

 public:
  std::shared_ptr<FakeConnection> connection;
  std::shared_ptr<broker::Link> link;
};

}  // namespace lir::test
