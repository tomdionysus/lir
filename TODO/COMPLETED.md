# Lir - Completed Work

The record of the rewrite (from 2026-11-19, when the first design was
withdrawn). Items move here from `ACTIVE.md` as they land, with what shipped
and the gate counts. The newest entries come first, down to 2026-11-22; the
rewrite's earlier record, from 2026-11-19 to 2026-11-22, follows in the
order it happened.

Entries are never rewritten: an entry says what was true that day, and a
later one may supersede it. The first Lir's record (2026-11-03 to
2026-11-19, built before the premise was written down) is in
[`archive/COMPLETED-to-2026-11-19.md`](archive/COMPLETED-to-2026-11-19.md).

## 2026-12-26: Lugh's tokens on the admin API, on `feature/admin-api`

`e8bd890`: Lugh's verifier is the last entry of the root's `FirstOf`, on
whenever `lugh.issuers` is set, under the service's name `lir`; the calls to an
issuer have the relaxations `lugh.certificate` and `lugh.groups`; `lir-node`
stops and destroys its `RelyingParty` before the io context ends, which is safe
only with the mend in Lugh's `902ce5f`. The guide is Lugh's
`docs/admin-verifier.md`. Not merged to `develop`.

`e9caa95`: with `-DLIR_LUGH=ON` the build did not configure. Since Lugh 0.8.1
`lugh::client_topics` is the package's component `topics`, which has to be
named. It looks for an installed Lir, so building the plugin needs `liblir-dev`.
No CI builds the plugin, and `develop` still has the fault.

`8f8b7d6` on `feature/dannan-0.15`, merged into the branch by `b68764a`: the
suite had no TLS connection through the system's store.

| One run each, release, on node-c, on the tree of `feature/admin-api` | Result |
|---|---|
| Without the plugin: client, admin, settings | 80 of 80 passed |
| With the plugin, three of the sign-on's lines taken out | 11 of 14 passed; failed the three that had to: both `EdgeAdminLugh`, `EdgeSettings.TheCallsToAnIssuerHaveRelaxationsOfTheirOwn` |
| With the plugin, whole | 14 of 14 passed |
| A real node against an issuer on loopback, lines out | an unreachable issuer's token answered 401, not 503, as it had to be |
| The same, whole | every check passed: scopes, audience, an unsigned token, a classical issuer refused, a stop with a fetch under way, an ML-DSA-65 issuer with everything classical refused |
| `ClientOverTls.*` and `ClientTest.*`, the client's trust taken out | 33 of 35 passed; failed both `ClientOverTls` |
| The same, whole | 35 of 35 passed |

The client's first red run proved nothing: `LD_LIBRARY_PATH` put the installed
`liblir_client` before the build's own. The whole suite was not run on this
branch.

## 2026-12-26: late data is settled by the later write, on `feature/cluster-model`

Step 5 of the conformance (`f679cf9`), the maintainer's "Leave it out and
log"; the design is in `ACTIVE.md`, step 5. Not merged, and not wired into
`lir-node`: Dagda does not serve the port yet, so the tests use a fake of it.

| `LateDataTest.*`, one run each, release, on node-c | Result |
|---|---|
| A stub that does nothing | 0 of 13 passed, as it had to be |
| Three deliberate faults | 8 of 13 passed; failed the five that had to: `AMessageTheClusterMayHaveClearedIsLeftOutAndLogged`, `AClaimTheClusterMayHaveClearedIsDropped`, `AMessageWhosePayloadIsGoneIsLeftOutAndLogged`, `AMessageWhosePayloadIsOutOfReachWaitsAndHoldsNoOtherBack`, `ABatchAnsweredElsewhereIsLetGo` |
| The branch | 13 of 13 passed |

The whole suite was not run at this commit; nothing in the node calls the new
code yet.

## 2026-12-26: a SUBSCRIBE is granted when retained messages cannot all be read, on `feature/cluster-model`

Step 2 of the conformance (`f600741`), the maintainer's "Grant and stream";
the design is at the head of `TODO/2026-11-23-retained.md` there. Not merged.

| `Retained.*:RetainedRead.*`, one run each, release, on node-b | Result |
|---|---|
| The new tests on the old code | 39 of 44 passed; failed the five that had to: `AReadThatCannotBeMadeYetIsGoneOnWith`, `APayloadThatCannotBeReadFollowsOnceItCan`, `AMissingMessageSinceReplacedIsSentAsItIsNow`, `AMissingMessageSinceRemovedIsNoLongerMissing`, `AskingAgainReplacesTheReadStillGoingOn` |
| The branch | 44 of 44 passed |
| The whole suite on the branch, once, for steps 1, 2 and 3 | 502 of 502 passed, 6 disabled (the liveness scenario, which waits for wills) |

Tests of the old rule (refuse, or close the connection) replaced by tests of
the new: `AReadThatAlwaysFailsSaysSo` and
`APayloadsObjectThatCannotBeReadFailsTheRead` by the first four above;
`AFailedReadRefusesTheSubscription`, `MQTT31_AFailedReadClosesTheConnection`
and `AFailurePartWayClosesTheConnection` by
`ASubscriptionIsGrantedBeforeItsReadIsWhole`, in 5.0, 3.1.1 and 3.1;
`AFailedReadRefusesOnlyItsFilter` by `AnUnfinishedReadHoldsBackNoOtherFilter`;
`ASecondSubscribeSharesTheFirstsFailure` by `ASecondSubscribeSharesTheFirstsRead`.
The last three new ones named here pass on the old code too: they are guards.

## 2026-12-26: client-id claims leave with their node, and `lir-node` waits for its spaces, on `feature/cluster-model`

Steps 1, 3 and the texts of 6 of the conformance to draft 4f (`4a79581`,
`f0a3860`, `c67bc6a`, `92a2b45`), not merged. The whole suite's
run, with step 2, is in the entry above.

| One run each, release, on node-b | Result |
|---|---|
| Step 1's new tests on the old code | 6 failed as designed; the guard `AConnectionTakenOverRemovesNothing` passed |
| An opening that does not retry | 43 of 46 named passed; failed `Opening.OneThatDoesNotOpenIsTriedUntilItDoes`, `WhatItWaitsForIsToldWhenItChanges`, `NoTryFollowsItsEnd`, the three that had to |
| The branch at `92a2b45` | 46 of 46 named passed |
| Break 1 (`breaks.py`) | failed `ARemovalThatDoesNotStandIsMadeAgain`, `AConnectDuringRemovalsIsInTheNextCommit`, `ANodeGoneForGoodHasItsClaimsRemoved`, the three expected |
| Break 2 | failed `RemovalsPastACommitsBoundAreMadeInSeveral`, `ANodeGoneForGoodHasItsClaimsRemoved`, the two expected, and `AConnectDuringRemovalsIsInTheNextCommit`, which was not predicted |

Tests that left or changed, and why. Claims are no longer refreshed and do not
expire, so what tested only that left with its code:
`ALiveConnectionIsRefreshed`, `ARefreshShortOfAMajorityKeepsTheClientId`.
Replaced: `ARefreshLargerThanACommitRefreshesEveryClientId` by
`RemovalsPastACommitsBoundAreMadeInSeveral`; `AConnectDuringARefreshIsInTheNextCommit`
by `AConnectDuringRemovalsIsInTheNextCommit`; the settings tests
`ClientIdsAreRefreshedHourlyAndExpireInThreeHours` and
`AClientIdExpiryNotPastItsRefreshIsRefused` by
`AClientIdsRefreshAndExpiryAreNoLongerSettings`. New:
`ARemovalThatDoesNotStandIsMadeAgain`, `ANodeGoneForGoodHasItsClaimsRemoved`.
Changed: `ClientIdsPastAsciiAreKeptThroughARestart`,
`AThousandConnectsAtOnceAreAccepted` and
`AThousandConnectsAtOnceWithTheirRegistersHeldAreAccepted`.

## 2026-12-25: the merged documents, corrected

On `feature/one-move` (`f7afd6f`), documents only; no code changed, so no suite
was run. `LLMS.yaml`: the connection and subscription limits, the 4 MiB bound
over every transport, Dagda as a dependency, the admin API and its page as
components; valid against the format's v1 schema (0 errors) and every one of
its 53 paths exists. `docs/contract.md`: one statement of the 4 MiB bound,
the SUBACK's 1 s for any one node and what a slow node means for a publish,
and restoring from a backup as Dagda 0.9.0 has it. `CHANGELOG.md`: client id
claims, the new limits and the SUBACK's bound. `README.md` and
`docs/packaging.md`: Dagda to build, amd64. `docs/conformance.md`, made again
from the merged tests, came out the same.

## 2026-12-25: every waiting branch merged together, on `feature/one-move`

A trial of the one move: `feature/majority`, `feature/client-bounds`,
`feature/suback-bound`, `feature/admin-api` and `develop` in one tree, on the
private prefix (Dannan `e48f8793`, Dagda `74d610128` with its
`feature/dannan-0160`). Never to be merged itself.

| One run each, release, on a build node | Result |
|---|---|
| The first build | failed: `run_in_real_time` defined in two test headers |
| The build at `5bdd1bb` | built whole, warnings as errors |
| The suite at `5bdd1bb`, in two shards | 491 of 492 passed, 6 disabled |
| `ClientRegistry.*` at `62100f8` | 7 passed |

The one failure was the test's: it let more simulated time pass than the
10 s deadline for a CONNECT that client-bounds adds, and the link was rightly
closed. It waits one second now. Only that test file changed after the suite,
so the suite was not run again.

## 2026-12-25: a clear says when it is not yet safe, on `feature/admin-api`

The admin API and its page show what a majority does not yet hold: a clear on
a cut-off node is made and answered 200 with `not_yet_safe`, and each node's
two counts are in its figures, `GET /nodes` and the Nodes screen. The
operator's guide is written. Not merged: it waits for Dannan 0.16.0, Dagda
0.9.0 and gap A's merge.

| One run each, `407d6fa`, release, on a build node | Result |
|---|---|
| The five new tests against broken code (round F) | 5 failed, as they should |
| The suite | 474 passed, 6 disabled |
| The six `ScenarioLiveness` tests, enabled | 6 failed: a CONNECT with a will is refused, 0x9A |
| The page: type check, tests, both builds | 31 passed, both built |
| The page's four new breaks | 4 red |

The dead node's liveness test was ended by the 120 s limit: after its refused
CONNECT it waits in simulated time for a will that cannot come.
Built on Dannan `e48f8793` and Dagda `74d610128` merged with its
`feature/dannan-0160` (`c32134309`) in a scratch copy, for trial only.

## 2026-12-25: both spaces commit to a majority, on `feature/majority`

The storage audit's gap A. Client ids and retained messages ask for a majority
of the agreed members (`lir/broker/majority.h`). A write or a claim that falls
short is kept and counted by `not_yet_safe()`, never refused, and is safe once
a later commit finishes. Both spaces declare `later_write_wins` by name. Not
merged: it waits for Dagda's 0.9.0 tag.

| One run each, release, Dannan 0.15.0 | Result |
|---|---|
| The 14 named cut-off, heal and majority tests, Dagda `31dd64440` | 14 passed |
| Red rounds 1 to 5, the same Dagda | each of the 14 failed at least once |
| The suite, the same Dagda | 380 passed, 2 failed |
| The four takeover tests, Dagda `74d610128`, built from empty | 4 passed |
| The suite, the same build | 382 passed, 6 disabled |

Round 1 stopped at its time limit part way; the later rounds covered what it
had not reached. The red rounds were not repeated on `74d610128`.
The 6 disabled are `lir/test/scenario_liveness_test.cpp`, which waits on wills.

The two failures (`ClientIds.ATakeoverTheViewHasNotReachedEndsTheFirst`,
`ATakeoverToldOfDuringAPassEndsTheFirst`) were a commit held by 1 of 2 joined
nodes. Found by reading: a majority offer stores on the peer, then accepts
there, and the peer's history cut at 256 records between the two dropped the
stored commit. Dagda confirmed it and mended it at `74d610128`, a second
writer's sibling included, with four forced cases red then green. Those are the
proof: the failure was intermittent, and both tests also passed once on the old
Dagda.

## 2026-12-24: `mqtts` and `wss` ask for the post-quantum hybrid, on the adoption's branches

The coordinator asked every project that serves TLS to look, from Louhi's
finding. Lir had the fault, in `lir/edge/settings.cpp` on the four unmerged
branches with the adoption: `X25519MLKEM768:X25519:P-256` is one tuple to
OpenSSL 3.5, so a client that could do the hybrid but sent an X25519 share
first settled on plain X25519. Now `X25519MLKEM768/X25519:P-256` (`c8ae37b` on
`feature/dannan-0.15`, merged into client-bounds, suback-bound and admin-api).

| On node-c, 1 core, release, Dannan 0.15.0 | Result |
|---|---|
| `EdgeServer.*` and `EdgeSettings.*`, the old list | 29 run, 27 passed; the 2 written for this failed |
| The same, mended | 29 passed |

`EdgeServer.AClientThatCanDoTheHybridEndsOnIt` is a real handshake with
OpenSSL's own client: the hybrid first, X25519 first with the hybrid offered
(the one case that failed), X25519 alone and P-256 alone, the last two still
served. The suite was not run on that branch.

