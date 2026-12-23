//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// Both ways in: the standalone page's token, and the console's mount.

import { fireEvent, render, screen, waitFor } from "@testing-library/react";
import { createMemoryRouter, RouterProvider } from "react-router";
import { browserTimer } from "tir-admin-ui";
import { afterEach, describe, expect, it, vi } from "vitest";
import plugin from "../src/plugin.tsx";
import { screens } from "../src/screens.tsx";
import { Standalone } from "../src/standalone.tsx";
import { client, StandIn } from "./standIn.ts";

afterEach(() => vi.unstubAllGlobals());

describe("the standalone page", () => {
	const start = (lir: StandIn) =>
		render(
			<Standalone request={lir.fetch} timer={browserTimer}>
				{signOut => <RouterProvider router={createMemoryRouter(screens({ embedded: false, copy: async () => {}, signOut }), { initialEntries: ["/clients"] })} />}
			</Standalone>,
		);
	const offer = (token: string) => {
		fireEvent.change(screen.getByLabelText("Access token"), { target: { value: token } });
		fireEvent.click(screen.getByRole("button", { name: "Sign in" }));
	};

	it("refuses a token the node does not know, and takes one it does", async () => {
		const lir = new StandIn();
		lir.clients = [client("a")];
		start(lir);
		offer("bad");
		expect((await screen.findByRole("alert")).textContent).toBe("This token is not known");
		offer("good");
		expect(await screen.findByText("sensor-a")).toBeTruthy();
		fireEvent.click(screen.getByRole("button", { name: "Sign out" }));
		expect(await screen.findByLabelText("Access token")).toBeTruthy();
	});

	it("asks again when the token stops being good", async () => {
		const lir = new StandIn();
		lir.clients = [client("a")];
		start(lir);
		offer("good");
		await screen.findByText("sensor-a");
		lir.token = "another";
		fireEvent.click(screen.getByRole("button", { name: "Read again" }));
		expect((await screen.findByRole("alert")).textContent).toBe("The node no longer accepts this token");
		expect(screen.getByLabelText("Access token")).toBeTruthy();
	});
});

describe("the plugin", () => {
	it("draws the screens in the console's root with its tokens, and takes them away", async () => {
		const lir = new StandIn();
		lir.clients = [client("a")];
		vi.stubGlobal("fetch", lir.fetch);
		window.history.pushState(null, "", "/lir/clients");
		const root = document.body.appendChild(document.createElement("div")).attachShadow({ mode: "open" });
		const reauthenticate = vi.fn();
		const unmount = plugin.mount(root, {
			basePath: "/lir",
			apiBase: "https://node.lir.test",
			cluster: { id: "lir", title: "Lir" },
			accessToken: async () => "good",
			reauthenticate,
			log: { info() {}, error() {} },
		});
		await waitFor(() => expect(root.textContent).toContain("sensor-a"));
		expect(root.querySelector("h1")).toBeNull();
		expect(lir.asked.every(asked => asked.authorization === "Bearer good")).toBe(true);
		expect(new Set(lir.asked.map(asked => asked.origin))).toEqual(new Set(["https://node.lir.test"]));
		expect(reauthenticate).not.toHaveBeenCalled();
		unmount();
		await waitFor(() => expect(root.textContent).toBe(""));
	});
});
