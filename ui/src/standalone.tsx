//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The standalone page's sign-on: a password where the node takes one, or one of its configured tokens.
// What either gives is held in this page's memory and nowhere else, so that a reload asks again.

import { type FormEvent, type ReactNode, useEffect, useMemo, useState } from "react";
import { ApiContext, ApiError, BearerEvents, errorOf, EventsContext, type Timer } from "tir-admin-ui";
import { LirApi } from "./api.ts";

// The level a session signed on with a password has.
const PASSWORD = "urn:dannan:acr:password";

const TOKEN_ENDED = "The node no longer accepts this token";
const SESSION_ENDED = "Your session has ended. Sign in again";
const TOO_OLD = "This needs a fresh sign-on. Sign in again";
const TOO_WEAK = "This needs a stronger sign-on than this page can give";

// `path` is where a password's session is ended; a configured token has none.
type SignedOn = { token: string; path?: string };

// Signs on with a password. A refusal that says how long to wait is given as that.
async function signOn(request: typeof fetch, timer: Timer, path: string, username: string, password: string): Promise<SignedOn> {
	let wait: string | null = null;
	const noted: typeof fetch = async (input, init) => {
		const response = await request(input, init);
		wait = response.headers.get("retry-after");
		return response;
	};
	try {
		const { token } = await new LirApi(noted, timer).signOn(path, username, password);
		return { token, path };
	} catch (cause) {
		if (!(cause instanceof ApiError) || wait === null) throw cause;
		if (cause.status === 429) throw new Error(`Too many sign-ons have failed. Try again in ${wait} s`);
		if (cause.status === 503) throw new Error(`The node is busy. Try again in ${wait} s`);
		throw cause;
	}
}

export function Standalone({ request, timer, children }: { request: typeof fetch; timer: Timer; children: (signOut: () => void) => ReactNode }) {
	const [signedOn, setSignedOn] = useState<SignedOn>();
	const [error, setError] = useState("");
	const [notice, setNotice] = useState("");
	// Where the node takes a password: null where it takes none, undefined until it has said.
	const [path, setPath] = useState<string | null>();

	useEffect(() => {
		new LirApi(request, timer).manifest().then(
			manifest => setPath(manifest.password ?? null),
			() => setPath(null),
		);
	}, [request, timer]);

	const session = useMemo(() => {
		if (signedOn === undefined) return undefined;
		const bearer = () => Promise.resolve(signedOn.token);
		const end = (why: string) => {
			setSignedOn(undefined);
			setNotice("");
			setError(why);
		};
		const refused = (acr?: string, maxAge?: number) => {
			if (acr === undefined && maxAge === undefined) return end(signedOn.path === undefined ? TOKEN_ENDED : SESSION_ENDED);
			// A step-up: a password answers one that takes a password's level, or asks only for a recent sign-on.
			if (signedOn.path !== undefined && (acr === undefined || acr.split(" ").includes(PASSWORD))) return end(TOO_OLD);
			setNotice(TOO_WEAK);
		};
		const api = new LirApi(request, timer, "", bearer);
		api.onUnauthorised = refused;
		const signOut = () => {
			// Its own client: the session is gone from here whatever the node answers.
			if (signedOn.path !== undefined) new LirApi(request, timer, "", bearer).signOff(signedOn.path).catch(() => {});
			end("");
		};
		return { api, events: new BearerEvents(bearer, refused), signOut };
	}, [signedOn, request, timer]);

	if (session) {
		return (
			<ApiContext value={session.api}>
				<EventsContext value={session.events}>
					{notice && (
						<p className="form-error" role="alert">
							{notice}
						</p>
					)}
					{children(session.signOut)}
				</EventsContext>
			</ApiContext>
		);
	}
	if (path === undefined) return null;

	const attempt = async (signing: Promise<SignedOn>) => {
		setError("");
		try {
			setSignedOn(await signing);
		} catch (cause) {
			setError(errorOf(cause));
		}
	};
	const withToken = async (token: string) => {
		await new LirApi(request, timer, "", () => Promise.resolve(token)).whoami();
		return { token };
	};
	return (
		<SignOn
			error={error}
			onPassword={path === null ? undefined : (username, password) => attempt(signOn(request, timer, path, username, password))}
			onToken={token => attempt(withToken(token))}
		/>
	);
}

type SignOnProps = { error: string; onPassword?: ((username: string, password: string) => Promise<void>) | undefined; onToken: (token: string) => Promise<void> };

function SignOn({ error, onPassword, onToken }: SignOnProps) {
	const [byToken, setByToken] = useState(false);
	const [username, setUsername] = useState("");
	const [password, setPassword] = useState("");
	const [token, setToken] = useState("");
	const [busy, setBusy] = useState(false);
	const asksPassword = onPassword !== undefined && !byToken;
	const submit = async (event: FormEvent) => {
		event.preventDefault();
		setBusy(true);
		if (asksPassword) {
			setPassword("");
			await onPassword(username, password);
		} else {
			await onToken(token.trim());
		}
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
					{asksPassword ? (
						<>
							<label className="field wide">
								<span>Username</span>
								<input name="username" autoComplete="username" required value={username} onChange={event => setUsername(event.target.value)} />
							</label>
							<label className="field wide">
								<span>Password</span>
								<input
									name="password"
									type="password"
									autoComplete="current-password"
									required
									value={password}
									onChange={event => setPassword(event.target.value)}
								/>
							</label>
						</>
					) : (
						<label className="field wide">
							<span>Access token</span>
							<input name="token" type="password" autoComplete="off" required value={token} onChange={event => setToken(event.target.value)} />
						</label>
					)}
					<div className="form-actions">
						<button type="submit" className="btn primary" disabled={busy}>
							Sign in
						</button>
						{onPassword && (
							<button type="button" className="btn" onClick={() => setByToken(!byToken)}>
								{byToken ? "Use a password" : "Use an access token"}
							</button>
						)}
					</div>
				</form>
			</section>
		</main>
	);
}
