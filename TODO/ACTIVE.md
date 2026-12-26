# Lir - Active Work

Last updated: 2026-12-26. `COMPLETED.md` is the record of what landed;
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

**First: conform to the new cluster design** (the maintainer, relayed
2026-12-26, lifting the build stop of the day before: "the focus is on
building out and integrating with the new Dannan/Dagda structure. All Tir
projects must conform to it ASAP."). All other work below waits behind it.

**Stood down 2026-12-26, 19:40Z**, by the maintainer's order, relayed by the
coordinator: every project but Dannan, Dagda, TirML and Forestquest finishes its
current task and stops; Ilmarinen mends the forge first. No new runs, branches
or design questions until the coordinator says work starts again. Nothing of
Lir's runs, and it holds no cores and no place in the queue. First on
resuming: queue for 2 cores and run `build/ci/held/run.sh 2` (step 4 below).

The design is Dannan's draft 4g of 2026-12-26, in its working tree; the
rulings are in its `TODO/2026-12-25-cluster-model.md`. Lir answered no
objection to 4f, with its plan, and none to 4g (2026-12-26, the text whose
sha256 starts `6cbc000e`; entries 89-114 of `bfea9e73` and
115-119 of `cbe832b1` the same day). No objection to 120-131 either
(`f3dba9e4`). Entry 128 took Lir's two points on seeding administrators: a
cluster upgraded by founding over its stores is seeded once, where it had no
space for them; only the node that ran the act seeds, and never of itself once
restored or its stores are lost. Changes over several keys or sets
are on hold for every host until their model passes; Lir has none. Questions go to the
coordinator, who puts them to the maintainer.

How Lir maps onto it: two spaces (retained messages, client-id claims), both
merged, `later_write_wins`; no decided calls, no change over several keys, one
domain. Wills will be the only user of a lease. A live node's wills are never
published on a lapsed lease alone (`lease_wait`).

In order, on `feature/cluster-model` (`../lir-wt-move`, cut from
`feature/one-move`), a red test first for each. Step 1's design
is at the head of `TODO/2026-12-02-client-ids.md` there. Steps 1 and 3 (its
waiting part) are written and their named runs are done, green, red and broken
(`COMPLETED.md`, 2026-12-26), and so are step 2's and step 5's. The whole
suite passed once on the branch at `f600741` for steps 1 to 3: 502 of 502.
Step 4 is written and untested. The rest waits on others: Dannan for
the node states and the found acts; Dagda for serving the late data port; both
for the administrators' store.

The first headers of both contracts are out, declarations only: Dannan's
`feature/contract-2` (`dannan/cluster/`: the node states, events, list,
founding, leases) and Dagda's `feature/cluster-contract`
(`dagda/context_v10.h`: the evidence of a merged write, `read_handover`).
Corrections go to the coordinator. The open that names a merged space's rule
is not in them yet.

1. Client-id claims have no expiry and no refresh. The fault, reproduced on
   the old code: the refresh gives an old claim a new stamp, so after a split
   longer than the refresh (an hour) it beats a newer claim made on
   the other side, against `docs/contract.md`. A node removes a claim when its
   connection ends, and its own leftovers after a restart; the claims of a
   node gone for good are cleared on the member events, behind a port.
2. A SUBSCRIBE is granted when retained messages cannot all be read (the
   maintainer, 2026-12-26; Decisions). Written on the branch (`f600741`) and its
   named runs done, red and green; the design is at the head of
   `TODO/2026-11-23-retained.md` there.
3. `lir-node` stays up while it waits for a founding, and says which command
   founds it. A new node refuses CONNECT (0x88; 3.1.1: 3); one with old stores
   serves them. Staying up is written (above). Left: the reason logged is the
   store's own, so the command is named only once Dannan and Dagda answer with
   it; test that against the node states when they work.
4. **In hand.** The admin API's retained DELETE takes If-Held, not If-Match:
   412 `lir.not_held` when this node holds another version; without If-Held,
   whatever it holds is cleared, so the port's `remove` takes an optional
   version. Written with its tests and docs on `feature/cluster-model`
   (`225fd3c`, on GitHub only), not yet compiled. `build/ci/model/lir-held-red.tgz` has the route still on
   If-Match, `lir-held-green.tgz` is the whole. Left:
   - a build prefix with Dannan's develop at `d422d63c` or later (`call->if_held`),
     200 commits past the trial set's Dannan, and a Dagda that builds on it;
   - `AdminRetained.*:RetainedAdministration.*`, red then green; then
     `COMPLETED.md`.
   - The page (`ui/src/api.ts:77`, `clear`; `ui/test/standIn.ts:83`) still sends
     If-Match, which the API then ignores: it must send If-Held in the same
     move. It is not released.
   - Two rules of the web standard (Tir Admin's `docs/admin-api.md`, "Changes")
     that Dannan's kit does not do as read at `b0e62f15`: a tag in If-Match on a
     merged object is `400 invalid`; a change short of its spread says so in
     `Tir-Spread` and `spread`, where Lir answers `{"not_yet_safe":true}`. The
     coordinator has ruled that Dannan's kit takes both (2026-12-26); Lir writes
     neither, and moves to `spread` when the kit has it.
   The clients' DELETE (`lir/admin/client_routes.cpp:161`) stays If-Match.
   The build is `build/ci/held/run.sh` (Dannan `b0e62f15`, Dagda `6c77b6dac`, in
   `/root/lir-work/held` on the node the queue gives). Aonbharr reads its prefix:
   tell that session when it is ready, and before removing it.
   The forge refuses pushes since 2026-12-26 (its store is full): push to origin
   only, and once to the forge when the coordinator says it is mended.
   Design pass 11 (entries 132 to 134): answered, no objection; asked that a
   removal also mark the id a node's setting would be seeded under.
5. Late data is settled by the later write, with the original stamps. Written
   (`f679cf9`), its 13 tests passed (`COMPLETED.md`):
   `lir/broker/late_data.{h,cpp}` over Dagda's
   `v10::LateDataPort` (`feature/cluster-contract`, `2bd42dd22`), tested
   against a fake. Left: wire it in when Dagda serves the port, and the whole
   suite, last run at `f600741`, once then. The design:
   - It takes the batches of Lir's two spaces, those pending at the start and
     each as it is told, one at a time, page by page. A batch of anything else
     is left unanswered for an operator, with one warning.
   - Each key is `keep_as_written`, without `below_frontier_too`: a later write
     or a removal the cluster saw stands.
   - `below_frontier`: `read_handover`. Where the cluster still holds an older
     write there (`first` is `brought`), it cannot have seen the brought one,
     so that is kept with `below_frontier_too`. Dagda agrees (2026-12-26), but
     for three cases. The older write was itself put back below the frontier:
     Lir puts one back only over an older one still held, so it makes no such
     write. A set re-formed with a loss, or restored from an older copy: the
     topic then already shows a message that may have been cleared, and the
     brought one only replaces it with a later one (accepted, by reasoning, not
     tested). A keep-both space: Lir has none. It rests on Dagda stamping
     every new write above the dropped frontier, which its step 6 must
     guarantee and test. Otherwise it is left out: a retained message is logged,
     a claim or a removal is not.
   - A retained message whose payload's object is `named_and_gone` is left out
     and logged, or a SUBSCRIBE's read would look for it for ever;
     `copies_unreachable` waits.
   - Dagda's header is laid into the build prefix (`/root/lir-work/p0160` on
     node-b and node-c), so the branch builds against no released Dagda until
     that is out. The run: `build/ci/model/late-run.sh`, untracked.
   - A refusal tries the batch again after a delay that grows; every step may
     be repeated. `take` is answered only when every key is settled.
6. The found act in the settings, package text, man page and
   `docs/contract.md`; no package runs it. The texts are written on the branch
   (2026-12-26), true only once Dannan's found acts work: check them then, and
   name the commands. Left: the act callable through the node, tested.
   With the fixed domain: a node it has not reached (`no_entry`) is waiting.
   Lir answers 503 and refuses CONNECT then, never 404 (read 2026-12-26), but
   the admin routes' 503 does not name the reason: name it, with a test. Lir
   says once, at registration, that it has nothing outside its stores.
7. Administrators and the sign-in method become Lir's own data in Dagda,
   seeded once at the founding; the node's setting is then a logged
   break-glass. Today `ConfiguredUsers` (`tools/lir_node.cpp:123`) reads them
   from the node's file through the kit's `UserStore`. Every host on the kit
   needs the same store, seeding and routes, so Lir writes none of its own
   until the shared parts exist. Agreed (relayed 2026-12-26): Dannan extends
   `dannan::admin::UserStore` (asynchronous, a deadline, held and sought) and
   writes the routes, the seeding and the break-glass in its kit, after the
   admin routing and page base; Dagda writes the adapter after its step 6 (five
   hosts want it, Lir among them), one record per administrator under a random
   id. A removal is final (Decisions). Lir's part is to name the space, merged (a
   third space in the mapping above), and to pass the seed.
   A space's options are fixed when it is founded, and another set is refused
   even on an empty one (Dagda, read at `da2dbe748`, relayed 2026-12-26). So the
   founding names all three: `tombstone_wins`, `TombstonePolicy::never` and
   `ConcurrentRule::later_write_wins`. A removed key is never written again.
   Lir has founded no such space, so nothing is carried over but the settings,
   as the seed. A put on a removed key is refused where the removal is held;
   elsewhere it is "saved here" and may lose at the merge, so an edit is
   answered so and watched (Dagda). The other two spaces keep their options: the default tombstone
   policy, and `later_write_wins`, which a space founded before 0.9.0 accepts.

