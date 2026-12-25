//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// A stand-in of Lir's admin API, as the design has it: a fetch that answers from memory, with the
// scopes, versions, pages, orders and searches the real one has.

import type { LirNode, NotYetSafe, OneClient, Retained } from "../src/api.ts";

type Asked = { method: string; origin: string; path: string; authorization: string | null; ifMatch: string | null };
type Item = Record<string, unknown> & { id: string };

const PAGE = 2;

const answer = (status: number, body?: unknown, etag?: string, more: Record<string, string> = {}) =>
	new Response(body === undefined ? null : JSON.stringify(body), { status, headers: { "content-type": "application/json", ...(etag && { etag }), ...more } });
export const refuse = (status: number, code: string, message: string, more?: Record<string, string>) => answer(status, { error: { code, message } }, undefined, more);

export const base64 = (bytes: Uint8Array) => btoa(String.fromCharCode(...bytes));
export const idOf = (topic: string) => base64(new TextEncoder().encode(topic)).replaceAll("+", "-").replaceAll("/", "_").replaceAll("=", "");

export const client = (id: string, more: Partial<OneClient> = {}): OneClient => ({
	id,
	client_id: `sensor-${id}`,
	node: "node-1",
	address: "192.0.2.10:50000",
	transport: "tls",
	protocol: "5.0",
	connected_unix_ms: 1797148800000,
	subscriptions: 1,
	filters: [{ filter: "home/#", qos: 0 }],
	...more,
});

export const retained = (topic: string, more: Partial<Retained> = {}): Retained => ({
	id: idOf(topic),
	topic,
	size: 4,
	qos: 0,
	publisher: "sensor-1",
	written_unix_ms: 1797148800000,
	expires_unix_ms: null,
	...more,
});

export const node = (id: string, more: Partial<LirNode> = {}): LirNode => ({
	id,
	connections: 2,
	published_per_second: 1.5,
	retained_not_yet_safe: 0,
	client_ids_not_yet_safe: 0,
	limits: { maximum_qos: 0 },
	...more,
});

export class StandIn {
	token = "good";
	// The password of its one user, ada. Empty: it takes none, and its manifest names no sign-on.
	password = "";
	// What the next sign-on is answered with, whatever was typed.
	turnedAway: Response | undefined;
	// While set, every route behind the sign-on asks for this step-up (RFC 9470).
	stepUp = "";
	scopes = ["lir:read"];
	nodes: LirNode[] = [node("node-1")];
	// The node asked is cut off from the others, so what it clears is not yet safe.
	cutOff = false;
	clients: OneClient[] = [];
	unanswered: string[] = [];
	retained: Retained[] = [];
	payloads = new Map<string, Uint8Array>();
	// A thing's version; a test raises one to stand for a change made by another.
	versions = new Map<string, number>();
	readonly asked: Asked[] = [];

	readonly fetch: typeof fetch = async (input, init) => {
		const url = new URL(String(input), "http://lir.test");
		const headers = new Headers(init?.headers);
		const method = init?.method ?? "GET";
		const asked = { method, origin: url.origin, path: url.pathname + url.search, authorization: headers.get("authorization"), ifMatch: headers.get("if-match") };
		this.asked.push(asked);
		if (asked.path === "/.well-known/tir-admin.json") return answer(200, { contract: 1, version: "1.2.3", ...(this.password && { password: "/session" }) });
		if (asked.path === "/session" && this.password) return this._session(method, headers, String(init?.body ?? ""));
		if (asked.authorization !== `Bearer ${this.token}`) return refuse(401, "unauthorised", "This token is not known");
		if (this.stepUp)
			return refuse(401, "step_up_required", "Sign on again", { "www-authenticate": `Bearer error="insufficient_user_authentication", ${this.stepUp}` });
		return this._route(method, url, asked.ifMatch);
	};

	etag(id: string): string {
		return `"${this.versions.get(id) ?? 1}"`;
	}

	private _session(method: string, headers: Headers, body: string): Response {
		if (method === "DELETE") {
			if (headers.get("authorization") === `Bearer ${this.token}`) this.token = "";
			return new Response(null, { status: 204 });
		}
		const turnedAway = this.turnedAway;
		this.turnedAway = undefined;
		if (turnedAway) return turnedAway;
		if (headers.get("content-type") !== "application/json") return refuse(400, "invalid", "Not JSON");
		const typed = JSON.parse(body);
		if (typed.username !== "ada" || typed.password !== this.password) return refuse(401, "unauthorized", "The username or the password is wrong");
		this.token = "dss_1";
		return answer(200, { token: this.token, token_type: "Bearer", expires_unix_ms: 1797192000000, subject: "person-1", name: "Ada", scopes: this.scopes });
	}

	private _may(scope: string): boolean {
		return this.scopes.includes(scope) || this.scopes.includes("lir:admin");
	}

	private _route(method: string, url: URL, ifMatch: string | null): Response {
		const [, , , what = "", id, part] = url.pathname.split("/").map(decodeURIComponent);
		if (what === "whoami") return answer(200, { subject: "person-1", name: "Ada", scopes: this.scopes });
		const needed = method === "DELETE" ? `lir:${what}.write` : part === "payload" ? "lir:admin" : "lir:read";
		if (!this._may(needed)) return refuse(403, "forbidden", `Needs ${needed}`);
		if (id === undefined) {
			if (what === "nodes") return this._list(url, this.nodes, { limits_agree: new Set(this.nodes.map(node => JSON.stringify(node.limits))).size < 2 });
			if (what === "clients") return this._list(url, this.clients.map(({ filters: _, ...listed }) => listed), { unanswered: this.unanswered });
			if (what === "retained") return this._list(url, this.retained);
			return refuse(404, "not_found", "No such route");
		}
		const held: Item[] = what === "clients" ? this.clients : this.retained;
		const at = held.findIndex(item => item.id === id);
		const one = held[at];
		if (!one) return refuse(404, "not_found", "It is no longer there");
		if (part === "payload") return answer(200, { payload_base64: base64(this.payloads.get(id) ?? new Uint8Array()) }, this.etag(id));
		if (method === "GET") return answer(200, one, this.etag(id));
		if (ifMatch !== this.etag(id)) return refuse(412, "changed", "It has changed since it was read");
		held.splice(at, 1);
		if (this.cutOff && what === "retained") return answer(200, { not_yet_safe: true } satisfies NotYetSafe);
		return new Response(null, { status: 204 });
	}

	private _list(url: URL, all: Item[], more: object = {}): Response {
		const q = (url.searchParams.get("q") ?? "").toLowerCase();
		const sort = url.searchParams.get("sort") ?? "id";
		const field = sort.replace(/^-/, "");
		const down = sort.startsWith("-") ? -1 : 1;
		const found = all.filter(item => Object.values(item).some(value => typeof value === "string" && value.toLowerCase().includes(q)));
		found.sort((a, b) => down * String(a[field]).localeCompare(String(b[field]), "en", { numeric: true }) || a.id.localeCompare(b.id));
		const from = Number(url.searchParams.get("cursor") ?? 0);
		const next = from + PAGE < found.length ? String(from + PAGE) : null;
		return answer(200, { items: found.slice(from, from + PAGE), next, ...more });
	}
}
