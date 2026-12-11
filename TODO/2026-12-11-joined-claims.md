# Client ids claimed together

Status: approved by the coordinator (2026-12-11), 0x89 included, with the six
points under "The review", and its bounds. Built and tested on
`feature/client-ids` (`586f57e`; `COMPLETED.md`, 2026-12-11).
For 0.3.0. Changes `lir/broker/client_ids.*` on `feature/client-ids`.

## The fault

Each CONNECT is one Dagda commit of one register. A space makes its commits
one at a time, each on disk before it answers: about 40 a second on a build
node. A claim waits for the whole queue against a 10 s deadline, so of 1000
clients at once 71% to 85% are refused (`COMPLETED.md`, 2026-12-11).

## What is Dagda's, and what is Lir's

One commit takes a list of registers and is paid for once, plus the tree
nodes it touches. Dagda's session (2026-12-11, read from its code): the list
is the intended use, as Lir's hourly refresh already is; nothing bounds the
number of operations; Dagda does not join commits and does not plan to. So
Lir hands Dagda a list. It adds no store, log or replication of its own.

## The design

1. **One commit of claims under way at a time, on each node.** A claim that
   finds none under way is committed at once, alone. One that finds a commit
   under way waits, and when that commit ends, those waiting go together in
   the next. There is no timer, so a client alone waits for nothing extra.
2. **No claim can fail another by a conflict.** A claim is an unconditional
   put, after a restart too, when the register already exists: the later
   claim wins [MQTT-3.1.4-3]. So a commit of claims has no condition to fail
   and nothing is retried. The conditional writes stay out of it: a reclaim
   (only if absent) and the refresh (only at this version) are commits of
   their own, as now.
3. **Nor by a bad operation.** An operation past Dagda's bounds throws when it
   is made. A client id longer than a register key (8192 bytes) is refused
   by the link with 0x85, Client Identifier not valid, before it is a claim.
   See "Found on the way".
4. **One operation for a client id in a commit.** Of two operations on one key
   Dagda keeps the later and says nothing, so the second CONNECT waits for
   the next commit. The first is committed, gets its CONNACK, and is ended
   with Session taken over when the second's commit lands, as now. Claims of
   one client id are committed in the order they came.
5. **No CONNACK before the commit that holds the claim has finished.** A commit
   that did not finish refuses every claim in it with 0x88, as one does now.
   It may still land; then a register names a connection that was refused,
   until the client's next CONNECT or the 3 h expiry, also as now. Dagda's
   answer does not yet tell a commit that never ran from one still running,
   and the refusal is right for both.
6. **Time.** A claim is answered within 10 s of being made, as now: a commit
   is given 5 s, and a claim that is not in a commit within 5 s is refused.
7. **Bounds** (the coordinator, 2026-12-11, from the table below), all four
   settable:

   | Bound | Default |
   |---|---|
   | `claims_per_commit` | 1000 |
   | `bytes_per_commit` | 1 MiB |
   | `claims_waiting` | 3000 |
   | `bytes_waiting` | 2 MiB |

   Bytes count a claim's key and value: the client id and the owner's token.
   The first two bound one commit, the last two the claims waiting for one;
   the commit under way is not counted among them. Past either queue bound a
   CONNECT is refused at once, with 0x89, Server busy, "try again later"
   (3.1.1: return code 3), and those already waiting are still accepted.
   0x88 says the server is not available and 0x97 that a set quota was
   passed; neither is what happened.
   The queue bounds admit only what can be served in the 5 s of point 6. The
   last of 3000 short ids waits for the commit under way and two full ones:
   2.7 s at the median, 3.9 s at the worst measured. The last of 2 MiB of long
   ids waits for two: about 2.8 s, and about 6 s at the worst, where the
   clock still refuses.
   The node refuses to start when a queue bound is below its commit bound, or
   when `bytes_per_commit` cannot hold one claim of the longest client id.
8. **The refresh goes one commit at a time.** It is now one commit of every
   live client id, in front of every new claim. It is cut to the bounds of one
   commit and shares the one commit under way of point 1: the claims waiting
   go between two of its commits, and it goes between two commits of claims,
   so neither holds the other up for more than one commit.

## The review (the coordinator, 2026-12-11)

To be settled here before the code; none changes the shape.

