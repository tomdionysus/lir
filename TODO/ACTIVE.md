# Lir - Active Work

Last updated: 2026-12-02. `COMPLETED.md` is the record of what landed;
what this file said before is in its history.

## The goal

The maintainer, 2026-11-03 night: "It must expose a MQTT interface and support all MQTT
functionality. But, it needs to be distributed, multimaster, clustered, using
Dannan as the network layer."

- All of MQTT 3.1, 3.1.1 and 5.0. A feature left out is a finding.
- Any node accepts any client operation. Both sides of a split serve, and
  merge after.
- Dannan is the network layer. What Lir persists lives in Dagda.

## Built on Dannan

The premise is [`2026-11-19-premise-and-audit.md`](2026-11-19-premise-and-audit.md);
the design being built is [`2026-11-20-rewrite-design.md`](2026-11-20-rewrite-design.md).
In short (the maintainer, 2026-11-19 and 20):

- Lir is built on Dannan, not a system of its own that uses Dannan. Dannan
  is the distributed system; Lir is MQTT expressed in Dannan's nouns, and
  Dagda's for what persists.
- The question for every piece is "which Dannan or Dagda noun is this?" A
  piece that is Lir's own mechanism is wrong by construction.
- A gap is never Lir's to fill: it is a need for Dannan or Dagda, and Lir
  waits. No interim.
- Lir has no kind of node that Dannan does not have. Dannan has no special
  nodes. There is no single-node Lir: one node is a cluster of one.
- Nothing acknowledges a guarantee it does not have. The cluster is never
  stopped as a whole to change it.

## Resume here

**Handoff (2026-12-02, afternoon, before a /clear).** `develop` is clean
and pushed. Two feature branches, local only, stacked:

- `feature/retained` (`c6f0e1d`, on `develop` at `7b3d9a2`): retained
  messages on Dagda's register map, done. Dannan 0.13.0 and Dagda
  `ddd5d0e` (its pushed `feature/audit-bugs`, 0.5.1's fixes); release
  build and suite 306 of 306. Waits only on Dagda tagging 0.5.1.
- `feature/client-ids` (`525f7f2`, on `feature/retained`): one
  connection per client id, by
  [`2026-12-02-client-ids.md`](2026-12-02-client-ids.md), written and
  in its first test run. `contract::ClientIds`, `broker::ClientIdSpace`
  (space `lir/clients`, a watch and `changed()`, the hourly batched
  refresh, a re-claim when absent), Link's `claiming` state (bytes held
  until the CONNACK, 0x8E on a takeover, 0x88 when no register is
  written), the settings `client_ids.refresh` and `.expiry`, and 11
  tests plus 2 settings tests. Still to do on the branch: whatever the
  run finds; then the README, man page and example config for the two
  settings; then `docs/conformance.md` (5.0 [MQTT-3.1.4-3], 3.1.1
  [MQTT-3.1.4-2]).

When Dagda tags 0.5.1 (Dagda tells this session; its `main` and
`develop` were at `9f72886` on 2026-12-02, untagged): rebase
`feature/retained` onto `develop`, pin `LIR_DAGDA_TAG` to `0.5.1`
(`tools/ci.sh` reads only an `x.y.z` pin), build and run the suite once,
squash-merge it; then the same for `feature/client-ids`. The Lugh plugin
moves to Dannan 0.13.0 only with a Lugh release on it (Lugh 0.7.0 is on
0.12.4, and its decoders would run lenient under 0.13.0); until then
neither branch's plugin build is run.

Node-a's missing memory controller is with the maintainer, through the
coordinator.

