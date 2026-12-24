//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// Both ways in: the standalone page's sign-on, and the console's mount.

import { fireEvent, render, screen, waitFor } from "@testing-library/react";
import { createMemoryRouter, RouterProvider } from "react-router";
import { browserTimer } from "tir-admin-ui";
import { afterEach, describe, expect, it, vi } from "vitest";
import plugin from "../src/plugin.tsx";
import { screens } from "../src/screens.tsx";
import { Standalone } from "../src/standalone.tsx";
import { client, refuse, StandIn } from "./standIn.ts";

afterEach(() => vi.unstubAllGlobals());

describe("the standalone page", () => {
	const start = (lir: StandIn) =>
		render(
			<Standalone request={lir.fetch} timer={browserTimer}>
				{signOut => <RouterProvider router={createMemoryRouter(screens({ embedded: false, copy: async () => {}, signOut }), { initialEntries: ["/clients"] })} />}
			</Standalone>,
		);
	const offer = async (token: string) => {
		fireEvent.change(await screen.findByLabelText("Access token"), { target: { value: token } });
		fireEvent.click(screen.getByRole("button", { name: "Sign in" }));
	};

	const type = async (password: string) => {
		fireEvent.change(await screen.findByLabelText("Username"), { target: { value: "ada" } });
		fireEvent.change(screen.getByLabelText("Password"), { target: { value: password } });
		fireEvent.click(screen.getByRole("button", { name: "Sign in" }));
	};
	const withPassword = () => {
		const lir = new StandIn();
		lir.clients = [client("a")];
		lir.password = "right";
		return lir;
	};

	it("refuses a token the node does not know, and takes one it does", async () => {
		const lir = new StandIn();
		lir.clients = [client("a")];
		start(lir);
		await offer("bad");
		expect((await screen.findByRole("alert")).textContent).toBe("This token is not known");
		await offer("good");
		expect(await screen.findByText("sensor-a")).toBeTruthy();
		fireEvent.click(screen.getByRole("button", { name: "Sign out" }));
		expect(await screen.findByLabelText("Access token")).toBeTruthy();
	});

	it("asks again when the token stops being good", async () => {
		const lir = new StandIn();
		lir.clients = [client("a")];
		start(lir);
		await offer("good");
		await screen.findByText("sensor-a");
		lir.token = "another";
		fireEvent.click(screen.getByRole("button", { name: "Read again" }));
		expect((await screen.findByRole("alert")).textContent).toBe("The node no longer accepts this token");
		expect(screen.getByLabelText("Access token")).toBeTruthy();
	});

	it("asks for no password where the node takes none", async () => {
		start(new StandIn());
		await screen.findByLabelText("Access token");
		expect(screen.queryByLabelText("Password")).toBeNull();
		expect(screen.queryByRole("button", { name: "Use a password" })).toBeNull();
	});

	it("signs on with a password, and ends the session at the node when signed out", async () => {
		const lir = withPassword();
		start(lir);
		await type("right");
		expect(await screen.findByText("sensor-a")).toBeTruthy();
		expect(lir.asked.at(-1)?.authorization).toBe("Bearer dss_1");
		fireEvent.click(screen.getByRole("button", { name: "Sign out" }));
		await screen.findByLabelText("Password");
		await waitFor(() => expect(lir.asked.at(-1)).toMatchObject({ method: "DELETE", path: "/session", authorization: "Bearer dss_1" }));
		expect(lir.token).toBe("");
		expect(screen.queryByRole("alert")).toBeNull();
	});

	it("says a password was wrong, and does not keep it", async () => {
		start(withPassword());
		await type("wrong");
		expect((await screen.findByRole("alert")).textContent).toBe("The username or the password is wrong");
		expect(screen.getByLabelText<HTMLInputElement>("Password").value).toBe("");
	});

	it("says how long to wait when it is turned away", async () => {
		const lir = withPassword();
		start(lir);
		lir.turnedAway = refuse(429, "rate_limited", "Too many attempts", { "retry-after": "8" });
		await type("right");
		expect((await screen.findByRole("alert")).textContent).toBe("Too many sign-ons have failed. Try again in 8 s");
		lir.turnedAway = refuse(503, "busy", "Busy", { "retry-after": "1" });
		await type("right");
		await waitFor(() => expect(screen.getByRole("alert").textContent).toBe("The node is busy. Try again in 1 s"));
	});

	it("takes a configured token beside the password", async () => {
		start(withPassword());
		fireEvent.click(await screen.findByRole("button", { name: "Use an access token" }));
		await offer("good");
		expect(await screen.findByText("sensor-a")).toBeTruthy();
	});

	it("asks for the password again when the session ends, or is too old for a route", async () => {
		const lir = withPassword();
		start(lir);
		await type("right");
		await screen.findByText("sensor-a");
		lir.token = "another";
		fireEvent.click(screen.getByRole("button", { name: "Read again" }));
		expect((await screen.findByRole("alert")).textContent).toBe("Your session has ended. Sign in again");
		for (const asks of ['max_age="300"', 'acr_values="urn:lugh:acr:phr urn:dannan:acr:password"']) {
			await type("right");
			await screen.findByText("sensor-a");
			lir.stepUp = asks;
			fireEvent.click(screen.getByRole("button", { name: "Read again" }));
			expect((await screen.findByRole("alert")).textContent).toBe("This needs a fresh sign-on. Sign in again");
			lir.stepUp = "";
		}
	});

	it("says a route needs a stronger sign-on than a password, and keeps the session", async () => {
		const lir = withPassword();
		start(lir);
		await type("right");
		await screen.findByText("sensor-a");
		lir.stepUp = 'acr_values="urn:lugh:acr:phr"';
		fireEvent.click(screen.getByRole("button", { name: "Read again" }));
		expect(await screen.findByText("This needs a stronger sign-on than this page can give")).toBeTruthy();
		expect(screen.queryByLabelText("Password")).toBeNull();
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
