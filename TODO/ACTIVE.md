# Lir - Active Work

Last updated: 2026-12-01. `COMPLETED.md` is the record of what landed;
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

**Handoff (2026-12-01, late evening, before a /clear; the maintainer's
token rule: a fresh session, and a handoff and a /clear before about
200k tokens of context).** On `develop`, clean apart from this handoff,
pushed to `8d11339`. No branch open, no job running, no cores held. Done
this session: the plan read against Dagda 0.5.0 and Dannan 0.12.4
(below); Dagda's D5 answer taken (client ids on a D6 register now; wills
on Dagda 0.6.0's `release` and `take_over`, pushed on Dagda's
`feature/lease-release` `c538d89`); a fourth node joined the standing
cluster, 4 of 4 (`COMPLETED.md`); the test-repeat rule (never more than
10 runs; a flake made deterministic, not brute-forced). Start with
"Owed first", the slow-peers answer to Dannan, then "Next" in order.
Nothing is owed to the coordinator. Dagda tells this session when 0.6.0
has a date. Node-a's missing memory controller is with the maintainer,
through the coordinator.

**Where it stands (2026-12-01).**
- `develop` (`df20edf` and after, hosted CI green; Dannan `0.12.1`, Lugh
  `0.6.0`, no Dagda yet): the broker, step 2 of
  the design. One client's protocol (`lir::broker::Link`) over Dannan's
  streams (`lir::edge`), every node alike (`lir::edge::Server`); QoS 0
  across nodes on Dannan's ordered delivery; wildcards, subscription
  options, topic aliases, keep-alive, enhanced authentication; MQTT over
  TCP, TLS and WebSocket; anonymous clients by filter; the optional Lugh
  plugin (Lugh 0.6.0); the system topics; `lir-node` on Dannan's
  node-program helper, its listeners named as the stack's (`mqtt`, `mqtts`,
  `ws`, `wss`), packaged as `lir`. Its limits, said in
  MQTT's own terms until Dagda's nouns are in: Maximum QoS 0, Retain
  Available 0, every will refused, session expiry answered as 0.
  - Last full gate (on Dannan 0.12.0, 2026-11-24): release, ASan and
    UBSan, TSan 281 of 281 each (6 disabled: AthenaSIP's scenario, waiting
    on Dagda); coverage 98.0% of lines (2026-11-23); with the Lugh plugin
    its tests pass. Conformance: 128 of 5.0's 252 statements proven.
- `main` and tag `0.2.0`: `lir::mqtt` and `lir::client`. Its packages and
  `0.1.0`'s are staged in `../tomcully-apt/incoming/lir/` for the
  maintainer to publish.
- Released since Lir's pins, read against the plan on 2026-12-01 (the
  changelogs, Dagda 0.5.0's `context.h` and `lease/keeper.h`, and both
  projects' `ACTIVE.md`); the code itself is read at the repin:
  - **Dagda 0.5.0** (on Dannan 0.12.2): the register map (D6) through
    `Context::registers()`, with expiry per key and `refs` for objects the
    collector keeps while a register names them; reads at a named head
    (`get_at`, `list_at`); majority commits (`SpaceSpec::majority`); the
    SimNodes fixture (`dagda/test/fixtures/sim_nodes.h`, `run_paced`).
    **This unblocks retained messages.**
  - **Dagda 0.5.0's leases (D5) do not carry Lir's client-id or will
    design** (`2026-11-20-rewrite-design.md`, "Client id" and "Wills").
    `Context::leases()` offers `acquire`, `read` and `standing` only. A
    lease's holder is a node, and another node takes it only once the
    holder has been absent from the roster for the absence window (10
    minutes by default, `LeaseOptions::absence`, node-wide). There is no
    take-over from a present holder and no release (Dagda's own known
    limit, and case 5 of its D5 design). A claim is taken only once a
    majority of the active nodes hold it. So: a client that reconnects on
    another node cannot move its lease there; a minority side of a split
    can take no lease, where the design has both sides hold it and serve;
    and a will's take-over comes after minutes, not the keep-alive. Lir's
    requirements asked only for the move on absence (`2026-11-20-requirements.md`,
    "D5"), so the gap is Lir's ask not made, not Dagda's fault. Answered
    the same day (Decisions, 2026-12-01): `release` and `take_over` in
    Dagda 0.6.0, and the client-id owner in a D6 register.
  - **Dannan 0.12.2 to 0.12.4**: Dagda 0.5.0 needs 0.12.2 at least; 0.12.3
    "no RSA anywhere" (nothing in Lir's tree is RSA, searched 2026-12-01;
    its test certificates are EC); 0.12.4, a stream channel keeps its
    order. All patches on 0.12.0's ABI.
  - **Lugh 0.7.0** (on Dannan 0.12.4 and Dagda 0.5.0), for the plugin.
  - Next from them: Dagda 0.5.1 (the audit's bug fixes, a patch Lir takes
    only for a fix it needs), Dannan 0.13.0 (target 2026-12-05), Dannan
    0.14.0 (mid-December).