**Where it stands (2026-12-02).**
- `develop` (Dannan `0.12.4`, Lugh `0.7.0`, no Dagda): the broker, step 2
  of the design. One client's protocol (`lir::broker::Link`) over Dannan's
  streams (`lir::edge`), every node alike (`lir::edge::Server`); QoS 0
  across nodes on Dannan's ordered delivery; wildcards, subscription
  options, topic aliases, keep-alive, enhanced authentication; MQTT over
  TCP, TLS and WebSocket; anonymous clients by filter; the optional Lugh
  plugin; the system topics; `lir-node` on Dannan's node-program helper,
  its listeners named as the stack's (`mqtt`, `mqtts`, `ws`, `wss`),
  packaged as `lir`. Its limits, in MQTT's own terms until Dagda's nouns
  are in: Maximum QoS 0, Retain Available 0, every will refused, session
  expiry answered as 0.
  - Last suite on `develop` (2026-12-02, Dannan 0.12.4): release 283 of
    283, 6 disabled (AthenaSIP's scenario); with the Lugh plugin 289 of
    289 before the channel-bound fix. Last full matrix (Dannan 0.12.0,
    2026-11-24): ASan and UBSan, TSan 281 of 281 each; coverage 98.0% of
    lines (2026-11-23). Conformance: 128 of 5.0's 252 statements proven
    (139 with retained).
- `main` and tag `0.2.0`: `lir::mqtt` and `lir::client`. Its packages and
  `0.1.0`'s are staged in `../tomcully-apt/incoming/lir/` for the
  maintainer to publish.
- The standing cluster that carries the claim board runs the old code
  (`4762186`, Dannan 0.9.2) on four build nodes, majority 3 of 4. Moving
  the board onto current code needs retained messages and its HTTP
  endpoints (`docs/contract.md`, section 7) on Dannan 0.13.0's HTTP core.
  Every restart of that cluster needs the maintainer's word
  (`deploy/test-cluster/README.md`).

**Owed: nothing.** Carried into the work: the board's SSE handler ends its
own streams at shutdown (Dannan's `Server::stop` waits for them); the
dashboard's web UI takes react-router 7.18.7 and Vitest 4.1.12 with
`@vitest/browser-playwright`.

**Next, in this order.**
1. Retained messages: done on `feature/retained`; merge at Dagda 0.5.1.
2. One connection per client id: on `feature/client-ids`; merge after 1.
3. Wills, on Dagda 0.6.0's leases (`release`, `take_over`, contract 6,
   pushed on Dagda's `feature/lease-release`, `c538d89`: a Lir branch may
   build on it, and merges only once 0.6.0 is tagged): a lease per will,
   released when its connection ends cleanly, taken over by the
   newcomer's node, and taken after a silent holder at Dannan's
   `dead_after` plus the window Lir passes to `acquire`. A design note
   first. Open: whether `dead_after` is short enough for a will's timing;
   if not, it is a Dannan option to ask for.
4. AthenaSIP's liveness scenario passes (`lir/test/scenario_liveness_test.cpp`,
   disabled until 1 to 3), then release `0.3.0` on the maintainer's word,
   and word to Louhi and AthenaSIP. 0.3.0 waits on Dagda 0.6.0; Louhi and
   AthenaSIP are told so once Dagda says when.
5. The status and admin dashboard on `@lugh/admin-ui` (Lugh 0.6.0 or
   later) and Dannan 0.13.0's HTTP core (the maintainer: after client
   ids).
6. `lir-node`'s retire command on the current code, asked of Dannan
   (2026-11-25): whether the node-program helper should offer one for
   every program.
7. The later pieces: shared subscriptions on Dannan's placement, Server
   Reference, MQTT-SN, the rules engine, history; sessions, QoS 1 and 2
   as Dagda ships caught-up (D1, D2) and the log (D9).

## How work is done

- Before a design or a question to the maintainer, name the Dannan or
  Dagda noun each part is built on. A missing noun means wait and tell that
  project. Never offer the maintainer an option that is Lir's own
  mechanism. Say "I don't know" when that is the answer.
- No builds or test runs on the workstation: the build nodes only, in
  `/root/lir-work`, at no more `-j` than the cores claimed, under
  `nice 19`. Claim one step at a time, alone, and confirm the claim before
  starting the job; release it the moment the step ends.
