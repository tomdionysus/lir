# Lir - Active Work

Last updated: 2026-12-23. `COMPLETED.md` is the record of what landed;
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

**In progress and next, 2026-12-24 (each is detailed below):**
1. The adoption of Dannan 0.15.0 and Dagda's develop: `feature/dannan-0.15`
   builds and passes (`COMPLETED.md`). It is merged into
   `feature/client-bounds` (`40b50a4`) and `feature/suback-bound` (`c5bf494`),
   whose suites have not finished. client-bounds is built on node-d (tree
   `/root/lir-work/view/cb2`); its suite was stopped after 257 passes and no
   failure, when the scheduler took the cores for a priority session
   (`cb2-partial.log`), and is run again from the start. suback-bound (`sb2`)
   is not built.
2. The figures advert's mend, `feature/figures-retain`: never compiled.
   A session has one place in the queue, and a second wait replaces the first:
   Lir's (2 cores, any node, claim name `branches`) serves 1, then this, the
   claim's text changed between them.
   A claim that looks idle can pass to another session before its `until`:
   read the board again before each run on a claim, not only the first.
3. The Tir Admin plugin's API: in hand, `feature/admin-api`
   (`../lir-wt-api`), cut from `feature/dannan-0.15` with the screens merged
   in. Written: three ports and their fakes, and every route
   (`lir/admin/*_routes.*`) with its tests on a loopback server
   (`lir/test/fixtures/admin_server.h`); `GET /nodes` reads
   `Views::figures`. All three adapters too: `broker/retained_admin.*`
   (`2dee41b`), `broker/client_registry.*` (`6101684`) and
   `admin/node_client_calls.*` (`6bae677`). `admin/cluster_source.*` is
   written and each node advertises its version (`07fcb61`, the tip). **None
   of it compiled, no test seen red.** Next: `lir::edge::Admin`.
4. Naming `later_write_wins` for Lir's two register spaces: waits for Dagda
   to say the names are on its develop.

Nothing is open with the maintainer from Lir. Their yes is still needed for
every tag and release and for the standing cluster's upgrade. Hosted CI on
`develop` was green on both architectures at its last code change (`588044e`).

Merging client ids, client-bounds and
suback-bound waits on one move: the stack takes Dagda 0.9.0 (not tagged) and
Dannan 0.15.0 (tagged) together, one way (the coordinator, 2026-12-23).

**Dagda 0.9.0 is held for keep-both** (Decisions, 2026-12-24; no date). In a
new space, two writes to one key made on both sides of a split are both kept
at the heal, and a write with no condition to that key is refused until its
owner settles them, unless the space names `later_write_wins`. The design is
accepted: Dagda's `TODO/2026-12-24-keep-both-design-2.md`, on its
`feature/upgrade-check`. Lir's rows, recorded there:

| Space | Rule | Majority |
|---|---|---|
| Retained messages, client ids | `later_write_wins`, named at every open; no settle path | not asked |
| Wills (not built) | `keep_both`, Lir's proposal: a dropped will would leave no sign | asked |

- Why the first two must name it: any node writes them with no condition
  (`retained.cpp:92-120`; `client_ids.cpp:122-162` on the branches), and one
  conflicted client id would refuse its whole commit, up to 1000 claims.
- They ask no majority, so a node cut off alone still answers finished and
  both sides of a split serve (Decisions, 2026-12-01).
  `Registers::defaults()` asks none and will not.
- Rolling upgrade: these two spaces open at once, and naming the rule for a
  space founded before 0.9.0 is accepted. A `keep_both` space is refused
  (`form_not_read`, retryable) until every member is on 0.9.0 or retired.
- Wills ask through `heads::RegisterOptions::majority`, set alike on every
  node, as no head records it; without it `held` is never more than 1. For
  the redesign: what a CONNECT with a will gets on a node cut off alone (its
  put is kept, but answers `short_of_majority`), and how a put meeting
  another node's remove is settled.

When the names are on Dagda's develop: a feature branch against it, tests
first. Both spaces name the rule, and a topic and a client id written on both
sides of a split are written again after the heal. Lir does not move to 0.9.0
without it. The heal test runs again on that Dagda: a result from the
adoption's prefix is of the behaviour before it.

