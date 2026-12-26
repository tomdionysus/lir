# Lir's admin API and Tir Admin plugin (2026-12-23)

A design, before any code. It replaces "The status and admin dashboard" in
`2026-11-20-rewrite-design.md` where the two differ. The contract is Tir
Admin's: `../../tir-admin/docs/admin-api.md` (normative) and `plugins.md`,
with the library `tir-admin-ui`. Read on 2026-12-23, as was Dannan's admin
kit, on its `develop`, untagged; both may still move before 0.16.0.

One set of screens has two entries, a standalone page and the plugin. It is
optional: a node with no admin listener configured serves none of it.

## Which noun each part is

| Part | Built on | Lir's own |
|---|---|---|
| Listener, routes, static files, SPA fallback, TLS | Dannan's `http::Server`, `http::Router`, `http::StaticSite` | The settings' values |
| Credentials, scopes, errors, CORS, deadlines, OpenAPI | Dannan's `admin::Api` | Lir's scope names |
| Paging, sorting, filtering, cursors | Dannan's `admin::ListSpec`, `ListSource`, `page` | The fields of each list |
| `whoami`, `cluster`, `node`, `/health`, `/ready`, and everything under `/api/v1/dannan/` | Dannan's kit | The checks `node` reports |
| Each node's figures and limits | The `lir.figures` advert, on Dannan's roster | Nothing new: it is advertised today |
| The clients connected now, and their subscriptions | Each node's own links, asked for by a Dannan call (`Routes::call`) | The message's body |
| Retained messages | Dagda's register space `lir/retained` | Decoding the value |
| Ending a client's connection | A Dannan call to the node that holds it | DISCONNECT 0x98 |
| Clearing a retained message | A Dagda commit with `RegisterExpect::at(version)` | Telling live subscribers |
| Who may sign on | A verifier behind the kit's port: Dannan's configured tokens, or Lugh's | Nothing |

## The clients, from any node

An administrator sees the whole cluster from whichever node answers.

- The client-id registers are not the list. A register outlives its connection,
  until its expiry (3 hours), because a disconnect writes nothing. It says who
  last claimed an id, never that anyone is connected.
- The node that answers asks every node in the roster, itself included, for one
  page in the order and filter asked for, merges the pages and cuts one. The
  cursor is the kit's: it resumes after a key, so it needs no state on any node.
- A node that does not answer within the call's deadline is named in
  `unanswered`, beside `items`. The list is then what the others hold, and the
  screen says so. It is never shown as the whole.
- A node that stops answering between two pages is named on each page it missed.
  The cursor still holds, being a key and not a place in any node's list: the
  others' clients are neither repeated nor missed. The clients of a node that
  answers again are listed from the cursor on, and those before it stay missing,
  as the earlier page said. So a list read to its end is whole only if no page
  named a node.
- A node of an earlier release has no handler for the call, and is named in
  `unanswered` the same way.

## Routes

All under `/api/v1/`, beside the kit's own.

| Route | Scope | Answer |
|---|---|---|
| `GET /nodes` | `lir:read` | Each Lir node's figures and limits, and whether the limits agree |
| `GET /clients` | `lir:read` | Clients connected now, as above |
| `GET /clients/{id}` | `lir:read` | One connection with its subscriptions; carries an ETag |
| `DELETE /clients/{id}` | `lir:clients.write` | Ends it: 5.0 with DISCONNECT 0x98 (Administrative action), 3.x by closing |
| `GET /retained` | `lir:read` | Topic, size, QoS, publisher, when written, when it expires; no payload |
| `GET /retained/{id}` | `lir:read` | One of them, no payload; carries an ETag, the register's version |
| `GET /retained/{id}/payload` | `lir:admin` | `{"payload_base64":"..."}`, with the same ETag |
| `DELETE /retained/{id}` | `lir:retained.write` | Removes it, with `If-Held` only the version named: 204, or 200 with `{"not_yet_safe":true}` |

