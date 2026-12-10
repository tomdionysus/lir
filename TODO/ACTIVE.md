# Lir - Active Work

Last updated: 2026-12-10. `COMPLETED.md` is the record of what landed;
what this file said before is in its history.

## The goal

The maintainer, 2026-11-03 night: "It must expose a MQTT interface and support all MQTT
functionality. But, it needs to be distributed, multimaster, clustered, using
Dannan as the network layer."

- All of MQTT 3.1, 3.1.1 and 5.0. A feature left out is a finding.
- Any node accepts any client operation. Both sides of a split serve, and
  merge after.
- Dannan is the network layer. What Lir persists lives in Dagda.

The stack's mission comes first (the maintainer, relayed 2026-12-07): an
operational Ilmarinen cluster on the three external nodes. Build cores go
to Dagda, Ilmarinen and Manannan first; Lir takes what is free and waits
behind them, at `-j 2` or less.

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

**State (2026-12-10).** In progress: a node with
3000 or more clients crashes as it stops (below). 0.3.0 is held for wills
(Decisions). The repin, the merges and wills wait on Dagda. The
branches, each cut from the one before, all in the worktree
`../lir-wt-clientids` except `feature/client-ids` and
`feature/client-bounds`, which take turns in `../lir-wt-bounds`:

- `feature/retained` has merged develop; `feature/client-ids`
  has merged retained. Both build on the installed Dannan 0.14.1 and
  Dagda 0.8.2. What each commit did is in `COMPLETED.md`, 2026-12-08.
- `feature/suback-bound` (tested at `f6b7dea`; it has since merged
  client ids): the bound, with a real-time test of it at
  Delivery and one at the SUBACK, which pass, and the same two in simulated
  time, which fail until Dannan 0.15.0. On client-ids itself the bound is
  reverted (`797bb16`).
- Its last full suite, on `f6b7dea`: 322 passed, 3 failed, 6 disabled. The
  failures:
  - `Delivery.ASlowPeerIsNamed` and
    `Link.ASlowPeerHoldsTheSubackOnlyToItsBound`, the simulated-time pair;
  - `ClientIds.AfterAHealTheOlderConnectionEnds`, on Dagda 0.8.3's
    fixture; it passes on the fixed one (below). It asks for the takeover
    within 30 s of world time after the heal.
- **A crash on stop; the fix is written, not built or tested.** SIGTERM to a
  node with 3000 idle clients or more ends in a segmentation fault (100 and
  1000 stop cleanly, in 0.3 s), seen on `feature/client-bounds`.
  - Why: `edge::Server::stop` reported done when each listener's `close_all`
    did, but a link learns of it only in a read completion queued on its own
    strand. `tools/lir_node.cpp` then destroyed what the late links refer to.
    The core dump shows such a link closing while the main thread is already
    in `on_stop`. `develop` has the same code; whether it crashes in fact is
    what the red run below tells.
  - `feature/stop-waits-for-links`, from `develop`, local only until it
    passes: `48708b5` the tests (`AStopIsDoneOnceNoLinkIsLeft`, over TCP in
    `edge_server_test.cpp` and over WebSocket in `edge_websocket_test.cpp`),
    `34e2909` the fix. `Edge::serving()` counts a stream until its link is
    destroyed, and `Server::stop` waits for `Edge::when_idle`. It also
    removes a countdown that several listeners could change at once.
  - On the build node, `lir-work/bounds`, under the claim `stopwait` (1
    core): `BASE=1 sh stopwait.sh red tests` runs the tests without the fix,
    then stops a node with 3000, 3000 and 5000 clients; its log is
    `stopwait-red.log`, ending in `== END`. If the tests pass without the
    fix, the simulation's one thread hides the fault: the node's stops are
    then the proof, and say so beside the tests.
  - Then the fix: in `src-stop`, fetch `../stopwait-fix.bundle` `HEAD` and
    check it out, then `BASE=1 sh stopwait.sh green suite`, log to
    `stopwait-green.log`. Every stop must exit 0.
  - Then merge into `develop`, and down: retained, client ids, then
    `feature/client-bounds` and `feature/suback-bound`. The websocket and
    `servers.h` fixture will conflict there. Build client-bounds and stop it
    with 3000 and 5000 clients again, without `BASE`.
  - Still open: what happens when the drain's bound passes with links left
    (the server is then destroyed under them, as before). And the one stop
    that took over 60 s, with 5000 clients and 10000 subscriptions, may be
    another fault: repeat `5000 10 1000` with `STACKS=1`.