Waits on Dannan: the node states, the found acts, the member list and its
events, leases, If-Held, and an event for a member gone for good but not
retired. Waits on Dagda: the command that founds, in `SpaceOpened::why`; the open that names kind and rule, merged
writes that always stand locally, `read_handover`, and 0.10.0's divided
spaces. Nothing is built on the rule for several keys (4.7).

The trial of the admin interfaces is stopped (the maintainer, relayed
2026-12-26), so no trial build waits. The one move below waits behind the
conformance work. Feature branches are committed and pushed freely; merges to
`develop`, tags and releases of this work need his yes (the same).

The standing cluster changes only on the maintainer's own word: every node
stops once, the new build goes on all, then it is founded over its stores,
proved first on a copy. The old build cannot read a store the new one has
written, so a revert restores the old binaries and the copied state. What was
written since the act is set aside, recoverable, until Dagda's separate move to
layout v20 (the maintainer, relayed 2026-12-26). The claim board is away
meanwhile; its window is put to him later.

**What was in hand before, now behind that** (the coordinator, 2026-12-25):
gap A's merge waits on
the Dagda 0.9.0 tag; meanwhile the six liveness tests, red first, and the Tir
Admin plugin.
- The six tests: recorded red once, 2026-12-25 (`COMPLETED.md`). They wait on
  wills, so on Dagda 0.10.0 ("Next" 2 and 3).
