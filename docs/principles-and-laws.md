# Lir principles and laws

These principles and laws govern every part of Lir: `lir-node`, the broker
and its listeners, the client library, the HTTP endpoints and the dashboard.
They define the conceptual boundary of the product and the priority contract
every component must preserve. They are constraints on design and
implementation, not performance aspirations.

The four scheduling laws and five self-healing disciplines keep the numbers
and order every project in the stack cites them by, so "law 2" or
"discipline 5" means the same thing in Lir as in Dannan or Dagda. Each
change that touches scheduling, admission, priority, retry or recovery says
which law it serves and which discipline it follows.

## The principle behind the laws

Lir is built for the people who use it and run it. A device publishing, an
application subscribing and an operator watching the cluster come before
Lir's own work, which is nonetheless never left undone, and one client is
never kept waiting on another.
Nothing a client is told is a guess: an acknowledgement is sent only once
the guarantee it names is true, and a capability is announced only when it is
kept.

It is built to an elite standard of engineering practice. It recovers by
itself from a node lost, a connection cut or a split healed, without an
operator's hand, and no change to it needs the cluster stopped. It proves
what it claims: support for MQTT is the specification's conformance
statements, each one a named test, run through real clients against a
simulated cluster. It is bounded in every resource and every wait: every
parser of what a client sends, every queue, buffer and table, and every
deadline.

The laws and disciplines below are how that principle is kept.

## Conceptual principles

### Lir is an MQTT event system

Lir is a clustered publish and subscribe bus that presents itself to clients
as one MQTT broker, 3.1, 3.1.1 and 5.0, with everything those versions
define: retained messages, wills, wildcards, shared subscriptions, sessions
that follow a client between nodes, and MQTT over TCP, TLS and WebSocket.
It is not a database, a stream log, a job queue or an integration platform.
A feature outside MQTT and the sections its design names (MQTT-SN, the rules
engine, opt-in history, HTTP publish) is added only by the owner's decision,
never because a neighbouring broker has it.

### Built on Dannan, persisted in Dagda

Lir is MQTT expressed in Dannan's nouns, and in Dagda's for what persists.
Dannan is the distributed system: membership, placement, transport,
channels, clocks and the roster are Dannan's. What Lir keeps beyond a
connection, retained messages, sessions, a client id's owner and a will's
lease, is Dagda's. Lir has no kind of node Dannan does not have, keeps no
node list, and replicates nothing itself. A piece that is Lir's own
distributed mechanism is wrong by construction; where Dannan or Dagda lacks
what MQTT needs, Lir waits for it and says so.

### Authority and presentation remain separate

The cluster owns the facts: what is retained under a topic, which session a
client id has, which connection owns a client id, and which guarantee each
acknowledged message carries. A client owns what it asks for: its
subscriptions, their options, its QoS, its keep-alive and its session's
lifetime. The dashboard owns presentation.

**The server serves facts; the client negotiates.** CONNACK states what this
cluster can do (Maximum QoS, Retain Available, the limits), and the client
works within it. Lir never announces a capability it cannot keep, and never
acknowledges a publish, a subscription or a session at a guarantee it does
not have. A system topic says which node rendered it, because it is that
node's view.

### Control, data and cache are distinct

