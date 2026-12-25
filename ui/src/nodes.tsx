//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// Lir's nodes, each with its own figures and limits. The limits are each node's configuration: shown
// here, and changed there.

import { type Column, DataTable, Messages, useApi, useReading } from "tir-admin-ui";
import type { Limit, LirApi, LirNode } from "./api.ts";
import { Again, Page, valueOf, whyNot } from "./page.tsx";

const shown = (limit: Limit | undefined) => (limit === undefined ? "not given" : limit === true ? "yes" : limit === false ? "no" : String(limit));

const count = (unsafe: number | null) => unsafe ?? "not given";

const keepsUnsafe = (node: LirNode) => (node.retained_not_yet_safe ?? 0) + (node.client_ids_not_yet_safe ?? 0) > 0;

// The limits that are not the same on every node given, by name.
function differing(nodes: LirNode[]): Set<string> {
	const names = new Set(nodes.flatMap(node => Object.keys(node.limits)));
	return new Set([...names].filter(name => new Set(nodes.map(node => node.limits[name])).size > 1));
}

function Limits({ limits, differ }: { limits: LirNode["limits"]; differ: Set<string> }) {
	const names = [...new Set([...Object.keys(limits), ...differ])].sort();
	return (
		<dl className="details">
			{names.map(name => (
				<div className="detail" key={name}>
					<dt>{name.replaceAll("_", " ")}</dt>
					<dd>
						{shown(limits[name])}
						{differ.has(name) && <span className="pill"> differs</span>}
					</dd>
				</div>
			))}
		</dl>
	);
}

export function Nodes() {
	const api = useApi<LirApi>();
	const { reading, busy, again, paging, ordering, searching } = useReading((cursor, query, signal) => api.nodes(cursor, query, signal), [api]);
	const page = valueOf(reading);
	const differ = differing(page?.items ?? []);
	const unsafe = (page?.items ?? []).filter(keepsUnsafe);
	const columns: Column<LirNode>[] = [
		{ key: "id", label: "Id", render: node => <span className="mono">{node.id}</span>, sortable: true },
		{ key: "connections", label: "Connections", sortable: true },
		{ key: "published_per_second", label: "Messages a second", render: node => node.published_per_second.toFixed(1), sortable: true },
		{ key: "retained_not_yet_safe", label: "Retained, not yet safe", render: node => count(node.retained_not_yet_safe), sortable: true },
		{ key: "client_ids_not_yet_safe", label: "Client ids, not yet safe", render: node => count(node.client_ids_not_yet_safe), sortable: true },
		{ key: "limits", label: "Limits", render: node => <Limits limits={node.limits} differ={differ} /> },
	];
	return (
		<Page title="Nodes" actions={<Again again={again} />}>
			<Messages loadError={whyNot(reading, "the nodes")} />
			{page && !page.limits_agree && (
				<div className="notice warn" role="alert">
					The nodes do not all run with the same limits. A client is held to those of the node it connects to.
				</div>
			)}
			{unsafe.length > 0 && (
				<div className="notice warn" role="alert">
					Some writes are not yet safe: no majority of the cluster is known to hold them. They are lost if the node that keeps them goes for good first: {unsafe.map(node => node.id).join(", ")}.
				</div>
			)}
			<DataTable label="Nodes" columns={columns} rows={page?.items} rowKey={node => node.id} paging={paging(page?.next ?? null)} ordering={ordering} searching={searching} busy={busy} empty="No nodes" />
		</Page>
	);
}