- The plugin: `feature/admin-api` (`../lir-wt-api`), code at `407d6fa`, is
  built and passes whole, its page too (`COMPLETED.md`). It waits for the one
  move below.
- The trial merge of every branch, `feature/one-move`, builds and passes
  (below). Nothing more of the move can be done before the upstream commits.
  The operator's guide (`docs/admin.md` on the branch) is written, linked and
  in LLMS.yaml, which passes its schema. A limit it states: a `not_yet_safe`
  count falls at the node's next write that a majority holds, not at the heal,
  since Dagda's contract tells a host nothing sooner. Dagda has it in its plan
  (2026-12-25), placed in 0.10.0 by the coordinator: per register space,
  this node's commits not known to be held by a majority, "not known" after a
  restart until the members are asked. Then Lir's counts read it, and `null`
  covers "not known". Until then no dummy commit, and no count cleared from
  Dagda's `head_holders` status, which is only a hint.

- Dagda's drafts 1 and 2 of placed register spaces (0.10.0) are answered; what
  each side said is in [`2026-12-10-wills.md`](2026-12-10-wills.md). Nothing is
  built on them. Awaited:
  - Dagda and the coordinator: the agreed design of the division (draft 1 is
    answered), and what it costs many CONNECTs at once;
  - the maintainer, to be asked with the wills questions: what a cut-off node
    answers a subscription whose retained messages it cannot read.

**The one move is to the releases of the new cluster design** (Decisions,
2026-12-26). They replace Dannan 0.16.0 and Dagda 0.9.0, which will not be
released as such; wherever this plan still names those two as something to wait
for, read the new design's releases. Neither is numbered or tagged. `feature/dannan-0.15` is not released on its own. The
admin API merges in that move, after gap A, without its page (Decisions). Before Dannan's tag come its
lone-genesis recovery mend, (g6), (g5) and its parts 6 and 3.
- Done: the only change Lir needed for 0.16, the `return` dropped from two
  `Time::after` waits, is on `feature/dannan-0.15` (`6ac23c0`) and merged into
  `feature/majority` (`0be6a87`), `feature/client-bounds` (`d95545b`),
  `feature/suback-bound` (`6a6d437`) and `feature/admin-api` (`c5284ef`, whose
  content did not change). It compiles on 0.15 too, but none is built since.
- Done: `feature/one-move` (`62100f8`, `../lir-wt-move`), a trial merge of all
  four and `develop`, builds and passes (`COMPLETED.md`). It is not itself
  merged to `develop`; the squash merges take these resolutions from it:
  - client-bounds with admin-api: both parameters kept, `Seats` and
    `ClientRegistry*` in `Link::create`, `connections` then `clients` in `Edge`;
  - suback-bound with admin-api, which git does not flag: `run_in_real_time`
    was in two headers; it stays in `fixtures/real_time.h` (`5bdd1bb`);
  - client-bounds with admin-api, which git does not flag: the client list
    test waited past the deadline for a CONNECT (`62100f8`).
- The merged documents are corrected against the merged code on
  `feature/one-move` (`f7afd6f`, 2026-12-25). After the last squash merge,
  `develop` and that branch must differ in nothing but the pins and the plan,
  so its documents are taken as they stand. Left for the repin: the versions
  `CHANGELOG.md` and `docs/contract.md` name, read against the tagged
  changelogs (the restore text is from Dagda's 0.9.0 guide, not yet
  released), and `project.version` and `checked_against` in `LLMS.yaml`.
- Ports: the live nodes drop inbound traffic by default (relayed 2026-12-25).
  Any new port goes to the coordinator before it is used. The admin
  listener, 9443, will be one, only where an operator turns it on.
- Each of the four branches runs alone once on the final pins before its
  squash merge (the coordinator, 2026-12-25).
- **Lugh's sign-on for the admin API is done on `feature/admin-api`**
  (`COMPLETED.md`, 2026-12-26). No release of Lir takes a Lugh client older than
  `902ce5f`. Until the branch merges, `develop` cannot be built with the Lugh
  plugin (`lir/CMakeLists.txt` must name the component `topics`).