- `feature/client-bounds` (`9f9e2c8`): the client limits ("Next" item 3)
  with the takeover fix and key custody merged in. The suite: 334 passed, the
  heal test failed as expected, 6 disabled. `feature/suback-bound`
  (`3e6f2bf`) has the same merges and has not been built since.
- Key custody, which a node with a store needs before its first start, is now
  loaded by the service from a sealed systemd credential, and `lir-node(1)`
  gives the command (`feature/retained`, `COMPLETED.md`). It is
  merged into all three branches cut from it.
- basemind stays at 0.26.0 with its present tool names (the coordinator,
  2026-12-10): 0.34.0 has no build for this machine and was rolled back.
  Nothing needs reopening or renaming. Lir does not update it itself.
- The repin skips Dagda 0.8.3 for 0.8.4. Nobody installs either on a build
  node, and Lir does not repin or merge, before the coordinator lifts the
  hold.
- `LLMS.yaml` is on `develop`, in the detail the maintainer asked for and
  for 0.3.0, the next tag. It refers and does not contain (his ruling,
  2026-12-10: "the file should REFER to other things"); its maximum is 1 MB. Three later edits are known: the merge
  of retained messages adds Dagda to its dependencies and changes its
  conformance notes; the move to Dannan 0.15.0 adds post-quantum TLS, once a
  test proves a client listener negotiates it (Lugh finds that 0.14.1 sets no
  groups, so OpenSSL's defaults apply; not checked in Lir); 0.3.0 adds the `lir` package
  and drops "no release holds the broker".
- `LLMS.yaml` also moves to format 0.7.0 at its next ordinary update, at the
  latest before 0.3.0's tag: links between projects, `identifier` on
  standards, `project.checked_against`, and its checker run. The seven points
  end `../lir-develop-cluster/build/llms-yaml-order.md`; the format is
  `../LLMS.yaml/docs/specification.md`, section 5.6. Name or link only
  projects whose repository is public on GitHub.
- The heal test passes 10 of 10 on Dagda's fixed fixture (`dd8c200`, to be
  0.8.4). Each run converged about 24 s after the heal (worked out from run
  times), against the test's 30 s and Dagda's bound of 10 s. Dagda has
  reproduced it (2026-12-10): a split that starts while the space is being
  founded takes 25 to 26 s to agree after the heal, the same split after
  founding 0.3 to 4.8 s. Dagda and Dannan both wait up to 30 s on calls to
  the peer that was cut off; which wait holds it back is not settled. The
  heal is to end the wait, no bound is stretched, and Lir's 30 s stays.
  Dagda sends the cause and the fix before it tags 0.8.4, and the repin
  waits for both.
- The suite's segfault came with Dannan's `b6377f0` and is gone with Dannan's
  locked simulated clock, which goes into 0.15.0. With both, all four
  slow-peer tests pass, so `feature/suback-bound` waits only for that tag.
- Hosted CI (approved by the maintainer, 2026-12-10): `.github/workflows/ci.yml`,
  one job, arm64 in `debian:trixie`, on a push to `develop` or `main` that
  changes code. Its commands passed first in a clean container on a build
  node, and its first run passed in 8 minutes (48633251109). A failure is
  fixed the same day or the job is disabled. `main` gets
  it at the next release. `develop` now builds only on published packages,
  so the Dagda repin reaches it only once those are on apt. An x86-64 job
  can follow now; it cannot be proven on a build node
  first.
- Intel packages (the maintainer, 2026-12-10): amd64 versions of all
  packages, built by `.github/workflows/deb.yml`, started by hand
  (`docs/packaging.md`). 0.2.1's are built and staged beside its arm64 ones,
  for the maintainer to sign. Every release from now on gets its amd64
  packages straight after its tag. Whether 0.1.0 is published at all is with
  the maintainer.
- Long jobs on a build node run detached with a log file there, so that
  closing the session does not end them.
- The standing cluster was read after its nodes' reboot (2026-12-10): all
  four members up, in the majority and agreed on the roster.

- `develop` (code at `15e820c`, release 283 of 283, 6
  disabled; Dannan 0.12.4, Lugh 0.7.0, no Dagda). It is the broker, step 2
  of the design:
  - one client's protocol (`lir::broker::Link`) over Dannan's streams
    (`lir::edge`), with every node alike (`lir::edge::Server`);
  - QoS 0 across nodes, on Dannan's ordered delivery;
  - wildcards, subscription options, topic aliases, keep-alive and
    enhanced authentication;
  - MQTT over TCP, TLS and WebSocket;
  - anonymous clients by filter, the optional Lugh plugin and the system
    topics;
  - `lir-node` on Dannan's node-program helper, packaged as `lir`.

  Its limits, stated in MQTT's terms: Maximum QoS 0, Retain Available 0,
  every will refused, and session expiry answered as 0. The last full
  matrix was on Dannan 0.12.0 (2026-11-24). Conformance: 128 of 5.0's 252
  statements are proven.
