//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

import { fireEvent, render, screen, within } from "@testing-library/react";
import { createMemoryRouter, RouterProvider } from "react-router";
import { ApiContext, browserTimer } from "tir-admin-ui";
import { beforeEach, describe, expect, it } from "vitest";
import { LirApi } from "../src/api.ts";
import { screens } from "../src/screens.tsx";
import { client, idOf, retained, StandIn } from "./standIn.ts";

let lir: StandIn;
beforeEach(() => {
	lir = new StandIn();
});

function open(path: string) {
	const api = new LirApi(lir.fetch, browserTimer, "", async () => "good");
	const router = createMemoryRouter(screens({ embedded: false, copy: async () => {} }), { initialEntries: [path] });
	render(
		<ApiContext value={api}>
			<RouterProvider router={router} />
		</ApiContext>,
	);
}

const press = async (name: string) => fireEvent.click(await screen.findByRole("button", { name }));
const confirm = async (name: string) => fireEvent.click(within(await screen.findByRole("dialog")).getByRole("button", { name }));

describe("the sections", () => {
	it("are those the person's scopes reach", async () => {
		lir.scopes = [];
		open("/nowhere");
		await screen.findByText("Ada");
		expect(screen.queryByRole("link", { name: "Clients" })).toBeNull();
		expect(screen.getByRole("link", { name: "Overview" })).toBeTruthy();
	});

	it("are all shown to lir:admin", async () => {
		lir.scopes = ["lir:admin"];
		open("/nowhere");
		for (const name of ["Nodes", "Clients", "Retained"]) expect(await screen.findByRole("link", { name })).toBeTruthy();
	});
});

describe("nodes", () => {
	it("marks a limit the nodes do not share", async () => {
		lir.nodes = [
			{ id: "node-1", connections: 2, published_per_second: 1.5, limits: { maximum_qos: 0, retain_available: true } },
			{ id: "node-2", connections: 0, published_per_second: 0, limits: { maximum_qos: 1, retain_available: true } },
		];
		open("/nodes");
		expect((await screen.findByRole("alert")).textContent).toContain("do not all run with the same limits");
		expect(screen.getAllByText("differs")).toHaveLength(2);
	});

	it("says nothing when they agree", async () => {
		open("/nodes");
		await screen.findByText("node-1");
		expect(screen.queryByRole("alert")).toBeNull();
	});
});

describe("clients", () => {
	beforeEach(() => {
		lir.clients = [client("a"), client("b"), client("c")];
	});

	it("reads on with the cursor, and orders the whole list anew from its first page", async () => {
		open("/clients");
		await screen.findByText("sensor-a");
		expect(screen.queryByText("sensor-c")).toBeNull();
		await press("Next");
		await screen.findByText("sensor-c");
		await press("Client id");
		await screen.findByText("sensor-a");
		await press("Client id");
		await screen.findByText("sensor-c");
		expect(lir.asked.at(-1)?.path).toBe("/api/v1/clients?sort=-client_id");
	});

	it("names the nodes that did not answer", async () => {
		lir.unanswered = ["node-3"];
		open("/clients");
		const alert = await screen.findByRole("alert");
		expect(alert.textContent).toContain("not every client");
		expect(alert.textContent).toContain("node-3");
	});

	it("says why there is no list", async () => {
		lir.scopes = [];
		open("/clients");
		expect(await screen.findByText("Your scopes do not let you read the clients")).toBeTruthy();
		expect(screen.queryByText("No clients connected")).toBeNull();
	});

	it("shows one with its subscriptions, and no way to end it without the scope", async () => {
		open("/clients/a");
		expect(await screen.findByText("home/#")).toBeTruthy();
		expect(screen.queryByRole("button", { name: "Disconnect" })).toBeNull();
	});

	it("ends one with the version it was read with, once confirmed", async () => {
		lir.scopes = ["lir:read", "lir:clients.write"];
		open("/clients/a");
		await press("Disconnect");
		expect(lir.asked.some(asked => asked.method === "DELETE")).toBe(false);
		await confirm("Disconnect");
		await screen.findByText("Disconnected");
		expect(lir.asked.find(asked => asked.method === "DELETE")).toMatchObject({ path: "/api/v1/clients/a", ifMatch: '"1"' });
		expect(lir.clients.map(held => held.id)).toEqual(["b", "c"]);
		expect(screen.queryByRole("button", { name: "Disconnect" })).toBeNull();
	});

	it("ends nothing that changed since it was read", async () => {
		lir.scopes = ["lir:admin"];
		open("/clients/a");
		await screen.findByRole("button", { name: "Disconnect" });
		lir.versions.set("a", 2);
		await press("Disconnect");
		await confirm("Disconnect");
		expect((await screen.findByRole("alert")).textContent).toBe("It has changed since it was read");
		expect(lir.clients).toHaveLength(3);
	});
});

