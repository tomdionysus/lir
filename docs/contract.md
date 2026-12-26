# Lir - The Contract Kept Through the Rewrite

The maintainer, 2026-11-20: Lir is rewritten from scratch, and its existing contract is
stored, because other systems use it. This file is that contract: what the
rewrite must still provide, so that nothing built on Lir breaks. The code it
was taken from is `develop` at `e809114`; nothing else of that code binds the
rewrite.

The headers named below are kept verbatim under
[`contract-v1/`](contract-v1/), at the paths they had, as the reference. They
are not compiled. Where the rewrite changes one, it says so here first, and
the systems that use it are told before it lands.

## Who uses it

| System | Uses | Pinned at |
|---|---|---|
| Louhi | `lir::client` and the `lir::mqtt` types it exposes, fetched with `LIR_BUILD_SERVER=OFF` (`../louhi/CMakeLists.txt:75-82`, `louhi/events/lir.cpp`) | `e40dd2e` |
| Lugh | Its principal-events publisher is to use `lir::client` (`ACTIVE.md`, "Owed to others"); its topic-scope grammar for Lir (`lugh/scopes/topic_scope.h`) | not yet linked |
| Mimir | Its Lugh plugin is to use `lir::client` (named in Mimir's design only) | not yet linked |
| Lugh's `lugh_client` | `lir::mqtt`'s topic grammar (`topic.h`: validity, matching, coverage, shared filters) for its topic-scope checks; one copy, settled by the stack on 2026-11-20 (placement item 58) | to come |
| The Lugh plugin (in Lir) | `lir::contract::Authenticator`, `Grant`, `Peer` | in tree |
| Any MQTT client, the claim board's included | The wire, the transports, the token as password, the system topics | - |

A pinned commit keeps building whatever the rewrite does; the contract binds
what those systems get when they next move their pin.

## 1. The client library, `lir::client`

[`contract-v1/lir/client/client.h`](contract-v1/lir/client/client.h), whole:
`Client` (`start`, `stop`, `publish`, `subscribe`, `unsubscribe`,
`on_state`), `ClientConfig`, `Tls`, `Message`, `Outcome`,
`SubscribeOutcome`, `ConnectionState`, `StateChange`, `SubscriptionId`.

What it promises, as its header states: MQTT 5.0 or 3.1.1 over TCP or TLS; a
password asked at every CONNECT (a fresh Lugh token); QoS 0 and 1 publish and
receive; retained publish; a will; wildcard subscribe kept across
reconnects; reconnect with jittered backoff; finding Lir's nodes in the
process's Dannan roster by the `lir` advert and their `lir.endpoints`, or a
fixed host and port without Dannan. Thread-safe, every callback posted to
the client's strand, in order. Since then, for Dannan 0.15.0, `Tls` also
takes the caller's `tuning` (the Suite's TLS algorithms, and a named
relaxation for each classical one a broker needs), which is required, and
the `environment` the system's trust store is found through, required with
an empty `trust`. Owed on request: QoS 2, topic aliases, user
properties.

## 2. The MQTT types the client exposes, `lir::mqtt`

`client.h` and `authenticator.h` name `mqtt::Bytes`, `mqtt::QoS`,
`mqtt::Version`, the reason-code constants (`mqtt::reason::*`) and
`mqtt::Connect` with its `Properties`. Louhi names `lir::mqtt::Bytes` and
`lir::mqtt::QoS` directly. Kept as declared in
[`packet.h`](contract-v1/lir/mqtt/packet.h),
[`properties.h`](contract-v1/lir/mqtt/properties.h) and
[`wire.h`](contract-v1/lir/mqtt/wire.h); `topic.h` is kept for reference
(topic validation and matching, which a client of the library may call).
The codec behind them is rewritten.

## 3. The build a consumer sees

- CMake targets `lir::mqtt` and `lir::client`; option `LIR_BUILD_SERVER`,
  which off builds only those two (Louhi forces it off). `lir::mqtt`
  builds alone on Dannan and nothing else, which `lugh_client` relies on.
- Dannan is taken from the consumer when it already has `dannan::dannan`
  (one Dannan a process), else fetched at Lir's pinned tag.
- Headers included from the repository root as `lir/client/client.h`,
  `lir/mqtt/packet.h`.

## 4. The authentication plug-in, `lir::contract`

