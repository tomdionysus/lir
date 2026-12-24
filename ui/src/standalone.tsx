//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The standalone page's sign-on: one of the node's configured tokens, held in this page's memory and
// nowhere else, so that a reload asks again.

import { type FormEvent, type ReactNode, useMemo, useState } from "react";
import { ApiContext, BearerEvents, errorOf, EventsContext, type Timer } from "tir-admin-ui";
import { LirApi } from "./api.ts";

const ENDED = "The node no longer accepts this token";

export function Standalone({ request, timer, children }: { request: typeof fetch; timer: Timer; children: (signOut: () => void) => ReactNode }) {
	const [token, setToken] = useState<string>();
	const [error, setError] = useState("");

	const signedOn = useMemo(() => {
		if (token === undefined) return undefined;
		const bearer = () => Promise.resolve(token);
		const ended = () => {
			setToken(undefined);
			setError(ENDED);
		};
		const api = new LirApi(request, timer, "", bearer);
		api.onUnauthorised = ended;
		return { api, events: new BearerEvents(bearer, ended) };
	}, [token, request, timer]);

	if (!signedOn) {
		const signOn = async (offered: string) => {
			setError("");
			try {
				await new LirApi(request, timer, "", () => Promise.resolve(offered)).whoami();
				setToken(offered);
			} catch (cause) {
				setError(errorOf(cause));
			}
		};
		return <TokenSignOn error={error} onToken={signOn} />;
	}
	return (
		<ApiContext value={signedOn.api}>
			<EventsContext value={signedOn.events}>{children(() => setToken(undefined))}</EventsContext>
		</ApiContext>
	);
}

function TokenSignOn({ error, onToken }: { error: string; onToken: (token: string) => Promise<void> }) {
	const [token, setToken] = useState("");
	const [busy, setBusy] = useState(false);
	const submit = async (event: FormEvent) => {
		event.preventDefault();
		setBusy(true);
		await onToken(token.trim());
		setBusy(false);
	};
	return (
		<main className="sign-in">
			<section className="panel">
				<h2>Sign in to Lir</h2>
				{error && (
					<p className="form-error" role="alert">
						{error}
					</p>
				)}
				<form onSubmit={submit} className="form-grid">
					<label className="field wide">
						<span>Access token</span>
						<input name="token" type="password" autoComplete="off" required value={token} onChange={event => setToken(event.target.value)} />
					</label>
					<div className="form-actions">
						<button type="submit" className="btn primary" disabled={busy}>
							Sign in
						</button>
					</div>
				</form>
			</section>
		</main>
	);
}