- `lir:admin` includes the others.
- A node: `id`, `connections`, `published_per_second`,
  `retained_not_yet_safe`, `client_ids_not_yet_safe`, `limits` (an object, the
  advert's own names). The page also has `limits_agree`.
- The two `not_yet_safe` counts are the node's writes that no majority of the
  cluster is known to hold; `null` from a node too old to say, never 0.
- A message cleared on a node cut off from the others is cleared there, and is
  not yet safe: if that node goes for good before the others have it, the
  message is back. The answer says so with a body, and the screen must too. It
  is not an error: a retry would find nothing to clear.
- A client in the list: `id`, `client_id`, `node`, `address`,
  `transport`, `protocol` (3.1, 3.1.1 or 5.0), `connected_unix_ms`,
  `subscriptions` (a count). One client adds `filters`, each `filter` and `qos`.
- A retained message: `id`, `topic`, `size` (or `null`: see below), `qos`, `publisher`,
  `written_unix_ms`, `expires_unix_ms` (or `null`).
- A client's `{id}` names the node and the connection, not the client id. A client
  that reconnected is another connection, so an old page cannot end a new one.
  It is `<node>_<connection>`, with no dot: the page is served by a static site
  that takes a path with a dot for a file, so reloading that client's own screen
  would have been a 404.
- Ending a connection does not ban the client: it may connect again at once.
  The confirmation says so.
- A retained message's `{id}` is its topic in base64url, opaque to a client. A
  topic cannot be a path segment itself: `.` and `..` are topics, and a browser
  takes them out of a path even percent-encoded. The listener
  takes a request head of 768 KiB, so the longest topic can be opened and listed
  past: a cursor holds it escaped and its id too, 641 kB for one of control
  characters.
- The payload is a route of its own so that `lir:retained.write` alone can read
  the ETag it clears with; the payload still needs `lir:admin`.
- An error of Lir's own is `lir.<code>`: `lir.not_held` (412), the clear of a
  retained message whose `If-Held` names a version this node does not hold.

## Screens

1. Overview: the library's, with Dannan's partition and clock.
2. Nodes: Lir's nodes (connections, messages a second, limits, disagreement
   marked). Its own screen, as the library's Overview is whole and reads itself.
3. Clients: the list, then one client with its subscriptions and "Disconnect".
4. Retained: the list, found by topic, then one message and "Clear".
5. Dannan's four, from `dannanRoutes("lir")`.

Changed from the earlier design, with the reason:
- No conformance screen: the figures are a release gate's result, not something
  a running node can read.
- Shared groups join when shared subscriptions are built.
- `tir-admin-ui` replaces `@lugh/admin-ui`, which it took over.

## Code

- `lir::admin`: the routes, given `admin::Api&` and the ports it reads.
- The listener's settings are Lir's own reader's (`edge/settings.*`), by the
  kit's key names, the timing keys in milliseconds with the `_ms` suffix
  (Dannan, 2026-12-24). Settled here: the port is 9443; without a certificate
  only a loopback address is taken, because the credential is a bearer token;
  the TLS is the admin contract's, the Suite's key exchange alone with a
  classical certificate as a relaxation of its own (`admin.certificate`); a
  bad value or token stops the start even with no listener given; an origin a
  browser never sends (a trailing slash, `*`) is refused, being allowed in vain.
- Two ports in `lir::contract`: the node's connections (page, one, end), with
  the links behind it, and retained administration (page, one, remove at a
  version). Each has a fake for tests.
  Written: `contract/connected_clients.h`, `contract/retained_admin.h`, and
  the fakes in `test/fixtures/admin_ports.h`.
- A third port, `contract/node_clients.h`, asks a named node for its clients.
  Its adapter makes the Dannan calls. It carries the query string's pairs, and
  each node reads them itself; the node that asked merges the pages.
- Written: `admin/retained_routes.*`, `admin/client_routes.*`,
  `admin/node_routes.*` and their tests, which drive a server on the loopback.
- A connection's tag is its `{id}`. The id is never used for another
  connection, and a changed subscription is no reason to refuse to end it.
- The clients' port gives a node's clients whole, without their filters, and
  the kit's `VectorSource` sorts and cuts them. The retained port gives parts in
  topic order only: Dagda reads by key, so any other sort reads every part and
  keeps the best page of them, never the whole list.
- A retained message's version is opaque in the port. A removal checks it
  against the answering node's own view, as `RegisterExpect` does: it stops a
  stale page's removal and is not a lock across nodes.
- A payload too large for its register is an object, and Dagda gives no
  object's length without reading it. So Lir records the length in the
  register, where the payload would have been; every reader already replaces
  that with the object's bytes. A message written before this has no size on
  record: it says `null`, and nothing is read only to measure it.
- `broker/retained_admin.*` is the retained port's adapter.
  The reads and the removal are `RetainedSpace`'s; the adapter adds
  telling this cluster's subscribers through the node's `Delivery`. Two classes
  because the space is made before the server that owns the delivery.
