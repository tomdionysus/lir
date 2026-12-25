//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

#include <boost/asio/any_io_executor.hpp>
#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "dannan/context.h"
#include "dannan/status/log.h"
#include "lir/broker/client_registry.h"
#include "lir/broker/delivery.h"
#include "lir/broker/seats.h"
#include "lir/contract/authenticator.h"
#include "lir/contract/client_ids.h"
#include "lir/contract/connection.h"
#include "lir/contract/retained.h"
#include "lir/mqtt/packet.h"
#include "lir/system/views.h"

// One client's protocol (the rewrite's design, "Connection"): fed the bytes
// its transport read, it answers through contract::Connection, and has no I/O
// of its own. What a cluster needs it takes from below: delivery is Dannan's
// channel (Delivery), time is the node's (dannan::Time). Until a noun ships,
// it says so in MQTT's own terms (the design, "What may be acknowledged"):
// Maximum QoS 0, no shared subscriptions or subscription identifiers, no
// wills, and a session that ends with its connection. Retained messages and
// which connection holds a client id are Dagda's register map, through
// contract::Retained and contract::ClientIds.
namespace lir::broker {

// The nearest 3.1 and 3.1.1 CONNACK return code for a 5.0 refusal.
uint8_t connack_code_3x(uint8_t reason) noexcept;

class Link : public std::enable_shared_from_this<Link> {
 public:
  struct Limits {
    // The largest packet taken from the client, told to it in a 5.0 CONNACK.
    uint32_t maximum_packet_size = 1024 * 1024;
    // How long a SUBACK waits for the cluster to hold a new subscription.
    std::chrono::milliseconds subscribe_deadline{5000};
    // How long it waits for any one peer within that (requirement 8). Past
    // it the peer is slow: the SUBACK goes without it.
    dannan::net::PeerBound subscribe_peer_bound{.per_peer = std::chrono::milliseconds(1000)};
    // The most topic aliases a 5.0 client may set on its connection, told
    // to it in CONNACK; 0: none.
    uint16_t topic_alias_maximum = 64;
    // How long a link waits for its CONNECT and any authentication exchange
    // before it closes the connection. A WebSocket handshake, which comes
    // before the link, has as long again.
    std::chrono::milliseconds connect_deadline{10000};
    // The most filters one client may hold; one past them is refused.
    size_t subscriptions = 1000;
  };

  // Everything runs on `strand`: every call here is made on it, and every
  // completion Link waits for is posted to it. `delivery`, `retained`,
  // `client_ids`, `seats`, `authenticator`, `time` and `views` outlive the
  // link. With `views`, a subscription to `$lir/` or `$dannan/` is answered from them,
  // and the link publishes its client's connection and disconnection
  // (TODO/2026-11-22-system-topics.md); without, neither. With `clients`,
  // which outlives it too, the link is entered there while it is connected.
  static std::shared_ptr<Link> create(boost::asio::any_io_executor strand, Delivery& delivery, contract::Retained& retained, contract::ClientIds& client_ids,
                                      Seats& seats, contract::Authenticator& authenticator, dannan::Time& time,
                                      std::shared_ptr<contract::Connection> connection, dannan::status::ScopedLogger logger, Limits limits,
                                      system::Views* views = nullptr, ClientRegistry* clients = nullptr);
  Link(const Link&) = delete;
  Link& operator=(const Link&) = delete;

  // Bytes the transport read, in order. Waits on nothing.
  void receive(std::span<const uint8_t> bytes);
  // The transport ended: the link drops what it holds. Idempotent.
  void closed();
  // Ends a connected client's connection as the server's act: DISCONNECT with
  // `reason` in 5.0, then the close. False when it is not connected.
  bool end(uint8_t reason, const std::string& why);

  bool connected() const noexcept { return _state == State::connected; }
  const std::string& client_id() const noexcept { return _client_id; }
  // Each filter granted and still held, in order of its bytes.
  std::vector<contract::ClientFilter> subscriptions() const;

 private:
  // `claiming`: accepted, its client id being claimed before the CONNACK;
  // what the client sends meanwhile waits in the input, unread.
  enum class State { awaiting_connect, authenticating, claiming, connected, closed };

  // One read of a filter's retained messages, as Retain Handling asked for
  // it: begun once the cluster holds the filter, and gone when it ends, when
  // the filter is dropped or when the link closes, which ends the read
  // itself (contract::Retained, `wanted`).
  struct RetainedRead {
    std::shared_ptr<const void> wanted = std::make_shared<int>();
    // No page has come yet, so no SUBACK may grant the filter.
    bool awaited = true;
    // Topics a live publish with RETAIN 1 was sent for meanwhile: what the
    // read finds for them may be older, and is not sent.
    std::set<std::string, std::less<>> settled;
  };
  // One filter this connection holds. `delivery` is Delivery's id, `token`
  // this link's, so a late answer for a filter since dropped is told apart;
  // `held` once the cluster holds it. The SUBACKs waiting (SUBACK, filter
  // index) are answered once it is held and no read is awaited.
  struct Held {
    uint64_t delivery = 0;
    // The views' subscription, for a system filter; zero for none.
    uint64_t view = 0;
    uint64_t token = 0;
    mqtt::Subscription options;
    bool held = false;
    // A SUBACK has granted it.
    bool granted = false;
    std::vector<std::pair<uint64_t, size_t>> waiting;
    std::map<uint64_t, RetainedRead> reads;
  };
  // A SUBACK not yet sent: one reason per filter, and how many still wait.
  struct PendingSuback {
    uint16_t packet_id = 0;
    std::vector<uint8_t> reasons;
    size_t outstanding = 0;
  };

