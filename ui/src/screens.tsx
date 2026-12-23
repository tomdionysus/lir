//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// Lir's admin screens: one route table for both entries, which reach the API each in their own way.

import { Outlet, type RouteObject } from "react-router";
import { AdminShell, type Copy, dannanRoutes, dannanSections, Messages, Overview, type Section, useApi, useLoad, visible } from "tir-admin-ui";
import type { LirApi } from "./api.ts";
import { Clients, OneClientScreen } from "./clients.tsx";
import { Nodes } from "./nodes.tsx";
import { Page } from "./page.tsx";
import { OneRetained, RetainedMessages } from "./retained.tsx";

const READ = ["lir:read", "lir:admin"];
const SECTIONS: Section[] = [
	{ to: "/", label: "Overview" },
	{ to: "/nodes", label: "Nodes", scope: READ },
	{ to: "/clients", label: "Clients", scope: READ },
	{ to: "/retained", label: "Retained", scope: READ },
	...dannanSections("lir").map(section => ({ ...section, to: `/${section.to}` })),
];

// `signOut` is the standalone page's: in the console, the console has it.
export type ScreensConfig = { embedded: boolean; copy: Copy; signOut?: () => void };

function Layout({ embedded, signOut }: ScreensConfig) {
	const api = useApi<LirApi>();
	const { value, error } = useLoad(() => api.whoami(), [api]);
	const scopes = value?.scopes ?? [];
	return (
		<AdminShell embedded={embedded} brand="Lir" sections={visible(SECTIONS, scopes)} scopes={scopes} account={{ name: value?.name ?? value?.subject ?? "" }} signOut={signOut && { onSignOut: signOut }}>
			<Messages loadError={error} />
			<Outlet context={scopes} />
		</AdminShell>
	);
}

export function screens(config: ScreensConfig): RouteObject[] {
	const { copy } = config;
	return [
		{
			element: <Layout {...config} />,
			children: [
				{ index: true, element: <Overview service="lir" copy={copy} dannan /> },
				{ path: "nodes", element: <Nodes /> },
				{ path: "clients", element: <Clients /> },
				{ path: "clients/:id", element: <OneClientScreen copy={copy} /> },
				{ path: "retained", element: <RetainedMessages /> },
				{ path: "retained/:id", element: <OneRetained copy={copy} /> },
				...dannanRoutes("lir", { copy }),
				{ path: "*", element: <Page title="No such screen" /> },
			],
		},
	];
}