- **The shape of admin interfaces** (the maintainer's ruling, relayed
  2026-12-25: "admin interfaces shouldn't care what they're served under",
  each only a container for its plugin, on the common component library, with
  no "visual or stylistic jarring"). The
  coordinator's answers the same evening, which the maintainer may overrule:
  - The standalone page is the plugin's host: it signs on, then calls the
    plugin's own `mount(root, host)`. Tir Admin writes that one host in
    `tir-admin-ui` (sign-on by password, or by Lugh where issuers are
    configured; account; sign-out; the frame), and every project uses it.
    Lugh on the page comes with it and may follow the first release.
  - **No token field on any page** (the maintainer's rule of 2026-12-13:
    "Nobody signs in by pasting a token"). Configured tokens are for programs
    calling the API. Lir's form in `ui/src/standalone.tsx` has such a field:
    it must be gone before `feature/admin-api` merges, with the docs that
    describe it. A node with tokens and no passwords is administered through
    the console, or is given a password.
  - Console origins and issuer URLs may be configured; an app is never chosen
    by `Host`. A route that sets or reads a cookie takes only the `Origin`
    `https://` and the `Host`, any name; one that returns a bearer token and
    sets no cookie, as the kit's `POST /session` does, takes its own origin or
    a configured one.
    The kit has no such check today, only CORS; Dannan adds a 403 to its
    0.17.0 candidate, so Lir writes none. It is asked to accept `https://` and
    the `Host` whatever the listener's scheme, `http://` and the `Host` only
    where a plain sign-on is allowed, a listed origin, or no `Origin`.
  - Lir's to do on `feature/admin-api`, tests first: one
    function that builds the tree `ui/src/main.tsx` and `ui/src/plugin.tsx`
    draw; times through the library's `when`.
  - After a new `tir-admin-ui` tag: the shared host in place of
    `ui/src/standalone.tsx`; the library's heading, "Read again" and refused
    text, and its field list in a cell, in place of Lir's own. The coordinator
    has sent Tir Admin the list; Lir sends none.
  - Dannan's, asked by the coordinator: a password session is known only to
    the node that gave it, so a name any node answers breaks that sign-on.
    Dannan proposes sealed sessions any member can verify, for 0.17.0, if the
    maintainer agrees.
  - The maintainer's ruling on routing, relayed 2026-12-25, which replaces the
    earlier answers on paths: "Routing for admin interfaces: Proper grown up
    RESTful paths, no amateur-hour hash or query routing, real paths, path base
    injection (that's what the admin shell is for), refreshes work properly,
    hard linking works properly. No exceptions." The coordinator withdrew the
    rule on the manifest's base and the exception for `index.html`. The rule:
    real paths only; the shell is given its base and hands it to the plugin
    (`host.basePath`), and every link, asset and API address is built on what
    is handed over, the shell's own page included; any path under the base
    answers the shell page, and an unknown screen is a not-found screen.
  - Its gate: `tir-admin-ui`'s source check, and three browser tests of the
    built admin under a base that is not "/": a hard link to a deep screen, a
    refresh on one, and a link inside the admin, each red first. Admin work
    does not merge, ship or get a tag without both. Tir Admin and the library
    bring the coordinator one design for how the shell gets its base and for
    the manifest's form; nothing is built before that.
  - Lir's gaps, sent 2026-12-25; the coordinator accepted the plan the same
    day. API paths joined to
    `apiBase` and sections resolved by the router on `host.basePath` are
    allowed; the library's helper settles their spelling. Fixed paths: the page router's base
    (`ui/src/main.tsx`), Vite's base and the manifest (`ui/vite.config.ts`),
    `ui/index.html`, the prefix, sign-on path and redirects
    (`lir/edge/admin.cpp`), the API paths where the page's base is empty
    (`ui/src/api.ts`), and the sections' "/nodes" form (`ui/src/screens.tsx`).
    Hard links answer only under `/admin/`. No browser test and no runner.
    With Tir Admin for the design, from Lir: how a served page learns its base (Dannan's
    `StaticSite` serves it unchanged), a catch-all at the root against the
    kit's 404 under `/api/`, and one browser runner for every project.
  - The design is accepted (2026-12-25): `../tir-admin/docs/admin-base.md`
    is the one reference; read it before any admin work. Order: the library, then Dannan's part in 0.17.0, then Lir's admin. So
    the branch is split (Decisions): the API alone in the move to Dannan
    0.16.0, the page after 0.17.0. Lir's share by it: the
    base is a setting of the admin listener, never in code; the page carries
    `%TIR_ADMIN_BASE%`, filled by Dannan's site; the module moves from beside
    the page to a reserved prefix, since no other name under the base answers
    a file; the manifest's `entry` and `password` lose their slash (the console
    refuses the old form from 0.2.0); paths of screens are built by the
    library's helper; `signed-on` and item 7's names are no screen's; the gate
    runs the library's `checkRouting` on Playwright Test 1.66.1.
  - Theme: "Dark and light", in `tir-admin-ui`; no colour of Lir's own, checked
    in both. The web standard's amendment is the coordinator's to draft.
- Later: `feature/one-move` built, and the suite once, on
  Dagda `6c77b6dac` (`feature/dannan-0160`, named by the coordinator 2026-12-25)
  and Dannan `2cede831`, which contains `92b859af` (`contract::Cancel`). A
  branch commit: a private prefix, or the read-only shared install Dagda will
  post on the board; nothing merges on it. These are not the final pins: it
  lacks `88cefefc3` (an unfounded register space can read as finished and
  empty; `at.generation` 1 or 0 is the sign) and `5f0d17deb` (a converged read
  does not name the members it did not hear), which come with 0.9.0 and touch
  gap A's reads. So the four branches run alone at the tags, not now; the
  coordinator is told. Read against Lir's code: it passes no `Schedule` of its
  own, and `tools/ci.sh` builds with `-Werror`, so a callback with a missing
  return does not build.
