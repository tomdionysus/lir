# Lir - Active Work

Last updated: 2026-12-11. `COMPLETED.md` is the record of what landed;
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

**State (2026-12-11).** CONNECTs refused in a burst are fixed on
`feature/client-ids`, merged up, and tested on all three branches
(`COMPLETED.md`, 2026-12-11).
- **Nothing is pushed to the forge** until the coordinator says its live swap
  is finished (2026-12-11). GitHub is free. Then push there every branch that
  has moved since: `develop` after `04df3b5`.
- **Under way on `feature/client-ids`, for 0.3.0: a takeover missed behind a
  head notice.** Dagda's current view can be older than the head a notice
  names, so a read at that view just after a notice can miss a takeover. Two
  tests force it on the real store and were red on `fa2cabf` with Dagda 0.8.2
  (2026-12-11): `ClientIds.ATakeoverTheViewHasNotReachedEndsTheFirst` and
  `ClientIds.ATakeoverToldOfDuringAClaimEndsTheFirst`. The fix, in the
  worktree and not yet built or committed:
  - after a claim, judge by the register the notice itself showed while the
    claim was in flight; no read at all;
  - when a change walk fails (`check_all`), read every live client id with
    `get_register_at` at the newest notice's `after`. If one is not read,
    start the whole pass again at the newest notice, never at the view. A
    later change walk does not list a takeover missed here, as both of its
    heads hold it. Dagda 0.8.6 holds a head while it is walked; nothing more
    than the restart is built round that.
  Next: each test once, green, then the suite once; commit; merge into
  `feature/client-bounds` and `feature/suback-bound`; GitHub only.