Lir separates control (Dannan's membership, adverts and channels'
interest, health, readiness and configuration), message DATA (publishes in
flight, and the retained values and session state in Dagda's register map
and head spaces) and non-authoritative CACHE (a node's interest table, its
system-topic views, a connection's working copy of its session). Every
component preserves this distinction in its own behaviour:

- control and status remain responsive independently of message traffic;
- a retained message or a session is read from Dagda, never inferred from
  what a node happens to have forwarded;
- cached state is an optimisation, never proof of what is retained, of
  where a client is connected, or of what a client may do.

### A connection has one owner

A client id has one connection in the cluster, and that connection's node
owns it: its packet ids, its in-flight messages, its subscriptions' interest
and its will. Nothing else creates, replaces or abandons them. A second
CONNECT with the same client id, anywhere, supersedes the first, which ends
(MQTT-3.1.4-3). When a connection ends, everything it held is released or
handed on within a deadline: its interest withdrawn, its will released or
published, its session committed.

### Work is bounded and event-driven

Demand, resource availability, completion, queue transitions and pressure
thresholds wake work through events. Polling, artificial quiet periods and
unbounded hidden work are not substitutes for explicit ownership and bounded
state transitions.

Retries, buffering, recovery, queues and caches must be bounded. Failure and
degraded states must be visible and actionable rather than becoming
indefinite waiting.

### Compatibility is explicit

Support for MQTT is defined by named gates: the specification's conformance
statements, each a test named after it, listed in `docs/conformance.md`.
Every protocol version, property and transport Lir accepts is one it serves
completely. A difference between versions (3.x has no reason codes, so a
refusal there closes the connection) is deliberate and tested, and must not
silently weaken a guarantee, an access check or the priority contract.

## The classes of work

- **Control** is membership, health, readiness, configuration, the adverts
  and interest that let a node know where to send a message, keep-alive,
  cancellation and shutdown, and the bounded control work needed to admit a
  client's request. It must stay answerable whatever else is happening,
  because it is how the cluster, the load balancer and the operator find out
  anything at all.
- **A client** is a device or program connected right now, and an operator
  using the HTTP endpoints or the dashboard. Publishing and receiving are
  the point of the system and are equals: neither yields to the other. A
  client's work is its CONNECT and CONNACK, its SUBSCRIBE and SUBACK, a
  PUBLISH from it across the cluster to every subscriber's node, and each
  message on its way out to it. A message is client work for as long as it
  flows, so a subscriber whose messages are still draining is a client
  present.
- **A loader** is durable work that must finish but need not finish first:
  publishing a will after its delay, sending a new subscriber its retained
  messages, and, when they are built, the rules engine's actions and
  bridging to another broker.
- **Speculative** work, the background work of law 2, is everything nobody
  is waiting for. Nobody waits for it, but it must happen: none of it is
  switched off or starved because the node is busy (law 2). Lir's is putting
  a live connection's client id again when a removal made across a split took
  it, removing the claims of client ids that a stop left, reading every live
  client id again when a change notice could not be read, asking whether a large
  retained message's payload has its copies yet, rendering system-topic views
  as the roster changes, diagnostics, and, when sessions are built, expiring
  them. All of it is owed progress (law 4): a claim left behind
  is a register kept for no one. Expiring retained messages and
  dropping their tombstones is Dagda's background work, not Lir's.

Work has exactly one class, and every part of Lir that admits, paces,
schedules or measures work reads that one class from Dannan's work classes.
None keeps its own notion of which work is which.

A request's class is the class of answering it; the work it starts has its
own. A SUBSCRIBE is answered as client work, and the retained messages sent
after its SUBACK are loader work; a connection ended abnormally is control
work to notice and loader work to publish its will.

What work may wait on is said beside its class: by default control may wait
on its own state device and locks, never the DATA device or the network, and
every other class on anything; work may allow itself less, never more.

## Scheduling laws

1. **Thou Shalt Not Make Control Wait.** Membership, health, readiness,
   configuration, keep-alive, cancellation, shutdown and the bounded control
   work needed to admit a client's request must never queue behind or execute
   inline with message traffic. Control has independently reserved admission
   and execution capacity which lower classes never occupy. Shared physical
   capacity may be used work-conservingly only while an independent control
   submission credit and a bounded completion path remain available.
   Control's reservation is a floor, not a share of the clients': it is set
   aside first, and client priority operates within what remains. A node that
   forwards messages perfectly while missing its peers' heartbeats has broken
   this law, and its peers will take it for dead.
2. **Thou Shalt Not Make The Client Wait. And no client may be allowed to
   make another client wait.** Publishing and receiving, with the control
   work required to serve them, have equal priority with each other, and
   priority over everything but control, to a point. Background work must
   happen: a share of the node's CPU, bandwidth, memory and time is always
   reserved for it, an idle node gives it all of them, and its share rises as
   its backlog grows, up to a bound, whatever the clients are doing. The
   loader (wills, retained delivery, the rules engine) has a reserved share of
   its own. Within what is left the client comes first, and loader and
   background work may cost a client no more than their shares. The shares are
   options with documented defaults, not part of the law; none of them may be
   zero. The second clause is not a footnote: protecting clients as a class
   against loader and speculative work is only half of the law. One client
   must not be able to consume a shared resource to the point where another
   cannot connect, publish or receive. A slow subscriber fills its own bounded
   queue, never a shared one, and never holds back a publisher or another
   subscriber; every per-client resource needs a bound per identity, a bound
   per address for anonymous clients, and a node-wide one.
3. **Thou Shalt Not Make The Loader Wait, Unless It Would Make A Client
   Wait.** In the absence of client contention, wills, retained delivery and
   the rules engine must use the available network, CPU and storage capacity.
   They may be paced for hard capacity, durability, bounded memory, fairness
   or genuine downstream throughput limits, but not by an artificial quiet
   period or the mere existence of other loader work. Its second clause makes
   it subordinate to law 2: loader work yields to a client rather than
   negotiating with one, down to its reserved share and no further.
4. **Thou Shalt Not Shoot Thyself In The Foot.** No operation, code path or
   subsystem may leave a node or the cluster in a state it cannot recover
   from on its own. It is different in kind from the three above: laws 1-3
   decide who goes first, this one decides what may not be done **at any
   priority**. It is a veto over all three and where it conflicts it wins,
   because a node that has destroyed itself serves no client.

   "Non-recoverable" is deliberately broad, and means any of these:

   - it needs physical access to fix, which on a remote node means an outage
     lasting until somebody travels;
   - it needs manual state surgery, or an operator who knows an undocumented
     incantation;
   - it loses what was already acknowledged: a message PUBACKed at QoS 1 or
     2, a retained value, a session a CONNACK said was present;
   - it cannot be stopped or restarted cleanly, or needs the whole cluster
     stopped to change it, so the ordinary remedy is unavailable;
   - it degrades without bound and offers no path back - a loop that will not
     finish, a queue that will not drain, a budget that cannot admit one item.

   The last is the easiest to ship by accident and the hardest to see, because
   the component stays up and reports itself healthy the whole time.

   Its test: *if this goes wrong on the node furthest away, does it come back
   without me?* If the honest answer is no, it does not ship in that form.

These laws define priority, not polling. Client demand, resource
availability, durability completion, queue transitions and pressure
thresholds must wake or pace work through events.

They also define priority, not exclusion. The strict order is:

```text
control > client >> loader > speculative
```

Capacity is work-conserving where safe, but a lower class may have only a
bounded amount of non-pre-emptible work outstanding when a higher class
arrives. The loader's share and the background share must each prove
continued progress under sustained publishing, for every kind of work in the
class. A gate that waits for the node to be quiet breaks this.

## Self-healing disciplines

Law 4 comes with five disciplines governing how a component behaves when
something is wrong. They exist because a system whose failures do not fail
loudly produces outages that are only visible one at a time, each hiding the
next. They are cited by number like the laws.

1. **Re-derive, don't assert.** A check that fails against recorded evidence
   probes the ground truth and re-stamps the evidence. It never retries the
   stale assertion, and bookkeeping that could be cheaply re-derived is never
   trusted over the truth it records. (A node's interest table is re-derived
   from Dannan's channels, never repaired by hand.)
2. **One work-item policy.** Every retried unit of work has backoff, a failure
   budget, a parked state that is visible, and an operator action. No loop
   retries at a fixed interval, and no wait on another component lacks a
   deadline. "Not yet" must never silently become "forever".
3. **Recover by resolving.** Recovery paths do not throw on an inconsistency
   that has a deterministic resolution: they resolve it, log one line, record
   the outcome so the next start does not see it again, and count it. Only a
   genuinely fatal condition may refuse to start: for recovery, that is key
   mismatch or header corruption. A configuration the node cannot work with
   is a separate matter, refused at startup for the operator to correct. A
   component that stays up with a counter to read beats one that exits
   correctly. (Two retained values for one topic after a heal resolve by
   (stamp, node id); two owners of one client id resolve the same way, and the
   older connection ends.)
4. **Compact history out of the hot path.** The size of live state is a
   function of what is live, not of its history. Retirement history and
   resolved conflicts belong in separately compacted structures, so that
   read, merge, replay and transfer cost scales with the clients and topics
   live now rather than with their past. (Cleared retained topics, expired
   sessions and ended client ids leave the register map.)
5. **A bound smaller than one unit of its own work is not a bound.** A cache
   whose eviction policy can evict everything a running operation needs to
   make progress converts a linear operation into a quadratic one, silently.
   The same holds for any budget: if it cannot admit one item, it does not
   degrade gracefully, it fails superlinearly and without a log line. Prefer a
   bound derived from the observed unit size over a byte count chosen when the
   unit was smaller, make a budget that cannot admit one item a visible error
   at startup, and count pinned or exempt entries against the budget rather
   than reporting a capacity the caller cannot actually use. (A connection's
   buffers hold at least one packet of the Maximum Packet Size it announced.)

## Non-bypassable end-to-end invariant

Classification at the listener, HTTP or dashboard boundary is necessary but
insufficient. Priority must accompany a request through every resource it
can wait for or occupy:

```text
client intent -> transport (TCP, TLS, WebSocket, HTTP) -> admission
              -> executor -> lock -> buffer/byte credit -> CPU work
              -> Dannan channel -> peer node -> Dagda read or write
              -> subscriber's queue -> transport
```

No function called from bounded work may hide an unbounded subordinate
operation. A lower-priority operation may not hold a shared lock, executor
slot, buffer reservation, network allowance or lease while waiting for slow
work if doing so can block control or client progress.

Priority inversion is a correctness failure, not merely a poor benchmark.
Bookkeeping, wills, retained delivery, system-topic rendering, diagnostics
and expiry must not delay a CONNACK, a SUBACK, a publish on its way across
the cluster, or a message on its way out to a subscriber.

These are software scheduling invariants, not a promise that failed hardware
or an unavailable peer has zero latency. When a required resource is
unavailable, the higher class must complete from already-published state
where its contract permits or fail/degrade within an explicit boundary: a
reason code in 5.0, a closed connection in 3.x. It must never wait
indefinitely while lower-priority work continues against the same resource.

## Review gates

Any material change is reviewed against these questions, beside the gates in
`CONTRIBUTING.md`.

- Which Dannan or Dagda noun is this built on? Is any part Lir's own
  distributed mechanism?
- Can control, keep-alive, cancellation, shutdown or error recovery become
  queued behind message traffic, wills, retained delivery, diagnostics or
  speculative work? (Law 1.)
- Can a publish or a delivery wait for unrelated bookkeeping, a will,
  retained delivery or another client's work? Can a slow subscriber hold back
  anyone but itself? (Law 2.)
- Is a will, retained delivery or the rules engine held back by anything
  other than a client or a genuine hard limit? (Law 3.)
- Can any loader or background work be switched off, given a zero share or
  starved because the node is busy? Does an idle node give background work
  everything, and does its share rise with its backlog? (Laws 2 and 4.)
- If this goes wrong where nobody can reach it, does it come back on its own?
  Can an acknowledged message, retained value or session be lost? Does it
  need the cluster stopped? (Law 4.)
- Does any acknowledgement or CONNACK property claim a guarantee the cluster
  does not have?
- Is any retry, queue, buffer, cache, recovery loop or connection's state
  unbounded, or bounded below one unit of its own work? (Disciplines 2 and
  5.)
- Is polling being introduced where an event or owned state transition
  exists?
- Is cached or local state being mistaken for what is retained, where a
  client is connected, or permission?
- Does a version difference silently change a guarantee, an access check or
  the priority contract?

If any answer is uncertain, add characterization or regression coverage
before changing the mechanism.
