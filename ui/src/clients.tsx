//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// The clients connected now, over the whole cluster, and one of them.

import { useState } from "react";
import { Link, useParams } from "react-router";
import { type Column, type Copy, DataTable, DetailPanel, Messages, useAct, useApi, useConfirm, useReading } from "tir-admin-ui";
import type { Client, LirApi, OneClient } from "./api.ts";
import { Again, Page, time, useMay, valueOf, whyNot } from "./page.tsx";

const COLUMNS: Column<Client>[] = [
	{ key: "client_id", label: "Client id", render: client => <Link to={`/clients/${encodeURIComponent(client.id)}`}>{client.client_id || "(empty)"}</Link>, sortable: true },
	{ key: "node", label: "Node", render: client => <span className="mono">{client.node}</span>, sortable: true },
	{ key: "address", label: "Address", render: client => <span className="mono">{client.address}</span>, sortable: true },
	{ key: "transport", label: "Transport", sortable: true },
	{ key: "protocol", label: "MQTT", sortable: true },
	{ key: "connected_unix_ms", label: "Connected", render: client => time(client.connected_unix_ms), sortable: true },
	{ key: "subscriptions", label: "Subscriptions", sortable: true },
];

export function Clients() {
	const api = useApi<LirApi>();
	const { reading, busy, again, paging, ordering, searching } = useReading((cursor, query, signal) => api.clients(cursor, query, signal), [api]);
	const page = valueOf(reading);
	return (
		<Page title="Clients" actions={<Again again={again} />}>
			<Messages loadError={whyNot(reading, "the clients")} />
			{page && page.unanswered.length > 0 && (
				<div className="notice warn" role="alert">
					<span>
						This is not every client. Not answering, their clients missing here: <span className="mono">{page.unanswered.join(", ")}</span>
					</span>
				</div>
			)}
			<DataTable label="Clients" columns={COLUMNS} rows={page?.items} rowKey={client => client.id} paging={paging(page?.next ?? null)} ordering={ordering} searching={searching} busy={busy} empty="No clients connected" />
		</Page>
	);
}

const FILTERS: Column<OneClient["filters"][number]>[] = [
	{ key: "filter", label: "Topic filter", render: held => <span className="mono">{held.filter}</span>, sortBy: held => held.filter },
	{ key: "qos", label: "QoS", sortBy: held => held.qos },
];

export function OneClientScreen({ copy }: { copy: Copy }) {
	const { id = "" } = useParams();
	const api = useApi<LirApi>();
	const may = useMay("lir:clients.write");
	const { reading, again } = useReading((_cursor, _query, signal) => api.client(id, signal), [api, id]);
	const { act, error, message, busy } = useAct();
	const { ask, dialog } = useConfirm();
	const [ended, setEnded] = useState(false);
	const read = valueOf(reading);
	const client = read?.value;

	const disconnect = async (etag: string) => {
		await api.disconnect(id, etag);
		setEnded(true);
	};
	const confirm = (etag: string) =>
		ask(
			"Disconnect this client",
			<p>Its connection is closed now. This does not keep it out: it may connect again at once.</p>,
			"Disconnect",
			() => void act(() => disconnect(etag), "Disconnected"),
		);

	return (
		<Page
			title={client ? client.client_id || "(empty client id)" : "Client"}
			actions={
				<>
					{read && may && !ended && (
						<button type="button" className="btn danger" disabled={busy} onClick={() => confirm(read.etag)}>
							Disconnect
						</button>
					)}
					{!ended && <Again again={again} />}
				</>
			}
		>
			<p>
				<Link to="/clients">All clients</Link>
			</p>
			<Messages loadError={whyNot(reading, "this client")} error={error} message={message} />
			{client && (
				<>
					<DetailPanel
						title={ended ? "As it was" : "Connection"}
						onCopy={copy}
						details={[
							{ label: "Client id", value: client.client_id, mono: true, copy: client.client_id },
							{ label: "Node", value: client.node, mono: true, copy: client.node },
							{ label: "Address", value: client.address, mono: true, copy: client.address },
							{ label: "Transport", value: client.transport },
							{ label: "MQTT", value: client.protocol },
							{ label: "Connected", value: time(client.connected_unix_ms) },
						]}
					/>
					<section className="panel">
						<h3>Subscriptions</h3>
						<DataTable label="Subscriptions" columns={FILTERS} rows={client.filters} rowKey={held => held.filter} filterText={held => held.filter} empty="No subscriptions" />
					</section>
				</>
			)}
			{dialog}
		</Page>
	);
}