- **Then, on `feature/retained`, before 0.3.0: a retained read that fails**
  (the local read, a page, or a large payload's object). Today it is logged,
  and the subscriber keeps an old message or none. Build what the maintainer
  chose (Decisions, 2026-12-11): the subscription goes live first, the
  retained messages are read before the SUBACK, with a bounded number of
  tries. Tests: a failed read gives 0x80 and no subscription; a failure part
  way closes the connection; a message published during the tries never
  arrives older after newer; an unsubscribe or a disconnect ends the tries.
  Correct the comment in `retained.cpp` `matching()`: a local read covers
  this node's own commits, and a peer's accepted branch only after the merge.
- **Signed `char`** (the coordinator, 2026-12-11). Dannan 0.9.0 to 0.14.2 can
  lose names past ASCII in its agreement on a node whose `char` is signed
  (x86-64, macOS). Neither Lir nor Dagda 0.8.5 uses that agreement, so Lir's
  amd64 packages are not held by it. Every release gate still has one run
  where `char` is signed: the hosted x86-64 job on the commit to be tagged,
  its failures read, or `-fsigned-char` on a build node where that job cannot
  install a dependency. It covers the retained and client id suites with a
  topic and a client id past ASCII, through write, read and restart. Both
  tests are to be written, after the two fixes above.
- **Before 0.3.0 is tagged** (the coordinator, 2026-12-11): one commit of 1,
  100 and 1000 claims timed once on three build machines with a disk each,
  with clients connected and publishing. It runs on Dagda 0.8.5, after the
  suite there, so that the figures are those of the version 0.3.0 ships on.
  If the worst times are above those in `TODO/2026-12-11-joined-claims.md`,
  or 1000 at once are not all accepted, the table goes to the coordinator
  before any bound is changed. Its scratch tools are written and not yet run
  (`build/ci/rows/README.md`).
- **The client id over 8192 bytes is fixed** (`e339d39`; `COMPLETED.md`,
  2026-12-11), on `feature/client-ids` and both branches cut from it. No
  catch-all goes around the strand: it would hide the next one.
- The history test is corrected and on all three branches that hold it
  (`COMPLETED.md`, 2026-12-11).
- The one full suite run is on Dagda 0.8.5, when the coordinator says it is
  staged.
The repin, the squash merges and wills wait on Dagda. All branches are pushed
to both servers; each is cut from the one before:

- `feature/retained` (`9479a6b`) and `feature/client-ids` (`fa2cabf`), on the
  installed Dannan 0.14.1 and Dagda 0.8.2. `feature/client-bounds`
  (`068f377`) and `feature/suback-bound` (`b49c946`) are both cut from
  client-ids; since their last suites each has the long client id's fix and
  the joined claims merged in, built, and tested in part. All four have merged `develop`'s whole
  fix for the crash on stop, resolved by hand in `tools/lir_node.cpp`. Since
  then client-bounds is built and tested (at `8ec3989`: 338 of 339, the one
  failure corrected since), and so is suback-bound (below). The first three take turns
  in the worktree `../lir-wt-bounds`; suback-bound is in
  `../lir-wt-clientids`.
- `feature/suback-bound` (tested whole at `7fd7cc0`): the bound, with a real-time test of it at
  Delivery and one at the SUBACK, which pass, and the same two in simulated
  time, which fail until Dannan 0.15.0. On client-ids itself the bound is
  reverted (`797bb16`).
- Its last full suite, on `7fd7cc0` with Dagda 0.8.2: 327 passed, 3 failed,
  6 disabled (`COMPLETED.md`, 2026-12-11). The failures:
  - `Delivery.ASlowPeerIsNamed` and
    `Link.ASlowPeerHoldsTheSubackOnlyToItsBound`, the simulated-time pair;
  - `ClientIds.AfterAHealTheOlderConnectionEnds`, Dagda's
    defect in 0.8.2; it passes on the commit that fixes it. It asks for the takeover
    within 30 s of world time after the heal.
- **The crash on stop is fixed on `develop`** (`COMPLETED.md`, 2026-12-10),
  and `feature/client-bounds` is tested with it, stops under load included.
  - Why the drain runs out is Dannan's: each `Fanout::unsubscribe` sorts and
    advertises every prefix left, so N filters cost N squared, and all the
    io threads wait in it (stacks, 2026-12-10). Dannan confirms the cause
    and proposes one advert for a burst of changes, in 0.16.0 (not 0.15.0;
    it waits on the maintainer's word), with nothing for Lir to change.
    Until then, a node with that many subscriptions may end
    by the 30 s bound. Lir works round nothing.
- basemind stays at 0.26.0 with its present tool names (the coordinator,
  2026-12-10): 0.34.0 has no build for this machine and was rolled back.
  Nothing needs reopening or renaming. Lir does not update it itself.
- Dagda 0.8.1 and later can delete live data on a store first written by
  0.5.0 (2026-12-11; the fix is for 0.8.5). Lir is not exposed: no deployed
  Lir uses Dagda, and no store of 0.5.0's is carried forward. By
  Dagda's reading the fault does not touch two register spaces with no
  provider, which is what 0.3.0 ships, on a store made by 0.5.1 or later;
  Dagda adds that case to its tests.
- Two faults of Dagda's in every version to 0.8.5 (the coordinator, 2026-12-11;
  Dagda has run its restore cases; the fixes are planned for 0.8.6). Neither
  holds 0.3.0.
  - A node restored from a backup can lose acknowledged writes without a log
    line: it reuses commit numbers its peers have seen from it. Its peers'
    acknowledged writes can go too, at every node, when it lost fewer commits
    than it has made since. A plain restart does not do this. The cure,
    proven by Dagda on 0.5.0, 0.7.0, 0.8.2 and 0.8.5's code: an empty file
    named `author-chain-broken` in each space's directory under `heads/`
    before the restored node first starts.
  - 0.8.6's guard can refuse a restored node's lease calls with an error
    until its peers have been heard. That touches the wills design; the
    coordinator passes on the exact error. Build nothing on it before.
  - A removed key can come back from a node whose state is older than the
    tombstone window, if it holds commits its peers never saw. Both of Lir's
    spaces are on Dagda's default, 30 days; a returned client id has expired
    and does no harm, so this is cleared retained messages only.
  - Both are named in `docs/contract.md`, section 6, on the branches;
    `LLMS.yaml` names them at 0.3.0. No node of the standing cluster is
    restored from an old copy; one that lost its store joins empty. Emptying a
    store on this account is asked of the coordinator first.
- Lir stays on Dannan 0.14.1 for now. 0.14.2 (on apt, 2026-12-11) fixes two
  faults of `http::Server`, which Lir does not use: its changelog asks
  nothing else. Lir's next Dannan is 0.15.0.
- Dannan rewrote its history on 2026-12-11: every commit has a new id, the tags
  keep their names, and no code changed. Lir pins by tag, so nothing moves. A
  clone of Dannan made before is fetched with `git fetch --force --tags` and
  reset, never merged, and from GitHub only until the coordinator says the
  forge has the new history.
- The repin skips Dagda 0.8.3 and 0.8.4 for 0.8.5 or later (the coordinator,
  2026-12-11, for the fault above). Nobody installs either on a build node,
  and Lir does not repin or merge, before the coordinator lifts the hold.
- At the next release `LLMS.yaml` gets `project.version` (optional, format
  0.8.0; the coordinator, 2026-12-11).
- `LLMS.yaml` is on `develop`, in format 0.7.0, and its checker passes. It
  refers and does not contain (the maintainer, 2026-12-10: "the file should
  REFER to other things"). Edits that are known:
  - with the merge of retained messages: Dagda among the dependencies, and
    the conformance notes;
  - with `feature/client-bounds`: the limits under its `MQTT listener`;
  - with Dannan 0.15.0: post-quantum TLS, once a test proves a client
    listener negotiates it (Lugh finds that 0.14.1 sets no groups, so
    OpenSSL's defaults apply; not checked in Lir);
  - at 0.3.0: the `lir` package, "no release holds the broker" dropped, and
    `checked_against` once the whole file is compared;
  - a sentence on whether what Lir serves over TLS is post-quantum yet, after
    checking the code (the order for the file asks for it);
  - `manifest` on Dannan, Dagda, Lugh and Louhi, once each gives its own.
  Name or link only projects whose repository is public on GitHub.
- The heal test passes 10 of 10 on Dagda `1d9ab558`, each heal in under
  0.3 s (`COMPLETED.md`, 2026-12-10). Dagda and the coordinator have the
  times. No Lir test looks for objects
  missing after a heal, or stops a node during a merge.
- The suite's segfault came with Dannan's `efe1126` and is gone with Dannan's
  locked simulated clock, which goes into 0.15.0. With both, all four
  slow-peer tests pass, so `feature/suback-bound` waits only for that tag.
- Hosted CI (approved by the maintainer, 2026-12-10): `.github/workflows/ci.yml`,
  first one job, arm64 in `debian:trixie`, on a push to `develop` or `main` that
  changes code. Its commands passed first in a clean container on a build
  node, and its first run passed in 8 minutes (48633251109). A failure is
  fixed the same day or the job is disabled. `main` gets
  it at the next release. `develop` now builds only on published packages,
  so the Dagda repin reaches it only once those are on apt. An x86-64 job
  runs beside it since 2026-12-11 (the maintainer's word); no build node can
  prove it first. Both pass (48773983089, 287 of 287 each). The job holds
  every `libdannan*` package at the pinned version: naming `libdannan-dev`
  alone failed once 0.14.2 was on apt. The Dagda repin does the same for
  `libdagda*`, here and in `deb.yml`.
- Intel packages (the maintainer, 2026-12-10): amd64 versions of all
  packages, built by `.github/workflows/deb.yml`, started by hand
  (`docs/packaging.md`). 0.2.1's are on apt, with
  Dagda 0.8.2 and Dannan 0.14.1 for amd64 (the coordinator, 2026-12-11). Every release from now on gets its amd64
  packages straight after its tag. `deb.yml` does not install Dagda yet; when
  it does (0.3.0), it names the version, since an unversioned `libdagda-dev`
  on amd64 is 0.8.4, live by accident and not to be used. Whether 0.1.0 is published at all is with
  the maintainer.
- Long jobs on a build node run detached with a log file there, so that
  closing the session does not end them.
- The standing cluster was read after its nodes' reboot (2026-12-10): all
  four members up, in the majority and agreed on the roster.

- `develop` (code at `a7ac823`, release 287 of 287, 6
  disabled; no Dagda). It is the broker, step 2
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
1. Repin to Dagda 0.8.5, once Dagda has tagged it and the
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
   coordinator's finding, 2026-12-10: a node may admit anonymous clients, and
   `develop` sets no limit):
   - Written and tested on `feature/client-bounds`: connections per node,
     subscriptions per client, a deadline to the CONNECT, bounds on a slow
     WebSocket reader, on an unread message and on what is kept while a
     client id is claimed (`COMPLETED.md`, 2026-12-10). The figures are in
     `$lir/nodes/<id>`, `lir-node(1)`, `config.yaml` and `docs/contract.md`
     there.
   - It merges after client ids, at the repin.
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
     left null throws (Dannan `05d2a0f`).
   - A peer stopped cleanly no longer makes its neighbour read as a
     minority (Dannan `a4ef1b9`): check what Lir's status topics say then.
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
7. The status and admin dashboard, on Dannan's HTTP core. It is built from
   the start as a Tir Admin plugin that also runs standalone (the maintainer's
   plugin split, relayed 2026-12-11; `../tir-admin/docs/plugins.md` and
   `../tir-admin-ui/docs/using.md`, read before its design, which still
   names `@lugh/admin-ui`). Lir's HTTP, the claim board's endpoints included,
   answers CORS ("Every API needs to do CORS", the maintainer, relayed the
   same day) from Dannan 0.16.0's HTTP core, never Lir's own, and requires
   its own scope in the token. Then move the standing cluster onto current code, with a plan for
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
  `contract::TimeWait` in world time (`efe1126` on `feature/crypto-ports`,
  pushed 2026-12-10, its suite 1599 of 1599). Lir's four slow-peer tests pass
  with it and the locked simulated clock; they are rerun on the 0.15.0 tag. `sim::Time` and `NodeClock` now take a `World&`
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
- **Dagda 0.8.5:** prompt convergence after a heal, and the collector's
  fix. The coordinator says when it is staged; Lir skips 0.8.3 and 0.8.4.
  Nobody installs either on a build node, which stay on 0.8.2.
- **Dagda, later:** 0.9.0 (the v19 prepare, on Dannan 0.15.0), then the
  v20 cut in 0.10.0 (contract 9, SHA-384 ids); the log (D9: QoS 1 and 2) and D1/D2
  placement (sessions), unscheduled.
- **Lugh:** nothing. 0.8.0 is on apt for both architectures with `lugh-dev`
  and `lugh-topics-dev` (`lugh::client_topics`, which breaks the Lir and Lugh
  cycle). Lir 0.3.0's plugin links `lugh-dev` only (Lugh, 2026-12-07), ships
  as its own package and copies no Lugh source.
- **OASIS:** an approved MQTT-SN 2.0 Committee Specification.

What Lir owes others:

- **Louhi and AthenaSIP:** the broker with retained messages and wills,
  in Lir 0.3.0.
- **The claim board:** the standing cluster on current code, after
  retained messages.

## Decisions

Not reopened without asking the maintainer.

- (2026-12-11, the coordinator) The joined claims' bounds: 1000 claims and
  1 MiB a commit, 3000 claims and 2 MiB waiting, all settable. Reason: a claim
  must be in a commit within 5 s, so a queue that admits more only refuses it
  later. The refresh goes one commit at a time between claims, or it would
  hold every new CONNECT for seconds.
- (2026-12-11, the coordinator) CONNECTs refused in a burst are fixed in
  0.3.0 by committing the waiting claims together; the 10 s deadline is not
  raised. Reason: "A restart that refuses most of its clients is a fault to
  fix, not a deadline to raise." Lir joins them, not Dagda: Dagda's list of
  operations is made for it, and Dagda does not plan to join commits.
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
  "no hosted CI" of 2026-12-07; linked packages stand, and arm64 only stood
  until the next decision.
  Reason: failing runs were mailing him, and he wants working ones.
- (2026-12-11, the maintainer) When the retained messages for a SUBSCRIBE
  cannot be read after a bounded number of tries, the client is told: the
  SUBACK reports failure for that filter and the subscription is dropped;
  when it fails part way through the list, the connection is closed, with a
  reason in 5.0. 3.1 has no failure code, so there it is always closed.
  Reason: a subscriber left believing it has everything is the worst outcome.
- (2026-12-11, the maintainer, through the coordinator) No brute force
  repetition of tests. A race is found by reading and shown by a test that
  forces it: once red without the fix, once green with it, then the suite
  once. A test that needs repeating to fail does not force the order yet.
- (2026-12-11, the maintainer) Hosted CI builds and tests x86-64 as well as
  arm64. Reason: Lir ships amd64 packages, and nothing else tests `develop`
  there before a release. He also had pull request 3 closed: it bumped an
  action that `ci.yml` no longer uses.
- (2026-12-10) The client limits' defaults stay 10000 connections, 1000
  subscriptions and 10 s to the CONNECT. Reason, measured on one node: 10000
  idle clients take about 250 MiB, and one client at its limit 1.2 MiB. Not
  bounded by them: every client at its limit at once (about 11 GiB).
- (2026-12-10) A stopping node waits up to 30 s past its drain for the last
  link, then ends with exit 1 and destroys nothing. Reason: every link refers
  to the server, so destroying it under one crashes, and a wait needs a
  bound; 30 s of drain and 30 s more end within systemd's 90 s.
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