describe("retained messages", () => {
	it("opens a topic no path could hold", async () => {
		lir.retained = [retained("..")];
		open("/retained");
		fireEvent.click(await screen.findByRole("link", { name: ".." }));
		await screen.findByRole("heading", { name: ".." });
		expect(lir.asked.at(-1)?.path).toBe(`/api/v1/retained/${idOf("..")}`);
	});

	it("gives its times by the person's clock, and says when it does not expire", async () => {
		lir.retained = [retained("home/hall", { written_unix_ms: 1797148800000 })];
		open(`/retained/${idOf("home/hall")}`);
		expect(await screen.findByText(new Date(1797148800000).toLocaleString())).toBeTruthy();
		expect(screen.getByText("never")).toBeTruthy();
	});

	it("says a size is not known, never nothing", async () => {
		lir.retained = [retained("home/plan", { size: null })];
		open("/retained");
		expect(await screen.findByText("not known")).toBeTruthy();
		fireEvent.click(screen.getByRole("link", { name: "home/plan" }));
		await screen.findByRole("heading", { name: "home/plan" });
		expect(screen.getByText("not known")).toBeTruthy();
	});

	it("clears one without lir:admin, its payload never offered", async () => {
		lir.scopes = ["lir:read", "lir:retained.write"];
		lir.retained = [retained("home/hall")];
		open(`/retained/${idOf("home/hall")}`);
		await press("Clear");
		expect(screen.queryByRole("button", { name: "Show the payload" })).toBeNull();
		await confirm("Clear");
		await screen.findByText("Cleared");
		expect(lir.retained).toEqual([]);
		expect(lir.asked.some(asked => asked.path.endsWith("/payload"))).toBe(false);
	});

	it("clears nothing rewritten since it was read", async () => {
		lir.scopes = ["lir:admin"];
		lir.retained = [retained("home/hall")];
		open(`/retained/${idOf("home/hall")}`);
		await screen.findByRole("button", { name: "Clear" });
		lir.versions.set(idOf("home/hall"), 2);
		await press("Clear");
		await confirm("Clear");
		expect((await screen.findByRole("alert")).textContent).toBe("It has changed since it was read");
		expect(lir.retained).toHaveLength(1);
	});

	it.each([
		["text", new TextEncoder().encode("21 degrees"), "21 degrees"],
		["bytes", Uint8Array.of(255, 65), "ff 41"],
		["control characters", Uint8Array.of(65, 0, 27), "41 00 1b"],
	])("shows a payload of %s when lir:admin asks for it", async (_, payload, shown) => {
		lir.scopes = ["lir:admin"];
		lir.retained = [retained("home/hall")];
		lir.payloads.set(idOf("home/hall"), payload);
		open(`/retained/${idOf("home/hall")}`);
		const button = await screen.findByRole("button", { name: "Show the payload" });
		expect(lir.asked.some(asked => asked.path.endsWith("/payload"))).toBe(false);
		fireEvent.click(button);
		expect(await screen.findByText(shown)).toBeTruthy();
	});
});
