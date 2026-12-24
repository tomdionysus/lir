//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// What Lir's own screens share: their frame, why a reading has no answer, and what a person may do.

import type { ReactNode } from "react";
import { useOutletContext } from "react-router";
import type { Reading } from "tir-admin-ui";

export function Page({ title, actions, children }: { title: string; actions?: ReactNode; children?: ReactNode }) {
	return (
		<div className="page">
			<div className="page-header">
				<h2>{title}</h2>
				<div className="actions">{actions}</div>
			</div>
			{children}
		</div>
	);
}

export function Again({ again }: { again: () => void }) {
	return (
		<button type="button" className="btn" onClick={again}>
			Read again
		</button>
	);
}

export const valueOf = <T,>(reading: Reading<T>): T | undefined => (reading.state === "read" ? reading.value : undefined);

// A time of the API, in milliseconds since 1970, as the person's own clock shows it.
export const time = (unixMs: number) => new Date(unixMs).toLocaleString();

export function whyNot(reading: Reading<unknown>, what: string): string | undefined {
	if (reading.state === "refused") return `Your scopes do not let you read ${what}`;
	if (reading.state === "failed") return reading.message;
	return undefined;
}

// The person's scopes, as the layout read them; lir:admin includes the others.
export function useMay(scope: string): boolean {
	const scopes = useOutletContext<string[]>();
	return scopes.includes(scope) || scopes.includes("lir:admin");
}