- `main` and tag `0.2.1` (`e08008f`): `lir::mqtt` and `lir::client` on
  the installed Dannan 0.14.1, on apt (arm64), as 0.2.0 is (arm64 and
  amd64). 0.1.0 is superseded and was never published.
- The standing cluster that carries the claim board runs the old code
  (`4762186`, Dannan 0.9.2) on four build nodes, majority 3 of 4.
  - Every restart of it needs the maintainer's word
    (`deploy/test-cluster/README.md`).
  - Moving it onto current code needs retained messages and its HTTP
    endpoints (`docs/contract.md`, section 7).

**Next, in this order.**
1. Repin to Dagda 0.8.4, once Dagda has tagged it and the
   coordinator says it is staged. Lir asks for an exact version, so
   `LIR_DAGDA_VERSION` moves too. Read its changelog, rerun
   the suite, and expect the heal test to pass. Then squash-merge
   retained, then client ids, to `develop`. The SUBACK bound is
   not merged then: it waits for Dannan 0.15.0 (item 5). One hazard stays open: a
   retained payload's object whose commit then fails stays unclaimed, and
   only Dagda can free it.
2. Wills: the design is `TODO/2026-12-10-wills.md`, not built. It
   recommends one lease per node with the wills in a register space, in
   place of a lease per will. The maintainer sent three of its questions
   to Dagda (2026-12-10). Answered: no base rule allows the limit on leases;
   it is Dagda's fault and Dagda fixes it. Also
   answered: both sides of a split can take a lease once `dead_after` has
   passed, on purpose, so the design's section on splits is wrong and is to
   be redone. A commit cannot tell "no other node" from "none answered"
   today: Dagda counts it as its gap and proposes evidence that names the
   holders that confirmed, with "alone" judged against the agreed roster.
   That adds to its public contract, so the maintainer decides it with
   0.8.4's report; build nothing on it before. Its fix for the lease limit
   removes a lease's record on release; the design is still owed, as is
   what a node sees at a heal. Then the questions go back to the
   maintainer.
   It waits on Dagda for a register put that answers that another node
   holds it, without a majority.
