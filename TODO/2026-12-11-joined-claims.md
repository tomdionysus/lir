# Client ids claimed together

Status: approved by the coordinator (2026-12-11), 0x89 included, with the six
points under "The review". No code for it is written.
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
7. **Bounds.** `claims_per_commit` and `bytes_per_commit` bound one commit, and
   the refresh, now one commit of every live client id, is cut to the same
   size. `claims_waiting` bounds the queue: past it a CONNECT is refused at
   once, with 0x89, Server busy, "try again later" (3.1.1: return code 3).
   0x88 says the server is not available and 0x97 that a set quota was
   passed; neither is what happened. The three defaults are measured, not
   chosen here: below.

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

To be measured, on three nodes, before the defaults are set: a commit of 1,
10, 100, 1000 and 5000 claims, with client ids of 20 bytes and of 8192; the
time, the `syncfs` calls, and that the peers take it.

## Tests, written before the code

- 1000 CONNECTs at once, each commit taking 25 ms of stepped time: all
  accepted within the deadline.
- The same when every client id already has a register from before a restart.
- A CONNECT alone is in a commit at once, with no time stepped.
- Two CONNECTs with one client id while a commit is under way: both are
  accepted, in order, and the first is then taken over.
- No CONNACK while the commit that holds the claim has not finished.
- A commit that does not finish refuses the claims in it and no others.
- Past `claims_waiting`, 0x89 at once; those already waiting are accepted.
- A refresh larger than one commit's bound refreshes every client id.
- A client id of 8193 bytes gets 0x85 and the node goes on serving.

The delay needs a seam: `ClientIdSpace` is handed the commit as a function by
the composition root, the store's own there, one that takes 25 ms in a test.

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