[`authenticator.h`](contract-v1/lir/contract/authenticator.h): `Grant`
(`may_publish`, `may_subscribe`, `expires`), `Unrestricted`, `Nothing`,
`AuthDecision` (accept, refuse, challenge), `Peer`, `Authenticator`
(`connect`, `auth`), `AllowAll`. Authentication is pluggable (decided
2026-11-04); token verification stays Lugh's (`lugh_client`), through the
optional Lugh plugin.
[`connection.h`](contract-v1/lir/contract/connection.h) (`Connection`,
`ClientCertificate`) is the transport seam under a client, kept as a
reference, not a promise to others.

## 5. What a node says in Dannan's roster

[`endpoints.h`](contract-v1/lir/contract/endpoints.h): every Lir node
advertises `lir` (empty value) and `lir.endpoints`, the transports it serves
as `tcp=host:port;tls=host:port` (also `ws`, `wss`). `lir::client` finds Lir
by these; Dannan's roster is the one list of Lir's nodes (the maintainer, 2026-11-15).

## 6. What a client of the broker sees

- **The wire:** MQTT 5.0, 3.1.1 and 3.1, over TCP, TLS, WebSocket and
  secure WebSocket (subprotocols `mqtt`, `mqttv3.1`). MQTT-SN 1.2 over UDP
  and DTLS. What "supports MQTT" means is
  [`conformance.md`](conformance.md).
- **Limits**, each a node's setting and each in its `$lir/nodes/<id>`
  (`limits`): `connections`, the clients served at once over all its
  listeners (10000 unless set), past which a CONNECT is answered 0x97 (3.x: return code 3), a
  client reconnecting while its old connection still counts included;
  `subscriptions`, the topic filters one client holds (1000 unless set), past
  which a filter is
  answered 0x97 (3.1.1: 0x80; 3.1 has no failure code, so the connection is
  closed) and replacing one already held is not; `maximum_packet_size`. A
  connection not accepted within the connect deadline (10 s, and as long
  before it for a WebSocket handshake) is closed, and so is a reader with
  more than 4 MiB waiting for it, over every transport.
- **Signing in:** a Lugh access token as the CONNECT password, or by the
  MQTT 5 authentication method, when the Lugh plugin is on; anonymous
  clients refused unless a node allows them, then held to configured
  publish, retain and subscribe topic filters (the maintainer,
  2026-11-22).
- **Topic scopes**, the grammar the maintainer decided on 2026-11-04
  (`../lugh/TODO/2026-11-04-oauth.md`, "Topic scopes, for Lir"):
  `"lir:" ("pub" | "sub" | "retain") ":" percent-encoded MQTT filter`.
  `pub` is a PUBLISH without the retain flag to a topic the filter
  matches; `retain` is one with it, and does not imply `pub`; `sub` is a
  SUBSCRIBE whose filter the granted one covers, the filter inside
  `$share/<g>/` for a shared one. Each level is decoded on its own, so an
  encoded `/` makes no level boundary. A level that is exactly `{sub}` is
  the token's subject.
- **The system topics**, JSON, subscribe-only for clients: `$lir/nodes/<id>`
  and `$dannan/nodes/<id>` (retained, each node its own), `$lir/cluster`
  (retained), `$lir/clients/connected` and `/disconnected` (events),
  `$dannan/roster/joined`, `/left`, `/changed` (events). Each view is
  rendered by the subscriber's own node from Dannan's roster and adverts,
  and every payload says which node rendered it ("from"); a connection
  event is published by the node that saw it. No node publishes for
  another (`TODO/2026-11-22-system-topics.md`, built on `develop`). The
  views sent at SUBSCRIBE carry RETAIN 1 though Lir stores nothing for
  them. A node stopped cleanly withdraws its figures first, so its
  `$lir/nodes/<id>` empties and `$lir/cluster` stops counting it once peers
  hear that. `$dannan/nodes/<id>` empties, and `$dannan/roster/left` is sent,
  only when the node has been unheard for Dannan's active window (30 s by
  default), as after a crash; a crashed node's figures stay as long. No topic
  says that a node is stopping, or tells a clean stop from a crash.
- **Delivery**, at QoS 0, which is all the broker serves yet: at most once,
  and in order from any one node. No order holds between messages published
  on different nodes. Nothing is replayed: a message is lost to a node that
  has no open route or whose route is busy, and one over 64 KiB is sent to
  another node only while nothing else waits on that route. What is on its
  way when a node dies is lost, and during a split each side serves its own
  clients. Once a SUBACK grants a filter, every node known as a member has
  taken the interest, so a publish made after it on any of them is sent to
  that subscriber's node. The exception is a node too slow to answer within
  1 s: a publish made there is sent once the interest reaches it, by its next
  heartbeat at the latest.
