# Changelog

## Unreleased

- Retained messages: the broker keeps them in Dagda's register space
  `lir/retained` (a payload past a register's bound as an object the
  register names), sends them on SUBSCRIBE by Retain Handling, honours
  Retain As Published and Message Expiry. When some cannot be read the
  subscription is still granted, what the node holds is sent, and the rest
  follows once it can be read; the node logs what is missing. After a split the later
  write wins on every node. Built on Dagda 0.8.6 (`libdagda0.8.6`), held at
  that release.
- Retained messages and client ids are asked to be held by a majority of the
  cluster's members, those down or cut off included until they are retired. A node cut off from the others still takes both, and logs
  that they are kept and not yet safe, and when they are.
- One connection is served per client id across the cluster: a second CONNECT
  with it, on any node, ends the first. The ids in use are kept in Dagda's
  register space `lir/clients` (`client_ids.*`, `lir-node(1)`), written once
  and removed when the connection ends, so after a split of any length the
  later connection stands.
- `lir-node` stays up while its store cannot open Lir's spaces and tries
  again, where it stopped after 30 s. It is `not_ready`, logs what it waits
  for, and refuses every CONNECT as Server unavailable meanwhile.
- Limits on what clients can take from a node: `mqtt.connections` (10000),
  `mqtt.subscriptions` (1000 a client) and `mqtt.connect_deadline` (10 s). A
  slow reader is closed at 4 MiB waiting over WebSocket too.
- A SUBACK waits at most 1 s for any one node that does not answer, and goes
  without it, where it waited 5 s and refused the filter.
- The node's key custody can be loaded from a systemd credential.
- Built on Dannan 0.15.0: the cluster's handshake, identities and TLS are
  post-quantum. `mqtts` and `wss` prefer X25519MLKEM768 and ML-DSA-65, and
  allow classical key exchange and certificates with a warning at each use;
  `tls.relaxations.mqtt.certificate.refuse`, `.groups.refuse` and
  `.client_certificate.refuse` refuse them.
- `lir::client` (breaking): `Tls` takes a required `tuning`, and an
  `environment` when `trust` is empty. Dannan's process-wide clock and sinks
  are gone, so a program makes its own.
- The admin API, on a listener of its own (`admin.*`, `lir-node(1)`): the
  cluster and its nodes, the connected clients and the retained messages, and
  the page and console module that show them, with how many writes of each
  node are kept and not yet safe. It is called with a configured
  token (`admin.tokens`) or, on the node's own page, a password
  (`admin.users`).
- The service units (`lir.service`, and the standing cluster's
  `lir-node.service`) start after `time-sync.target` and want it, so a node
  does not judge expiry and leases by a clock not yet set.

## 0.2.1

No change to `lir::mqtt` or `lir::client`'s code or API.

- Built on Dannan 0.14.1 (`libdannan0.14`), and with it the stack's Boost
  1.92.0. Dannan is always linked as the installed package (or a prefix),
  never fetched or copied in: `LIR_SYSTEM_DANNAN`, `LIR_DANNAN_TAG` and the
  fetch are gone, and `LIR_DANNAN_VERSION` names the release.
- Lir no longer names OpenSSL or Boost itself: both come with Dannan.
- Packages for arm64 only, built on the build nodes; the hosted CI, CodeQL,
  Dependabot and Codecov are removed.

## 0.2.0

**The broker is still not functional:** this release adds the client the
stack's projects publish and subscribe with, and nothing that serves
clients.

- `lir::client`, the contract's MQTT client (`lir/client/client.h`): MQTT
  5.0 or 3.1.1 over TCP or TLS on Dannan's connector, a client certificate
  optional; Lir's nodes found in Dannan's roster by their `lir` advert and
  tried in turn, then Dannan's backoff with jitter; a password asked at
  every connect; QoS 0 and 1, QoS 1 sent again with DUP after a reconnect
  that kept the session; a will; wildcard subscriptions subscribed again
  when the broker kept no session; the broker's CONNACK limits honoured;
  every callback posted to the caller's executor, and time injected.
- Debian package `liblir-client0.2`; the codec's is now `liblir-mqtt0.2`.
- Built on Dannan 0.10.2 (`libdannan0.10`); `lir::mqtt`'s UTF-8 check is
  Dannan's.
- The fuzz targets register with Dannan's fuzz harness, and the test
  binary smokes each one on every run.

## 0.1.0

The first release of the rewrite. **The broker is not yet functional:** this
release is the MQTT codec the stack's projects link, and nothing that serves
clients.

- `lir::mqtt`: every control packet of MQTT 5.0, 3.1.1 and 3.1, encoded and
  decoded, with every MUST the specification states about a packet's own
  bytes checked on both sides; MQTT 5.0 properties checked against the packet
  that carries them; the fixed header framed from a stream before the body
  has to be held.
- Topic names, topic filters, shared subscriptions (`$share/<group>/<filter>`)
  and matching, the `$` rule included; `covers` for checking a subscription
  against a granted filter.
- Tested against the specification's statements by identifier and against a
  real MQTT client (the mosquitto command-line clients); three libFuzzer
  targets (packets, properties, topics) under ASan and UBSan.
- Debian packages for trixie on x86-64 and arm64: `liblir-mqtt0.1` and
  `liblir-dev`, with a CMake package (`find_package(lir)`, `lir::mqtt`).
- The contract other systems build against, `docs/contract.md`, kept from the
  first Lir.
