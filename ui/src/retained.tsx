//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The retained messages, and one of them. A payload may hold anything a client published, so it is
// read only when asked for, and only with lir:admin.

import { useState } from "react";
import { Link, useParams } from "react-router";
import { type Column, type Copy, DataTable, DetailPanel, Messages, useAct, useApi, useConfirm, useReading } from "tir-admin-ui";
import type { LirApi, Retained } from "./api.ts";
import { Again, Page, time, useMay, valueOf, whyNot } from "./page.tsx";
import { type Readable, readable } from "./payload.ts";

const expires = (message: Retained) => (message.expires_unix_ms === null ? "never" : time(message.expires_unix_ms));

const size = (message: Retained) => message.size ?? "not known";

const COLUMNS: Column<Retained>[] = [
	{ key: "topic", label: "Topic", render: message => <Link to={`/retained/${encodeURIComponent(message.id)}`}>{message.topic}</Link>, sortable: true },
	{ key: "size", label: "Bytes", render: size, sortable: true },
	{ key: "qos", label: "QoS", sortable: true },
	{ key: "publisher", label: "Publisher", render: message => <span className="mono">{message.publisher}</span>, sortable: true },
	{ key: "written_unix_ms", label: "Written", render: message => time(message.written_unix_ms), sortable: true },
	{ key: "expires_unix_ms", label: "Expires", render: expires, sortable: true },
];

export function RetainedMessages() {
	const api = useApi<LirApi>();
	const { reading, busy, again, paging, ordering, searching } = useReading((cursor, query, signal) => api.retained(cursor, query, signal), [api]);
	const page = valueOf(reading);
	return (
		<Page title="Retained messages" actions={<Again again={again} />}>
			<Messages loadError={whyNot(reading, "the retained messages")} />
			<DataTable label="Retained messages" columns={COLUMNS} rows={page?.items} rowKey={message => message.id} paging={paging(page?.next ?? null)} ordering={ordering} searching={searching} busy={busy} empty="No retained messages" />
		</Page>
	);
}

function Payload({ id }: { id: string }) {
	const api = useApi<LirApi>();
	const [payload, setPayload] = useState<Readable>();
	const { act, error, busy } = useAct();
	const read = async () => setPayload(readable(await api.payload(id)));
	return (
		<section className="panel" aria-label="Payload">
			<h3>Payload</h3>
			<Messages error={error} />
			{payload ? (
				<>
					{payload.cut && <p className="muted">Only the first part is shown.</p>}
					{payload.kind === "hex" && <p className="muted">Not text: its bytes in hexadecimal.</p>}
					<pre className="mono">{payload.text}</pre>
				</>
			) : (
				<button type="button" className="btn" disabled={busy} onClick={() => void act(read)}>
					Show the payload
				</button>
			)}
		</section>
	);
}

export function OneRetained({ copy }: { copy: Copy }) {
	const { id = "" } = useParams();
	const api = useApi<LirApi>();
	const mayClear = useMay("lir:retained.write");
	const mayRead = useMay("lir:admin");
	const { reading, again } = useReading((_cursor, _query, signal) => api.message(id, signal), [api, id]);
	const { act, error, message: done, busy } = useAct();
	const { ask, dialog } = useConfirm();
	const [cleared, setCleared] = useState(false);
	const [unsafe, setUnsafe] = useState(false);
	const read = valueOf(reading);
	const message = read?.value;

	const clear = async (etag: string) => {
		const answer = await api.clear(id, etag);
		setUnsafe(answer?.not_yet_safe === true);
		setCleared(true);
	};
	const confirm = (etag: string) =>
		ask(
			"Clear this retained message",
			<p>It is removed from the whole cluster, and a client that subscribes from now on is not sent it. It cannot be brought back.</p>,
			"Clear",
			() => void act(() => clear(etag), "Cleared"),
		);

	return (
		<Page
			title={message?.topic ?? "Retained message"}
			actions={
				<>
					{read && mayClear && !cleared && (
						<button type="button" className="btn danger" disabled={busy} onClick={() => confirm(read.etag)}>
							Clear
						</button>
					)}
					{!cleared && <Again again={again} />}
				</>
			}
		>
			<p>
				<Link to="/retained">All retained messages</Link>
			</p>
			<Messages loadError={whyNot(reading, "this message")} error={error} message={done} />
			{unsafe && (
				<div className="notice warn" role="alert">
					This is not yet safe: only the node you are signed on to is known to have cleared it. If that node goes for good before the others have it, the message is back.
				</div>
			)}
			{read && message && (
				<>
					<DetailPanel
						title={cleared ? "As it was" : "Message"}
						onCopy={copy}
						details={[
							{ label: "Topic", value: message.topic, mono: true, copy: message.topic },
							{ label: "Bytes", value: size(message) },
							{ label: "QoS", value: message.qos },
							{ label: "Publisher", value: message.publisher, mono: true, copy: message.publisher },
							{ label: "Written", value: time(message.written_unix_ms) },
							{ label: "Expires", value: expires(message) },
						]}
					/>
					{/* Another version is another payload: what was shown of the last one goes. */}
					{mayRead && !cleared && <Payload key={read.etag} id={id} />}
				</>
			)}
			{dialog}
		</Page>
	);
}