- **A write no majority holds yet.** A retained message and a client id's
  claim are each asked to be held by a majority of the cluster's members,
  those down or cut off included until an operator retires them; so in a
  cluster of two, neither is safe while one node is away. On a node cut off
  from the others they are taken all the same: the message is kept and served there, and the CONNECT is
  accepted. Neither is safe until the others have it: if that node is lost
  for good first, so is the write. The node's log says when it starts to
  keep such writes and when they are safe; no client is told, and a node
  restarted in between does not say it again. After the
  split the others fetch them, the later retained message stands, and the
  later claim of a client id ends the earlier connection, however long the
  split lasted: a claim is written once, and removed when its connection
  ends. A retained
  payload past 64 KiB is safe when its message is and a majority of the
  nodes that are to keep the payload have it.
- **Limits.** Each is told to the client where MQTT has a way to tell it:
  - a packet from a client, 1 MiB (`mqtt.maximum_packet_size`);
  - topic aliases on a connection, 64 (`mqtt.topic_alias_maximum`);
  - a topic name, 4096 bytes (Dannan's bound); past it the connection ends;
  - a client id, 8192 bytes; past it CONNACK 0x85 (3.1.1: return code 2);
  - CONNECTs waiting on a node for their client ids to be claimed, 3000, or
    2 MiB of client ids with 32 bytes added to each
    (`client_ids.claims_waiting`, `client_ids.bytes_waiting`); past either,
    CONNACK 0x89, Server busy (3.1.1: return code 3), at once. Trying again
    later is right. One that waits 5 s for its turn, or whose commit does not
    finish in another 5 s, is told 0x88, Server unavailable (return code 3).
    So is every CONNECT on a node whose store has not opened Lir's spaces yet,
    as on one that waits to be founded;
  - bytes waiting for a slow reader, 4 MiB over every transport; past it the
    connection is closed;
  - a SUBACK waits up to 5 s for the other nodes, and at most 1 s for any one
    that was sent the interest and has not answered, which it then goes
    without. A filter that could not be sent to a node in time is refused;
  - it then waits for the first of the filter's retained messages to be read,
    tried 3 times, 500 ms apart, each call into the store within 5 s. If they
    cannot be read by then the filter is granted all the same. What can be
    read is sent, and the rest follows once it can be, as it is by then: the
    node logs that some are missing and tries again, at most 30 s apart, until
    it has them all or the filter or the connection is gone. A client is not
    told that some are missing. Those that come late are out of topic order. A
    SUBSCRIBE to the same filter that asks for them again starts over.

  **Restoring a node's state from a backup** is Dagda's guide's subject
  (`docs/guide/restore.md` there). Two things can still go wrong:
  - A node whose files show that they were copied back loses no commits. A
    file system snapshot, a whole machine put back, and a backup from before
    Dagda 0.9.0 do not show it. Retained messages and client id claims can
    then be lost, on every node, unless an empty file named
    `author-chain-broken` is put in each space's directory under the store's
    `heads/` before the node's first start.
  - A retained message cleared more than 30 days ago can come back, if the
    node holds writes the others never saw. A node that was off, or cut off,
    that long can do this too.

  A plain restart does neither. A node that has lost its state starts empty.

  The tests run clusters of one to five simulated nodes.
- **The operator's side** (the `lir-node` command line, `config.yaml`, the
  HTTP API, the rules engine, MQTT-SN's predefined topics as retained
  messages under `$lir/mqttsn/topics/`) is described in the old README at
  `e809114`. It is Lir's product, built again from the design's sections
  (`TODO/archive/2026-11-04-lir-sections.md`), and not a contract with another
  system.

## 7. The HTTP endpoints the claim board uses

The development cluster's claim board talks to Lir over HTTP, so these are
kept, same paths and semantics, rebuilt on Dannan's HTTP core (the maintainer,
2026-11-20, Q1):
- `POST /publish?topic=&qos=&retain=`: the body is the payload; an empty
  body with `retain=1` clears that retained topic.
- `GET /retained?filter=`: a JSON array of `{topic, qos, retain, payload}`,
  with `payload_hex` in place of `payload` when the payload is not UTF-8.
- `GET /subscribe?filter=`: Server-Sent Events, one event per message.