On `feature/admin-api` at `7d2bb07`, with the mend merged, against the private
prefix (Dannan `e48f8793`, Dagda `c32134309`), node-d, 1 core: the whole suite
once, 458 of 458 passed, 6 disabled. It is also the first whole run since that
branch's one failing test was mended.

Not affected: the admin listener (the Suite's group alone), `develop`, `main`
and the releases (no group list), and the standing cluster (the node looked
at serves no TLS).

## 2026-12-24: the admin API is written and passes, on `feature/admin-api`, not merged

At `c8c139a`, against a private prefix of Dannan `e48f8793` (0.16.0, untagged)
and Dagda `c32134309`, on node-d, 2 cores, release, warnings as errors.

| | Result |
|---|---|
| Suite, once, at `e0b70dd` | 457 run, 456 passed, 1 failed, 6 disabled |
| The one failed, mended in `c8c139a` | red with the filter broken, then green |
| The admin tests, 97, after the mend | 97 passed |
| The page | 28 of 28, each new test seen red; it builds |

The suite was not run again after `c8c139a`, which changes one line of one
test. That test, `NodeClientCalls.TheNodeAskedFiltersSortsAndCuts`, asked for
`client_id=c`; the admin kit names a filter `filter[client_id]` and passes over
a name it does not know. Its red run had not shown this, as the break failed
the same line: a test is seen green on whole code before its red run counts.

The 85 new C++ tests were each seen red for their own reason (rounds A to E of
`build/ci/api-breaks.py`).

Faults in Lir found on the way, all mended:
- every `GET /clients` leaked, which also held a node's stop (`4adfd1f`);
- the request head was too small for the longest cursor, 768 KiB now
  (`4adfd1f`);
- a removal of a retained message could outlive its request and reach the
  delivery after the server had gone (`397983f`).

Faults in the tests: two in `4adfd1f`; `SystemViews.ANodeLeavingEmptiesItsTopicsAndRejoiningFillsThem`
(`089d94f`), which restarted a node at one simulated instant, told by Dannan's
develop as `changed` (why it passed on 0.15.0 was not looked into); and a
fixture that ended its client calls after its nodes (`e0b70dd`).

## 2026-12-24: the figures advert says retained messages are available

`lir.figures` said `retain_available: false`, though CONNACK has offered
retained messages since `039899e`, so `$lir/nodes/<id>` said it wrongly. One
line in `edge/server.cpp`, and a test that holds each advertised limit to what
the CONNACK states (`SystemViews.ANodesLimitsAreThoseItsConnackStates`): red
at `e3ca39a`, green at `0b0c143`. The suite once, built cold on node-b,
release, warnings as errors: 327 of 327, 6 disabled, 589 s. Squash merged as
`759e713`; the branch is deleted on both remotes.

## 2026-12-24: what the status topics say on a clean peer stop

Read in the code, Lir's and Dannan 0.15.0's; not measured. Dannan 0.15.0's
leave notice gives up the stopping node's vote and does not take it off the
active roster, so the adoption changes nothing on Lir's topics:
`$lir/nodes/<id>` empties when the figures' withdrawal arrives,
`$dannan/nodes/<id>` after the active window, as after a crash. Written in
`docs/contract.md`. Lir publishes no topic for the vote or the partition
reading, and none was asked for.

## 2026-12-24: client-bounds and suback-bound pass on the adoption, not merged

`feature/client-bounds` at `40b50a4`, on the same private prefix (Dannan
0.15.0, Dagda `cbe0fbf78`), release, warnings as errors, on a build node: the
suite once from the start, 382 of 382, 6 disabled, 725 s. An earlier run was
stopped at 257 passes, when the cores went to a priority session.

`feature/suback-bound` at `c5bf494`, the same way: 373 of 373, 6 disabled,
682 s. The slow-peer tests pass on the released Dannan 0.15.0:
`Delivery.ASlowPeerIsNamed`, `Link.ASlowPeerHoldsTheSubackOnlyToItsBound`, and
each in real time.

Both ran on Dagda before keep-both.

## 2026-12-24: Dannan 0.15.0 and Dagda's develop adopted, on `feature/dannan-0.15`, not merged

At `c342ee6`, against a private prefix of Dannan 0.15.0 (tagged) and Dagda
`cbe0fbf78` (untagged, reporting 0.8.6); `ldd` shows the test binary loading
the prefix's libraries. Lir's own code compiled as written; three test files
needed mending.

| On a build node, 2 cores, release, warnings as errors | Result |
|---|---|
| Suite, once | 369 run, 368 passed, 1 failed, 6 disabled |
| The five new TLS tests, their guarantees broken | 5 red |
| The same, restored | 5 green |

- The one failure, `EdgeServer.ARefusedClassicalCertificateStopsTheStart`,
  was the test's fault: a channel stays open for its node's life, so a node
  hosts one Lir server, and the test started several. It now restarts the
  node for each, and passes. The suite was not run again: only test files
  changed after it.
- `EdgeSettings.ClassicalTlsIsAllowedUnlessRefused` first stayed green when
  broken: it began from `TlsAlgorithms{}`, whose lists are empty, so "the
  Suite's come first" was always true. The settings tests now use real lists.
- Both heal tests pass, once each: `Retained.AfterAHealEveryNodeSendsTheLaterWrite`
  and `ClientIds.AfterAHealTheOlderConnectionEnds`. This is Dagda before
  keep-both; they run again after it. Dagda was told.

## 2026-12-23: the admin screens, on `feature/admin-ui`, not merged

The Tir Admin plugin's screens and both entries (the console's plugin, the
standalone page with a token), in `ui/`, at `44601c4`. Tested against a
stand-in of the API only: the API is not written, so they have never read a
real node. Tir Admin checked the routes; a retained message's `{id}` and the
payload's own route came after, and it agreed to them.

| On a build node, 1 core | Result |
|---|---|
| Type-check, and the page and plugin builds | clean |
| Tests | 20 of 20 |
| Guarantees broken one at a time | each test red |

The first red pass found three tests that stayed green. Two were weak and
were strengthened: the payload of bytes also held a control character, and
the stand-in ignored the host. The third broke Lir's own filter of the
sections, which repeated the library's; it was removed, and a section's scope
is what the test now guards. The first type-check found times
given to the library's `when`, which takes text; Lir formats the API's
milliseconds itself. The hosted CI job has not run.

## 2026-12-23: hosted CI green again, on Dannan 0.14.2

The retained merge's hosted run (51396853596) failed on arm64 at "Install
packages", and the merge had been reported as done without looking at it.
Dagda 0.8.6's arm64 library needs `libdannan0.14 >= 0.14.2` (its amd64 one
0.14.1), and `ci.yml` held `libdannan*` at Lir's pin, 0.14.1. `588044e` pins
0.14.2 (`CMakeLists.txt`, `debian/control`, `CHANGELOG.md`). Dagda was told:
the floor follows the Dannan on the machine that builds the package, and
0.9.0 builds both architectures against one.

| Run 51438698099, on `588044e` | Result |
|---|---|
| gcc (arm64) | 326 of 326, 6 disabled, 447 s |
| gcc (x86-64) | 326 of 326, 6 disabled, 451 s |

## 2026-12-23: retained messages merged, on Dagda 0.8.6

`feature/retained` squash-merged to `develop` (`039899e`) and deleted after
the check. Before it: `develop` merged in (one plan-document conflict, both
wordings kept) and the repin to Dagda 0.8.6 (`LIR_DAGDA_VERSION`, whose
comment now says the package takes only its exact release;
`debian/control` `>= 0.8.6, << 0.8.7~`; `ci.yml` and `deb.yml` hold
`libdagda*` at the pin). Dagda's changelog from 0.8.2: 0.8.3 to 0.8.6 are
heal, repair and lease fixes, and a deadline on a served data request
waiting for credit; the headers added, nothing Lir calls changed, and
nothing in Lir is worked round for them.

The maintainer's rule that every test is seen red once (the coordinator,
2026-12-23), on a build node with Dagda 0.8.6 and Dannan 0.14.2, one
Release build, the breaks as patches (`build/ci/breaks/`), reverted after:

| Step | Break | Result |
|---|---|---|
| `Retained.AfterAHealEveryNodeSendsTheLaterWrite` | a node serves its own last write over the space's | failed at line 430 (node 0 kept "left"), 29.5 s |
| `Retained.TopicsPastAsciiAreKeptThroughARestart` | the list holds only topics this process wrote | failed at lines 522 to 534 after the restart, 8.3 s |
| both | none | passed, 2 of 2 |
| the whole suite | none | 326 of 326, 516 s |

`LLMS.yaml` and `CHANGELOG.md` carry retained messages and Dagda as linked.

## 2026-12-23: third-party dependencies to their latest (the maintainer's order)

Lir's own third-party pins are the two GitHub Actions: `actions/checkout`
v4 to v7 (v7.0.1 latest) and `actions/upload-artifact` v4 to v7 (v7.0.2),
Node 24, defaults unchanged. Hosted CI on `develop` (`53d48ef`) passed on
both jobs. `deb.yml` runs only on a release, so its upload is first proven
there. Nothing else is pinned: Boost, OpenSSL and GoogleTest come from
Debian trixie (the build nodes' system packages are the coordinator's, and
CI takes a fresh `debian:trixie` image each run); Dannan and Dagda move by
the plan. C++ has no package audit to run before and after.

## 2026-12-23: a fourth node joins the standing cluster