- Who founds a cluster is answered by draft 4f: an operator's act, run once,
  never a package and never a node by itself (step 6 above).

**In progress and next, 2026-12-25 (each is detailed below):**
1. The adoption of Dannan 0.15.0 and Dagda's develop: `feature/dannan-0.15`
   builds and passes (`COMPLETED.md`). It is merged into
   `feature/client-bounds` (`a7b45a1`) and `feature/suback-bound` (`1b3f0aa`),
   and both passed whole before the TLS group list's mend was merged in. Keep-both is run on
   `feature/majority` (4 and 5); these three run once more at the 0.9.0 move.
2. The figures advert's mend is on `develop` (`759e713`, `COMPLETED.md`).
   A session has one place in the queue, and a second wait replaces the first:
   name each wait for the step it serves.
   A claim that looks idle can pass to another session before its `until`:
   read the board again before each run on a claim, not only the first.
3. The Tir Admin plugin's API: `feature/admin-api` (`../lir-wt-api`, tip
   `167d3c1`, its code `407d6fa` built and tested, `COMPLETED.md`,
   2026-12-25); not merged. The design and its reasons are in the branch's
   `TODO/2026-12-23-admin-plugin.md`. Left:
   - Lugh's sign-on, node and page together: waits for Lugh's verifier for
     Dannan's kit, which comes in Lugh's release on 0.16.0. Without it the
     node refuses the token the page would get. The page's half is
     `tir-admin-ui`'s (`lughSignInUrl`, `finishLughSignIn`); the merge does
     not wait for it. Lugh's develop (`04ec5b8`, in no release yet) can grant
     the API's scopes, `lir:read`, `lir:admin` and `lir:<area>.write`, which
     are the names Lir uses. They need an `api` application registered at Lugh
     with `scope_prefix` `lir`: for the operator's guide when this is written;
   - after Dannan 0.16.0 and Dagda 0.9.0 are tagged, and gap A merged: the pins, a package
     build (none is made on an untagged pin), the merge of the API alone, its
     message naming the split, and its first hosted CI run. The suite
     runs once on the split.
   To run it again: a private prefix of Dannan `e48f8793` and Dagda
   `c32134309` is on every build node in `/root/lir-work/p0160/prefix/usr`,
   except node-b, whose prefix has the newer Dagda below and a warm build. `build/ci/api-tests.sh <jobs>
   <filter>` builds and runs; `api-red.sh <jobs> <round> <filter>` runs a red
   round and leaves the binary broken. That Dagda is too old for the
   branch since it took in `feature/majority` (seen 2026-12-25: it lacks
   `ConcurrentRule`): `build/ci/api-dagda.sh <jobs>` puts Dagda `74d610128`,
   merged with its `feature/dannan-0160` in a scratch copy, in
   its place on the node it runs on, then runs `api-gate.sh`. (`/root/dagda-0160` will not do, its
   Dannan is older, and is not Lir's to move.) An error in Dagda goes to Dagda.
4. Keep-both is on Dagda's develop at `31dd64440` (2026-12-24).
   `feature/majority` names `later_write_wins` on both spaces, so it builds
   only on that Dagda or later. The cut-off and heal tests' counts are sent.
5. **The storage audit is accepted** (2026-12-24, by the coordinator). The
   majority below is built and waits for the 0.9.0 tag; the capacity gap
   waits on Dagda. Read
   from `feature/admin-api` `7d2bb07` and Dagda `cbe0fbf78`, nothing run:
   - One node or many, no special node, no permanent role: met.
   - **Capacity, the real gap:** the retained and client id spaces are whole
     on every node (`Registers::defaults()`, `lir/broker/retained.cpp:403`,
     `client_ids.cpp:458`), and both grow with use. Waits on Dagda:
     `Policy::replicas` is refused until it places holders
     (`dagda/heads/space.h:70`); its holder rule is written (Dagda
     `3b071b0a0`), not built. Large payloads are placed on 3 nodes: met.
   - **A write on one node: built, waits for Dagda 0.9.0.**
     `feature/majority` (`../lir-wt-majority`, cut from
     `feature/dannan-0.15` `c8ae37b`), with its tests and docs: 382 of 382 on
     Dagda `74d610128`, 2026-12-25 (`COMPLETED.md`). Until it merges, a write
     on `develop` is lost if its node goes for good before a peer fetches it.
     - Majority counts the agreed members, so a cut-off node stays short
       however long it is alone, until its peers are retired. What a cut-off
       side answers is decided (Decisions, 2026-12-24).
     - Known limit: the count of what is not yet safe is in memory, so a
       restart forgets it, and only the contract says so.
     - At the 0.9.0 move: build from empty (Dagda's installed headers carry
       their commit's date, and ninja keeps older objects), and the suite once
       on Dagda's tagged package, not its develop; the coordinator gives its
       word for the move after that run (2026-12-25).
     - At admin-api's merge: show both spaces' `not_yet_safe()`, and its
       `remove` reads `finished`, so mind short commits.
     - To run it: `majority-run.sh 74d610128` in `/root/lir-work/view` on
       node-a, which has the prefix, the tree and a warm build.
   - **Retiring** is local to each node; whether it needs restarts on the new
     code is unchecked, and Dannan's to answer (`<name> retire NODE_ID` comes
     in 0.16.0). Until a lost member is retired it keeps its place in the
     majority's count.
   - **Wills** must not add to it: stored wills grow with clients, and Dagda's
     lease table holds 65,536 names for the cluster, so no
     lease per will, and no stored wills in an every-node space (agreed with
     the coordinator).

Nothing is open with the maintainer from Lir. Their yes is still needed for
every tag and release and for the standing cluster's upgrade. Hosted CI on
`develop` was green on both architectures at its last code change (`759e713`).

Merging client ids, client-bounds and
suback-bound waits on one move: the stack takes Dagda 0.9.0 and Dannan
0.16.0 (neither tagged) together, one way (the coordinator, 2026-12-25).

**Dagda 0.9.0 is held until keep-both is gated** (Decisions, 2026-12-24; on
Dagda's develop at `31dd64440`, no date for the tag). In a
new space, two writes to one key made on both sides of a split are both kept
at the heal, and a write with no condition to that key is refused until its
owner settles them, unless the space names `later_write_wins`. The design is
accepted: Dagda's `TODO/2026-12-24-keep-both-design-2.md`, on its
`feature/upgrade-check`. Lir's rows, recorded there:

| Space | Rule | Majority |
|---|---|---|
| Retained messages, client ids | `later_write_wins`, named at every open; no settle path | asked, on `feature/majority` |
| Wills (not built) | `keep_both`, Lir's proposal: a dropped will would leave no sign | asked |

- Why the first two must name it: any node writes them with no condition
  (`retained.cpp:92-120`; `client_ids.cpp:122-162` on the branches), and one
  conflicted client id would refuse its whole commit, up to 1000 claims.
- They ask a majority, set alike on every node, as no head records it. A node
  cut off alone answers `short_of_majority`: the write stands there, is owed to
  the peers, and is served, so both sides of a split still serve (Decisions,
  2026-12-01 and 2026-12-24). `Registers::defaults()` asks none.
- Rolling upgrade: these two spaces open at once, and naming the rule for a
  space founded before 0.9.0 is accepted. A `keep_both` space is refused
  (`form_not_read`, retryable) until every member is on 0.9.0 or retired.
- Wills ask the same way. For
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
coordinator at once. For Lir: Dagda's pushed develop (`31dd64440`; the
adoption was built on `cbe0fbf78`) needs Dannan 0.15.0, so one prefix of
the two serves all three branches. Dannan's own develop is 0.16.0, which that
Dagda does not take. All three branches took `develop` in on
2026-12-23.

The adoption is `feature/dannan-0.15` (`c8ae37b`, on both remotes, in
`../lir-wt-ids`, cut from client-ids `6b4bd2c`). Built and passed on a build
node, 2026-12-24. The prefix is Aonbharr's, read only, on all four build nodes
at `~/aonbharr/build-cbe0fbf78/prefix/usr`. Lir's copy, on node-c and node-d, `/root/lir-work/view/prefix-cbe0fbf78`; the tree beside it is `adopt`.
Copying needs cores held; `CMAKE_PREFIX_PATH` at the copy's `usr` is enough to
find it before the installed packages. Left to do:
1. Random ids (`client_ids.cpp`, `link.cpp`) still use `RandomId::random()`;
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
3. In the same move, Dannan 0.16.0: the slow-peer tests, then suback-bound.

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
   2026-12-23), whose route is on Dannan's `develop`; Lir's side is
   written ("Resume here" 3). Lugh's sign-on on the
   page is not written either.