- `broker/client_registry.*` is the connections' port:
  each link enters itself once its CONNECT is accepted and leaves as
  it closes, and `edge::Server::clients()` gives the node's. A connection's
  name is random, so a restarted node repeats none. Subscriptions counted and
  listed are those a SUBACK granted. An end runs on the link's own strand.
- `admin/node_client_calls.*` is the third port's adapter.
  The nodes listed are Dannan's agreed members: a retired node goes, a
  dead one stays named. One not heard from within the roster's own bound is
  named as unanswered without being asked, so it costs no deadline. A node
  answers for itself without a call.
- An end that got no answer is `unknown`, as it may have happened. It is
  `unreachable` only where it cannot have run: the node was not asked, the
  request was too large to send, or the node refused it unrun (501, 503).
- A message's layout never changes under its name. A changed one takes a new
  name, which an older node answers 501, and so is named in `unanswered`.
- A removal takes its turn among the node's writes to the topic. Subscribers
  are told only once it is committed, and not when a later write of the topic
  already waits on that node: its publish has reached them, and an empty
  message after it would say it was cleared.
- `admin/cluster_source.*` is `/api/v1/cluster`'s members.
  Their states are `DannanRoutes::members()`'s in the contract's
  words, so the two lists never disagree: `present` is `up`, `draining` is
  `leaving`, `silent` and `departed` are `down`. The address is the roster's;
  the version is `version` in each node's `lir.figures`, empty from a node too
  old to say it. The cluster's `id` is the service's name, `lir`, as in the
  contract's example.
- `edge/admin.*` is the listener with all of it. It
  is given the ports and creates none of them.
- The page is served under `/admin/`, where the module is. `/` redirects there,
  as a catch-all at `/` would take a missing `/api/` path from the kit's 404;
  so does `/admin`, the path the page's router gives its own root.
- A page whose manifest is missing or does not parse stops the start.
- A stop is done once no handler holds a request, as an answer still uses what
  is destroyed next. A client that has not taken its answer in 5 s is cut.
- `/ready` is ready while the node's health is `ready` or `degraded`. It says
  why not in a fixed sentence, as anyone may ask it; the checks' own reasons
  are in `/api/v1/node`.
