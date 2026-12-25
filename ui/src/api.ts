//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// What the screens ask of Lir's admin API (TODO/2026-12-23-admin-plugin.md, "Routes").

import { ApiClient, listParams, type ListQuery, type Page, type Versioned } from "tir-admin-ui";

export type Limit = string | number | boolean | null;
// The `_not_yet_safe` counts: the node's writes that no majority of the cluster is known to hold;
// null from a node too old to say.
export type LirNode = {
	id: string;
	connections: number;
	published_per_second: number;
	retained_not_yet_safe: number | null;
	client_ids_not_yet_safe: number | null;
	limits: Record<string, Limit>;
};
export type NodesPage = Page<LirNode> & { limits_agree: boolean };

export type Client = {
	id: string;
	client_id: string;
	node: string;
	address: string;
	transport: string;
	protocol: string;
	connected_unix_ms: number;
	subscriptions: number;
};
export type OneClient = Client & { filters: { filter: string; qos: number }[] };
// `unanswered`: the nodes that did not answer in time, whose clients are not in the list.
export type ClientsPage = Page<Client> & { unanswered: string[] };

// `size` is null for a large message written before sizes were recorded.
export type Retained = { id: string; topic: string; size: number | null; qos: number; publisher: string; written_unix_ms: number; expires_unix_ms: number | null };

// What a clear is answered with when only the node asked is known to have made it.
export type NotYetSafe = { not_yet_safe: true };

export type Whoami = { subject: string; name?: string | null; scopes: string[] };

// What a right password is answered with (Tir Admin's docs/admin-api.md, "Signing on with a password").
export type Session = { token: string; expires_unix_ms: number; subject: string; name: string | null; scopes: string[] };

// A cursor belongs to the order and filter it was given for, so both go with it.
function listed(path: string, cursor: string | undefined, query: ListQuery): string {
	const params = new URLSearchParams(listParams(query));
	if (cursor !== undefined) params.set("cursor", cursor);
	const text = params.toString();
	return text ? `${path}?${text}` : path;
}

const client = (id: string) => `/api/v1/clients/${encodeURIComponent(id)}`;
const message = (id: string) => `/api/v1/retained/${encodeURIComponent(id)}`;

export class LirApi extends ApiClient {
	whoami = () => this.read<Whoami>("/api/v1/whoami");

	manifest = () => this.read<{ password?: string }>("/.well-known/tir-admin.json");
	signOn = (path: string, username: string, password: string) => this.change<Session>("POST", path, { username, password });
	signOff = (path: string) => this.change("DELETE", path);

	nodes = (cursor: string | undefined, query: ListQuery, signal?: AbortSignal) => this.read<NodesPage>(listed("/api/v1/nodes", cursor, query), signal);

	clients = (cursor: string | undefined, query: ListQuery, signal?: AbortSignal) => this.read<ClientsPage>(listed("/api/v1/clients", cursor, query), signal);
	client = (id: string, signal?: AbortSignal): Promise<Versioned<OneClient>> => this.send("GET", client(id), undefined, undefined, signal);
	disconnect = (id: string, etag: string) => this.change("DELETE", client(id), undefined, etag);

	retained = (cursor: string | undefined, query: ListQuery, signal?: AbortSignal) => this.read<Page<Retained>>(listed("/api/v1/retained", cursor, query), signal);
	message = (id: string, signal?: AbortSignal): Promise<Versioned<Retained>> => this.send("GET", message(id), undefined, undefined, signal);
	payload = async (id: string, signal?: AbortSignal) => (await this.read<{ payload_base64: string }>(`${message(id)}/payload`, signal)).payload_base64;
	clear = (id: string, etag: string) => this.change<NotYetSafe | undefined>("DELETE", message(id), undefined, etag);
}