4. The API: "Resume here" 3.

**Come in since (the coordinator, 2026-12-16), nothing built for any:**
- 0.4.0, before the claim board moves to it (the maintainer, 2026-12-15,
  relayed): document `GET /retained`'s entry shape, `qos` and `retain`
  included; deliver retained repairs to subscribers, deletions included; a
  gap signal on lost messages; retry `catch_up`. As recorded they ship with
  wills, which 0.4.0 is held for; splitting them is the maintainer's to rule.
  Detail: the coordinator's `ACTIVE.md`, Decisions of 2026-12-15, and the
  Tir ML session.
- 0.3.0, the library release (`liblir-mqtt0.3`, `liblir-client0.3`,
  `liblir-dev`), on the one move's Dannan 0.16.0, not waiting for wills. The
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
| `develop` (Dannan 0.14.2, Dagda 0.8.6) | `759e713` and after | 327 of 327, 2026-12-24 | - |
| `feature/client-ids` | `6b4bd2c` | see the adoption | Dagda 0.9.0 |
| `feature/dannan-0.15`, from client-ids | `6ac23c0` | 368 of 369 at `c342ee6`, 2026-12-24, the one mended and green since | Dagda 0.9.0 |
| `feature/client-bounds`, the adoption merged in | `d95545b` | 382 of 382 at `40b50a4`, 2026-12-24 | Dagda 0.9.0, then client-ids merged |
| `feature/majority`, from the adoption | `0be6a87` | 382 of 382 at `3b30ce0` on Dagda `74d610128`, 2026-12-25 | Dagda 0.9.0 |
| `feature/suback-bound`, the adoption merged in | `6a6d437` | 373 of 373 at `c5bf494`, 2026-12-24 | Dagda 0.9.0, then client-ids merged |
| `feature/admin-ui` | `d89f6f1` | its screens' checks (`COMPLETED.md`) | goes in with admin-api |
| `feature/admin-api`, from the adoption, admin-ui and majority | `c5284ef` | 474 of 474 at `407d6fa`, 2026-12-25 | Dannan 0.16.0 and Dagda 0.9.0, then majority merged |
| `feature/one-move`, a trial merge of all of these | `62100f8` | 491 of 492, the one mended and passing | never merged itself |

