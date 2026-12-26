# Changelog

## Unreleased

- Retained messages: the broker keeps them in Dagda's register space
  `lir/retained` (a payload past a register's bound as an object the
  register names), sends them on SUBSCRIBE by Retain Handling, honours
  Retain As Published and Message Expiry, and refuses the filter, or closes
  the connection part way, when they cannot be read. After a split the later
  write wins on every node. Built on Dagda 0.8.6 (`libdagda0.8.6`), held at
  that release.
- Retained messages and client ids are asked to be held by a majority of the
  cluster's members, those down or cut off included until they are retired. A node cut off from the others still takes both, and logs
  that they are kept and not yet safe, and when they are.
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
  (`admin.users`). A node built with the Lugh plugin also takes the access
  tokens its issuers give for `lir`, the Tir Admin console's among them.
- With the Lugh plugin, a node logs when an issuer's keys cannot be read, with
  the reason, and when they are read again; and it lets go of Lugh's client
  before its io context ends, as that client requires. It ended in the wrong
  order before.
- With the Lugh plugin, a classical certificate or key exchange of an issuer is
  allowed with a warning, or refused by `tls.relaxations.lugh.certificate.refuse`
  and `tls.relaxations.lugh.groups.refuse`. An issuer with RSA anywhere in its
  chain is refused.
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