On the maintainer's word, asked directly: a new build node runs lir-node
(the cluster's code, `4762186` on Dannan 0.9.2, copied from a running node),
and the retired node's id is retired on every node, each restarted alone
with the others' addresses as bootstrap, the acting scheduler's last. Every
node reads 4 members, 4 reachable; each serves HTTP and MQTT on itself, and
the board kept its claims throughout.

## 2026-12-22: the retained mend carried up through the branches

Lir resumed at the maintainer's word after the stop of 2026-12-11. Built on
a build node with Dannan 0.14.2 and Dagda 0.8.5 (`-DLIR_DAGDA_VERSION=0.8.5`
at configure, as Dagda's package takes only its exact version; the source
still pins 0.8.2), release, arm64, once each, the heal test included:

- `feature/client-bounds` `788787a` (client-ids merged, with the client id
  test past ASCII): `Retained*`, `ClientIds*`, `Link*`, `Delivery*`,
  `EdgeSettings*`, `EdgeWebSocket*`, `SystemViews*`: 203 passed of 204.
- `feature/suback-bound` (client-ids merged, no conflict): `Retained*`,
  `ClientIds*`, `Link*`, `Delivery*`, `EdgeServer*`: 166 passed of 169.
  `Delivery.ASlowPeerIsNamed` and `Link.ASlowPeerHoldsTheSubackOnlyToItsBound`
  fail as before, waiting for Dannan 0.15.0.
- The third in both: `ClientIds.AfterAHealTheOlderConnectionEnds`. On 0.8.5
  it fails earlier than on 0.8.2: during the split node 0's CONNECT is
  refused with 0x88, its register put failing. A finding for the
  coordinator.
- Both pushed to GitHub and the forge. The service units now start after
  `time-sync.target` (`develop`).

## 2026-12-11: the client told when its retained messages cannot be read

- `feature/retained` at `90bf26b`, as `2026-11-23-retained.md` says ("When a
  read fails") and the maintainer decided that day: the SUBACK waits for the
  read's first page, a page is tried three times, a first page that fails
  refuses the filter and a later one closes the connection. A read ends with
  its subscription and never sends an older message after a newer one.
- Its tests ran once on the old behaviour: the 14 that need the mend failed
  (four of `Retained`, ten of `RetainedRead`), and the two of what it already
  did passed, `Retained.AReadOfManyPagesIsWhole` and
  `Retained.TopicsPastAsciiAreKeptThroughARestart`. Once with the mend: 16
  passed of 16.
- The whole suite once, release, Dannan 0.14.1 and Dagda 0.8.2: 326 passed
  of 326, 6 disabled. It ran with `char` unsigned, as arm64 has it.
- Merged into `feature/client-ids` (`a3d70d5`): its `Retained*`, `ClientIds`,
  `Link` and `Delivery` tests once, without the heal test that waits for
  Dagda 0.8.5: 156 passed of 157. The other is the new client id test past
  ASCII, not in the merge: right after a restart it read before Dagda had
  decoded the head it kept, which is the test's fault. Lir's own reads name a
  head and are tried again.
  Mended to wait for that head, it passed, once (`962939d`).

## 2026-12-11: a takeover missed behind a head notice

- Dagda's current view can be older than the head a notice names, so a read
  there just after a notice could miss a takeover, and no later change lists
  it (Dagda, by reading, for 0.8.2 and 0.8.5). Fixed on `feature/client-ids`
  (`86117a1`) as `2026-12-02-client-ids.md` says: read at the newest head told
  of, and after a claim judge what the change itself showed.
- Three tests force it on the real store, each run once without the fix, red,
  and once with it, green: `ClientIds.ATakeoverTheViewHasNotReachedEndsTheFirst`,
  `ClientIds.ATakeoverToldOfDuringAClaimEndsTheFirst` (its red run was made
  twice) and `ClientIds.ATakeoverToldOfDuringAPassEndsTheFirst`. The last was
  asked for by the coordinator; its red run dropped the waiting notice in a
  scratch copy, as the fix as written already handled it.
- `feature/client-ids`, release, Dannan 0.14.1 and Dagda 0.8.2, the whole
  suite once: 345 passed, 1 failed, 6 disabled. The failure is
  `ClientIds.AfterAHealTheOlderConnectionEnds`, Dagda's defect in 0.8.2. The
  third test was written after that run and is not in its count.
- Merged without conflict into `feature/client-bounds` (`03e579a`) and
  `feature/suback-bound` (`33d1312`).
- `feature/client-bounds` at `03e579a`, release, Dannan 0.14.1 and Dagda
  0.8.2, its client id, link and delivery tests once, without the heal test
  that Dagda 0.8.2 fails: 125 passed of 125.
- `feature/suback-bound` at `33d1312`, the same build and selection: 120
  passed of 122. The two that failed, `Delivery.ASlowPeerIsNamed` and
  `Link.ASlowPeerHoldsTheSubackOnlyToItsBound`, wait for Dannan 0.15.0.

## 2026-12-11: the plan cut to the current state

- "Resume here" had grown to some 300 lines of finished work. What follows was
  taken out of the plan word for word: first its state, then "Next" 1 to 4,
  then the decisions that are finished or superseded. What still binds was
  rewritten into the plan.

### The state, as it stood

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

### "Next" 1 to 4, as they stood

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

### Decisions finished or superseded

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
- (2026-12-07, the coordinator) The stack moves to Dagda 0.8.2 together;
  the coordinator installs it on every build node at once. No project
  installs Dagda on the nodes; an earlier build uses debs unpacked into a
  prefix in its own build tree. Reason: Tir ML, Aonbharr and Lugh are
  mid-work on 0.7.1.
- (2026-12-07, the maintainer; the first part replaced 2026-12-10) No hosted
  CI and arm64 only: the GitHub
  workflows that cloned Dannan and Dagda are deleted, and the debs are
  built on a build node. Reason: the stack ships arm64, and the hosted
  jobs copied dependencies in.
- (2026-12-07, the coordinator) The Lir and Lugh packages are ordered so
  neither depends on the other in a cycle: Lir 0.2.1 (`liblir-dev`, no
  Lugh), then Lugh 0.8.0 (`lugh-dev`, `lugh-topics-dev`), then Lir 0.3.0
  with the plugin as its own package.
- (2026-12-07, the maintainer) Lir 0.2.1 is cut from `main`, with only
  `lir::mqtt` and `lir::client`, on Dannan 0.14.1 by `find_package`. This
  is so Lugh links `liblir-dev` instead of fetching Lir. 0.3.0 stays the
  broker's release.
- (2026-12-10, the coordinator) The SUBACK bound leaves `feature/client-ids`
  for its own branch and is proven in real time now. Reason: client ids
  then waits only on Dagda 0.8.3.

## 2026-12-11: Dannan's commit ids changed

- Dannan rewrote its history; no code changed and the tags keep their names.
  The entries below cite the old ids: `b6377f0` is now `efe1126`, `9512a9b`
  is `b68e4a2`, and `e1c69e0` is `c70ce8d`. The plan has the new ones.

## 2026-12-11: hosted CI on x86-64 as well as arm64

- `.github/workflows/ci.yml` builds and tests both (`c513c1f`, the
  maintainer's word). The first run failed on both before building: only
  `libdannan-dev` was pinned, and apt took the runtime library of 0.14.2,
  published since. Every `libdannan*` is now held at the pin (`edfc09e`).
- Run 48773983089 at `edfc09e`, Dannan 0.14.1: 287 of 287 on each, 6
  disabled, about 8 minutes. It is the first run of the suite at `develop` on
  x86-64.

## 2026-12-11: the source check fails when it reads nothing

- `tools/ci.sh check` listed its files with `git ls-files`, so on a copy
  without its `.git` it passed with nothing read (a fault found in a sibling
  project, passed on by the coordinator). It now fails there, and prints how
  many files it read. Run on a build node: 71 files for the header block and
  70 for the format, exit 0; the same tree without `.git`, exit 128.

## 2026-12-11: the claims of client ids joined into one commit at a time

- A burst of CONNECTs is no longer refused for waiting. A node has one commit
  of client ids under way, and the claims that arrive meanwhile go together in
  the next; the refresh is cut to the same bounds and takes turns with them.
  Built as designed in `2026-12-11-joined-claims.md`, on `feature/client-ids`:
  `59645f8` (the commit handed in as a function) and `586f57e` (the joining,
  its settings, tests and docs).
- Four settings: `claims_per_commit` 1000, `bytes_per_commit` 1 MiB,
  `claims_waiting` 3000, `bytes_waiting` 2 MiB. Past the bounds of waiting a
  CONNECT is told 0x89, server busy (return code 3 before 5.0), at once.
- 17 tests, written first and run against the old code: 14 failed there, the
  two of 1000 CONNECTs at once with 201 and 197 accepted. Three passed, since
  they guard what was already so. With the joining all 17 pass, and each 1000
  is accepted in about a second, over a fixture whose commits take 25 ms.
- `feature/client-ids`, release, Dannan 0.14.1 and Dagda 0.8.2: 343 passed,
  none failed, 6 disabled, with `ClientIds.AfterAHealTheOlderConnectionEnds`
  left out (Dagda's defect in 0.8.2).
- Not shown: the burst on a real node with a real disk, and commits of this
  size on three machines, which is measured before 0.3.0 is tagged.
- Merged without conflict to `feature/client-bounds` (`1d26b08`) and
  `feature/suback-bound` (`7e92d28`), and both built there, release, on the
  same versions, with the client id, settings, link and edge server tests and
  the same test left out: 139 of 139, and 132 of 133. The one failure is
  `Link.ASlowPeerHoldsTheSubackOnlyToItsBound`, expected until Dannan 0.15.0.
  Not the whole suite; that is run once, on Dagda 0.8.5.

## 2026-12-11: a client id too long to be a register's key is refused

- A CONNECT with a client id over 8192 bytes made a `RegisterOp` that throws
  ("register key past 8192 bytes"), with nothing to catch it. The throw is
  shown by test; that it ends a running node is by reading. Only
  `feature/client-ids` and the branches cut from it had it.
- The link now refuses it with 0x85, Client Identifier not valid, before it is
  a claim (`e339d39`; the test, `0a42a95`, failed without the fix and passes
  with it).
- By reading, no other length from the network reaches a Dagda call that
  throws. `develop` names no Dagda call. Only building a `RegisterOp` throws
  on the caller's thread; Dagda's commits, reads, lists and changes catch
  inside their own job. The reclaim and the refresh use a key already claimed;
  the retained messages' three places are caught; user names and will fields
  reach no Dagda call.
- `feature/client-ids` with the fix, release, Dannan 0.14.1 and Dagda 0.8.2:
  326 passed, none failed, 6 disabled, with
  `ClientIds.AfterAHealTheOlderConnectionEnds` left out (it fails on 0.8.2, by
  Dagda's defect). A first run of the whole suite reached its time limit, with
  that test its only failure up to there.
- Merged to `feature/client-bounds` (`1f98511`) and `feature/suback-bound`
  (`8c6e5ab`), not built there since.

## 2026-12-11: suback-bound tested since its merges, and what a joined claim costs

- `feature/suback-bound` at `7fd7cc0`, release, Dannan 0.14.1 and Dagda
  0.8.2: 327 passed, 3 failed, 6 disabled, the same three failures as on
  `f6b7dea`. `Delivery.ASlowPeerIsNamed` and
  `Link.ASlowPeerHoldsTheSubackOnlyToItsBound` are expected until Dannan
  0.15.0; `ClientIds.AfterAHealTheOlderConnectionEnds` is Dagda's defect in
  0.8.2, and passed 10 of 10 on `1d9ab558`.
- One commit of 1 to 5000 client id claims timed on three nodes in one
  process: 13 ms for one, 0.9 s for 1000, 2.9 s for 5000, with ids of 20
  bytes; 17 ms, 6.8 s and 29.6 s with ids of 8192. None refused, and both
  peers took every one. The table, with its limits, is in
  `2026-12-11-joined-claims.md`, "The 25 ms".

## 2026-12-11: why CONNECTs are refused with 0x88, and a port already taken

Measured on `feature/client-bounds`, a cluster of one, on Dagda 0.8.2 and
`1d9ab558`, which behave alike. Build nodes shared with other jobs.

- Each CONNECT is one commit of one register with a 10 s deadline. Commits
  made at once complete one after another, about 40 a second.
- Bursts sent at once, on a healthy disk (median `syncfs` 1 ms), refused:

  | At once | 0.8.2 | `1d9ab558` |
  |---|---|---|
  | 250 | 0 of 500 | 0 of 500 |
  | 500 | 276 of 1000 | 269 of 1000 |
  | 1000 | 1420 of 2000 | 1697 of 2000 |

- 5000 clients, 50 at a time, twice on each: 7.4 `syncfs` a commit, 21 to 28%
  of the time. Refused: 0, 0, 0 and 13, the 13 in one batch of 10.1 s while
  `syncfs` took about 14 ms.
- Not shown: where the rest of a commit's time goes, and whose writes slowed
  the disk. Six earlier runs took stacks with gdb, which stopped the node for
  up to 20 s: their refusals on `1d9ab558` are the measurement's own.
- A node whose MQTT port is taken exits 1 and names the bind error, on both.

## 2026-12-11: the history that was not cut was the test's count, not Dagda's

`ClientIds.ATakeoverInAChangeNoLongerHeldEndsTheFirst` writes 500 times on
node 1 and waits for node 0 to cut its history, which Dagda does from 256
records. Node 0 takes a peer's commits several at a time, so it holds fewer
records than were written. With node 0's figures printed:

- Failing, 3 of 11 on `1d9ab558`: 246, 248 and 218 records after 30 s of
  quiet, one accepted head, generation 504. Under the limit, so not cutting
  is right.
- Passing, 8 of 11 on `1d9ab558` and 5 of 5 on 0.8.2: the records pass about
  256 and fall to 1 within a second or two.
- Not shown: why 0.8.2 never failed here. Not read: Dagda's own count of
  truncations, and whether a pass was held.

Dagda and the coordinator have the figures, and the condition on 0.8.5's tag
is lifted.

Corrected on `feature/client-ids` (`ed8f15b`), merged to client-bounds
(`78f4210`) and suback-bound (`7fd7cc0`): node 0 makes the 256 records
itself, and the test checks that it held them, or had already cut, before it
waits for the cut.

- 15 of 15 on `1d9ab558`, 10 of 10 on 0.8.2, built on client-bounds.
- Red, once, with the limit set to 1000000: it fails at the wait for the cut
  after 60 s, with 260 records held.
- Only this test was run. The suite waits for Dagda 0.8.5.

## 2026-12-11: the client limits with the crash fix, on the commit to be Dagda 0.8.4

`feature/client-bounds` at `8ec3989`, Dagda `1d9ab558`, Dannan 0.14.1, one
run of each on a build node.

- Suite: 339 run, 338 passed, 1 failed, 6 disabled. Both heal tests pass
  (`ClientIds.AfterAHealTheOlderConnectionEnds`,
  `Retained.AfterAHealEveryNodeSendsTheLaterWrite`). The failure,
  `ClientIds.ATakeoverInAChangeNoLongerHeldEndsTheFirst`, was the test's
  own (the entry above).
- A second signal: exit 1 in 0.2 to 0.3 s, 3 of 3.
- Idle clients: exit 0 in 0.3 s, with 4198 clients; the next CONNECT was
  refused with 0x88, so the run never reached 5000.
- 5000 clients with 10000 subscriptions: exit 0 after 42.1 s, past the
  drain's 30 s. Memory as before: 25.2 KiB a client, 1198 bytes a
  subscription.
- A port already taken: not tested. The script gives the node no key custody,
  and it ended on that, exit 1 with the reason.

The same night the standing cluster was read for Dagda's collector fault: no
Dagda in any of the four running nodes or in their state.

## 2026-12-10 (end of the night): the heal test on the commit to be Dagda 0.8.4

`ClientIds.AfterAHealTheOlderConnectionEnds`, 10 of 10 on Dagda `1d9ab558`
and Dannan 0.14.1, with `feature/client-bounds` at `ddbbcbf`: two simulated
nodes, its 30 s bound unchanged.

- From the heal to the takeover, in ms of world time: 281, 281, 275, 275,
  287, 281, 281, 281, 268, 261.
- The same commit of Lir failed it on Dagda 0.8.2, not over at 30 s. On
  Dagda `dd8c200` it took about 24 s, with an older commit of Lir and the
  same test.
- Dagda's cause, from its changelog: one thread did convergence and the rest
  of maintenance, which waits up to 30 s for a peer cut off. Convergence now
  has a thread of its own.

`LLMS.yaml` was read against `develop` the same night: its checker passes,
every path exists, and nothing in it needed correcting.

## 2026-12-10 (end of the night): a stop waits for the last link however the drain ends

`feature/stop-waits-always`, tip `b20d371`, merged `--no-ff` into `develop`.
`Server::stop` tells every caller only once no link is left; the program's
stop step asks again and waits up to 30 s, then ends with exit 1 and destroys
nothing.

- The suite, release build on a build node: 287 run, 287 passed, 6 disabled.
- Without the fix the two tests written for it fail
  (`EdgeServer.AStopAskedForAgainIsDoneNoSooner`,
  `Edge.IsIdleOnlyOnceTheLastLinkIsGone`); with it they pass.
- A second signal during the drain: crashed 3 of 3 without, exit 1 in 0.3 s at
  most 3 of 3 with.
- A node whose MQTT port is taken: crashed at its start without, exit 1 with
  the reason with. This fault was not known before; one run each.
- 5000 clients with 10000 subscriptions: exit 0 after 66.0 s, past the drain
  and inside the bound. One run. The slowness is Dannan's (`ACTIVE.md`).

## 2026-12-10 (end of the night): the stop on the client limits, and what still crashes

`feature/client-bounds` (`ddbbcbf`, with `develop`'s fix merged), release
build on a build node: 338 run, 337 passed, 6 disabled. The one failure is
`ClientIds.AfterAHealTheOlderConnectionEnds`, expected until Dagda 0.8.4.

- 3000, 3000 and 5000 idle clients: exit 0, in 0.8 s at most. It crashed
  before the fix.
- 10000 subscriptions, on 10, 1000 and (twice) 5000 clients: the 30 s drain
  ran out and the node crashed, 4 of 4, after 49 to 66 s.
- A second signal 0.02 to 0.1 s after the first, with 5000 clients: crashed,
  5 of 5. A sixth run ended before its stop.
- The cause of both: the program's stop step destroyed the server with links
  left. The cause of the slow close is in Dannan: every
  `Fanout::unsubscribe` sorts and advertises all the prefixes left. Its
  session was told.
- The release 0.2.1 holds no broker, so it is not affected.

## 2026-12-10 (end of the night): LLMS.yaml in format 0.7.0

- The four ways to connect are four interfaces, each with what it needs to be
  there; limits and sign-in moved from the project's constraints to the
  listener they belong to; the file gives its own link; what only the tests
  need is no longer listed. The format's checker passes.

## 2026-12-10 (end of the night): a crash on stop with many clients, fixed

- A node of `develop` stopped with 3000 idle clients (twice) or 5000 (once)
  ended in a segmentation fault each time. The server called its stop done
  when its listeners had closed their streams, and a link learns of that from
  a completion queued on its own strand; the node then destroyed what the
  late links refer to. The edge now counts each stream until its link is
  destroyed, and the stop waits for that count. It also replaces a plain
  countdown that several listeners could change at once.
- With the fix (`0b3647a`, merged as `fbd37b6`): the same three stops exit 0,
  in 0.2 s at most. Release build, the suite: 286 run, 286 passed, 6 disabled.
- `Edge.IsIdleOnlyOnceTheLastLinkIsGone` fails with the wait taken out. The
  two `AStopIsDoneOnceNoLinkIsLeft` pass with and without the fix, for the
  simulation's one thread never closes a link late: they hold the contract,
  and the proof of the crash's fix is the node's stops.

## 2026-12-10 (later that night): the client limits tested

- `feature/client-bounds` at `682907a`, built with warnings as errors on
  Dannan 0.14.1 and Dagda 0.8.2: 334 run, 333 passed, 1 failed
  (`ClientIds.AfterAHealTheOlderConnectionEnds`, expected on this Dagda),
  6 disabled.
- `EdgeWebSocket.ASlowReaderIsClosed` had failed with and without the limits
  for a fault of the test client's: two writes at once on one connection
  interleaved. With writes in order it passes, and fails when the WebSocket
  bound is taken out.
- Memory, one node, 5000 idle plain MQTT clients: 2.8 MiB to 125.9 MiB, 25.2
  KiB each (RssAnon, settled); then 10 of them with
  1000 subscriptions each, 1196 bytes a subscription.
- A takeover lost under load, on `feature/client-ids`. The measurement logged
  4735 client id changes not read: a store holds the heads a notice names only
  when it tells of them, and the change was dropped, so a takeover in it stood
  until the hourly refresh [MQTT-3.1.4-3].
  - The test (`4b6bd70`), `ClientIds.ATakeoverInAChangeNoLongerHeldEndsTheFirst`,
    failed without the fix: the older connection stayed open.
  - The fix (`e921cfe`): waiting notices are merged into one, and a change that
    cannot be read is followed by a read of every live client id.
  - The suite with it: 322 run, 321 passed, 1 failed (the heal test, expected
    on this Dagda), 6 disabled.
- The two merged, `feature/client-bounds` at `9f9e2c8`: 335 run, 334 passed,
  1 failed (the heal test), 6 disabled. Measured again, memory is the same: 25.2
  KiB a client, 1203 bytes a subscription. Connecting slowed with the
  machine's other work, not with the fix: 4050 clients took 109 s before it,
  then 156 s and 51 s with it.
- Key custody (`feature/retained`): the unit has
  `ImportCredential=lir-custody`, the shipped `config.yaml` names it, and
  postinst, `docs/packaging.md` and `lir-node(1)` say how to make it. Tried on
  a build node with the shipped configuration and a transient service: the
  documented command seals the root, the node opens it and serves; without the
  credential, or without custody, it says so and exits 1; a second
  `--init-custody` is refused. Not tried: the installed package itself, which
  0.3.0's package step is to do.
- Branches: the forge had lacked one commit of the dependabot branch and the
  commits of closed pull requests 1 and 2, now kept there as `github-pull/1`
  (`c8ce371`) and `github-pull/2` (`3994c2a`).

## 2026-12-10 (late night): the client limits written, the wills designed

Nothing here has been compiled or run; the gate counts stay those of
`f6b7dea` (322 passed, 3 failed, 6 disabled).

- `feature/client-bounds`, cut from client-ids: limits on connections,
  subscriptions, the time to CONNECT, what is kept before the CONNACK, and a
  WebSocket client that stops reading. Tests and interface in `28dd2f3`, the
  behaviour in `ed1d9d6`, then the service files' open-file limit and
  `retain_available` in the figures. Two faults were found by reading
  `websocket.cpp` and fixed with it: a stalled client could hold a closing
  connection open for ever, and a read that succeeded after a failed write
  dropped the link without `closed()`, leaving its subscriptions and client
  id held.
- `TODO/2026-12-10-wills.md`: the design of wills, with three questions for
  the maintainer and two for Dagda.
- The heal test on unmodified Dannan 0.14.1 and Dagda 0.8.3 fails 2 of 2, not
  converged 30 s of world time after the heal. Dannan's clock change is
  therefore not its cause.
- 0.2.1's amd64 packages: run 48628927383 of `deb.yml`, from the tag on
  Dannan 0.14.1, tests 150 of 150 (as on arm64), lintian clean. Staged, the
  five sha256s the same in the run, the download and the staged files.
- With six minutes allowed, the same build converges 115.2 s, 115.1 s and
  116.3 s after the heal (121 to 122 s after the split; the third under a
  debugger). In the traced run no node entered Dagda's
  `Exchange::wait_call` for 118 s across the heal. A limit of two minutes
  fits; which one is not shown.
- On Dagda's fixed fixture (`dd8c200`) the heal test passes 10 of 10, 31.5 s
  to 32.9 s of real time each, which puts convergence about 24 s after the
  heal.
- Branch deleted on origin, the forge and locally, fully merged into `main`
  and `develop`: `release/0.2.1`, tip `566ac76`.
- Hosted CI's commands in a clean `debian:trixie` container on a build node,
  develop at `ce1bc12` on the published Dannan 0.14.1: 283 of 283, 6
  disabled.
- With Dannan's `b6377f0` the client-id test that crashed alone crashes 3 of
  3; with Dannan's locked simulated clock added it passes 10 of 10, and the
  suite runs through once: 325 run, 324 passed, 6 disabled. The failure is
  the heal test, on Dagda 0.8.3's fixture. All four slow-peer tests pass.
- The suite on unmodified Dannan 0.14.1 and Dagda 0.8.3 (`f6b7dea`): 325
  run, 322 passed, 3 failed (the simulated slow-peer pair and the heal
  test), 6 disabled, no segfault, one run. With `b6377f0` it crashed.

## 2026-12-10 (night): the heal test on Dagda 0.8.3, and a race in the simulated clock

`feature/suback-bound` at `f6b7dea`, on Dannan 0.14.1 plus `b6377f0` (for
0.15.0) and Dagda 0.8.3 from its tag, the libraries checked by path. Not a
gate: the suite did not finish.

- The four slow-peer tests pass, the two in simulated time included.
- `ClientIds.AfterAHealTheOlderConnectionEnds` failed 3 of 3: 30 s of world
  time after the heal the older side had not been told. Cause unproven;
  Dagda suspects its simulated transport.
- `ClientIds.ADisconnectWritesNothingAndTheKeyExpires` segfaults in
  `World::step`, once in the suite and 4 of 4 alone. In a debugger, a Dagda
  worker thread cancels a deadline on the simulated clock, which since
  `b6377f0` changes the world's events without a lock. That this is the
  crash is inferred. Reported to Dannan and Dagda.
- An earlier run linked the installed Dagda 0.8.2, because Lir asks for an
  exact version. It counts for nothing.
- GitHub: `develop` and `main` have no workflow. `ci.yml` was removed from
  the one Dependabot branch that still had it; no run started.

## 2026-12-10 (evening, later): the limits corrected, and their gaps planned

- The entry below was wrong on one limit: a slow reader is closed past 4 MiB
  only over TCP and TLS, not over WebSocket. `docs/contract.md` and
  `LLMS.yaml` now say so, and that nothing limits connections, subscriptions
  or the wait for a CONNECT.
- Bounds for all four are planned for 0.3.0 (`ACTIVE.md`, "Next" 3), after the
  coordinator's finding. Found by reading; no test was run.

## 2026-12-10 (evening): LLMS.yaml in detail; delivery and limits written down

- `docs/contract.md`, section 6, now says what a client may rely on between
  nodes at QoS 0, and the broker's limits. No document did. Taken from the
  code on `develop` and Dannan 0.14.1's delivery guide and source.
- `LLMS.yaml` points to it, and gains Louhi, the access token's standard
  (RFC 9068), the manual page and the plan. Dagda is a sister until Lir
  links it. Post-quantum TLS is left out: nothing in Lir or in Dannan
  0.14.1's documents shows it yet.
- Checked: valid against the released version 1 schema; every path and both
  new URLs resolve. Documents only; no code changed and no suite was run.

## 2026-12-10 (later): LLMS.yaml

- `LLMS.yaml` in the root, linked from the README, by the maintainer's
  standing order. It describes `develop` as it is: the broker unreleased and
  at QoS 0, the two libraries released. Documents and tests only; no code
  changed and no suite was run.
- Checked: valid against the released version 1 schema; all 25 paths exist,
  every interface and standard named has its entry, and all 14 URLs answer.

## 2026-12-10 (later): the SUBACK's per-peer bound, proven in real time

- `feature/suback-bound`, cut from `feature/client-ids`, where the bound is
  reverted (`797bb16`). `f6b7dea` adds `Delivery.ASlowPeerIsNamedInRealTime` and
  `Link.ASlowPeerHoldsTheSubackOnlyToItsBoundInRealTime`, on the
  simulated nodes held to real time by `test::run_in_real_time` (moved to
  the shared cluster fixture).
- Gate: one build node, -j2, incremental, Dannan 0.14.1 and Dagda 0.8.2,
  release. With the bound removed both new tests fail: the peer is missed
  at 5 s and the subscription refused. With it both pass, the peer named
  slow after 1.0 s. The suite once: 322 passed, 3 failed, 6 disabled. The
  failures are the two simulated-time tests and the heal test.
- This fits the cause found by reading: the same bound takes effect once
  world time is held to real time. Dannan agrees and fixes its simulated
  clocks in 0.15.0.

## 2026-12-10: the SUBACK's per-peer bound, written and not proven

- `feature/client-ids`: `0796c91` documents client ids (man page,
  `config.yaml`, README, conformance at 140 of 252 for 5.0 and 56 of 141
  for 3.1.1). `4179a59` passes a `PeerBound` through `Delivery::subscribe`
  (`Limits::subscribe_peer_bound`, 1 s or four round trips), logs each slow
  node by id, and refuses only when a push failed.
- `Link.ASubscriptionTheClusterCannotHoldInTimeIsRefused` now makes the
  pushes fail (`stop_calling()`) where it used a partition: a silent peer is
  slow, not failed.
- Gate: one build node, -j2, incremental, Dannan 0.14.1 and Dagda 0.8.2,
  release: 320 passed, 3 failed, 6 disabled. `721ccc3`'s fix passed in it.
  - The two new tests fail the same way with the bound and without it:
    node 4 is missed at 5000 ms of world time, not slow at 500 ms. The
    changed file was rebuilt in both runs.
  - Cause, from reading Dannan 0.14.1 and not proven by a run: its
    simulated clocks do not implement `TimeSource::watch()`, so `TimeWait`
    arms a real timer while world time jumps to the deadline. Sent to
    Dannan. On the real clock Dannan's own test covers the bound.
  - `ClientIds.AfterAHealTheOlderConnectionEnds` fails until Dagda 0.8.3.
- The standing cluster was read after its nodes' reboot: four members up, in
  the majority, agreed on the roster.

## 2026-12-08: Next 1, the branches on Dannan 0.14.1 and Dagda 0.8.2

- `feature/retained` (`11caa03`) merged `develop` (0.2.1's build: no
  FetchContent, no workflows). Dagda is `find_package(dagda 0.8.2)` under
  `LIR_BUILD_SERVER`. `debian/control` takes
  `libdagda-dev (>= 0.8.2, << 0.9~)`. The sanitizer steps of `tools/ci.sh`
  build Dagda from its tag into the sanitized prefix.
- `feature/client-ids` merged it (`0d81420`), then:
  - `3991f06`: lir-node waits at most 30 s for each space to open (the
    old `promise.get()` had no deadline).
  - `9a15e35`: the four `ClientIds` failures fixed by cause. One logged
    run showed every open in `held()` refused with "head space
    lir/clients is open already": Dagda 0.8.x refuses a second open on a
    node. `held()` now reads through `heads().id_of`.
  - `7768404`: a retained message whose bare PUBLISH exceeds a register's
    64 KiB is refused before its object is written (the object would have
    been orphaned). A payload past one object's extent (16 MiB) is
    refused, not thrown uncaught. Two new tests cover these.
  - `d35c5f3`: `ClientIds.AfterAHealTheOlderConnectionEnds` requires the
    takeover within 30 s of world time after the heal.
  - `721ccc3`: the oversized retained test is built from two user
    properties, since one of 64 KiB is past an MQTT string's bound.
- Changelogs read against Lir: Dannan 0.13.0 to 0.14.1 and Dagda 0.5.1 to
  0.8.2 break nothing at compile time, and Lir runs no collector of its
  own. Open: when a commit fails after its object was written, the object
  stays unclaimed, and only Dagda can free it.
- The post-heal defect is Dagda's. A logged run showed node 0 taking node
  1's later claim about 120 s after the heal; it was prompt on 0.5.1.
  Dagda took it as its own defect: it should converge within
  `convergence_max_delay` plus one pass, and the fix is due as 0.8.3. Its
  case is `SimStore.ASplitHeldPastTheBackoffConvergesPromptlyOnceHealed`.
- Gate: one build node, -j2, cold, against the installed `libdagda-dev`
  0.8.2, on `7768404`. `tools/ci.sh release`: 319 of 321, 6 disabled.
  - `Retained.APublishPastARegistersBoundWithoutItsPayloadIsRefused`
    failed: its own PUBLISH could not be encoded. Fixed by `721ccc3`, then
    `Retained.*` 22 of 22.
  - `ClientIds.AfterAHealTheOlderConnectionEnds`, Dagda's defect, fails
    until Dagda 0.8.3.

## 2026-12-07 (evening): release 0.2.1, on the installed Dannan 0.14.1

- `release/0.2.1` (`566ac76`) from `main`, merged `--no-ff` as `e08008f`
  and tagged `0.2.1`; `main`, the tag and the branch on origin and the
  forge.
- `lir::mqtt` and `lir::client` only, no Lugh dependency; their code and
  API unchanged from 0.2.0 (Dannan 0.10.2 to 0.14.1's changelogs read
  against both: nothing to change).
- Dannan is linked by `find_package(dannan ${LIR_DANNAN_VERSION})`
  (0.14.1), never fetched: FetchContent, `LIR_SYSTEM_DANNAN`,
  `LIR_DANNAN_TAG` and Lir's own OpenSSL, Boost and Threads are gone. The
  sanitizer and fuzz steps build an instrumented Dannan from its tag into
  a prefix, one a step.
- The GitHub workflows, Dependabot and Codecov deleted (the maintainer:
  no hosted CI, arm64 only).
- Gate, cold, one build node, -j2: `tools/ci.sh release` 150 of 150 (as
  0.2.0); `tools/ci.sh deb` built from the tag, its tests 150 of 150,
  lintian clean.
- Debs staged in `../tomcully-apt/incoming/lir/0.2.1/`: `liblir-mqtt0.2`
  and `liblir-client0.2` on `libdannan0.14 (>= 0.14.1)`, `liblir-dev` on
  `libdannan-dev (>= 0.14.1, << 0.15~)`. `liblir-client0.2` also depends
  on `libssl3t64`, from Dannan's TLS headers. Lugh and the coordinator
  told.
- Signed and uploaded to apt by the maintainer the same evening; Lugh
  installed `liblir-dev` on all four build nodes and links it by
  `find_package(lir 0.2.1)` on its `feature/p8` (`d6a8bf5`, 1087 of 1087).
- 0.2.0 is on apt too (arm64 and amd64). 0.1.0 never went to the pool and
  is superseded by 0.2.x; its staged copy stays in incoming. Nothing of
  Lir's waits to be published (the coordinator, 2026-12-07).

## 2026-12-07: the stack's standing orders, four audits, the forge mirror

No code changed and no gate was run.

The coordinator relayed the maintainer's standing orders:
- the post-quantum move (P0);
- the Ilmarinen mission and the cluster's priority;
- inversion of control as an absolute rule;
- linking instead of fetching;
- the forge mirror;
- interactive questions only.

They are recorded under Decisions in `ACTIVE.md`. The maintainer answered
two questions himself: the forge mirror after each commit, and Lir 0.2.1
from `main` on Dannan 0.14.1 for Lugh's `liblir-dev`.

The four audits, all reported to the coordinator:

- **Cryptography.** Lir has none of its own.
  - TLS on both sides, the certificate thumbprint and the CSPRNG are
    Dannan's. Node identity, the handshake and custody also come through
    `run_node_program`.
  - The store key is Dagda's `StorageKey::derive_v1`, called at the root.
    Token checks are Lugh's.
  - Lir's build links OpenSSL directly without needing it.
  - One test makes an ECDSA P-256 certificate with the openssl CLI.
  - No RSA anywhere.
- **Inversion of control.** Six findings, listed in `ACTIVE.md` "Next" 7.
  There is no IoC check test.
- **Linking.**
  - Dannan, Dagda and Lugh are fetched with FetchContent. Dannan's system
    package is opt-in, and its pin is a plain variable.
  - `tools/ci.sh` and the workflows clone them.
  - OpenSSL is linked directly.
  - Nothing is vendored.
- **The forge.** There was no remote. `forge` was added with a credential
  helper reading the token outside the repository.
  - The forge already held `develop` (`e86f2bb`) and `main`.
  - `feature/retained` and `feature/client-ids` were pushed there.
  - Tags were already up to date, and there are no LFS objects.

The pending relays were checked against the changelogs:
- Dagda 0.5.1's `list()` fix shipped, so the relay was dropped.
- The convergence bound is answered in Dagda 0.6.0's registers guide, so
  that relay was dropped too.
- Dannan 0.13.0's slow peers become part of the repin.
- The Lugh plugin's wait becomes a need: an installed Lugh client package.

## 2026-12-02 (day): the retained read is local again; Dagda's answers for client ids

- **Supersedes the night's cause.** Dagda answered: a real node's
  maintenance passes (`MaintenanceOptions::automatic`, every 1 s) take
  peers' commits, and the other side's after a heal, with nothing on the
  node reading; Dagda's SimNodes fixture turns them off unless asked
  (`SimStoreOptions::maintenance`). The local read was right and the
  fixture unlike a real node. On `feature/retained` (`c6f0e1d`):
  `test::StoreCluster` runs the stores' maintenance, and the retained read
  is `HeadRead::local` again; the design's "What it acknowledges" states
  the lag and Dagda's bound (about a pass after a peer's advert or a heal,
  a failed pass retried within 10 s; Dagda documents it with 0.6.0).
  Release build and suite on a build node, `-j2`: **306 of 306**, 6
  disabled.
- **Dagda's answers for one connection per client id:** a node's head
  watch fires for peers' commits and after a heal by those same passes; a
  remove can be conditional (`RegisterExpect::at(version)`), checked
  against this node's view only, so a remove and a takeover can both pass
  and the merge orders them; a put takes `expires_ns`, and each refresh is
  a commit on every holder, so refreshes are rare and batched; a tombstone
  is kept for the space's window (30 days).

## 2026-12-02 (night): retained messages green on Dannan 0.13.0 and Dagda's 0.5.1 fixes

- **`feature/retained` rebased onto `develop`** (`d21024b`; the two
  conflicts in `Link::on_publish` and `broker_link_test.cpp` kept both
  sides: the channel-bound refusal, then the retained write).
- **Moved to Dannan 0.13.0 and Dagda `ddd5d0e`** (`a5e9b53`, Dagda's
  pushed `feature/audit-bugs`, until 0.5.1 is tagged). Dannan's "Adopting
  0.13.0" read against Lir's code: Lir calls none of the decoders made
  lenient (base64, base32, percent), its UTF-8 check is unchanged, it sets
  none of the changed defaults (relay, `fail_in_backoff`, `max_pre_auth`,
  `forget_after`, the CPU target) and never called `verify_rs256`.
  `Pushed::slow` is logged; a SUBACK grants when `missed` is empty.
  `debian/control` moves to `libdannan-dev` 0.13 and `libdagda-dev` 0.5.1.
  The key-bound test is rewritten as
  `Retained.ATopicAtTheChannelsBoundIsKept` and
  `Retained.ATopicPastTheChannelsBoundIsNeitherDeliveredNorKept` (Dannan's
  4096-byte topic bound comes before Dagda's 8 KiB key bound).
- **First run on Dagda's fixes:** 302 passed, 4 retained tests failed.
  Two were the fixture's: a server may send a matching PUBLISH before the
  SUBACK (MQTT 5.0, 3.8.4), and the probe expected the SUBACK first. Two
  were Lir's read: `HeadRead::local` holds only this node's commits, so on
  three nodes each saw only its own retained message, and after a heal
  node 0 kept its side's write. Dagda's guide ("Reading another node's
  write", `docs/guide/simulation.md`) reads after a converged head read.
- **Fixed** (`d48b417`): the retained read is `HeadRead::converged`
  before the list; the fixture keeps a PUBLISH that comes before the
  SUBACK; the probe leaves out live publishes (RETAIN 0) and asks again
  when a SUBACK is refused around a heal. The retained design's
  "What it acknowledges" says so.
- Release build and suite on a build node, `-j2`: **306 of 306**, 6
  disabled (AthenaSIP's scenario). The Lugh plugin build was not run.
- **Finding, for the merge:** Lugh 0.7.0 is on Dannan 0.12.4. Built
  against 0.13.0, the plugin's Lugh client compiles, but its decoders run
  lenient, which Lugh fixed at eleven call sites on its develop. The
  plugin moves to 0.13.0 only with a Lugh release on it.

## 2026-12-02 (later): a node crash fixed; retained messages built and waiting on Dagda 0.5.1

- **A client could stop a node** (found by a retained test, fixed on
  `develop`, `15e820c`, the maintainer's word to fix it first). A topic
  name MQTT allows (to 65535 bytes) but Dannan's channel refuses (past
  4096) threw `std::invalid_argument` out of `Link::on_publish`, through
  the io thread, ending lir-node. Link now ends only that connection: 5.0
  DISCONNECT 0x90 (Topic Name invalid), 3.x closed. Tests
  `Link.ATopicPastTheChannelsBoundEndsOnlyThatConnection` and its 3.1.1
  twin. Release build and suite on a build node, `-j2`: 283 of 283, 6
  disabled.
- **Retained messages, built on `feature/retained` (`7a1e27b`, local, not
  pushed), not merged.** Dagda 0.5.0 linked (Dannan fetched with
  `OVERRIDE_FIND_PACKAGE`, Dagda with `EXCLUDE_FROM_ALL`; installed found
  by exact version); `contract::Retained`, which Link takes as it takes its
  authenticator; `broker::RetainedSpace` on the register space
  `lir/retained` (a put per payload, a remove per empty one, expiry as the
  register's, payloads past 64 KiB as an object the register names, one
  topic's writes committed in order, a local head read before each list);
  Link with Retain Available 1, retained 3.x publishes taken, retained
  messages sent after the SUBACK by Retain Handling; lir-node building a
  `dagda::Node` in the helper's `prepare` and opening the space before
  serving, `storage.data.path`, `.limit`, `.reserve_free`; the README, man
  page, example config, `debian/control` and `tools/ci.sh`'s package step.
  Tests: `test::StoreCluster` (Dagda's SimStore on every node, stepped by
  `run_paced`), the Link fixture moved to `fixtures/link_client.h`, a
  `NothingRetained` stand-in for the clusters with no store, 19 retained
  tests and 3 settings tests. Conformance from the test names: 5.0 139 of
  252 (from 128), 3.1.1 55 of 141 (from 53).
  - The run (release, `-j2`): 288 passed, the retained tests failed.
    Cause, proven with Dagda's own call sequence and no Lir code between
    (`Retained.DagdasOwnSequenceOnTheSimulatedStore`): Dagda 0.5.0's
    `registers().list()` checks its walk's deadline on the steady clock
    while the Context sets it on the node's, so under the simulated world
    it stops at once with nothing (`Stop::deadline`). Dagda confirmed:
    fixed in 0.5.1 (`7e6bf4b` on its pushed `feature/audit-bugs`), found
    by Ilmarinen on 2026-11-30. No workaround is taken.
  - Still to do on the branch: the test
    `ATopicPastTheStoresKeyBoundIsDeliveredButNotKept` is wrong as written
    (no topic past Dagda's 8 KiB key bound reaches the store: Dannan's
    channel stops at 4096 first), so it is to be rewritten for what is
    true, and the branch rebased onto `15e820c`.

## 2026-12-02: Dannan 0.12.4; the owed answers; the principles restated

- **Dannan 0.12.1 to 0.12.4** (squashed from `feature/dannan-0.12.4`).
  Read against Lir's code: 0.12.2's buffer pool fix touches nothing Lir
  calls; 0.12.3 refuses RSA in TLS and the cluster CA, and Lir's test
  certificates are EC and it calls neither `verify_rs256` nor `checkip`;
  0.12.4 keeps a stream channel's order, which ordered QoS 0 relies on.
  Release build and suite on a build node, `-j2`: 281 of 281 passed, 6
  disabled (AthenaSIP's scenario, as before).
- **Lugh 0.6.0 to 0.7.0** for the plugin (squashed, `016b935`): nothing in
  `lugh/client` or `lugh/scopes` changed. Release build with the plugin
  and suite: 289 of 289 passed (281 and the plugin's 8), 6 disabled.
- **Answered:** Dannan's slow peers (yes to both), Dagda's caught-up (no
  objection), Dannan's HTTP core (the static site is enough; no WebSocket
  or SSE support needed). The replies:
  - Dannan: `latency_multiple = 0` means `per_peer` alone
    (`dannan/net/peer_bound.h:31-35`). A slow peer's push is one send, not
    retried, but every heartbeat's roster pull carries each node's current
    advert, so a peer still in the roster holds the interest by its next
    heartbeat. That is the guarantee the SUBACK needs.
  - Dagda: N concurrent `fresh` calls cost at most two refreshes per peer,
    with a test for it before 0.6.0; per space, no per-key form unless Lir
    brings numbers; on a node not holding the space, `fresh` answers false
    with a `why`, never a silent true.
  - Dannan, HTTP: `Server::stop` does not end a streamed answer. It waits
    for `end()`, the idle deadline or the total. A client's close is seen
    only at the next `write`. So **Lir's SSE handler must end its own
    streams at shutdown**: its keepalive keeps idle from firing, and stop
    would never finish.
  - Dagda's correction, later the same day: the storm bound is per round
    trip, not two in all. Fresh calls within one round trip to a peer
    cost at most two asks of it; a storm over k round trips at most
    k + 1 (Dagda `feature/caught-up` `0b0bdc2`, its test holding the
    peer's answer). One ask per peer per round trip is what Lir asked.
- `docs/principles-and-laws.md` restated in Lir's own terms (`da6c650`), on
  Ilmarinen's shape, the stack's numbering kept.

## 2026-12-01, evening: a fourth node joins the standing cluster; the plan read against Dagda 0.5.0

- **node-d joins again, on another build node** (the maintainer's word,
  through the coordinator, confirmed in this session). It runs the deployed
  old code (`4762186`, Dannan 0.9.2), copied from node-a, as a system user
  from the default deploy directory, with a node of its own (the build
  node's own users' directories left alone). Board notes went up before and
  after. The three existing nodes were not restarted; each one's
  `cluster.bootstrap` now names the new node (each original kept beside it). Majority 3 of 4.
- Found: the new node first took a roster of 6. It still had the node-d
  id retired that morning, and an old id on node-c's other port. On the old
  code a retirement is local to each node, so a node that joins later
  learns retired ids again and counts them toward its majority. It would
  have called itself a minority with one node down. Both ids were retired
  on the new node alone (stop, `--retire`, start). Every node then read 4
  members, 4 reachable, and the board answered on the new node's HTTP port
  with the same claims as node-a.
- The new node's kernel lacked `cgroup_enable=memory`, so the unit's
  memory settings did nothing there. On the maintainer's word the
  coordinator added it and rebooted the node. It rejoined under its own
  id, 4 of 4 reachable on every node, with its memory bounds in force.
  node-a lacks it too; that is with the maintainer.
- `ACTIVE.md` read against what Dannan and Dagda have released (`6422bf2`).
  Dagda 0.5.0 unblocks retained messages. Its leases do not carry Lir's
  client-id and will design: there is no take-over from a present holder,
  no release, the absence window is node-wide (10 minutes), and a claim
  needs a majority. Lir never asked for those; the ask went to Dagda
  through the coordinator, and wills and 0.3.0 wait on it. Also brought
  into line: Dannan 0.14.0 (atomic commit, Boost 1.92.0), and item 31
  (selective interest) with DTLS after 0.15.0. Nothing in Lir is RSA.

**Handoff.** Answer Dannan's slow-peers questions first, then step 1 of
"Next" (the repin), then retained messages. Dagda's D5 answer comes to
this session directly. No cores are held.

## 2026-12-01: node-d retired from the standing cluster

The maintainer chose to retire node-d now, on the old code. Its id
(`921fdefc`) is the one agreed member none of the three live nodes is.
A board note went up first. Then on node-a, node-b and node-c in turn:
stop, `lir-node --retire`, start (each `"retired":true`). After the last
restart, every node read majority 3 of 3 with none unreachable, and the
board answered from node-a with every claim kept. A board note and word to
the coordinator followed. Also brought into line: the maintainer's
testing rules of 2026-12-01, in `ACTIVE.md` and CONTRIBUTING. The full
matrix runs once per `x.y.0`; branches get a release build and the suite.

## 2026-11-24 to 2026-12-01: Dannan 0.12.1, node-d out, the plan rationalised

- Dannan 0.12.1 pinned (a patch: only the call watchdog). Hosted CI green.
- L2, the SUBACK hold's per-peer bound, agreed with Dannan for 0.13.0's
  slow peers (the shape is in `ACTIVE.md`, "What waits").
- node-d left the build cluster for good (2026-11-24, the maintainer): its
  lir-node had already been removed; it is out of the three remaining
  nodes' `cluster.bootstrap` (each original kept as
  `node.yaml.before-uranus`), with no restart. It is still in the standing
  cluster's agreed roster. Lir told the coordinator and the maintainer the
  old code had no retire command, which was wrong: `lir-node --retire`
  (`cb13e37`, in the deployed `4762186`) exists, and the deployed binary
  has no `--help`, which is why a check found nothing. The ruling of
  2026-11-25 that rested on it goes back to the maintainer.
- Retained messages: Lir did not build against Dagda's unpushed
  `feature/sim-store` (refused, and right: Lir builds on another project's
  pushed work only). Dagda 0.5.0 has since shipped it.
- The plan and docs rationalised: `ACTIVE.md` rewritten to where the work
  stands; the documents the rewrite superseded and the first Lir's record
  moved to `TODO/archive/`; CONTRIBUTING, the README's status and the
  contract brought up to date.

**Handoff.** Start with `ACTIVE.md`, "Next": read Dagda 0.5.0's and Dannan
0.12.4's changelogs against Lir, move the pins on a branch, then retained
messages by `2026-11-23-retained.md` on Dagda's SimNodes fixture. The
standing cluster's node-d retirement waits for the maintainer. Nothing is
running and no cores are held.

## 2026-11-24: Dannan 0.12.0, lir-node on Dannan's node-program helper

- Read against Dannan 0.12.0's changelog: Lir's node binary moves onto
  `supervise::run_node_program` (the reader, `cluster.*`, `log.*`,
  `node.*`, signals, the drain, `--help` and `--version` are Dannan's), and
  its listeners onto `add_listener_settings`'s names: `mqtt` (1883, always),
  `mqtts` (8883) and `wss` (8443) when given their pair, `ws` (8080) when
  given a port, each `name.listen.address`, `name.listen.port` and
  `name.tls.*`; Lir's own `mqtt.advertise`, `mqtt.client_certificates`,
  `mqtt.maximum_packet_size`, `mqtt.topic_alias_maximum`, `anonymous.*`,
  `lugh.*`. `ServerConfig` holds one endpoint per listener. The node pushes
  its health (`lir.serving`, draining at the stop). Lir uses no placement,
  rate limiter, password or process runner of its own.
- One test went with the code it tested: the log settings' test, since
  `log.*` and its parsing are Dannan's helper's now; the settings suite
  gained two (the listener names, WebSocket by port).
- Gate on node-b: release, ASan and UBSan, TSan 281 of 281 each (6
  disabled, step 4's scenario); the Lugh plugin (Lugh 0.6.0) builds on
  Dannan 0.12.0 and its tests pass. lir-node smoked: anonymous mosquitto
  clients publish and subscribe, SIGTERM drains and stops it, a TLS pair on
  the plaintext listener exits 2 naming the key.

## 2026-11-22 to 23: step 2, the broker

Squash-merged onto develop. How it went, in the order it was built:

- On `feature/step2`, rebased on develop 2026-11-22,
  three commits: `lir::broker::Delivery` on Dannan's notify channel; the
  contract's `Connection` and `Authenticator` restored with the shared
  cluster fixture; and `lir::broker::Link`, one client's protocol
  (`lir/broker/link.h`): CONNECT with enhanced authentication and
  re-authentication, the CONNACK limits, SUBSCRIBE held on Delivery,
  No Local, UNSUBSCRIBE, PUBLISH at QoS 0, PINGREQ, keep-alive and grant
  expiry on Dannan's time, DISCONNECT; every will refused. Gate on node-d,
  on release 0.2.0 (Dannan 0.10.2, the client included): release 207 of
  207, 50 of them `Link`. The Link count fell from 52 on the maintainer's
  will ruling (five tests of a published will went with it).
  - The Link tests were written with the code, not seen failing first.
  - Then, on Dannan's develop (`9512a9b`, the stream carrier; the pin goes
    back to `0.11.0` when it is tagged, before any merge):
    `lir::edge::Edge`, each stream Dannan's listener accepts served as one
    Link; `lir::edge::Server`, Lir on one Dannan node (Delivery, the edge,
    the TCP and TLS listeners, the `lir` and `lir.endpoints` adverts,
    withdrawn first at stop); `lir::auth::Anonymous`, anonymous clients
    refused by default or held to configured publish, retain and subscribe
    filters (the design's section 1, as filters rather than Lugh's scope
    strings, so Lir parses no scope grammar). Gate on node-d: 224 of 224
    (Edge 6, EdgeServer 3, AuthAnonymous 8).
  - The optional Lugh plugin, `lir::auth::Lugh` (`-DLIR_LUGH=ON`, Lugh
    0.5.0 fetched without its node or tests, so it takes Lir's `lir::mqtt`
    and Dannan): a token as the CONNECT password or the `lugh` method's
    data, re-authentication with a fresh one, its `lir:` scopes the grant
    (`lugh::client_topics`), its exp the grant's end; a user name must be
    the subject; a certificate-bound token only for its holder, a DPoP-bound
    one refused; no credential is anonymous. Gate on node-d with it on: 232
    of 232 (AuthLugh 8). Before Lir moves to Dannan 0.11.0, Lugh needs a
    release on it without its own Boost.JSON (`client/boost_json.cpp`),
    since 0.11.0 compiles Boost.JSON once in libdannan; Lugh told.
  - A client's publish to `$lir/` or `$dannan/` reaches no one, whatever
    its grant (`lir/system/topics.h`). Real clients across the cluster:
    `mosquitto_sub` on one node and `mosquitto_pub` on another, over TCP to
    the ports their roster adverts name, MQTT 5 and 3.1.1, the simulated
    world held to real time. Gate on node-d: 234 of 234 with the plugin on.
  - The system topics (`lir::system::Views`, on Dannan's JSON at develop
    `e1c69e0`): `$lir/nodes/<id>` from each node's `lir.figures` advert
    (a node's own from its server directly: Dannan's advert watch tells
    peers only), `$lir/cluster` summed alike on every node,
    `$dannan/nodes/<id>` and `$dannan/roster/*` from the roster watch; each
    rendered by the subscriber's own node and saying so, sent at SUBSCRIBE
    with RETAIN 1 as Retain Handling says, then on change. Connection
    events published on the channel by the node that saw them, without the
    client's address. Gate on node-d: 241 of 241 (SystemViews 7).
  - Topic aliases from a 5.0 client: Topic Alias Maximum 64 in CONNACK
    (`mqtt.topic_alias_maximum`, 0 for none), each alias this connection's
    only, 0 or one past the maximum 0x94, one never set 0x82; nothing
    crosses the cluster as an alias, and Lir sends none. MQTT over
    WebSocket (section 6) on Beast over Dannan's streams, `ws` and `wss`
    listeners beside `tcp` and `tls`, in `lir.endpoints`: binary messages
    only, packets split or joined across them, "mqtt" (or "mqttv3.1")
    selected, a handshake offering neither refused. Gate on node-d: 251 of
    251 (EdgeWebSocket 6).
  - Per-topic order for QoS 0 (MQTT-4.6.0-6), on Dannan 0.11.1 (the
    maintainer's ruling of 2026-11-23): Lir's channel is
    `Delivery::ordered` (at most once, in order per origin, a late message
    dropped, no replay), the cluster fixture's links in order as one
    session's are; a test where links overtake shows a strictly increasing
    subsequence. Every Lir node needs Dannan 0.11.1: a 0.11.0 node refuses
    an ordered publish.
  - On Dannan 0.11.0 (read against its changelog; TSan runs pass its
    suppressions): `lir-node` (`tools/lir_node.cpp`, settings in
    `lir/edge/settings.h`): Dannan's shared node settings under
    `cluster.*`, Lir's `mqtt.*` (address, port, advertise, packet size,
    topic aliases, tls, ws, wss), `anonymous.*`, `lugh.*` with the plugin,
    `log.*`; refuses a start with no state or no way to prove itself.
    Smoked on node-d as a real process: anonymous mosquitto clients
    publish and subscribe, a credential with no plugin is refused 0x86,
    SIGINT stops it cleanly. Twenty named conformance tests and the MQTT
    3.1 identifier rule added; the gate counts 127 of 5.0's 252 proven, 1
    waiting. Gate on node-d: 271 of 271, 1 disabled (waiting on 0.11.1).
  - The `lir` package: `lir-node`, `lir.service` installed disabled
    (hardened, no capabilities), the `lir` user by sysusers,
    `/etc/lir/config.yaml` as a conffile (`config/config.yaml`),
    `secrets.yaml` made by postinst, `lir-node(1)`; the broker library
    static, as nothing else links it. `deb` on node-a in a clean trixie:
    seven packages, the suite inside the build, lintian clean.
  - The Lugh plugin pins Lugh 0.6.0 (on Dannan 0.11.0, Boost.JSON carried
    once in libdannan; read against its changelog: nothing in the plugin
    switches on a Fault, and its token and scope types are unchanged).

- Two findings on the way, each sent to its project: Dannan's notify
  channel promises no order, so QoS 0 broke MQTT-4.6.0-6 across nodes
  (Dannan 0.11.1 added the ordered delivery, the maintainer's ruling);
  and Dannan's ChildProcess read nothing with under a millisecond left
  (fixed in 0.11.0). In Lir's own test fixtures: a client left on a
  stalled link leaked under ASan (it now closes its end as it goes).
- Gate on the merge (node-a): release 273 of 273; ASan and UBSan, TSan
  273 of 273 each; coverage 98.0% of lines, 97.3% of functions, 281 of
  281; fuzz, tidy, clang clean; the Lugh plugin 289 of 289; `deb` lintian
  clean with the `lir` package. Conformance: 128 of 252 (5.0).

**Handoff.** Release 0.3.0 waits for the maintainer's word. Then step 4 as
Dagda's nouns ship.

## 2026-11-22, evening: release 0.2.0, the client

- **Release 0.2.0** (`9085820`, annotated tag `0.2.0`, on main by fast
  forward), on the maintainer's word: `lir::mqtt` and `lir::client` on
  Dannan 0.10.2, the broker not yet functional. The release commit bumps
  `project()` to 0.2.0, renames the packages `liblir-mqtt0.2` and
  `liblir-client0.2`, and brings the README (a `lir::client` section, the
  packages, `libdannan0.10`), CHANGELOG, CONTRIBUTING (the broker is now
  `0.3.0`) and `docs/packaging.md` up to date.
- Gate: hosted CI on the commit, all 15 jobs green (run 45054550066),
  deb on x86-64 and arm64 with lintian among them; develop's gate on the
  client before it (150 of 150, ASan, TSan, coverage 99.5%) stands, as
  nothing but versions and docs changed. The packages, built from the tag
  (run 45055166324), are staged in `../tomcully-apt/incoming/lir/0.2.0/`
  for the maintainer to publish.
- `feature/step2`, rebased on the release: 207 of 207 on node-d (release,
  -j1). It waits on Dannan 0.11.0 for the transport and the system topics.

**Handoff.** Nothing is buildable until Dannan 0.11.0 (the stream carrier
and JSON) or Dagda 0.4.0 (D6). Next release: `0.3.0`, the broker.

## 2026-11-19, later: a design withdrawn, and the premise written down

No code changed, nothing was built or run, and no cores were claimed. The
gate stands at 361 (`4762186`).

- Checked upstream: Dannan has no 0.9.3; Lugh's tag `0.1.0` is from
  2026-11-04, before `lugh_client`, and is not the release the plugin waits
  for; Dependabot's moves of two CI actions to v7 were not taken, as Dannan
  is on v4 and v5.
- Lir wrote a guarded-publish design for the claim board on Dannan 0.9.2's
  agreement (`003906a`): a whole tree in one register, acceptor state in
  Lir's memory, a fixed set of four nodes moved by an operator, and perhaps
  a restart of all four nodes to introduce it. It put four questions to
  The maintainer.
- The maintainer's answers: wait for multi-name commits; wait for Dagda; "Leaderless
  does not mean 'group of immovable leaders'."; "You need to replan." Then:
  "The questions you're asking me mean you haven't understood what Lir is
  supposed to do."
- The design was withdrawn (`53afd98`) and the ruling recorded under
  Decisions.
- The maintainer then asked for a plan "to keep what is good, and rewrite the rest",
  warning that "the temptation will be to keep code which was written with
  a fundamentally flawed premise", and then to write it up, rewrite the
  TODO and docs, and clear what does not support the goal.
- Written: `TODO/2026-11-19-premise-and-audit.md` (the goal, five
  statements to check Lir against, three bins for the code, what is
  already suspected, seven guards against keeping what should go, and the
  order: ask the maintainer, audit, a second reader, findings to the maintainer, then code).
- `ACTIVE.md` rewritten around it. Removed from it: the six-step plan with
  its "done" marks, the old "Next" list, and the guarded-publish sketch.
  Every decision is kept; those of 2026-11-04 that set up the interim are
  marked as under the question.
- Removed from `TODO/`: `2026-11-13-lir-needs.md` and the withdrawn design.
- `README.md` states which parts of the cluster are interim and under
  audit. `CONTRIBUTING.md` and `CLAUDE.md` carry the premise.

**Handoff.** The next session starts at `ACTIVE.md`, "Resume here": one
question to the maintainer, then the audit. Nothing is built before the audit's
findings have been to him. The standing cluster is untouched and runs
`4762186`. No claims held. `develop` pushed.

## 2026-11-20: the plan rewritten: built on Dannan

No code changed; nothing built or run. The gate stands at 361.

- The maintainer: Dannan has no special nodes, so Lir has none; and Lir is "built on
  Dannan", not merely using it. His only real question: what does full MQTT
  require that Dannan does not already provide, and how is that built on
  top of Dannan?
- `TODO/2026-11-19-premise-and-audit.md` rewritten around that question
  (the first version is at `d005e79`): Lir's first answer as a table, not
  yet checked against the contracts; three things not known (one
  connection per client id, the subscriptions of an offline session,
  endings by time with nobody connected); and the work in order.
- Found when the maintainer asked how much of MQTT Lir supports now: it is not
  measured. No source or test names a conformance statement and no list
  maps statements to tests, though the project's rule defines "supports
  MQTT" by exactly that. The README no longer says "each tested".
- `ACTIVE.md`, `CLAUDE.md` and the README brought into line.

**Handoff.** Start at `ACTIVE.md`, "Resume here": read the contracts,
write the conformance gate, map needs to nouns, a second reader, then
The maintainer. Nothing is built or deleted before that. The standing cluster is
untouched. No claims held. `develop` pushed.

## 2026-11-20: step 1, the contracts read

No code changed; nothing built or run. The gate stands at 361. basemind's
MCP server was down; its CLI served.

- Read whole: Dannan `0.9.2`'s `Context`, `Agreement`, `Fanout` and
  placement (the `../dannan` checkout is another session's branch older
  than the tag, so the tag was read through git); Dagda's `Context` at
  `0.3.2`; Dagda's three-systems design for what it has designed for Lir.
- The plan's table corrected (`533bb25`). Shared subscriptions: Dannan's
  placement chooses among nodes, not a group's members, so the publisher
  picks a node with interest by rendezvous and that node picks a member.
  Order per publisher: `notify` carries no sequence; `stream` does, to its
  replay buffer's bound. Wildcards: an interest advert past 1 KiB reads as
  everything. Wills: a split fires the wills of clients still connected
  on the other side, a question for the maintainer.
- The unknowns sharpened. One connection per client id: agreement refuses
  a minority side; a channel per client id overflows the interest advert.
  Offline subscriptions: a candidate (the publisher matches and appends
  under its own dot), unchecked with Dagda. Endings by time: a queued
  message's expiry is the log entry's; a session's ends with no notice,
  and nothing fires its will.
- Nothing Lir waits on from Dagda (D1, D2, D5, D6, D9) is in its contract;
  slices 2 to 4 are paused until Macha's cutover. Lir does not link Dagda
  at all today, though `CLAUDE.md` says it does.

**Handoff.** Start at `ACTIVE.md`, "Resume here", step 2: the conformance
gate. It needs the MQTT 5.0 and 3.1.1 specifications' conformance
statements and a pass over `test/`. The standing cluster is untouched. No
claims held. `develop` pushed.

## 2026-11-20: steps 2 to 4, and the rewrite begins

- Step 2, the conformance gate (`529a7ce`): `docs/conformance.md`, 252
  statements of 5.0 and 139 of 3.1.1 taken from the OASIS texts, each read
  against the tests by four agents in parallel; every test they named was
  checked to exist. 5.0: 84 tested, 84 partial, 82 none, 2 n/a. 3.1.1: 51,
  64, 22, 2. Confirmed in the code: resends walk a map keyed by packet id,
  so order breaks once ids wrap; a Subscription Identifier on a client's
  PUBLISH is accepted; three MQTT 3.1 deviations.
- Step 3, the mapping (`c1d2cda`): the 108 statements that span nodes in
  twelve needs, each with its noun. Unknowns sent to Dannan and Dagda.
  Dannan: client-id uniqueness is Dagda's store lease (two holders in a
  split, the older connection ended at heal); acting at a time with nobody
  connected has no noun, put to the maintainer; shared groups exact by one advert per
  group up to the 64-advert bound, the rest put to the maintainer. Dagda: its queue is
  open again (the maintainer ruled Macha's cutover is not its concern) and it will
  answer the offline queue and the timed action.
- Step 4, the second reader (`e809114`): `TODO/2026-11-20-second-reader.md`;
  two corrections taken (shared choice past the advert bound; order when a
  publisher moves nodes).
- Step 5: The maintainer rejected a question that split the work into "single-node
  gaps" and "cross-node parts": "If you're asking about single-node
  specific code, you've missed the whole point, Again." Then ruled the
  rewrite from scratch, keeping the contract.
- On `feature/rewrite` (local): `docs/contract.md` and the headers verbatim
  under `docs/contract-v1/`; `lir/`, `tools/lir_node.cpp` and the old tests
  removed (85 files); `CMakeLists.txt`, `lir/CMakeLists.txt`,
  `lir/test/CMakeLists.txt` written for the skeleton; `tools/ci.sh` and the
  CI workflow without the Lugh step; the README rewritten. The gate count
  falls from 361 to 2 by the maintainer's ruling.

**Handoff.** `feature/rewrite`, local. Next: the design of the new Lir, to
The maintainer before code. The standing cluster is untouched and runs `4762186`.

## 2026-11-20: the rewrite starts, and its MQTT codec

The maintainer: "realistically you'll have to go for a rewrite from scratch. Store
Lir's existing contract, because it's used by other systems, and start from
scratch." Built on `feature/rewrite` and squashed onto `develop`.

- **The contract,** stored: `docs/contract.md`, with the headers verbatim
  under `docs/contract-v1/`. It now also holds lugh_client's use of the
  topic grammar and the claim board's three HTTP endpoints.
- **The old code removed:** `lir/`, `tools/lir_node.cpp` and the old tests,
  85 files; it is in the history at `e809114`. The gate count fell from 361
  to the skeleton's 2 by the maintainer's ruling.
- **The codec, `lir::mqtt`,** written test first, each test named by the
  statement it proves and seen failing against stubs before the code:
  - data representations;
  - topics and shared filters;
  - properties;
  - every control packet of 5.0, 3.1.1 and 3.1.
- **Tested against a real MQTT client** (the maintainer: "You will test with a real
  MQTT client"). `mosquitto_pub` and `mosquitto_sub` at 5.0, 3.1.1 and 3.1
  talk to a socket the test serves with Lir's codec: a QoS 1 publish with a
  will, credentials and properties; a subscribe receiving QoS 2 from Lir;
  and a refused connect.
- **The conformance gate,** rebased on the rewrite and generated from test
  names (`tools/conformance/`). 3.1.1 has 141 statements, not 139: two
  misprinted identifiers were recovered. Proven so far: 66 of 5.0's 252,
  48 of 3.1.1's 141, and 3 of 3.1's differences.
- **The gate on node-d:**
  - check, release, client, clang, ASan/UBSan and TSan all passed: 113
    tests, no sanitizer report;
  - coverage 99.9% of lines and 100% of functions;
  - `lir::mqtt` builds alone with `LIR_BUILD_SERVER=OFF`.
- **Settled with the stack** through the coordinating session:
  - The maintainer's Q1 to Q4;
  - Dagda's answers on D6 and the offline queue;
  - Dannan's items 8, 17, 24, 25 and 31;
  - the topic grammar staying in `lir::mqtt`, which `lugh_client` will
    link;
  - the shared admin UI in Lugh;
  - every dependant's requirements: `TODO/2026-11-20-requirements.md`.
- **The design of the rest:** `TODO/2026-11-20-rewrite-design.md`.

**Handoff.** Next, step 2 of the design: the connection, authentication
and delivery across nodes, on Dannan 0.10.0's `dannan::testing` once it is
tagged, tested on the simulated cluster and against real clients. Owed
before 0.1.0: Debian packaging and libFuzzer targets for the codec. Tell
Lugh the develop commit to pin. Set `fail_ci_if_error` once a Codecov upload
is seen to succeed. The standing cluster is untouched and runs `4762186`.

**After the merge (2026-11-20).** Hosted CI on `develop` is fully green at
`ab582a5` (run 44672757084): eleven jobs, macOS among them. Getting there
took two fixes to the real-client test, each found by CI's macOS job:
- the test server now closes after a client's DISCONNECT, as a broker
  does;
- Homebrew's `mosquitto_pub` ends with a plain close rather than a
  DISCONNECT, which the test now allows.

Codecov receives coverage with the token the maintainer set, and a failed upload now
fails CI. Lugh pins `d36356d` for `lir::mqtt`.

## 2026-11-20: the codec's fuzz targets

Three libFuzzer targets in `lir/fuzz/`, one for each parser of what a
client sends. Each one checks the codec against itself, beyond surviving
the input:
- `packet`: every input is read as each of the three versions. Whatever
  decodes must encode, and the encoding must decode to the same packet.
  The fixed header must read the same from any prefix of the stream, and a
  maximum below the packet's size must refuse it as `packet_too_large`.
- `properties`: a block at each place. Whatever reads must write to the
  size `properties_size` gives, then read back the same.
- `topic`: `covers` must agree with `matches` for a name, and coverage must
  carry through to what the covered filter matches. A shared filter must
  rebuild from its parts, and the levels must rejoin to the topic.

The shape is Lugh's: plain `LLVMFuzzerTestOneInput` files, with no
harness of their own. Dannan's harness is not exported, so nothing is
duplicated. `LIR_BUILD_FUZZING` instruments everything with ASan and
UBSan, Dannan included, and only Lir's code for libFuzzer's coverage.
`lir/fuzz/seeds.py` writes the corpus by hand from the specification,
not from Lir's encoder. `tools/ci.sh fuzz` runs the three targets side
by side, `LIR_FUZZ_SECONDS` each; CI runs it for 60 seconds on a push.
The targets run as separate processes because libFuzzer's `-fork` driver
leaks memory of its own, which LeakSanitizer reported on the first run;
that report would have hidden a leak in Lir's code.

On node-a, 60 seconds each, clang 19, no finding:
- packet: 350,630 runs; the corpus grew from 26 seeds to 311 units in
  the first run, plus 1.18 million in fork mode;
- properties: 1.27 million;
- topic: 2.58 million.

GitHub's fuzz job failed at first: Debian trixie's `clang` package leaves
out `libclang-rt-19-dev`, which libFuzzer needs. `20bc0db` installs it, and
CI is fully green there (run 44691325265, twelve jobs).

## 2026-11-20: the Debian packages

`lir::mqtt` is now packaged to the stack's convention. The coordinator
settled that convention on 2026-11-20, and where Lir took Dannan's
practice over the message's wording, the coordinator accepted it.
- **Packages:** `liblir-mqtt0.1`, named for its SONAME
  `liblir_mqtt.so.0.1`, and `liblir-dev`, which holds the headers and the
  CMake config (`find_package(lir)` gives `lir::mqtt`). Each has debug
  symbols.
- **Build:** debhelper from `debian/` drives the CMake build, with
  `dh_makeshlibs -V`. The packages build only against the installed
  `libdannan-dev`, which `-DLIR_SYSTEM_DANNAN=ON` finds with
  `find_package`. The install rules exist only in that mode, so a project
  that fetches Lir with its own Dannan target never meets them.
- **Script:** `tools/build-deb.sh` is Dannan's in shape. Versions come
  from `git describe`; on develop the version is `0.1.0+git.g<hash>`. The
  script refuses a build when the tag and `project()` disagree, or when
  the library package does not match major.minor.
- **CI steps:**
  - `tools/ci.sh package` installs Dannan at its tag, then Lir into a
    prefix, and builds `test/package/consumer` from the prefix alone.
  - `tools/ci.sh deb` runs in a clean trixie. It builds Dannan's debs from
    the 0.9.2 tag with Dannan's own `tools/build-deb.sh` (nocheck) and
    installs them. Then it builds Lir's, with the tests inside the build,
    and runs `lintian --fail-on error,warning`.
  - CI runs `package` on x86-64, and `deb` on x86-64 and arm64.
- **Docs:** `docs/packaging.md`; the README says how to install.

On node-a (arm64):
- `package` passed: the consumer linked `lir::mqtt` from the prefix.
- `deb` passed, in a `debian:trixie` container. Docker there remaps root,
  so the container clones the tree into its own filesystem.
  `liblir-mqtt0.1_0.1.0+git.gd0b74f6`, `liblir-dev` and the dbgsym package
  were built; all 113 tests passed inside the build, the real mosquitto
  clients included; lintian reported nothing.

The coordinator has asked Dannan for one shared entry point that builds
and installs its debs from a tag. Until it exists, Lir's `deb` step does
that itself.

## 2026-11-20: use after move, checked

Lugh found an argument moved from inside the same call that read it. C++
leaves the order of evaluation open, and GCC on x86-64 read the argument
after the move. At the coordinator's request, clang-tidy's
`bugprone-use-after-move` ran over all 14 of Lir's sources on
node-a and found nothing. The check was first shown to catch
Lugh's shape, so the zero is real.

`tools/ci.sh tidy` configures with clang, builds nothing, and runs the
check with warnings as errors. CI runs it on every push.

All 15 CI jobs are green at `879feef` (run 44692880068), among them
`tidy`, `fuzz`, `package`, and `deb` on both architectures.

## 2026-11-20 to 22: release 0.1.0, the history scrubbed, Dannan 0.10.1, step 2 begun

- **The history scrubbed** (the maintainer, 2026-11-20). Every tracked file
  and commit message was rewritten with git filter-repo so that none names
  the development setup: no host names (node-a to node-d), no real
  addresses (RFC 5737 192.0.2.x), no user paths, "the maintainer" for his
  name outside copyright, no session or hardware names.
  The deploy folder became `deploy/test-cluster/`, with
  `LIR_DEPLOY_DIR` and `LIR_DEPLOY_USER`. develop and
  feature/dannan-0.5 were force-pushed; the two Dependabot branches were
  deleted. The pre-scrub bundle, the commit map and the rules are in the
  maintainer's backup archive outside the repository. Commit hashes cited
  in these docs were remapped (`e558b97`). A later check for a scrubbed
  literal split across a line break found none.
- **Release 0.1.0** (`9074dcb`, annotated tag object `d21297b`, on main),
  the codec alone; the README says the broker is not yet functional.
  Gate on the tag: check, release, clang, ASan and UBSan, TSan, coverage,
  fuzz, tidy, package, deb (lintian clean); the sanitizer builds shown by
  nm to instrument Dannan. CODE_OF_CONDUCT.md (Contributor Covenant 2.1)
  added and linked. GitHub description and topics set. The packages,
  built by hosted CI for amd64 and arm64 from the tag (run 44770925157,
  which `workflow_dispatch` with a tag input now allows), are staged in
  `../tomcully-apt/incoming/lir/0.1.0/` for the maintainer to publish.
  The README's install section now points at the apt repository
  (develop; main keeps the release's text until the next merge).
- **Dannan 0.10.0, then 0.10.1** (`885a266`, `4e3e270`), each read against
  its changelog first. Lir's own UTF-8 decoder became
  `dannan::encoding::valid_utf8`; the asan and tsan steps build Dannan
  through `DANNAN_SANITIZE` and check libdannan's runtime symbols (35
  `__asan_`, 36 `__tsan_`); the deb step uses Dannan's `install-debs`,
  passing its job count; debian/control bounds libdannan-dev to
  `>= 0.10.1, << 0.11~`. Gate on node-b each time: check, release 113 of
  113, ASan, TSan, deb lintian clean.
- **CI quieter** (`bf75a3a`): push on develop and main and pull requests
  only, no markdown-only runs, superseded runs cancelled, CodeQL on main
  and weekly.
- **Step 2, Delivery** (feature/step2, local, `63adf83` rebased on
  develop): `lir::broker::Delivery` on Dannan's notify channel, written
  test first. Gate on node-b on Dannan 0.9.2: release 121 of 121, the 7
  Delivery tests among them. Not yet rerun on 0.10.1. Then `93b9a9a`, the
  connection core's start (unbuilt): the contract's `Connection` and
  `Authenticator` restored under `lir/contract/`, the cluster fixture
  shared.
- **Owed:** Louhi's requirements for the new `lir::client` recorded
  (`eba9b3e`). Python audited for the coordinating session (three
  dev-only scripts, no build or runtime use; none rewritten).
- **Config naming** (the maintainer, 2026-11-20): the node follows
  Dannan's `docs/config.md`.

## 2026-11-22: Link, Dannan 0.10.2, the fuzz smoke

- **Branches:** every branch merged into develop deleted, local and
  remote (44 local, `origin/feature/dannan-0.5`); `feature/rewrite` and
  `feature/packaging`, squash-landed as `d36356d` and `f560b35`, deleted
  on the maintainer's word. Left: `main`, `develop`, `feature/step2`.
- **Step 2 on Dannan 0.10.1** (feature/step2, rebased on develop): the
  Delivery and contract commits built for the first time on 0.10.1:
  release 121 of 121 on node-d.
- **`lir::broker::Link`** (feature/step2): one client's protocol on
  Delivery, the authenticator and the node's time: CONNECT with enhanced
  authentication and re-authentication, the CONNACK limits, SUBSCRIBE
  answered once the cluster holds each filter, UNSUBSCRIBE, PUBLISH at
  QoS 0, PINGREQ, keep-alive, grant expiry, DISCONNECT. Its tests were
  written with the code, not seen failing first. First gate 173 of 173.
- **The maintainer's rulings** (ACTIVE.md, Decisions): every will refused
  until Dagda's leases; a 3.x retained PUBLISH closes; No Local honoured
  by carrying the publisher's client id ahead of the PUBLISH on the
  channel. Five tests of a published will went with the first ruling and
  two were added: release 170 of 170 on node-d, 50 of them `Link`.
- **Dannan 0.10.2** (`92ff63a`, develop): read against its changelog;
  nothing of Lir's affected. Release 113 of 113.
- **The fuzz smoke** (`0de12b3`, develop): the three targets register with
  `dannan::testing` and `lir_tests` smokes them on every gate. Release 115
  of 115; the clang libFuzzer build clean; each target 30 s on node-d,
  about 1.2 million runs, no finding.
- **Owed:** `feature/step2` rebased onto `0de12b3` and not built since; its
  next gate covers it. Coverage, ASan, TSan and the fuzz run before step
  2's merge. The transport waits on Dannan 0.11.0 (0.10.2 is the latest
  tag).

## 2026-11-22: lir::client

- **`lir::client`** (feature/client, squashed onto develop): written new to
  `docs/contract-v1/lir/client/client.h`, kept byte for byte, with the
  contract's `endpoints.h` restored. Built on Dannan's `StreamConnector`,
  `ClientTrust` and `Certificates`, `RetryPolicy::unbounded` (jitter, half
  to all, on top), and the roster's `lir` and `lir.endpoints` adverts.
  Timers wait on the injected time source. It honours the CONNACK's
  Maximum QoS, Retain Available, Maximum Packet Size and Receive Maximum.
- **Tests:** 35, against a broker each test scripts on Dannan's listener on
  the loopback, TLS included (a certificate made by openssl). Release 150
  of 150; ASan and TSan 150 of 150 with Dannan instrumented; coverage
  99.5% of lines (client.cpp: a closing brace and the packet-id wrap left);
  the client-only build and the package consumer build clean; five debs,
  `liblir-client0.1` new, lintian clean (installed on node-d for it).
- **Louhi** (through the coordinating session): it keeps its pin until D5
  and D6, since its retained statuses and retained QoS 1 will need them.
  Owed to it: this commit, and word when retain and wills are accepted.

## Archived from ACTIVE.md, 2026-11-22

What `ACTIVE.md` carried before this date's rationalisation and no longer
needs:
- "Do this, in this order", steps 1 to 6 (2026-11-19 and 20), all done:
  the contracts read, the conformance gate written (5.0: 252 statements;
  3.1.1: 139), each cross-node need mapped to its noun, a second reader
  (`2026-11-20-second-reader.md`), the findings taken to the maintainer,
  who ruled the rewrite from scratch; then the rewrite on
  `feature/rewrite`, squashed to develop.
- The converged placement plan (2026-11-20), kept by the coordinating
  session: Dannan's next minor exports the simulation harness as
  `dannan::testing` and bounds the per-peer answer that settles the SUBACK
  hold (L2); Dagda's D6 first, then D5, with `HlcClock::admit` for the
  retained stamp; Lugh's scope parsing in `lugh_client`. The maintainer's
  answers: HTTP and JSON move into Dannan on Boost.JSON; the register map
  orders by (hlc stamp, node id); Dannan's DNS responder gives plain
  clients an address that survives a node; retirement stays an operator
  command. Dagda's D6 review: retained needs no index of Lir's; D6 opens
  capable("lir") once D1 exists; a QoS 1 or 2 retained PUBACK waits on
  D2's replicated commit.
- Dannan 0.9.3 (the clock ceiling) was overtaken by 0.10.0.
- Dagda's slices 1 to 4 and the step 5 design
  (`2026-11-13-step5-design.md`), built on the interim's shape, are
  superseded by the rewrite's design.
- The watch on two Dannan defects believed fixed in 0.9.x (the ledger's
  TSan report, the join gap in `SlowGossipClusterTest`): neither was seen
  again; the code that showed them is gone with the rewrite.
- The HLC question for retained ordering: answered (L1).
