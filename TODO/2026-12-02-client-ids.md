# One connection per client id on Dagda's register map (2026-12-02)

## Changed 2026-12-26: no expiry and no refresh

This section wins over the rest of the file, which is brought into line with
the code. Being built on `feature/cluster-model`; nothing of it is compiled.

The fault: the refresh puts a live claim again with a new stamp, on the
condition that this node's own view still holds the old one. Cut off for longer
than the refresh period, a node so out-stamps a newer claim made on the other
side, and the heal ends the rightful connection.

- A claim is put once, with no expiry, and keeps the stamp it was made with.
  `client_ids.refresh` and `client_ids.expiry` go, and `refreshed()` with them.
- A connection that ends has its claim removed: `remove` with
  `RegisterExpect::at(version)`. Removals, and claims put again because they
  read absent (`put` with `RegisterExpect::absent()`), are owed by client id in
  one map (`owed`) that takes the place the refresh had: joined into commits
  within the same bounds, in turn with claims. A conflict settles its key (a
  removal is dropped, a claim is judged by what was found) and the rest are
  committed again. A commit that does not stand is tried again after `retry`:
  the refresh used to repair a claim that failed to be put again, so nothing
  else would now. Both are joined because a split commonly moves many clients
  to the other side, and the side they left then removes their claims later
  than the new ones were made: every one is put again at the heal.
  - One ended by a later claim removes nothing.
  - One that ends while its claim is in a commit has it removed once that
    commit answers with a version.
  - A new claim of the id that stands drops an older removal owed, or a
    thousand clients reconnecting at once would conflict one by one. So does a
    later register seen in a notice.
- A claim of this node's own that no connection here holds, seen in a notice of
  the space's changes, is removed: this is how a claim Dagda made after its
  CONNECT was refused goes. "Not held": no live connection of that client id
  has that owner token or a later version.
- What a stop left: on opening the space, and when a notice's changes could not
  be read, the node lists the space a page at a time and removes its own claims
  not held, by the same rule. `ClientIdSpace` is given its node's id for this.
- The claims of a node gone for good are removed the same way, by a call that
  takes the node, made when Dannan's member events say so (`member_retired`,
  `member_gone`, a former member missing after `founded_over`). Until those
  events exist only tests make it.
- A removal can beat a later claim its node had not seen, across a split or
  within a pass. The live connection then reads its claim absent and puts it
  again if still absent, as before.
- Claims an older build wrote keep their expiry and lapse by it.

Tests, each seen red first:
- a claim made after the split stands at the heal, though the other side's node
  has served for longer than a refresh period since. Red on the old code only
  if node 1's refresh is held back by the test (two nodes' refreshes otherwise
  run in one phase, and the last one wins);
- a disconnect removes the claim (replaces
  `ADisconnectWritesNothingAndTheKeyExpires`);
- a thousand leaving at once are removed in few commits (changes the end of
  `AThousandConnectsAtOnceAreAccepted`, which asserted no commit);
- a restarted node removes its leftovers, and no other node's;
- a gone node's claims are removed, and a live one's kept;
- a removal that beat a live claim across a split: the claim is made again;
- a client gone while its claim was in a commit leaves nothing.
The refresh's own tests (`ALiveConnectionIsRefreshed`,
`ARefreshShortOfAMajorityKeepsTheClientId`,
`ARefreshLargerThanACommitRefreshesEveryClientId`,
`AConnectDuringARefreshIsInTheNextCommit`) leave with the code they test; the
last two are kept for removals under names that say so.

A design for the "Client id" row of the rewrite's design, before any code.
The maintainer settled the noun on 2026-12-01 (a D6 register per client id,
written on both sides of a split and merged at the heal; leases only where
one writer cluster-wide is needed) and the figures on 2026-12-02 (an expiry
of 3 hours, refreshed hourly in one commit per node, both configurable; a
register that cannot be written refuses the CONNECT as Server unavailable).
Dagda answered the two questions it rests on on 2026-12-02 (`COMPLETED.md`).

## Which noun each part is

| Part | Built on | Lir's own |
|---|---|---|
| Who holds a client id | One Dagda register space, `lir/clients`, opened by every Lir node (`Context::registers().open`, HLC stamps, the default); key the client id, value the owner | The owner: a random token made for the connection; the register's version already names the node that wrote it |
| The order of two CONNECTs with one client id, on any nodes, across a split | D6's (hlc stamp, node id), the greater winning per key | Nothing |
| A node learning that another took a client id | `heads().watch()` on the space, fired by this node's commits and by its maintenance passes for peers' commits and after a heal (Dagda, 2026-12-02), and `registers().changed(before, after)` for the keys that moved | Ending its own connection whose key now names another owner |
| A stale owner after a node or connection is gone | The register's expiry (`expires_ns`) | The hourly refresh of live connections, one commit per node |
| A refresh or re-claim that must not take a key back from a newer owner | `RegisterExpect::at(version)` and `RegisterExpect::absent()`, checked on this node's view | Dropping a key whose condition failed |
| Each Lir node running Dagda | `dagda::Node` in lir-node, as for retained messages | Nothing more |