- `tools/lir_node.cpp` wires it:
  - Lir's messages are registered in `spec.prepare`, on every node, and every
    node answers for its own clients whether or not it has the listener.
  - A call to another node takes 5 s, and never more than half of
    `admin.deadline_ms`, so a silent node is named before the answer is late.
  - SIGHUP (the unit's `ExecReload`) reads the configuration again for its
    tokens only. When that fails it is logged and the tokens in force stay.
  - `Admin` is made before the server starts, so a bad page stops the start,
    and started after it. It is not stopped in the drain, so `/ready` says the
    node is draining.
  - Stopped in order: `Admin`, the retained administration, the calls, the
    server, the client ids, the retained messages, the store. `Admin` and the
    server share one bound of 30 s.
  - A removal can outlive its request (a cut connection, a passed deadline), and
    the server goes before the store. `RetainedAdministration` therefore lets go
    of the delivery as it goes: such a removal is made, and tells nobody.
- `ui/`: the route table, `main.tsx` and `plugin.tsx`, built by Vite on a build
  node. The package installs the result; the directory served is a setting.

## Tests, from this design

- A client on each of three nodes is listed whole from any one of them, and
  paged and sorted across them with none repeated or missed.
- A node cut off is named in `unanswered`, and the rest are listed; cut off
  between two pages, the others' clients are still each listed once.
- A client on another node is ended with 0x98; a stale ETag ends nothing (412).
- A retained message rewritten since it was read is not cleared when `If-Held`
  names the version read (412); without `If-Held` it is.
- A clear reaches a live subscriber, and a new subscriber gets nothing.
- Every route refuses no credential (401) and a missing scope (403).
- The screens, in both entries, against a stand-in of the API.

## Settled (2026-12-23)

The maintainer:
1. The release: whichever is ready first. The plugin goes into 0.4.0 if it is
   ready when wills are; if sooner, releasing it ahead of them is asked then.
   No release is approved by this.
2. A retained message's payload is read with `lir:admin` only, as it may hold
   anything a client published. `lir:read` sees the rest.
3. Limits are shown, never changed. They are each node's configuration, and a
   change here would be lost, or disagree with the file, at the next restart.

Dannan (its `develop` at `eb23c577`):
- A hosted system registers a message by name before the node starts, and the
  name gives the number. A request and its reply are two names:
  `lir/clients` and `lir/clients-reply`, and the same for one connection and
  for ending one. Every node registers them with the same rules.
- The kit takes a bearer credential; 0.16.0 ships a verifier of configured
  tokens, and Lugh writes its own.
- The standalone page's password sign-on, which the maintainer asked for on
  2026-11-20 beside Lugh's, is built once for every service, in Dannan's kit,
  in 0.16.0 (the maintainer, 2026-12-23, relayed by the coordinator). Lir
  writes none; its page posts to the kit's route, in the kit since `c9ec9fd3`
  (2026-12-24).

## The password sign-on (2026-12-24)

Dannan's `docs/guide/admin.md`, "Signing on with a password", and
`admin/sign_on.h`; Tir Admin's `docs/admin-api.md`, the section of the same name.

Settings (`edge/settings.*`): `admin.users`, `Kind::node` beside
`admin.tokens`, so from the file and secrets.yaml only. `admin_users()` wraps
`users_from` in a ConfigError as `admin_tokens()` does, and `admin_settings()`
reads both whether or not the listener is given.

`Admin` (`edge/admin.*`): `AdminPorts` gains `PasswordSignOn* sign_on`, null
where none is offered. Given one, its `add_routes(_api)` comes before
`_api.install`, and the manifest gains `"password": "/session"`.

The root (`tools/lir_node.cpp`):
- One reader of the configuration serves two stores, tokens and users.
- Offered when at least one user is configured at the start. The manifest is
  fixed then, so the first user needs a restart; later changes, a reload.
- `Argon2id(suite.entropy)`; `SignOnOptions` at the kit's defaults.
  `refuse_plain` is not needed: Lir's plaintext listener is loopback only.
- `FirstOf({{sign_on, session_prefix}, {tokens, {}}})` is the Api's verifier.
- Hashing on a `boost::asio::thread_pool` of one thread, made by the root.
  A request can be answered at its deadline while its hash still runs, so the
  pool is joined after the admin listener has stopped. The sign-on is declared
  in `main` beside `tokens`: a finished hash posts its answer to the io
  context with the sign-on in it, and a reload may come late.
- On a reload the tokens and the users are read each on its own: one that
  cannot be read leaves the other's change in force. The warning that nobody
  can call the API is for neither tokens nor users.

The page (`ui/src/standalone.tsx`): it reads `/.well-known/tir-admin.json`.
With `password` there, a username and password form comes first, with "Use an
access token" beside it; without it, or if it cannot be read, the token form
alone. The session's token is held in memory only. "Sign out" sends
`DELETE /session` with it. A 401 at the form is the service's own sentence; 429
and 503 also give the `Retry-After` wait, which `ApiClient` does not expose, so
the page's fetch notes it on the way through. No route of Lir's asks for step-up;
if one is asked, the page follows the contract: the password again when
`acr_values` has `urn:dannan:acr:password` or there is only `max_age`,
otherwise that a stronger sign-on is needed.

Tests first, from the contract:
- `edge_settings_test`: users read from the file; one that cannot be used is
  refused, naming `admin.users`, with no listener given.
- `edge_admin_test`: a password gives a token that reads a route; `DELETE` ends
  it; a wrong password and an unknown user get one 401; the manifest has the
  field only when offered, and `POST /session` is 404 when not. Dannan's
  `test/fixtures/sign_on_fakes.h` has `HeldUsers`, `FormHash`, `form_cost` and
  `secret_of`; hashing goes to the test's io. `http_send` needs a body.
- `ui/test/entries.test.tsx`, with `standIn.ts` answering the manifest and
  `/session`: signs on, signs out, wrong password, 429's wait, no `password` in
  the manifest, an ended session.

Then the header comment in `settings.h`, `config/config.yaml` (the entry is a
secret: mode 0600, made by `dannan-admin user`), `lir_node.cpp`'s own comment,
the man page, `docs/packaging.md` and the CHANGELOG.

## Order

1. Done: the decisions above; the routes and scopes, checked by Tir Admin
   (2026-12-23) before a retained message was given an `{id}`.
2. The API, on a feature branch, against a private prefix of Dannan's `develop`
   and Dagda's `feature/dannan-0160`. It is cut from the 0.15.0 adoption, so
   that has to compile first.
3. Done, 2026-12-23: the screens, tested against the stand-in only.
4. Merged once Dannan 0.16.0 and Dagda's release on it are tagged.