1. **A commit past its 5 s may still land.** If it landed after a newer
   commit, a refused connection's claim would stand over a newer client's and
   end that client. On one node it cannot, by reading Dagda (`Spaces::submit`
   and `worker`, `dagda/heads/spaces.cpp:82`): every commit goes through one
   first-in, first-out queue and one thread, so a commit under way ends before
   the next starts, and one whose deadline passed in the queue never runs.
   That is what the code does, not yet a guarantee Dagda has stated.
   Between two nodes a small window is left, by reading. The later stamp
   wins, and Dagda stamps each attempt of a commit as it makes it
   (`RegisterMutation::stamp`, `dagda/heads/register_map.cpp:594`), retries
   included. So a commit that started inside its deadline and is stamped after
   it can beat a claim the same client has since made on another node. That
   client is then told its session was taken over, and has to connect again.
   The window is what is left of one commit. NEED, Dagda's: no attempt is
   stamped once the commit's deadline has passed. Lir works round nothing.
   Test: a
   commit ends late, its client id connects again meanwhile, the newer
   connection stays.
2. **Disconnects write nothing.** `release()` forgets the connection on its
   node; the register stays until its 3 h expiry or the next claim. So
   clients leaving do not fill the queue, and there is no removal to join.
   Test: 1000 clients leave and the space's head has not moved.
3. **A client gone while its claim waits** is taken out of the queue and not
   committed. Test.
4. **Stopping the node** answers every waiting claim and waits for the commit
   under way, within a bound. Test. Today, by reading: the server's stop
   closes every link, which withdraws its claim, and waits 30 s for them
   (`stop_bound`, `tools/lir_node.cpp`); the space is then destroyed without
   waiting; then Dagda's stop (`Spaces::stop`) finishes the commit under way,
   refuses those queued behind it, and joins its thread with no bound of its
   own. So the joined queue adds nothing to wait for: it is empty once the
   links are gone, and at most one commit is under way.
5. **Who can fill the queue.** A claim is made only once the authenticator has
   accepted the client (`Link::accept`), on `feature/client-ids`; on
   `feature/client-bounds` it must have a seat as well, so there the limit on
   connections bounds it. That limit is the node's, and on present
   reading no limit is for one address (the Limits text of its
   `docs/contract.md` names none), so one address may fill the queue
   where the authenticator accepts everyone. The change to the link on that
   branch takes one seat a connection and looks at no address: there is no
   such limit. `claims_waiting` bounds the queue itself on both branches.
6. **The key is the client id alone**, with no prefix, so the longest is 8192
   bytes. The test for the long client id has both sides, 8192 and 8193.

The measurements go to the coordinator as a table before the defaults are
set. Three nodes on one machine will do for the first table, if it says so.

## Is a commit needed for a client with a clean start and no session expiry?

Yes. [MQTT-3.1.4-3] ends the earlier connection with a client id whatever
either one's session, and the register is how the node holding the earlier
one learns of the later. Every session Lir serves today ends with its
connection, so every client is of this kind. An identifier the server
assigned is the one case where no earlier connection can exist; it is claimed
as any other now, and this design leaves it so.

## The 25 ms

Measured on a cluster of one: 7.4 `syncfs` a commit, median 1 ms, 21% to 28%
of the time (5 to 7 ms). Where the rest goes is not known, and peers were not
in it. Dagda is looking at the 7.4.

Measured on three nodes (2026-12-11, Dagda 0.8.2): all three in one process,
on one machine and one disk, shared with another project's build, with two
cores. A commit of N new claims, the ids spread over the tree; 40 commits a
row, 10 at 1000 and 4 at 5000. "After" is the median time from the commit's
end until both peers had its generation. No commit was refused and the peers
took every one.

| Claims | 20-byte ids: median, worst | both peers hold it after | 8192-byte ids: median, worst | both peers hold it after |
|---|---|---|---|---|
| 1 | 13 ms, 29 ms | 22 ms | 17 ms, 51 ms | 30 ms |
| 10 | 90 ms, 180 ms | 138 ms | 97 ms, 140 ms | 143 ms |
| 100 | 0.43 s, 2.3 s | 0.54 s | 1.1 s, 2.4 s | 1.6 s |
| 1000 | 0.91 s, 1.3 s | 0.95 s | 6.8 s, 8.1 s | 5.4 s |
| 5000 | 2.9 s, 3.7 s | 2.4 s | 29.6 s, 33.2 s | 17.1 s |
| 1, with 34440 held | 21 ms, 29 ms | 32 ms | 54 ms, 194 ms | 83 ms |