## What changes in MQTT's terms

- CONNECT, once the authenticator accepts: the node commits
  `put(client id, owner, expires = now + expiry)` before the CONNACK. A
  commit that fails, or a space not open on this node, refuses the CONNECT
  as Server unavailable (5.0 0x88, 3.1.1 and 3.1 return code 3): nothing
  acknowledges a guarantee Lir does not have. An assigned client id
  (5.0 [MQTT-3.2.2-16], 3.1.1 with a clean session) is claimed the same
  way.
- A second CONNECT with the same client id, on this node or any other,
  ends the first [MQTT-3.1.4-3]: the node holding the first sees the key
  move to another owner and ends that connection, 5.0 with DISCONNECT 0x8E
  (Session taken over), 3.x by closing it. The new connection is served
  from its CONNACK on; there is no window in which Lir waits for the old
  one to end, as there is nothing in a session yet to hand over.
- Across a split each side serves its own CONNECT. At the heal the merge
  keeps the greater (stamp, node id), and the other side's connection
  ends: the older connection, by its stamp.
- DISCONNECT and a dropped connection commit nothing: the key expires.
  A later CONNECT overwrites it anyway.

## How a node follows the space

- Each node keeps its live connections by client id: the connection's
  token, the version its put answered, and how to end it.
- On each `HeadMoved` it reads `changed(before, after)`, a page at a time,
  for every key. For a key with a live connection here:
  - another owner: that connection ends, as above;
  - absent (a tombstone won, or it expired): it is put again with
    `RegisterExpect::absent()`; a conflict means another owner got there,
    and the next notice ends this one;
  - this connection: its version is kept.
- It never judges a takeover by the node's current view just after a notice
  (2026-12-11): that view may not have reached the head the notice names, and
  a takeover missed there is in no later change, as both of its heads hold it.
  - When the changes cannot be read, since a head is no longer held, every
    live connection's client id is read at the newest head told of
    (`get_register_at` at its `after`). If one is not read, all are read
    again after the retry delay, at the newest head by then. A notice that
    comes meanwhile waits, and its changes are read from the head just done.
  - A change that shows a key whose claim is still being answered is kept,
    and judged by its version once the claim is. Nothing is read for it.
- Hourly (the refresh period), one commit puts every live connection's
  owner again with a new expiry, each with `RegisterExpect::at(version)`.
  A commit is all or nothing: a conflict names its key, which is dropped
  (the watch ends that connection), and the rest are committed again.
- A connection that ends is dropped from the node's map; nothing is
  written.

## What it acknowledges, and what it does not

- The first connection ends when its node's view holds the newer owner:
  at once on the same node; within about one maintenance pass of the
  advert on another node (1 s, Dagda's figure; a failed pass retried
  within 10 s; Dagda documents the bound with 0.6.0); after a heal, the
  same from the roster event. Until then both connections are served:
  stated, not hidden.
- Wills (sent when the ended connection had one) are built on Dagda 0.6.0's
  leases, not here; every will is still refused.

## Tests, from this design

On `test::StoreCluster` (Dagda's SimStore with maintenance on), the
refresh and expiry made seconds through `Limits` so a test can watch them:

- `ClientIds.MQTT_3_1_4_3`: a second CONNECT on the same node ends the
  first with 0x8E; the second goes on publishing and receiving.
- `ClientIds.ASecondConnectOnAnotherNodeEndsTheFirst`, and its
  3.1.1 twin, `ClientIds.MQTT311_3_1_4_2`, which is closed.
- `ClientIds.AfterAHealTheOlderConnectionEnds`: one client id connected
  on each side of a split, both served; after the heal, the earlier one
  ends and the later one is served.
- `ClientIds.OtherClientIdsAreUntouched`.
- `ClientIds.ADisconnectWritesNothingAndTheKeyExpires`.
- `ClientIds.ALiveConnectionIsRefreshed`: past several refresh periods its
  key is still its own, and a second CONNECT still ends it.
- `ClientIds.AKeyReadAbsentIsClaimedAgain`: a key removed under a live
  connection names it again.
- `ClientIds.ARegisterNotWrittenRefusesTheConnect`, 5.0 0x88 and 3.1.1
  return code 3.
- `ClientIds.AnAssignedClientIdIsClaimed`.
- `ClientIds.ATakeoverTheViewHasNotReachedEndsTheFirst`,
  `ClientIds.ATakeoverToldOfDuringAClaimEndsTheFirst` and
  `ClientIds.ATakeoverToldOfDuringAPassEndsTheFirst` (2026-12-11).
- `ClientIds.APacketSentBeforeTheConnackWaitsForTheClaim` [MQTT-3.1.4-6].