- No node is preferred (the maintainer, 2026-11-23): a job takes whichever
  build node has the cores free now, the tree synced there and built from
  scratch if need be. A missing tool or -dev package is installed there
  (one core claimed, `nice -n 19 apt-get install -y`, a board note naming
  it and the node). A wait names every node (`claim-board wait --any`).
  Set `LIR_DANNAN_REPOSITORY` to Dannan's GitHub URL on a build node.
- Features land on `develop` as one squash commit each, from a
  `feature/<name>` branch (the maintainer, 2026-11-20). Test once; a test
  is repeated only for a stated reason, and never more than 10 times
  (the maintainer, 2026-12-01: no `--gtest_repeat` over 10, no loops of
  runs). A suspected flake is found by reading the code and making its
  cause deterministic (injected time, explicit ordering, a forced
  interleaving), never by running it until it fails. No flaky test is
  tolerated.
  A branch, a merge and a patch release get a release build and the test
  suite on the build nodes; hosted CI runs their sanitizers, unwatched.
  The full matrix (ASan and UBSan, TSan, fuzzing, coverage, tidy,
  packages) runs once, for an `x.y.0` release; a finding there is rerun
  by the configuration that found it until it is fixed. Sanitizers
  otherwise only to hunt a bug nothing else pins (the maintainer,
  2026-12-01). Long jobs run in the background with one wake-up at the
  end: no tailing logs, polling or watching CI.
- Dannan and Dagda are moved to only at their minor releases, or for a fix
  Lir needs that a patch carries (the maintainer, 2026-12-01). A test is never deleted unless the
  code it tests leaves Lir; the record says so when it does.
- Every dependency repin reads that release's changelog against Lir's
  code first, and its commit says what changed and what was kept.
- A feature branch may build on another project's pushed develop to start
  early; nothing merges onto `develop` until it is on a tag. Never on
  another project's local, unpushed branch.
- Versions are written in full, `x.y.z`, everywhere.
- Nothing tracked names the development setup: no hosts, addresses, user
  paths, session or hardware names, and "the maintainer" for him outside
  copyright. The real values are in the gitignored `CLAUDE.local.md`.
- A problem in Dannan, Dagda or Lugh goes to that project's session. Lir
  does not investigate or patch their code.
