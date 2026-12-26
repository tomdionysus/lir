# Administering Lir

Every node can serve the admin API, and the same screens as a page of its own
or inside the Tir Admin console. Any node answers for the whole cluster: none
is special, and the node asked reads the others.

The settings are in `lir-node(1)` under `admin.*`. The routes and their fields
are in the node's own OpenAPI document, `GET /api/v1/openapi.json`.

## Turning it on

In `/etc/lir/config.yaml`:

```yaml
admin:
  listen: {address: 127.0.0.1, port: 9443}
  ui: /usr/share/lir/ui
```

Without a certificate the listener is plain HTTP and is refused any address
but a loopback one, since its credential is a bearer token. To reach it from
elsewhere, give it a certificate:

```yaml
admin:
  listen: {address: 0.0.0.0, port: 9443}
  tls:
    certificate: /etc/lir/tls/admin.pem
    key: /etc/lir/tls/admin.key
    classical_certificate: /etc/lir/tls/admin-ecdsa.pem
    classical_key: /etc/lir/tls/admin-ecdsa.key
  ui: /usr/share/lir/ui
```

The first pair is post-quantum, for services and tools. Browsers do not take
one yet and are served the second, ECDSA. No RSA is served.

Restart the node. `GET /health` and `GET /ready` need no credential.

## Who may call it

Nobody, until a token or a user is configured. Both lists are read from
`config.yaml` and `secrets.yaml` only, and again on `systemctl reload lir`. A
list that cannot be read leaves the one before it in force. Each node reads its
own files, so give every node the same entries.

| Scope | Allows |
|---|---|
| `lir:read` | Nodes, clients and retained messages; never a payload |
| `lir:clients.write` | Ending a client's connection |
| `lir:retained.write` | Clearing a retained message |
| `lir:admin` | All of these, and reading a retained message's payload |

### Programs: a token

```sh
dannan-admin token monitoring --scope lir:read
```

prints the token, once, and the entry to add under `admin.tokens`, which holds
only its hash:

```yaml
admin:
  tokens:
    - {subject: monitoring, sha3_256: <64 hex digits>, scopes: [lir:read]}
```

The program sends it as `Authorization: Bearer <token>`.

### People: a password on the node's own page

```sh
dannan-admin user ada --scope lir:read --scope lir:clients.write
```

asks for the password twice and prints an entry for `admin.users`. That entry
is a secret, as whoever reads it can try passwords against it. Put it in
`/etc/lir/secrets.yaml`, readable by the service alone.

- The first user needs a restart; later changes need only a reload.
- A session lasts 12 hours, or 30 minutes unused. A reload ends the sessions of
  a user whose entry was changed or removed.
- A session is known only to the node that gave it. Open the page by one node's
  own name, not by a name that any node answers.

### People: Lugh

Not yet: the node does not accept Lugh's tokens in this version. When it does,
Lir is registered at Lugh once, as an application of kind `api` with
`scope_prefix` `lir`, which gives the scopes above their names. Lugh never lets
a prefix be changed, or used again once its application is deleted, so do not
delete that application to start afresh.

## In the Tir Admin console

The console loads Lir's screens from the node and signs people on with Lugh, so
it needs the step above that this version lacks. Until then, list Lir in the
console's registry by its own page, which the console links to:

```json
{ "id": "lir", "title": "Lir", "standalone": "https://lir.example.com:9443/" }
```

Once Lugh's tokens are accepted, the entry becomes an `origin` with `scopes`,
and the console's origin is allowed on every node:

```yaml
admin:
  cors: {origins: [https://console.example.com]}
```

No other origin may call the API; none is allowed by default.

## What the actions do

- **Ending a connection** does not ban the client. It may connect again at once.
- **Clearing a retained message** removes it for the whole cluster and tells
  subscribers. A retained message is a merged object, the later write wins, so
  a node cut off from the others clears it too. `DELETE` may carry the ETag it
  read as `If-Held`: 412 `lir.not_held` if the node asked holds another version,
  and nothing is cleared. It says only that this node held what you saw, not
  that no other node has a later write. Without `If-Held`, whatever that node
  holds is cleared.

## "Not yet safe"

A write is safe once a majority of the cluster's agreed members hold it. A node
cut off from the others still accepts writes, and cannot reach that majority,
so what it accepts is *not yet safe*: if that node is lost for good before the
others have those writes, they are lost with it. Members that are down count in
that majority until they are retired.

- `GET /nodes` and the Nodes screen count them for each node:
  `retained_not_yet_safe` for retained messages, `client_ids_not_yet_safe` for
  the claims of connected client ids. `null`, shown as "not given", is a node
  that did not say, and is not zero.
- Clearing a message answers 204 when the clear is safe, and 200 with
  `{"not_yet_safe": true}` when it is not. The message is cleared on that node
  either way, so do not clear it again. If the node is lost before it rejoins,
  the message is back.

A count above zero means that node has not yet seen those writes reach a
majority. Restore its connection to the others, and do not wipe or retire it
while its count is above zero.

- The count returns to zero with the node's next write of that kind that a
  majority holds, not at the moment it rejoins. On a quiet node it can stay up
  for a while after the others already have everything.
- The count is since the node started. A restart sets it to zero without making
  those writes any safer, so do not take zero after a restart as proof.
- In a cluster of two, the majority is both: either one away leaves the other's
  writes not yet safe. A cluster of one is its own majority, and counts none.