- A claim joined with 999 others costs about 0.9 ms against 13 alone, so a
  burst of 1000 short ids fits in the deadline several times over.
- Size in bytes matters as much as count: 1000 long ids use most of the 10 s
  deadline, and 5000 pass it. The count alone is not a safe bound.
- The `syncfs` calls, over all three nodes, rise with the claims: 8 for one,
  281 for 100, 1307 for 1000, 3775 for 5000 (20-byte ids). Why is Dagda's.
- Not shown: three machines with a disk each, and a node serving clients
  meanwhile. The disk was shared, so these are more likely high than low.

Lir proposed 5000 claims and 4 MiB waiting; the coordinator lowered both
(2026-12-11), since the last of those would wait about 5 s or more and be
refused by the clock after waiting. The bounds are in point 7.

Before 0.3.0 is tagged, the rows of 1, 100 and 1000 are measured once more on
three build machines with a disk each, with clients connected and publishing
(the coordinator, 2026-12-11). Worst times above these reopen the defaults. It
does not hold up the code.

## Tests, written before the code

- 1000 CONNECTs at once, each commit taking 25 ms of stepped time: all
  accepted within the deadline.
- The same when every client id already has a register from before a restart.
- A CONNECT alone is in a commit at once, with no time stepped.
- Two CONNECTs with one client id while a commit is under way: both are
  accepted, in order, and the first is then taken over.
- No CONNACK while the commit that holds the claim has not finished.
- A commit that does not finish refuses the claims in it and no others.
- Past `claims_waiting`, 0x89 at once; those already waiting are accepted. The
  same past `bytes_waiting`.
- A refresh larger than one commit's bound refreshes every client id.
- A CONNECT during a refresh of several commits is in the next commit.
- Settings: each bound is read, and each refusal at start names its setting.
- A client id of 8193 bytes gets 0x85 and the node goes on serving.

The delay needs a seam: `ClientIdSpace` is handed the commit as a function by
the composition root, the store's own there, one that takes 25 ms in a test.

## The code

The shape it was written to (2026-12-11).

- `ClientIdSpace::Limits` gains the four bounds, `commit` (5 s, a commit's
  deadline, the refresh's too) and `wait` (5 s, the longest before one). The
  constructor takes the commit function after the store; `tools/lir_node.cpp`
  hands it the store's.
- The waiting claims are a map by token, so a released one is taken out at
  once and the order is that in which claims were made. One pass over it
  fills a commit: the first claim of each client id, stopping at the first
  that passes a bound.
- One function starts the next commit when none is under way: claims first,
  or the refresh's next piece if the last commit was of claims. Each
  piece's entries are looked at again when it is made; a conflict takes its
  key out and the rest wait their turn.
- One timer, for the oldest claim waiting, refuses those past `wait`.
- Destroying the space refuses the claims waiting.
- `contract::ClientIds::Claim` gains `busy`, which the link answers with 0x89.
- After a commit each claim's register is read again today, one read a claim on
  the thread that makes the commits. It is needed only when a change was
  seen for that client id, with another owner or absent, while the claim had
  no version: mark that, and read only those.
- The tests' store cluster takes a wrapper for the commit function: first in,
  first out, 25 ms of the world's time each, refusing what waited past its
  deadline, then the real commit; it keeps the keys of each commit. The space
  is tested through the cluster's own `ClientIdSpace`, since Dagda refuses a
  second open on one node.
- Settings `client_ids.claims_per_commit`, `.bytes_per_commit`,
  `.claims_waiting`, `.bytes_waiting`, checked in `lir_settings`.
- With it: `docs/contract.md` (the limits, 0x89), and the settings' own text.

## Found on the way

`ClientIdSpace::claim` makes its operation on the strand with nothing to catch
what it throws, and nothing above catches it: by reading, one CONNECT with a
client id over 8192 bytes ends the node. Retained messages catch the same
case. It is on `feature/client-ids` and the branches cut from it only, never on
`develop` or in a release. Proven by test and fixed first, on its own.

## Not solved here

A reclaim is still one commit for one client id. Many at once need a node
whose registers all expired while its clients stayed connected (3 h without a
refresh). They would hold the claims up; joining them is the same change with a
condition, and waits until this one is measured.

## Released versions

None has the fault. 0.1.0, 0.2.0 and 0.2.1 hold no broker (checked in each
tag's files), so nothing goes into their known limits.