- The stack negotiates through the coordinating session ("Lir Development
  Cluster"). Only what the group cannot settle goes to the maintainer, as
  interactive questions with a recommendation.
- Releases (the maintainer, 2026-11-20): the docs rationalised and the
  README about installation and use; the Debian packages built; for an
  `x.y.0`, the full matrix once; then tag `x.y.z`, merge to `main` and
  push, on his word. Packages are built by hosted CI from the tag (`gh
  workflow run CI --ref develop -f ref=<tag>`) and staged in
  `../tomcully-apt/incoming/lir/<tag>/` for him.
- Report findings before fixing.

## What waits, and on whom

- **Dagda 0.5.1** (no date; Dagda tells this session): the release on
  Dannan 0.13.0 that both feature branches merge at. Lir is on Dannan
  0.13.0 already on those branches (read against its "Adopting 0.13.0":
  nothing in Lir's code changed but `Pushed::slow` logged). Taken with it,
  not yet used: the HTTP core (the dashboard, HTTP publish, the board's
  endpoints; SSE is a streamed answer whose handler ends it at shutdown)
  and the DNS client (lir::client's `host` mode dials through the
  connector, which moves onto it).
- **Lugh, a release on Dannan 0.13.0:** the plugin's move to 0.13.0.
- **Dannan 0.14.0** (mid-December): atomic commit across names (guarded
  publish), and the stack's move to Boost 1.92.0 as Dannan's own package,
  which Lir's build, CI and the build nodes take at that repin.
- **Dannan, unscheduled (after 0.15.0, its SSH listener):** selective
  channel interest (its item 31, Lir's ask: interest that stays selective
  at 50,000 filters a node), and DTLS and UDP for `dannan::listen` (the
  MQTT-SN DTLS gateway).
- **Dagda 0.6.0** (no date): caught-up (contract 5, for Session Present
  at CONNECT through `Freshness::fresh`); D5's `Leases::release` and
  `take_over`, and an absence window per `acquire` (contract 6, on
  `feature/lease-release`), which wills wait on; the register-map guide
  stating the maintenance passes' bound, which the client-ids design
  cites. Then the log (D9: QoS 1 and 2) and D1/D2 placement,
  unscheduled.
- **OASIS:** an approved MQTT-SN 2.0 Committee Specification.
- **The maintainer:** publishing the 0.1.0 and 0.2.0 packages.

Not taken: Dependabot's moves of `actions/checkout` and
`codecov/codecov-action` to v7. Dannan, the reference for the stack's CI,
is on v4 and v5.

## Decisions

Not reopened without asking the maintainer.

- (2026-12-02, the maintainer) Client ids: each owner register expires
  3 hours after its last refresh, and a node refreshes its live
  connections' registers hourly in one commit, both configurable. A
  CONNECT whose register cannot be written is refused as Server
  unavailable (5.0 0x88, 3.1.1 return code 3). The status dashboard waits
  until client ids are done.

- (2026-12-01, the maintainer, relayed by the coordinator with Dagda's
  answer) A client id's owner is a D6 register, written on both sides
  of a split and merged at the heal; a lease is used only where one
  writer cluster-wide is needed, and leases keep majority commits. Dagda
  0.6.0 adds `Leases::release(scope, name, mine)` (no holder at
  epoch + 1), `Leases::take_over(scope, name, deadline, executor, done)`
  (a present holder's lease at epoch + 1, the old holder fenced), and an
  absence window per `acquire`, floored at Dannan's `dead_after`.

- (2026-12-01, the maintainer) node-d retired from the standing cluster
  with the old code's retire command. The cluster moves onto current code
  once retained messages work, with a plan for the board's claims brought
  to the coordinator before any restart.
- (2026-11-23, the maintainer) Lir's Dagda-backed tests run on Dagda's
  SimNodes fixture: functionally right under faults, splits and skew, not
  bit-for-bit replayable (Dagda's own threads and fsyncs). They wait on
  conditions, never on step counts or sleeps; a flaky run is a finding.
  Exact replay when Dagda moves its threads and disk onto the simulation's
  schedule.
- (2026-11-23, the maintainer) The broker is released as 0.3.0 once it
  accepts retained messages and wills, not before: what Louhi and AthenaSIP
  need of it.
- (2026-11-23, the maintainer) QoS 0 travels on Dannan's ordered delivery,
  so every topic is ordered (MQTT-4.6.0-6); a late message is dropped, as
  QoS 0 allows.
- (2026-11-23, the maintainer) No cluster DNS: plain clients are given node
  addresses or the operator's own DNS (L8); names are resolved by the
  system resolver, and by Dannan's DNS client from 0.13.0.
- (2026-11-22, the maintainer) Anonymous clients, when a node allows them,
  are held to three lists of MQTT topic filters (publish, retain,
  subscribe), checked by `lir::mqtt`, not Lugh's scope strings.
- (2026-11-22, the maintainer) `$lir/clients/connected` and
  `/disconnected` carry the client id, the MQTT version, the transport and,
  on disconnect, the reason, with "from"; never the client's address.
- (2026-11-22, the maintainer) The Lugh plugin: a user name sent with a
  token must be its subject (else 0x86); a DPoP-bound token is refused; a
  certificate-bound one serves only the connection that presented that
  certificate.
- (2026-11-22, the maintainer) A node's Dannan settings are Dannan's,
  under `cluster.*`; Lir's own never collide with them.
- (2026-11-22, the maintainer) The system topics as designed in
  [`2026-11-22-system-topics.md`](2026-11-22-system-topics.md): views each
  node renders for its own subscribers, each payload saying which node
  rendered it; connection events published by the node that saw them.
- (2026-11-22, the maintainer) Until Dagda's leases, every will is refused
  at CONNECT: 0x9B above QoS 0, 0x9A retained, otherwise 0x83; 3.x return
  code 3. A 3.x retained PUBLISH closes the connection. No Local is
  honoured by carrying the publisher's client id on Lir's channel.
- (2026-11-20, the maintainer) Lir is rewritten from scratch; its contract
  with other systems is kept (`docs/contract.md`). There is no
  single-node Lir.
- (2026-11-20, the maintainer) Lir is built on Dannan, not merely using it.
  The only real question is what full MQTT requires that Dannan does not
  already provide, and how that is built on top of it.
- (2026-11-20, the maintainer) Retained values order by (hlc stamp, node
  id) (L1); HTTP and JSON are Dannan's; retirement is an operator command.
- (2026-11-19, the maintainer) Lir builds no workaround for what Dannan or
  Dagda has not shipped, and does not offer one as a choice. Guarded
  publish waits for Dannan's atomic commit across names. No fixed or
  operator-moved replica set. The cluster is never restarted as a whole to
  introduce a feature. Dannan's code is Dannan's.
- (2026-11-16, the maintainer) SUBACK waits until every other node holds
  the new subscription, on Dannan's advert push, with a deadline. A fix of
  Dannan's is taken at its tag.
- (2026-11-15, the maintainer) Anything that can use agreement waits for
  Dannan's agreement primitive. Lir commits and pushes `develop` on its
  own; tags, releases and other publishing wait for his word. The
  repository is public. Lir keeps no node list: Dannan's roster is the one
  list. Acknowledgement levels are named across the stack: ephemeral,
  persisted, decided, replicated.
- (2026-11-14, the maintainer) No builds or test runs on the workstation.
  The Lugh plugin is optional, and Lir builds without Lugh.
- (2026-11-13, the maintainer) Dannan and Dagda serve Lir as a first-class
  user: the log is a noun; retained is a register-map space with expiry
  per key; leases on head spaces. A log keeps retired dots for 10 minutes,
  Lir's QoS 2 dedup window. PUBACK at QoS 1 with k = 2: p99 under 50 ms.
- (2026-11-04, the maintainer) Durability: QoS 0 ephemeral, QoS 1 and 2
  replicated (k = 2). Multimaster. Authentication is pluggable; token
  verification stays Lugh's. One process per node, `lir-node`, which
  advertises `lir`. Process-level tests are GoogleTest only. Up to about
  10,000 messages a second. The header tagline and the namespaces as in
  `CLAUDE.md`. In scope: WebSockets, MQTT-SN 1.2 and 2.0, the rules engine,
  opt-in history, Server Reference (the original sections,
  `archive/2026-11-04-lir-sections.md`).
- (2026-11-03 night, the maintainer) Lir is its own project, with Dannan's
  styles and layout. Macha is not modified until the maintainer says so.

## The documents

- The premise and the audit:
  [`2026-11-19-premise-and-audit.md`](2026-11-19-premise-and-audit.md).
  Read it first.
- The rewrite's design: [`2026-11-20-rewrite-design.md`](2026-11-20-rewrite-design.md),
  with what Lir needs up and down the stack in
  [`2026-11-20-requirements.md`](2026-11-20-requirements.md).
- Designs being built: [`2026-11-23-retained.md`](2026-11-23-retained.md)
  and [`2026-12-02-client-ids.md`](2026-12-02-client-ids.md); built:
  [`2026-11-22-system-topics.md`](2026-11-22-system-topics.md).
- History, superseded by the rewrite and kept for the record, in
  [`archive/`](archive/): the maintainer's original design
  (`2026-11-03-lir-plan.md` and `2026-11-04-lir-sections.md`), the interim's
  step 5 design, the second reader, and the record of the first Lir
  (`COMPLETED-to-2026-11-19.md`).
- What "supports MQTT" means: [`../docs/conformance.md`](../docs/conformance.md),
  generated from the tests. The contract other systems build against:
  [`../docs/contract.md`](../docs/contract.md). Packaging:
  [`../docs/packaging.md`](../docs/packaging.md).
- The standing cluster and the claim board: `deploy/test-cluster/README.md`.