  Link(boost::asio::any_io_executor strand, Delivery& delivery, contract::Retained& retained, contract::ClientIds& client_ids, Seats& seats,
       contract::Authenticator& authenticator, dannan::Time& time, std::shared_ptr<contract::Connection> connection, dannan::status::ScopedLogger logger,
       Limits limits, system::Views* views, ClientRegistry* clients);

  void handle(const mqtt::Packet& packet);
  void on_connect(const mqtt::Connect& connect);
  void on_auth(const mqtt::Auth& auth);
  void decided(const contract::AuthDecision& decision);
  void accept(std::shared_ptr<const contract::Grant> grant, std::optional<mqtt::Bytes> data);
  // The client id's claim came to `claim`: the CONNACK, then what waited.
  void claimed(contract::ClientIds::Claim claim, std::shared_ptr<const contract::Grant> grant, std::optional<mqtt::Bytes> data);
  void refuse_connect(uint8_t reason);
  void on_subscribe(const mqtt::Subscribe& subscribe);
  void on_held(uint64_t token, const std::string& filter, const dannan::membership::Pushed& pushed);
  void answer(uint64_t suback, size_t index, uint8_t reason);
  void on_unsubscribe(const mqtt::Unsubscribe& unsubscribe);
  void on_publish(const mqtt::Publish& publish);
  void on_disconnect(const mqtt::Disconnect& disconnect);
  void deliver(uint64_t token, const std::string& filter, const mqtt::Publish& publish, const std::string& publisher);
  // Reads the filter's retained messages: the read `id` of its `reads`.
  void begin_read(const std::string& filter, uint64_t token, uint64_t id);
  // A page of them: the first is what the SUBACK waited for, and what a page
  // holds is sent with RETAIN 1.
  void on_retained(uint64_t token, const std::string& filter, uint64_t id, contract::Retained::Page page);
  // Grants the filter to the SUBACKs waiting on it, if nothing is awaited.
  void grant(Held& held);
  // A view's state or change, or a roster event, for a system filter.
  void deliver_view(uint64_t token, const std::string& filter, const mqtt::Publish& publish);
  // The views' current state under `filter`, as Retain Handling allows.
  void send_views(uint64_t token, const std::string& filter);
  // `$lir/clients/<what>` on the channel, from this node.
  void announce(const std::string& what, std::optional<uint8_t> code, const std::string& why);
  // `_granted` has changed by one, up or down.
  void count_granted(bool up);
  // Drops a filter, answering the SUBACKs still waiting on it with `reason`.
  void drop(std::map<std::string, Held>::iterator it, uint8_t reason);

  void send(const mqtt::Packet& packet);
  // A 5.0 DISCONNECT with `reason`, then close; a 3.x connection just closes.
  void fail(uint8_t reason, const std::string& why);
  void close();

  void arm_keep_alive();
  void check_keep_alive();
  void arm_expiry();
  // Runs `fn` on the strand after `delay`, while the link lives.
  void after(std::chrono::milliseconds delay, std::function<void(Link&)> fn);

  boost::asio::any_io_executor _strand;
  Delivery& _delivery;
  contract::Retained& _retained;
  contract::ClientIds& _client_ids;
  Seats& _seats;
  contract::Authenticator& _authenticator;
  dannan::Time& _time;
  std::shared_ptr<contract::Connection> _connection;
  dannan::status::ScopedLogger _logger;
  Limits _limits;
  system::Views* _views;
  ClientRegistry* _clients;

  // All below: the strand's.
  State _state = State::awaiting_connect;
  mqtt::Bytes _input;
  mqtt::Version _version = mqtt::Version::v5;
  std::string _client_id;
  // The client id's claim, released when the connection ends; zero for none.
  uint64_t _claim = 0;
  // The connection's name in `_clients`, and how many filters are granted.
  std::string _registered;
  size_t _granted = 0;
  // Whether it holds one of the node's seats, given back as it closes.
  bool _seated = false;
  contract::Peer _peer;
  std::optional<mqtt::Connect> _connect;
  std::shared_ptr<const contract::Grant> _grant;
  uint64_t _grant_generation = 0;
  std::optional<uint32_t> _client_maximum_packet_size;
  std::chrono::milliseconds _keep_alive{0};
  dannan::contract::TimePoint _last_heard{};
  std::map<std::string, Held> _filters;
  // The client's topic aliases, this connection's only.
  std::map<uint16_t, std::string> _aliases;
  std::map<uint64_t, PendingSuback> _subacks;
  // Set at the CONNACK that accepted it: a disconnection is announced only
  // for a connection that was. And how the connection ended, for that.
  bool _announced = false;
  std::optional<uint8_t> _end_reason;
  std::string _end_why;
  uint64_t _next_suback = 1;
  uint64_t _next_token = 1;
  uint64_t _next_read = 1;
};

}  // namespace lir::broker