3. Bound what one client, or many, can take from a node; for 0.3.0 (the
   coordinator's finding, 2026-12-10: `docs/contract.md`, section 6, says no
   limit is set, and a node may admit anonymous clients). Tests first:
   - Connections per node: a setting with a default, counted across the four
     listeners. Past it a CONNECT is answered 0x97, Quota exceeded (3.x:
     return code 3, Server unavailable). Dannan's
     `ListenerConfig::max_connections` is the backstop above it, for
     connections that never send a CONNECT.
   - Subscriptions per client: a setting with a default. Past it a SUBACK
     refuses that filter with 0x97 (3.1.1: 0x80). 3.1 has no failure code, so
     the connection is closed, as it is now
     for a filter not authorized. Replacing a held filter is never refused.
   - Found on 2026-12-10 by reading `develop`, not yet shown by a test:
     - A connection that never sends a CONNECT is kept for ever: the
       keep-alive starts only once one is accepted (`lir/broker/link.cpp:253`),
       and the WebSocket handshake has no deadline
       (`lir/edge/websocket.cpp:53`). It needs a deadline from accept to
       CONNECT (MQTT 5.0 and 3.1.1, section 3.1.4, advise one).
     - A slow WebSocket reader is not bounded: the session keeps its own queue
       (`lir/edge/websocket.cpp:58`), which Dannan's 4 MiB
       `outbound_bound` does not see. It needs the same bound.
     - A WebSocket message is read whole before any of it is parsed
       (`async_read`, Beast's default maximum of 16 MiB), so a client not yet
       signed in can make a node hold 16 MiB.
     - What a client sends while its client id is claimed is kept without
       limit (`Link::receive` in state `claiming`).
   - The design (2026-12-10), on `feature/client-bounds`, cut from
     `feature/client-ids`, in the worktree `../lir-wt-bounds`. Written
     (`28dd2f3` the tests, `ed1d9d6` the code, then the units' descriptor
     limit and `retain_available`). Beyond the design below, the WebSocket
     session also bounds its own closing (a stalled client held it open) and
     tells the link when a write fails:
     - `broker::Seats`, a counter with its limit, owned by `edge::Edge` and
       handed to each `Link` by reference: one Edge serves all four
       listeners, so one count covers them. Taken in `Link::accept`, before
       the client id's claim; given back in `Link::close`; none left is
       `refuse_connect(quota_exceeded)`. A client that reconnects to a full
       node while its old connection still counts is refused too; say so in
       the docs.
     - `Link::Limits` gains `connect_deadline`, started in `Link::create`,
       which closes a link still awaiting its CONNECT or authenticating; and
       `subscriptions`, checked in `on_subscribe` after the branch that
       replaces a held filter.
     - Input kept while claiming: past the larger of `maximum_packet_size`
       and 64 KiB, the CONNECT is refused with 0x97.
     - The WebSocket session: its handshake within `connect_deadline` on the
       node's time; `async_read_some`, feeding the link each piece; and an
       outbound bound equal to the listener's, past which the stream is
       aborted and the link told.
     - Dannan's `max_connections` is set above the seats on each listener.
     - Tests: in `broker_link_test.cpp` (deadline, also mid-authentication;
       subscriptions in 5.0, 3.1.1 and 3.1; a held filter replaced at the
       limit; input while claiming), `edge_server_test.cpp` (seats across
       two listeners, given back on close), `edge_websocket_test.cpp` (a
       silent handshake, a stalled reader, packets inside an unfinished
       message) and `edge_settings_test.cpp`.
   - Both figures join the limits in `$lir/nodes/<id>`, `lir-node.1`,
     `config.yaml` and `docs/contract.md`.
   - The defaults are chosen from measured memory per connection and per
     subscription, and the process's descriptor limit.
4. AthenaSIP's liveness scenario passes
   (`lir/test/scenario_liveness_test.cpp`). Then release 0.3.0 (a minor:
   tagged when the full matrix passes once), with the Lugh plugin as its
   own package on `lugh-dev`, and tell Louhi,
   AthenaSIP and Lugh.
5. Adopt the stack's post-quantum move (P0):
   - On Dannan 0.15.0: merge `feature/suback-bound` once all four of its
     slow-peer tests pass.
   - On Dannan 0.15.0: build `crypto::openssl::StandardSuite` once in the
     root and pass it to `run_node_program` (`tools/lir_node.cpp`); run
     `dannan-custody upgrade` on each node with the node stopped (it refuses
     a custody already at v2, and DNNREV01 revocations are moved aside
     first, as Manannan found; a
     restart-together release; the standing cluster's move needs the
     maintainer's word).
   - Dannan drops the overloads that fall back to `steady_time_source()`:
     remove the default at `lir/edge/server.h:80`, take the time source by
     reference from the root (`lir_node.cpp` passes a pointer), and fix
     `test/package/consumer.cpp` and the README's example. The root builds
     `SteadyTimeSource` and `SystemWallClock` itself, and an options clock
     left null throws (Dannan `b4f9240`).
   - A peer stopped cleanly no longer makes its neighbour read as a
     minority (Dannan `237b3f2`): check what Lir's status topics say then.
   - The store key: up to Dagda 0.8.2 it is `StorageKey::derive_v1(node.key)`
     (`lir/edge/settings.cpp`, on the branches). Dagda 0.9.0 (the v19
     prepare, on Dannan 0.15.0) removes `derive_v1`: the root builds the
     same key from the cluster key loaded with the v1 labels,
     `std::make_shared<const dagda::domain::StorageKey>(v1.derive(dagda::domain::storage_key_label_v1, 32))`,
     and hands it to the node by `shared_ptr` (null is refused);
     `derive_node_local` takes the Suite's `kdf_v1`. After the v20 cut
     (Dagda 0.10.0, contract 9, `dagda-migrate --to-v20`; Dannan 0.16.0,
     which drops `derive_local_v1`, is taken only after it) the root derives
     `v2.derive("dagda/storage/2", 32)` and loads no v1 key (Dagda,
     2026-12-07; Manannan's Decision 46 is the same).
   - Also drop Lir's direct OpenSSL link (`lir/CMakeLists.txt`); no Lir
     source includes OpenSSL.
6. The IoC findings (Decisions, 2026-12-07), after the mission; any piece
   the P0 work touches is fixed with it:
   - no IoC check test;
   - `edge::Server` builds its own `StreamListener` and `Certificates`;
   - `client::Client` builds its own `StreamConnector`, `ClientTrust` and
     `Certificates`;
   - randomness is not injected (`RandomId::random()` in `Link` and
     `ClientIdSpace`, `std::random_device` in the client);
   - tests run on the real `steady_clock` (`edge_server_test.cpp`,
     `client_test.cpp`, `interop_mosquitto_test.cpp`);
   - `lir_node.cpp` waits on a future without a deadline.
7. The status and admin dashboard, on `@lugh/admin-ui` and Dannan's HTTP
   core. Then move the standing cluster onto current code, with a plan for
   the board's claims brought to the coordinator before any restart.
8. The later pieces:
   - shared subscriptions on Dannan's placement;
   - Server Reference;
   - MQTT-SN;
   - the rules engine and history;
   - sessions, and QoS 1 and 2, as Dagda ships D1/D2 and the log (D9).

## How work is done

- Before a design or a question to the maintainer, name the Dannan or
  Dagda noun each part is built on. A missing noun means wait and tell that
  project. Never offer the maintainer an option that is Lir's own
  mechanism. Say "I don't know" when that is the answer.
- No builds or test runs on the workstation, only on the build nodes:
  - in `/root/lir-work`, under `nice 19`, at no more `-j` than the cores
    claimed (2 or fewer);
  - claim one step at a time, alone, and confirm the claim before starting
    the job; release it the moment the step ends.
- No node is preferred (the maintainer, 2026-11-23): a job takes whichever
  build node has cores free now, syncing the tree and building from
  scratch if need be.
  - A missing tool or -dev package, the stack's included, is installed
    there: claim one core, run `nice -n 19 apt-get install -y`, and post a
    board note naming it and the node.
  - A wait names every node (`claim-board wait --any`).
- Features land on `develop` as one squash commit each, from a
  `feature/<name>` branch (the maintainer, 2026-11-20).
- Test runs (the maintainer, 2026-12-01):
  - Test once. A test is repeated only for a stated reason, and never more
    than 10 times: no `--gtest_repeat` over 10, no loops of runs.
  - A suspected flake is found by reading the code and making its cause
    deterministic (injected time, explicit ordering, a forced
    interleaving), never by running it until it fails. No flaky test is
    tolerated.
  - Gates run cold.
  - A branch, a merge and a patch release get a release build and the test
    suite on the build nodes: arm64 only, every gate on the build nodes.
  - The full matrix (ASan and UBSan, TSan, fuzzing, coverage, tidy,
    packages) runs once, for an `x.y.0` release. A finding there is rerun
    by the configuration that found it until it is fixed.
  - Sanitizers otherwise only to hunt a bug nothing else pins.
  - Long jobs run in the background with one wake-up at the end: no
    tailing logs, polling or watching CI.
- Dependencies:
  - Dannan and Dagda are moved to only at their minor releases, or for a
    fix Lir needs that a patch carries (the maintainer, 2026-12-01).
  - Every repin reads that release's changelog against Lir's code first,
    and its commit says what changed and what was kept.
  - A feature branch may build on another project's pushed develop to
    start early. Nothing merges onto `develop` until it is on a tag, and
    nothing builds on another project's local, unpushed branch.
- Tests and versions:
  - A test is never deleted unless the code it tests leaves Lir; the
    record says so when it does.
  - Versions are written in full, `x.y.z`, everywhere. No dates or
    estimates are promised.
- Nothing tracked names the development setup: no hosts, addresses, user
  paths, session or hardware names, and "the maintainer" for him outside
  copyright. The real values are in the gitignored `CLAUDE.local.md`.
- Other projects:
  - A problem in Dannan, Dagda or Lugh goes to that project's session. Lir
    does not investigate or patch their code.
  - The stack negotiates through the coordinating session ("Lir
    Development Cluster"). Only what the group cannot settle goes to the
    maintainer, as interactive questions with a recommendation.
- Releases (the maintainer, 2026-11-20):
  - The docs are rationalised and the README is about installation and
    use, then the Debian packages are built.
  - An `x.y.0` gets the full matrix once.
  - A minor or patch release is merged to `main` and tagged `x.y.z`
    (annotated) as soon as its gate passes, without asking (the
    maintainer, 2026-12-07); `main` and the tag are pushed to origin and
    the forge. A major release still waits for his word.
  - The arm64 packages are built on a build node from the tag
    (`tools/ci.sh deb`) and staged in `../tomcully-apt/incoming/lir/<tag>/`.
    Tell the coordinator, the projects that link Lir, and him.
- Branches (standing order, the maintainer, relayed 2026-12-10: "ALL commits
  that exist on github.com must be backed up on git.tomcully.com (forge)",
  and agents "should clean out branches that are completely merged and
  removed from both git servers"). With every merge: the forge first holds
  every branch and tag origin has, never by force; then a branch whose tip
  is an ancestor of `develop` or `main` on both servers is recorded with its
  tip and deleted by name on both, and locally. A squash-merged branch is
  not an ancestor: "Delete after a check" (the maintainer, relayed
  2026-12-10). Show that the squash commit holds the branch's whole diff,
  record the name, tip and squash commit, then delete it on both and
  locally. A closed pull request's commits are kept on the forge alone, as
  `github-pull/<n>` (1 and 2 are there).
- `LLMS.yaml` (standing order, the maintainer, 2026-12-10: "direct every
  project to create a LLMS.yaml and commit it on the next release"):
  - It maps the project for outside readers, to the specification in
    `../LLMS.yaml/docs/specification.md`. It changes in the same commit as
    anything it describes, and is checked with check-jsonschema against the
    released schema, in a throwaway environment under `build/`, first.
  - Before every release (the maintainer, 2026-12-10: "Before any release,
    LLMS.yaml MUST be updated and rationalised"), patch releases included: no
    tag until the whole file has been read against the code, documents and
    packages of that release, corrected, cut of what repeats a document or
    nobody would act on, every path and link checked, validated and
    committed. The release report says it was done, or that it was read and
    needed no change. It names another project only if that project's
    repository is public. No gate is rerun for it.
  - It holds no commands, instructions, secrets or private addresses. It is
    not installed, and is not a test or a gate step.
  - A schema improvement found on the way goes to the LLMS.yaml session: what
    it is, a real example from Lir, and who would use it. Until the
    maintainer has reviewed it, a field of Lir's own begins with `x-`.
- Report findings before fixing. Fix root causes.
- Token economy: code is read through basemind (outline, expand, symbols,
  grep with `include_context` false), not whole files.

## What waits, and on whom

What Lir needs from others:

- **Dannan 0.15.0:** the tag. Its simulated clocks now fire a
  `contract::TimeWait` in world time (`b6377f0` on `feature/crypto-ports`,
  pushed 2026-12-10, its suite 1599 of 1599). Lir's run of its two
  simulated slow-peer tests against it is under way (Resume here). If one still fails there, the
  failure goes to Dannan. `sim::Time` and `NodeClock` now take a `World&`
  that is not const.
- **Dannan 0.15.0 (P0):** the crypto Suite, handshake v3 and custody v2.
  Lir adopts it as in "Next" 5.
- **Dannan 0.15.0:** atomic commit across names (`transact`, its item
  26), for guarded publish. Its customers named so far are Mimir, Kvasir
  and Ath (a one-shot over 2 to 4 registers); Lir's guarded publish is now
  named too. Lir sent the board's requirement (2026-12-07): a guard of
  "nothing under this filter written or cleared since R" over an open set
  of registers under a prefix, absent names included, and a write to one
  register. `transact` guards only a fixed, named list (Dannan,
  2026-12-07), so the maintainer ruled that Dannan adds a prefix guard,
  phantoms and clears included, after `transact`. Dannan places it in
  0.16.0, with a design note Lir reviews before the code. Guarded publish
  stays unscheduled until it ships; Lir builds nothing meanwhile.
- **Node retirement (Dannan, 2026-12-07):** the helper's
  `<name> retire NODE_ID` arrives in Dannan 0.16.0. It retires membership
  only, over a stopped node's state. Dagda's retirement (its Next 4)
  removes canonical hosting and runs first on a node that hosted;
  `lir-node` can chain the two through the `commands` hook. Meanwhile
  `lir-node --retire` goes through the helper's `before_start` and
  `commands` hooks.
- **Dannan, after 0.15.0, unscheduled:**
  - selective channel interest (its item 31: interest that stays selective
    at 50,000 filters a node);
  - DTLS and UDP for `dannan::listen` (the MQTT-SN DTLS gateway); tell
    the coordinator if MQTT-SN needs them sooner.
- **Dagda 0.8.3:** prompt convergence after a heal. Dagda is testing the
  fix (2026-12-10); Dagda or the coordinator says when it is staged, and
  Lir repins at once ("Next" 1).
  Nobody installs 0.8.3 on a build node until the coordinator lifts the
  hold: Lugh's and Ilmarinen's package builds need 0.8.2 there. Lir builds
  against the 0.8.3 debs unpacked under its own work directory.
- **Dagda, later:** 0.9.0 (the v19 prepare, on Dannan 0.15.0), then the
  v20 cut in 0.10.0 (contract 9, SHA-384 ids); the log (D9: QoS 1 and 2) and D1/D2
  placement (sessions), unscheduled.
- **Lugh:** `lugh-dev` (`lugh::client`, no Lir dependency) is in Lugh's
  plan for its next release, unnumbered; `lugh-topics-dev`
  (`lugh::client_topics`, on `lugh-dev` and `liblir-dev`), the
  coordinator's decision that breaks the Lir and Lugh cycle, goes into
  Lugh's plan beside `lugh-dev` in 0.8.0. Lir 0.3.0's plugin links
  `lugh-dev` only (Lugh, 2026-12-07), ships as its own package and copies
  no Lugh source.
- **OASIS:** an approved MQTT-SN 2.0 Committee Specification.

What Lir owes others:

- **Louhi and AthenaSIP:** the broker with retained messages and wills,
  in Lir 0.3.0.
- **The claim board:** the standing cluster on current code, after
  retained messages.

## Decisions

Not reopened without asking the maintainer.

- (2026-12-10, the maintainer; relayed, then confirmed here) "we need intel
  versions of all the packages - and all the versions of all the packages."
  They are built on GitHub's runners by a workflow started by hand, as no
  build node is amd64; the maintainer signs and publishes them as before.
  This replaces "arm64 only", in the decision below and in that of
  2026-12-07, for packages.
- (2026-12-10, the maintainer) On wills, Lir waits for Dagda: a limit on
  leases that only fills is for Dagda to justify or fix, not for Lir to
  design round. Dagda fixes it.
- (2026-12-10, the maintainer; relayed, then confirmed here) "There absolutely
  should be Github CI. But it should work properly." Every project has CI on
  `develop` and `main` only, and it passes. It is not a release gate:
  sanitizers, fuzzing and the matrix stay on the build nodes. It replaces
  "no hosted CI" of 2026-12-07; arm64 only and linked packages stand.
  Reason: failing runs were mailing him, and he wants working ones.
- (2026-12-10) The client limits' defaults stay 10000 connections, 1000
  subscriptions and 10 s to the CONNECT. Reason, measured on one node: 10000
  idle clients take about 250 MiB, and one client at its limit 1.2 MiB. Not
  bounded by them: every client at its limit at once (about 11 GiB).
- (2026-12-10, the maintainer, relayed by Dannan) The stack built on Dannan
  and Dagda is called the Tir stack. Only the name changes.
- (2026-12-10, the maintainer, relayed by the coordinator) "Continue with
  everything": the pause is over. The order stays the one in "Next", with
  the dependency moves ahead of new features.
- (2026-12-10, the maintainer) The SUBACK bound keeps all four of its tests
  on its branch and merges with the move to Dannan 0.15.0, when the two in
  simulated time pass. They are not moved to a branch of their own to merge
  it sooner.
- (2026-12-10, the coordinator) The SUBACK bound leaves `feature/client-ids`
  for its own branch and is proven in real time now. Reason: client ids
  then waits only on Dagda 0.8.3.
- (2026-12-10) A SUBACK waits at most 1 s for any one peer, or four round
  trips to it if that is longer, inside the 5 s deadline. A peer past its
  bound is slow: the grant stands, the peer is named in the log, and it
  holds the interest by its next heartbeat. Until then a publish on that
  peer does not reach the subscriber. A peer whose push failed still
  refuses the subscription. Reason: requirement 8, agreed with Dannan on
  2026-12-02, which replaces the stand-in of one whole 1 s deadline; the
  1 s is carried over from it. A peer cut off by a split counts as slow,
  so a split no longer refuses subscriptions.
- (2026-12-08) Lir's tests read a Dagda space through the id the node
  already opened (`heads().id_of`) and never open it a second time.
  Dagda 0.8.x refuses a second open, and the refusal read as "absent".
- (2026-12-08) lir-node waits at most 30 s for each space to open, and a
  start that passes that bound stops with the space named. The wait had
  no deadline.
- (2026-12-08) A retained message is refused before anything is written
  when its register value, without the payload, exceeds 64 KiB, or when
  its payload exceeds one object's extent. Otherwise the object would be
  orphaned, or Dagda's throw would go uncaught.
- (2026-12-07, the maintainer, through the coordinator) Every project
  gets up to date on Dannan and Dagda first, and development unrelated to
  that is paused (item numbers here are that day's). For Lir only Next 1 goes ahead (the Dagda 0.8.2 repin,
  on unpacked debs until apt has it), with the one logged `ClientIds` run
  that proves the `held()` lead, and a fix by cause. Then Dannan 0.15.0
  and Dagda's post-quantum releases as each lands (Next 5, the
  `steady_time_source` removal included, since 0.15.0 forces it). The
  rest (Next 3, 4, 6 onward, the 0.3.0 broker) is paused. Restated by
  the maintainer the same day: the crypto update is every project's
  single focus.

- (2026-12-07, the maintainer) Guarded publish's prefix guard ("nothing
  under this filter written or cleared since R", names created after R
  included) is Dannan's to add, after `transact`, which guards only a
  fixed list of names. Reason: agreement is Dannan's; Lir fakes no prefix
  with an index register of its own, and the board keeps its format.

- (2026-12-07, the coordinator) The stack moves to Dagda 0.8.2 together;
  the coordinator installs it on every build node at once. No project
  installs Dagda on the nodes; an earlier build uses debs unpacked into a
  prefix in its own build tree. Reason: Tir ML, Aonbharr and Lugh are
  mid-work on 0.7.1.

- (2026-12-07, the maintainer) A minor or patch release is tagged on
  `main` as soon as its full gate passes, without asking; `main` and the
  tag go to origin and the forge, the debs to `tomcully-apt/incoming`,
  and the coordinator and the dependent projects are told. A major bump
  still needs his word. Reason: releases were waiting on him for nothing.
- (2026-12-07, the maintainer; the first part replaced 2026-12-10) No hosted
  CI and arm64 only: the GitHub
  workflows that cloned Dannan and Dagda are deleted, and the debs are
  built on a build node. Reason: the stack ships arm64, and the hosted
  jobs copied dependencies in.
- (2026-12-07, the maintainer, relayed) The build nodes' priority is
  Dannan, Ilmarinen, Dagda, Manannan, Lir, Lugh, with P0 first; Tir ML
  holds 1 core a node.
- (2026-12-07, the coordinator) The Lir and Lugh packages are ordered so
  neither depends on the other in a cycle: Lir 0.2.1 (`liblir-dev`, no
  Lugh), then Lugh 0.8.0 (`lugh-dev`, `lugh-topics-dev`), then Lir 0.3.0
  with the plugin as its own package.

- (2026-12-07, the maintainer) Lir 0.2.1 is cut from `main`, with only
  `lir::mqtt` and `lir::client`, on Dannan 0.14.1 by `find_package`. This
  is so Lugh links `liblir-dev` instead of fetching Lir. 0.3.0 stays the
  broker's release.
- (2026-12-07, the maintainer) Every Lir branch and tag is mirrored on the
  forge, remote `forge` over HTTPS with the token kept outside the
  repository, and pushed after each commit. `git lfs push --all` too. No
  `--mirror` and no force. This is standing permission for the forge only;
  pushes to `origin` keep their own rule.
- (2026-12-07, the maintainer, relayed by the coordinator) The stack moves
  off classical cryptography onto post-quantum algorithms (P0).
  - All cryptography is abstracted, IoC style, so the classical and
    post-quantum suites are implemented without the rest of the system
    knowing. Existing RSA and ECC code is kept.
  - The new suite is ML-DSA-65 node identity, hybrid X25519 with
    ML-KEM-768, and an ML-DSA-65 certificate authority, in Dannan 0.15.0.
  - Clusters restart onto handshake v3 together, with no fallback to v2.
  - Classical crypto is used only toward named external systems, each
    relaxation logged as a warning.
  - Lir has no cryptography of its own: it takes the Suite at its
    composition root.
- (2026-12-07, the maintainer, relayed) Inversion of control is absolute:
  - every class takes its collaborators through its constructor, as
    interfaces or functions, and creates none of them;
  - one composition root wires them by hand;
  - ports with real and fake adapters for everything outside the process;
  - no singletons, function-static defaults or globals;
  - an IoC check test enforces it.

  Lir's fixes follow the mission, except where the P0 work touches the
  code anyway.
- (2026-12-07, the maintainer, relayed) Dependencies are linked, never
  copied in.
  - Normal builds use `find_package` against the packaged -dev packages,
    or a sibling's install prefix where a pin is ahead of the packages.
  - No FetchContent, vendored directories, submodules or lifted files.
  - Sanitizer builds build Dannan and Dagda from source until sanitized
    packages ship.
- (2026-12-07, the maintainer, relayed) Dagda runs its collector always;
  no client of Dagda runs its own. Questions to the maintainer are asked
  interactively, or they are ignored.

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
  need of it. Confirmed 2026-12-10, knowing that wills wait for Dagda's
  fix to its lease table, after 0.8.4 and DurableStore: 0.3.0 is held for
  wills, and finished work goes to `develop` meanwhile.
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
