//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The standalone page's composition root.

import "@fontsource-variable/roboto";
import "tir-admin-ui/styles/all.css";

import { useMemo } from "react";
import { createRoot } from "react-dom/client";
import { createBrowserRouter, RouterProvider } from "react-router";
import { browserFetch, browserTimer, copyText, TimerContext } from "tir-admin-ui";
import { screens } from "./screens.tsx";
import { Standalone } from "./standalone.tsx";

function Screens({ signOut }: { signOut: () => void }) {
	const router = useMemo(() => createBrowserRouter(screens({ embedded: false, copy: copyText, signOut }), { basename: "/admin" }), []);
	return <RouterProvider router={router} />;
}

createRoot(document.getElementById("root")!).render(
	<TimerContext value={browserTimer}>
		<Standalone request={browserFetch} timer={browserTimer}>
			{signOut => <Screens signOut={signOut} />}
		</Standalone>
	</TimerContext>,
);