**Meanwhile (the coordinator, 2026-12-23, on the maintainer's yes):** while a
release is awaited, build and test against the upstream's develop from a
private prefix, on a feature branch, behind critical-path work. Merge to
`develop` only after the tag; nothing is packaged, released or deployed on an
untagged pin; an integration fault goes to the upstream session and the
coordinator at once. For Lir: Dagda's pushed develop (`cbe0fbf78`, read
`origin/develop`, the local branch lags) needs Dannan 0.15.0, so one prefix of
the two serves all three branches. Dannan's own develop is 0.16.0, which that
Dagda does not take. All three branches took `develop` in on
2026-12-23.

The adoption is `feature/dannan-0.15` (`c342ee6`, on both remotes, in
`../lir-wt-ids`, cut from client-ids `6b4bd2c`). Built and passed on a build
node, 2026-12-24. The prefix is Aonbharr's, read only, on all four build nodes
at `~/aonbharr/build-cbe0fbf78/prefix/usr`. Lir's copy, on node-c and node-d, `/root/lir-work/view/prefix-cbe0fbf78`; the tree beside it is `adopt`.
Copying needs cores held; `CMAKE_PREFIX_PATH` at the copy's `usr` is enough to
find it before the installed packages. Left to do:
1. client-bounds and suback-bound: build each, its suite once. The slow-peer
   tests (`Delivery.ASlowPeerIsNamed`,
   `Link.ASlowPeerHoldsTheSubackOnlyToItsBound`) are on suback-bound.
2. What the status topics say on a clean peer stop.
3. Random ids (`client_ids.cpp`, `link.cpp`) still use `RandomId::random()`;
   the injected `random(crypto::Entropy&)` is an IoC finding.
`debian/` and the workflows keep the old pins until the tags. Upstream's
exact sources are in `build/ref/`, untracked.

**Build nodes:** four, all in the standing cluster; none is preferred, build
cold on any free one. Each has `libdannan-dev` 0.14.2 and `libdagda-dev`
0.8.6. Dagda's package config takes only its exact version, so a branch still
pinning 0.8.2 is configured with `-DLIR_DAGDA_VERSION=0.8.6`
(`build/ci/merge-run.sh` passes extra CMake options).