- The standing cluster that carries the claim board runs the old code
  (`4762186`, Dannan 0.9.2) on four build nodes, majority 3 of 4: the
  first node-d was retired on 2026-12-01 with the old code's
  `lir-node --retire`, and a new node-d joined that evening.
  Moving the board onto current code needs retained messages and its HTTP
  endpoints (`docs/contract.md`, section 7), which wait on Dannan 0.13.0's
  HTTP core. Every restart of that cluster needs the maintainer's word
  (`deploy/test-cluster/README.md`).

**Answered 2026-12-01 (late evening); replies awaited, nothing blocks.**
- Dannan, slow peers: yes to both questions (`slow` apart from `missed`;
  the larger of `per_peer` and 4 x RTT). Asked: whether `latency_multiple = 0`
  means `per_peer` alone, and whether a slow peer's push keeps going after
  `done` until it lands or the peer leaves the roster (Lir needs that).
- Dagda, caught-up: no objection. Asked: whether concurrent `fresh` calls
  share one refresh per peer (reconnect storms), with a test for it; what
  `fresh` answers on a node that does not hold the space. Per-space
  granularity accepted for now.
- Dannan, HTTP core: the static site is enough; SSE fits `begin`/`write`/`end`
  with `total` unset and a comment keepalive under `idle`; Lir's WebSocket
  stays on `dannan/listen/beast.h`. Asked: does `Server::stop` end open
  streamed answers, and is a client's close noticed without a pending write.
- Lugh, for the dashboard's web UI when it is built: react-router 7.18.7,
  Vitest 4.1.12 with `@vitest/browser-playwright` (noted, nothing to answer).

**Owed first.**
- `docs/principles-and-laws.md` restated in Lir's own terms (the maintainer,
  2026-11-29): the four laws and five disciplines, the stack's numbering,
  nothing of Macha's or media's, with the principle behind them
  (user-centric; elite engineering). Ilmarinen's is the example.

**Next, in this order.**
1. Dagda 0.5.0, Dannan 0.12.4 and Lugh 0.7.0 (the plugin; one Dannan a
   build): read the changelogs against Lir's code, then move the pins on
   a branch. Dannan 0.12.4 moves alone first if Dagda's link takes
   longer, since it fixes a stream channel's order.
2. Retained messages on Dagda's register map, by
   [`2026-11-23-retained.md`](2026-11-23-retained.md): Lir links Dagda for
   the first time; each lir-node runs a `dagda::Node` (settings
   `storage.data` path, limit, reserve_free); tests on `SimStore`, waiting
   on conditions with `run_paced`. Retain Available 1, a 3.x retained
   publish taken, Retain Handling and Retain As Published, Message Expiry,
   payloads over 64 KiB as Dagda objects named by the register.