Worktrees: `../lir-wt-ids` on `feature/dannan-0.15`, `../lir-wt-bounds` on
client-bounds, `../lir-wt-clientids` on suback-bound,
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
2. Wills: [`2026-12-10-wills.md`](2026-12-10-wills.md), not built. Dagda's
   0.9.0 settles splits and the evidence of another holder. Two pieces are
   missing, both Dagda's: a register space held by some of the nodes, and a
   released lease's record going away. The coordinator placed both in Dagda
   0.10.0 (2026-12-25), so wills and Lir 0.4.0 follow that release. Once
   Dagda has their design, its three questions go to the
   maintainer. Nothing is built on leases before.
3. AthenaSIP's liveness scenario passes
   (`lir/test/scenario_liveness_test.cpp`). Its six tests are disabled. Every
   one connects with a will, which Lir refuses, so none can pass before 2.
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
   - On Dannan 0.16.0: merge `feature/suback-bound` once all four of its
     slow-peer tests pass.
   - On Dannan 0.16.0: build `crypto::openssl::StandardSuite` once in the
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
     prepare, on Dannan 0.16.0) removes `derive_v1`: the root builds the
     same key from the cluster key loaded with the v1 labels,
     `std::make_shared<const dagda::domain::StorageKey>(v1.derive(dagda::domain::storage_key_label_v1, 32))`,
     and hands it to the node by `shared_ptr` (null is refused);
     `derive_node_local` takes the Suite's `kdf_v1`. After the v20 cut
     (Dagda 0.10.0, contract 9, `dagda-migrate --to-v20`) the root derives
     `v2.derive("dagda/storage/2", 32)` and loads no v1 key (Dagda,
     2026-12-07; Manannan's Decision 46 is the same). Dagda 0.9.0 still needs
     Dannan's `derive_local_v1` and `kdf_v1`, which stay through 0.16.x
     (Dannan's changelog, 2026-12-25).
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

**Law 2 as reworded (2026-12-25):** loader and background work each have a
reserved share, never zero, set by a documented option, and the background
share rises with its backlog (`docs/principles-and-laws.md`). Lir's code has
no such options yet. Only the client ids' refresh has a share by construction:
it takes turns with claims (`client_ids.cpp`, `next_commit`). To do, after the
0.16.0 repin: retained delivery, the recheck of live client ids, asking after
large payloads' copies and the system-topic views, each with a test under
sustained publishing. The shares come from Dannan 0.16.0, its item g5 (the
coordinator, 2026-12-25), so Lir's part follows that repin.

## What waits, and on whom

What Lir needs from others:

- **Dannan 0.15.0:** the tag. Its simulated clocks now fire a
  `contract::TimeWait` in world time (`efe1126` on `feature/crypto-ports`,
  pushed 2026-12-10, its suite 1599 of 1599). Lir's four slow-peer tests pass
  with it and the locked simulated clock; they are rerun on the 0.16.0 tag. `sim::Time` and `NodeClock` now take a `World&`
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
  a notice only after the view has moved; the guard for a restored node.
- **Dagda 0.10.0:** a register space held by some of the nodes
  (wills, and gap C for client ids and retained messages), and a released
  lease's record going away (wills). Dagda, 2026-12-25: the first is an
  outline, the second unfinished on its `feature/lease-records`; the
  coordinator placed both in 0.10.0 (2026-12-25).
- **Dannan 0.16.0:** one advert for a burst of unsubscribes (until then a node
  with very many subscriptions may end by the 30 s bound when it stops), and
  CORS in its HTTP core. It waits on the maintainer's word.
- **Dagda, later:** 0.9.0 (the v19 prepare, on Dannan 0.16.0), then the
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

- (2026-12-26, the maintainer, relayed by the coordinator) "Grant and stream":
  when a SUBSCRIBE's retained messages cannot all be read, the subscription is
  granted, what is held is sent, the rest follows once readable, and the node
  logs what was missing. Reason: no operation fails for a partition unless it
  must involve a majority. This replaces, for that case, his decision of
  2026-12-11, that the client is told by a refusal or a close.
- (2026-12-26, the maintainer, relayed) The releases of the new cluster design
  replace Dannan 0.16.0 and Dagda 0.9.0. Reverting a cluster founded over its
  stores sets aside what was written after the act, recoverable, until Dagda's
  separate move to layout v20. A member cut off while a fixed domain was first
  declared refuses that domain by name; Lir's opening tries again and says why.
- (2026-12-26, the maintainer, relayed by the coordinator) Administrators live
  in a merged space, the later write wins. Accepted with it: one removed on one
  side of a split can sign in on the other until the two meet.
- (2026-12-26, the maintainer, relayed by the coordinator) Removing an
  administrator is final: the removal's marker beats any later edit and is kept
  for good. Adding the person again makes a new id.
- (2026-12-26, the maintainer, relayed by the coordinator) "Removal stops it":
  a node's settings never let in an administrator, token or credential that its
  copy of the cluster data shows as removed; break-glass is then a new entry in
  the file. A node cut off honours its own setting until the removal reaches it.
- (2026-12-26, the maintainer, relayed by the coordinator) "Leave it out and
  log": a retained message brought by a node away longer than the window, which
  the cluster does not hold and may have cleared, is left out and logged.
  Client-id claims in that case are dropped.
- (2026-12-26, the maintainer, relayed by the coordinator) The build stop is
  lifted, and conforming to the new cluster design comes before other work.
  The hosts' agreement stands in for his review of the state table, and the
  parts of the design that have stopped moving are built while the rule for
  several keys is modelled.
- (2026-12-25 and 26, the maintainer's rulings, relayed) What binds Lir: a
  merged write always stands on the node that took it, and a short spread is
  reported, not refused; every space names its kind and merge rule at open;
  late data keeps its original stamps and is held until the host answers;
  clusters never merge; a cluster is founded only by an explicit act, run
  once; administrators and the sign-in method are each host's own data.
- (2026-12-25, the maintainer, relayed) Admin pages use real paths, with no
  hash or query routing, a path base given by the shell, and working refreshes
  and hard links: "No exceptions." No page is released before it does; an
  API-only change may merge before.
- 2026-12-25, Lir's own: a classical certificate or key exchange of a Lugh
  issuer has relaxations of its own, `lugh.certificate` and `lugh.groups`,
  allowed by default with a warning as the others are, since what stands before
  an issuer is its operator's choice and not the listeners'. The admin API asks
  for the audience `lir` whatever `lugh.audience` is, which is the MQTT
  clients': a token for one is not good for the other unless both are `lir`.
- (2026-12-25, the maintainer, relayed by the coordinator) Dagda 0.9.0 goes
  onto Dannan 0.16.0, for its fair shares. So Lir's one move is to those two,
  the 0.15 adoption is not released on its own, and the admin API merges in
  that move after gap A, not after Dagda 0.10.0. The coordinator's word on gap
  A still follows the 0.9.0 tag and one suite run on the tagged packages.
  Wills and Lir 0.4.0 still follow Dagda 0.10.0. This replaces 0.15.0 in the
  library release's decision of 2026-12-23; its number, 0.3.0, stands.
- 2026-12-25, Lir's own: a node reads each of its register spaces before it
  serves clients, once they are placed, since one that never read a space must
  refuse writes to it; and a will is removed, then published, so a node dying
  between loses it and never sends it twice (QoS 0 is at most once).
- (2026-12-25, the maintainer, relayed) "Dagda, in 0.10.0": the store divides
  large key sets, built with placed spaces. So client ids and retained messages
  go into divided spaces from Lir 0.4.0, with no conversion, and Lir places
  nothing itself.
- (2026-12-25, the coordinator) Dagda 0.10.0 holds the three things Lir waits
  on: register spaces held by some of the nodes, released lease records
  leaving the lease table, and the read of a node's own commits not yet known
  held by a majority. Wills and Lir 0.4.0 follow it.
- 2026-12-25, Lir's own: a retained message cleared on a node cut off from the
  others is answered 200 with `not_yet_safe`, not as an error. The clear
  stands there, as a client's write does (the maintainer, 2026-12-24), and a
  retry would find nothing to clear; 204 stays for one a majority holds.
- (2026-12-25, the maintainer, relayed by the coordinator) "Carry it as
  written": law 2 as Dagda reworded it (`eed9af232`) goes into every
  project's laws. Background work always gets a reserved share, all of an idle
  node, rising with its backlog to a bound; the loader has its own; no share
  is zero. Carried in `docs/principles-and-laws.md`.
- (2026-12-24, the maintainer, relayed by the coordinator) On a cut-off side:
  a client id: "Accept the connection.", and the later claim ends the earlier
  connection at the heal; a retained message is kept and marked "not yet
  safe". Refusing would leave a two-node cluster with one node down taking no
  client at all.
- (2026-12-24, the maintainer, relayed by the coordinator) Dannan 0.16.0
  waits for Dannan's placement design, so what Lir has waiting on 0.16.0
  (the admin API, the guarded publish) waits longer.
- (2026-12-24, the maintainer, relayed by the coordinator) "All projects that
  store data need to be: any number of nodes. nodes can come and go. nodes
  add redundancy and capacity. No node special, no (permanent) role special."
  The coordinator's reading: one node or many; joining and leaving with no
  refound and no outage; data spread over subsets of nodes, not whole on
  every node; a role any node can take over is fine. The maintainer's
  clarification the same day: "there are valid cases for full replication."
  A whole copy on every node is right for small data every node reads
  (catalogues, settings); data that grows with people, content or traffic
  must be able to spread.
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
- 2026-12-25, the coordinator, asked by Lir: `feature/admin-api` is split. The
  API alone, with no page, module or manifest entry, merges in the one move;
  `ui/` and the page's serving stay on the branch until Dannan 0.17.0, the
  library's part and a green `checkRouting`. The page's gate needs 0.17.0, and
  the API need not wait for it. The merge commit names the split.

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