**Next:**
1. The heal test, once, on Dagda 0.9.0, and its result to Dagda. A node's
   first commit to a space at genesis surveys its peers (2.5 s) within the
   commit's deadline, then founds; a survey cut short is refused at once
   (Dagda cbe0fbf78: `MutationSettled::refused`, "not founded: the survey was
   cut short by the read's time point: ..."). Lir's 5 s client id deadline
   stays above the 3 s or so this needs; a refusal already reaches the client
   as its CONNECT refused, with the reason (`client_ids.cpp:148`, on the
   branches). The test is unchanged and nothing is worked round.
2. Dagda 0.9.0: client ids and client-bounds, each with the suite once,
   the 1/100/1000 rows, a red run of each new guarantee test, and the
   squash merges ("Next, in this order" 1 below).
3. In the same move, Dannan 0.15.0: the slow-peer tests, then suback-bound.

**The Tir Admin plugin comes next** (the maintainer, relayed by the
coordinator, 2026-12-23: "Your Tir Admin plugin should be higher priority."):
ahead of Lir's other work off the critical path; the adoption is on it. The design is
`TODO/2026-12-23-admin-plugin.md`, newest on `feature/admin-api`
(`../lir-wt-api`): read that one.
1. Done: the screens, on that branch, unmerged (`COMPLETED.md`). Their hosted
   CI job runs on `develop` and `main` only, so first at the merge.
2. Asked of Tir Admin and in its library's plan, not waited for: export
   `Shown`, `Heading` and `Copyable`, which would replace `ui/src/page.tsx`.
3. The standalone page's password sign-on comes with Dannan's kit (Decisions,
   2026-12-23). The page takes a configured token until then, and needs the
   form once the kit's route is on Dannan's `develop`. Lugh's sign-on on the
   page is not written either.
4. The API, on `feature/admin-api`, in a private prefix of Dannan's `develop`
   and Dagda's `feature/dannan-0160`. Merged after both are tagged. Tests
   first, in this order:
   - done: two ports in `lir::contract`, `connected_clients.h` and
     `retained_admin.h`, with their fakes (`test/fixtures/admin_ports.h`);
   - done, not compiled: the routes in `lir::admin`, on `dannan::admin::Api`
     (retained, clients, nodes), and `contract/node_clients.h`. Their tests
     drive a server on the loopback, as Dannan's `admin_api_test.cpp` does;
   - done, not compiled: `RetainedAdmin` over `broker::RetainedSpace`, with
     `broker_retained_admin_test.cpp` (Decisions, 2026-12-24, on `size`);
   - done, not compiled: `ConnectedClients`, as `broker::ClientRegistry`, which
     each `broker::Link` enters and leaves; `edge::Server::clients()`;
   - done, not compiled: `NodeClients`, as `admin::NodeClientCalls` over
     Dannan's calls, with `admin_node_client_calls_test.cpp`;
   - the settings are written with their tests (`edge/settings.*`; the timing
     keys in milliseconds, `_ms`, as Dannan settled on 2026-12-24);
   - next, `lir::edge::Admin` (`edge/admin.{h,cpp}`, test
     `edge_admin_test.cpp`), in `edge::Server`'s shape: given the ports it
     reads, it builds its own `admin::Api`, `Common`, `DannanRoutes`, Lir's
     three route classes, the `http::Server` and its `StreamListener`; `start()`,
     `port()`, `stop(executor, done)`. Given: `AdminSettings`, the TLS tuning,
     a `Verifier&`, the `Context&`, `Node::votes`, `clock_offset_bound`,
     `RetainedAdmin&` (`broker/retained_admin.h`), `NodeClients&`,
     `Views::figures`, `readiness`, `TimeSource&`, `WallClock&`, `FileSystem&`.
     With `admin.ui`: `Admin` reads its `.well-known/tir-admin.json` once at
     construction (`storage::read_whole`), refuses to start on one that does
     not parse, and gives it to `Common` as the manifest; one `StaticSite`
     (`immutable_prefix` `/assets/`, `spa_fallback` on) is `Common`'s module
     under `/admin/`. **The standalone page is served there too**, not at `/`:
     Vite's `base` and the router's `basename` are `/admin`, so the kit's one
     route serves the page, its own paths and its files, and `/` is an open
     route that redirects to `/admin/`. A catch-all at `/` would take a missing
     `/api/` path, and make another method on one a 405, before the Api's
     fallback. Without `admin.ui` the manifest is `contract` and `version`
     alone. `/ready` is ready while the node's health is `ready` or `degraded`,
     and says why in a fixed sentence, never a check's reason (the route is
     open); `/api/v1/node` carries the reasons. `stop`: `http::Server::stop`,
     then the listener's `close_all` after a `stop_bound` (5 s), which cuts a
     client that is not taking its answer. Its `done` comes only once no
     handler holds a request (Dannan's connection lives as long as its
     exchange, `http/server.cpp:205`), so a node's late answer never finds
     `Admin` gone; a request held by a handler is waited for, within the
     calls' own deadline. Tests first: a path missing under
     `/api/v1/` answers the kit's 404 with the page served; a page's own path
     answers the page; the manifest's entry is served, with CORS for a listed
     origin; no page, API alone; each of Lir's routes is there; stop waits
     for a request still held, and cuts a client that takes nothing. For them: `run_in_real_time` moves out of
     `edge_server_test.cpp` into a fixture, and `AdminServer::ask`'s request
     becomes a function both use;
   - the headers `Admin` wires were read again on 2026-12-24 (Dannan's
     `build/wt-develop`): `http::Status` is Beast's (`Status::found` for `/`),
     `ServerOptions::{time, wall, entropy, error_body}`;
   - **found 2026-12-24, to be mended with it, tests first**: a client's `{id}`
     becomes `<node>_<connection>`, not `<node>.<connection>`: `StaticSite`
     takes a path with a dot for a file, so the page's own
     `/admin/clients/<id>` was a 404 when loaded again; `/admin` redirects to
     `/admin/` as `/` does, as the router's own root path has no last slash;
   - `ui/vite.config.ts`: `base` `/admin/` for the page, the manifest's entry
     `/admin/plugin-<hash>.js`; `ui/src/main.tsx`: `basename` `/admin`;
   - **written** (`07fcb61`), not compiled: `/api/v1/cluster`, `admin/cluster_source.*`, a `ListSource<ClusterMember>`
     whose states are `DannanRoutes::members()`'s, so it never disagrees with
     `/api/v1/dannan/members`: `present` is `up`, `draining` is `leaving`,
     `silent` and `departed` are `down` (the contract's own mapping). The
     address is the record's `host:port`; the version comes from
     `Views::figures` (`NodeFigures::version`, last member), advertised as
     `version` in `lir.figures` by `edge::Server::tick` (additive;
     `docs/contract.md`), empty where not known. Filtering and order are the
     kit's `VectorSource`. The cluster's `id` is the service's name, `lir`, as
     the contract's example has it;
   - then the root, `tools/lir_node.cpp`: `register_client_calls` in
     `spec.prepare`; `NodeClientCalls` over `server->clients()` on every node,
     admin listener or not, its deadline below `admin.deadline_ms`; a
     `TokenStore` over `admin_tokens`, which on SIGHUP reads the configuration
     again (`Program::settings()` is the start's) and keeps the tokens in force
     when that fails. Stopped in this order: `Admin`, the calls, the server,
     the client ids, the retained messages, the store;
   - then a first compile in the private prefix, each test seen red once.
   To check: that a WebSocket client is in the registry (`edge.cpp` passes it,
   no test says so).

**The figures advert** (found 2026-12-23): on `develop`, `edge/server.cpp:106`
says `retain_available: false` in `lir.figures`, though CONNACK has offered
retained messages since `039899e`, so `$lir/nodes/<id>` says it wrongly.
`feature/figures-retain` (`../lir-wt-figures`) has the test (`e3ca39a`), then
the line (`0b0c143`), **not yet built**. In order: the
test red at `e3ca39a`, green at `0b0c143`, the suite once, a squash merge, and
hosted CI.

**Come in since (the coordinator, 2026-12-16), nothing built for any:**
- 0.4.0, before the claim board moves to it (the maintainer, 2026-12-15,
  relayed): document `GET /retained`'s entry shape, `qos` and `retain`
  included; deliver retained repairs to subscribers, deletions included; a
  gap signal on lost messages; retry `catch_up`. As recorded they ship with
  wills, which 0.4.0 is held for; splitting them is the maintainer's to rule.
  Detail: the coordinator's `ACTIVE.md`, Decisions of 2026-12-15, and the
  Tir ML session.
- 0.3.0, the library release on Dannan 0.15.0 (`liblir-mqtt0.3`,
  `liblir-client0.3`, `liblir-dev`), not waiting for 0.16 or for wills. The
  number is settled; the release needs the maintainer's yes, and Dagda 0.9.0's
  move first. Lugh waits for it, and has been sent the number and `391a379` to
  build in its own prefix; a compile error comes back here.
- No branch of Lir uses Dannan's agreement or its commit stamps, so the
  stamp fault in Dannan 0.15.0 does not reach it.

**State.** Retained messages are on `develop` (2026-12-23), the client told
when they cannot be read. Tests of
a topic and a client id past ASCII, through write, read and restart, pass on
retained and client-ids. One run of every release gate has `char` signed:
the hosted x86-64 job on the commit to be tagged, its failures read, or
`-fsigned-char` on a build node where that job cannot install a dependency
(the coordinator, 2026-12-11).

**Branches**, all on GitHub and the forge. The three with the adoption take
Dannan 0.15.0 and Dagda's develop `cbe0fbf78`:

| Branch | Tip | Last run | Waits for |
|---|---|---|---|
| `develop` (Dannan 0.14.2, Dagda 0.8.6) | `039899e` and after | 326 of 326, 2026-12-23 | - |
| `feature/client-ids` | `6b4bd2c` | see the adoption | Dagda 0.9.0 |
| `feature/dannan-0.15`, from client-ids | `c342ee6` | 368 of 369, 2026-12-24, the one mended and green since | Dagda 0.9.0 |
| `feature/client-bounds`, the adoption merged in | `40b50a4` | built; suite stopped part way, to run again | its suite, then client-ids merged |
| `feature/suback-bound`, the adoption merged in | `c5bf494` | not built; after client-bounds | its suite, then client-ids merged |
| `feature/figures-retain`, from `develop` | `0b0c143` | never built | cores |
| `feature/admin-ui` | `d89f6f1` | its screens' checks (`COMPLETED.md`) | goes in with admin-api |
| `feature/admin-api`, from the adoption and admin-ui | `9986170` | never built | Dannan 0.16.0 and a Dagda on it |

Worktrees: `../lir-wt-ids` on `feature/dannan-0.15`, `../lir-wt-bounds` on
client-bounds, `../lir-wt-clientids` on suback-bound, `../lir-wt-figures`,
`../lir-wt-admin` and `../lir-wt-api` on theirs.

**Holds in force:**
- The forge has no hold: the coordinator withdrew it on 2026-12-13 (the
  maintainer: "Forge is a carbon copy of Everything."). Every branch goes to
  GitHub and the forge after each commit.
- No merge of client ids or client-bounds before Dagda 0.9.0. No general
  `apt upgrade` on the build nodes. 0.8.1 to 0.8.4 can delete live data on a
  store first written by 0.5.0; Lir has no such store.
- No node's store is emptied on Lir's account without asking the coordinator.
- The standing cluster runs the old code (`4762186`, Dannan 0.9.2), whose
  `lir.retained` stream can lose retained messages at a rejoin, on four
  build nodes, majority 3 (the newest joined 2026-12-23). Every restart needs
  the maintainer's word.
- A clone of Dannan made before its history was rewritten (2026-12-11) is
  fetched with `git fetch --force --tags` and reset, never merged, from GitHub
  only. Lir pins by tag, so nothing moves.

**Released:** `main` and tag `0.2.1` (`e08008f`) hold `lir::mqtt` and
`lir::client` on Dannan 0.14.1, on apt for arm64 and amd64. `develop` is the
broker at QoS 0, with retained messages, no wills or session expiry; its
limits are in `docs/conformance.md`.

**Open question, with the maintainer:** whether 0.1.0 is published at all.

**Next, in this order.**
1. Dagda 0.9.0 for client ids and client-bounds (the heal test, and the
   rows, which time client id claims); retained merged on 0.8.6 (2026-12-23):
   - the whole suite once on each branch; a heal test failure on 0.9.0 is a
     finding for the coordinator;
   - one commit of 1, 100 and 1000 claims, timed once on three build
     machines with a disk each, with clients connected and publishing
     (`build/ci/rows/README.md`; the tools are written, not run). If the worst
     times are above those in `2026-12-11-joined-claims.md`, or 1000 at once
     are not all accepted, the table goes to the coordinator before any bound
     is changed;
   - repin: read its changelog, move `LIR_DAGDA_VERSION` and `debian/control`,
     hold every `libdagda*` at the pin in `ci.yml` and `deb.yml` (an
     unversioned `libdagda-dev` on amd64 is 0.8.4, live by accident);
   - squash-merge client ids, then client-bounds, to `develop`,
     each branch deleted after its check. `LLMS.yaml` changes with them: Dagda
     among the dependencies, the conformance notes, the limits under its
     `MQTT listener`.
   One hazard stays open: a retained payload's object whose commit fails stays
   unclaimed, and only Dagda can free it.
2. Wills: `2026-12-10-wills.md`, not built, and its section on splits is
   wrong. Owed by Dagda: the design of its fix to the lease limit (a released
   lease's record goes away), evidence that names the holders that confirmed
   a commit, a register put that answers that another node holds the key
   without a majority, and what a node sees at a heal. Known: both sides of a
   split can take a lease once `dead_after` has passed, on purpose; and
   0.8.6's guard can refuse a restored node's lease calls until its peers are
   heard (the coordinator passes on the error). Then redo the design and put
   its questions to the maintainer. Build nothing on any of it before.
3. AthenaSIP's liveness scenario passes
   (`lir/test/scenario_liveness_test.cpp`).
4. Release 0.4.0, a minor: tagged when the full matrix passes once.
   - The Lugh plugin is its own package on `lugh-dev`.
   - Known limits, Dagda's two included, unless 0.8.6 has fixed them: a node
     restored from a backup can lose acknowledged writes (the cure is an empty
     file `author-chain-broken` in each space's directory under `heads/`
     before its first start), and a removed key can come back from a node
     older than the tombstone window of 30 days. They are in
     `docs/contract.md`, section 6, on the branches.
   - `LLMS.yaml`: the `lir` package; "no release holds the broker" dropped;
     `project.version` added; `checked_against` set once the whole file is
     compared; one sentence on whether what Lir serves over TLS is
     post-quantum yet, after checking the code. Its path goes to the
     coordinator before the tag.
   - arm64 packages from the tag on a build node, amd64 straight after by
     `gh workflow run deb.yml -f version=0.4.0`; `deb.yml` installs Dagda by
     then, its version named. Try the installed package.
   - Tell the coordinator, Louhi, AthenaSIP and Lugh.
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
7. The status and admin dashboard, on Dannan's HTTP core (raised
   2026-12-23: see "Resume here"). It is built from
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
  - Test once. A new test of a race runs once red without the fix and once
    green with it, then the suite once; no repeats (Decisions, 2026-12-11).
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
  Reviewed 2026-12-16 (Dannan's 0.16.0 design, 5c): R is a digest, compared
  for equality only, which will do. Lir's side: the slot is that of a topic's
  first level, so a filter holding its whole first level stays in one slot;
  `a/#` needs the prefix `a/` and the name `a` guarded together, as it also
  matches `a`; after a refusal Lir reads again and never retries with the R
  it was handed. Agreed with Dannan the same day, not built yet: that pair in
  one guard; `changed_at` with each value, to match it to R; a version byte
  in R; a plain hash (0.08 ms at 100 names, 5 ms at 10,000, twice on each
  acceptor). The claim board has 4 names under its prefix, 8 in its tree.
  Left to Lir's design: the guard sees one slot only, so Lir refuses a filter
  without a whole first level, and a topic whose first level is another;
  each name Lir forgets in a slot refuses the guards open there once, so
  forgets must be rare; and a bound on the names under a guarded prefix.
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
  fix ("Next" 1).
- **Dagda 0.8.6:** a head being read is held, with a typed "head not held";
  a notice only after the view has moved; the guard for a restored node. And
  for wills, "Next" 2.
- **Dannan 0.16.0:** one advert for a burst of unsubscribes (until then a node
  with very many subscriptions may end by the 30 s bound when it stops), and
  CORS in its HTTP core. It waits on the maintainer's word.
- **Dagda, later:** 0.9.0 (the v19 prepare, on Dannan 0.15.0), then the
  v20 cut in 0.10.0 (contract 9, SHA-384 ids); the log (D9: QoS 1 and 2) and D1/D2
  placement (sessions), unscheduled.
- **Lugh:** nothing. 0.8.0 is on apt for both architectures with `lugh-dev`
  and `lugh-topics-dev` (`lugh::client_topics`, which breaks the Lir and Lugh
  cycle). Lir 0.4.0's plugin links `lugh-dev` only (Lugh, 2026-12-07), ships
  as its own package and copies no Lugh source.
- **OASIS:** an approved MQTT-SN 2.0 Committee Specification.

What Lir owes others:

- **Louhi and AthenaSIP:** the broker with retained messages and wills,
  in Lir 0.4.0.
- **The claim board:** the standing cluster on current code, after
  retained messages.

## Decisions

- (2026-12-24, Lir) A retained payload kept as an object has its length
  recorded in its register, in the payload's place; one written before that
  says `null` in the admin API. Reason: Dagda gives no object's length without
  reading it, and older nodes already replace that payload with the object.
- (2026-12-24, Lir) An administrator's clear tells subscribers after its
  commit, and not when a later write of the topic waits on that node. Reason:
  that write's publish has reached them, and an empty one after it would say
  the topic was cleared.
- (2026-12-24, the maintainer, relayed by the coordinator) A program may
  declare "later write wins" for a space when it opens it: "Yes, by name,
  never default". Lir declares it for retained messages and client ids.
  Reason: MQTT keeps a topic's last retained message, and a later CONNECT
  takes a client id over.
- (2026-12-24, the maintainer, relayed by the coordinator) A majority space
  counts the agreed members, so a lone node answers short of majority.
- (2026-12-24, the maintainer, relayed by the coordinator) Dagda 0.9.0 is not
  tagged until keep-both is in and gated. A cut-off node's write is "Kept, not
  yet safe"; kept-aside values go "Only when the owner settles"; a blind write
  to a conflicted key is "Refuse, showing both". Reason: after a split longer
  than `dead_after`, one of two acknowledged writes to a key was dropped with
  no flag.
- (2026-12-23, the maintainer, relayed by the coordinator) The password sign-on
  of the standalone admin pages is built once, in Dannan's kit, in 0.16.0. Lir
  writes none. Reason: every service's page needs the same one, and no code is
  duplicated between the projects.
- (2026-12-23, the maintainer) The library release on Dannan 0.15.0 is 0.3.0,
  and the broker with wills, once held for 0.3.0, is 0.4.0. Reason:
  `lir::client::Tls` changed incompatibly, a minor's patches keep the ABI, so
  it cannot be 0.2.2; and Lugh's move need not wait for wills. The number
  only: each tag and release still waits for their yes.
- (2026-12-23, the coordinator) A merge is reported as done only with its
  hosted CI run: the retained merge was reported with CI red on arm64.
- (2026-12-23, Lir's own, under P0's rule on external systems) lir-node
  allows classical TLS towards MQTT clients by default, through three named
  relaxations, each logged as a warning at every use and each refused by its
  own setting: MQTT clients and operators' certificates are classical, and
  Lir cannot change them.

Not reopened without asking the maintainer.

- (2026-12-11, the coordinator) The joined claims' bounds: 1000 claims and
  1 MiB a commit, 3000 claims and 2 MiB waiting, all settable. Reason: a claim
  must be in a commit within 5 s, so a queue that admits more only refuses it
  later. The refresh goes one commit at a time between claims, or it would
  hold every new CONNECT for seconds.
- (2026-12-11, the coordinator) CONNECTs refused in a burst are fixed in
  0.4.0 by committing the waiting claims together; the 10 s deadline is not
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
- (2026-12-07, the maintainer) Guarded publish's prefix guard ("nothing
  under this filter written or cleared since R", names created after R
  included) is Dannan's to add, after `transact`, which guards only a
  fixed list of names. Reason: agreement is Dannan's; Lir fakes no prefix
  with an index register of its own, and the board keeps its format.

- (2026-12-13, the maintainer, relayed) "have the agents wait": every tag,
  bump, staging and release waits for his fresh yes. It replaces the ruling
  of 2026-12-07 below to tag on a passing gate.
- (2026-12-07, the maintainer) A minor or patch release is tagged on
  `main` as soon as its full gate passes, without asking; `main` and the
  tag go to origin and the forge, the debs to `tomcully-apt/incoming`,
  and the coordinator and the dependent projects are told. A major bump
  still needs his word. Reason: releases were waiting on him for nothing.
- (2026-12-07, the maintainer, relayed) The build nodes' priority is
  Dannan, Ilmarinen, Dagda, Manannan, Lir, Lugh, with P0 first; Tir ML
  holds 1 core a node.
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
- (2026-11-23, the maintainer) The broker is released as 0.4.0 (0.3.0
  until 2026-12-23) once it
  accepts retained messages and wills, not before: what Louhi and AthenaSIP
  need of it. Confirmed 2026-12-10, knowing that wills wait for Dagda's
  fix to its lease table, after 0.8.4 and DurableStore: 0.4.0 is held for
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
- Designs being built: [`2026-11-23-retained.md`](2026-11-23-retained.md),
  [`2026-12-02-client-ids.md`](2026-12-02-client-ids.md) and
  [`2026-12-11-joined-claims.md`](2026-12-11-joined-claims.md); waiting:
  [`2026-12-10-wills.md`](2026-12-10-wills.md); built:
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