3. One connection per client id, on D6 now: the client id's owner (node,
   connection) is a register, written by the node a CONNECT reaches,
   on either side of a split, merged at the heal by (stamp, node id); a
   node that sees its connection's register taken by a later write ends
   that connection (MQTT-3.1.4-3). The design's "Client id" row is
   rewritten to it before code. Wills are built on Dagda 0.6.0's
   `release` and `take_over` (contract 6, pushed on Dagda's
   `feature/lease-release`, `c538d89`, on its caught-up branch: a Lir
   feature branch may build on it, and merges onto `develop` only once
   0.6.0 is tagged): a lease per will, released when its connection ends
   cleanly, taken over by the newcomer's node, and taken after a silent
   holder at Dannan's `dead_after` plus the window Lir passes to
   `acquire`. Open: whether `dead_after` is short enough for a will's
   timing; if not, it is a Dannan option to ask for.
4. AthenaSIP's liveness scenario passes (`lir/test/scenario_liveness_test.cpp`,
   disabled until 2 and 3), then release `0.3.0` on the maintainer's word,
   and word to Louhi and AthenaSIP. Because of wills, 0.3.0 waits on
   Dagda 0.6.0's leases; Louhi and AthenaSIP are told so once Dagda says
   when.
5. `lir-node`'s retire command on the current code, asked of Dannan
   (2026-11-25): whether the node-program helper should offer one for
   every program, since a command word runs before the node starts.
6. The status and admin dashboard on `@lugh/admin-ui` (Lugh 0.6.0 or later)
   and Dannan 0.13.0's HTTP; then the later pieces (shared subscriptions on
   Dannan's placement, Server Reference, MQTT-SN, the rules engine,
   history), and sessions, QoS 1 and 2 as Dagda ships caught-up (D1, D2)
   and the log (D9).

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

- **Dannan 0.13.0** (target 2026-12-05; on its develop already: the HTTP
  server and client, the DNS client, revocation watches; slow peers
  only as a signature): the HTTP core (the dashboard, HTTP publish),
  the DNS client (lir::client's `host`
  mode dials through the connector, which moves onto it; asked: the lookup
  within the dial's deadline, each address tried), and slow peers, which is
  L2, the SUBACK hold's per-peer bound: `Channels::subscribe` gains a
  `per_peer` bound; a slow peer is not waited for, but its push still lands
  and it holds the interest from then; `Pushed` names slow peers apart from
  failed; the bound is the larger of `per_peer` and a multiple of that
  peer's latency (agreed 2026-11-24). Dannan sends the signature first.
- **Dannan 0.14.0** (mid-December): atomic commit across names (guarded
  publish), and the stack's move to Boost 1.92.0 as Dannan's own package,
  which Lir's build, CI and the build nodes take at that repin.
- **Dannan, unscheduled (after 0.15.0, its SSH listener):** selective
  channel interest (its item 31, Lir's ask: interest that stays selective
  at 50,000 filters a node), and DTLS and UDP for `dannan::listen` (the
  MQTT-SN DTLS gateway).
- **Dagda, after 0.5.0:** 0.5.1 (bug fixes); caught-up (D1, D2: sessions
  and Session Present, retained reads at CONNECT), on its branch; D5's
  `Leases::release` and `take_over`, and an absence window per
  `acquire` (built and passing on `feature/lease-release`, contract 6,
  for 0.6.0; no date yet); then the AcceptorStore and the
  lease-bound secret (others'); the log (D9: QoS 1 and 2) and D1/D2
  placement, unscheduled.
- **OASIS:** an approved MQTT-SN 2.0 Committee Specification.
- **The maintainer:** publishing the 0.1.0 and 0.2.0 packages.

Not taken: Dependabot's moves of `actions/checkout` and
`codecov/codecov-action` to v7. Dannan, the reference for the stack's CI,
is on v4 and v5.

## Decisions

Not reopened without asking the maintainer.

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
- Designs being built: [`2026-11-23-retained.md`](2026-11-23-retained.md);
  built: [`2026-11-22-system-topics.md`](2026-11-22-system-topics.md).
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
