//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// A payload as a person can read it: its text when it is UTF-8 with no control characters, and otherwise
// its bytes in hexadecimal. A long one is cut, and says so.

export type Readable = { kind: "text" | "hex"; text: string; cut: boolean };

const SHOWN_BYTES = 65536;

export function readable(base64: string): Readable {
	const all = Uint8Array.from(atob(base64), character => character.charCodeAt(0));
	const cut = all.length > SHOWN_BYTES;
	const bytes = cut ? all.subarray(0, SHOWN_BYTES) : all;
	try {
		// Streaming, so that a character the cut divides is left out rather than refused.
		const text = new TextDecoder("utf-8", { fatal: true, ignoreBOM: true }).decode(bytes, { stream: cut });
		if (!/[^\P{Cc}\n\r\t]/u.test(text)) return { kind: "text", text, cut };
	} catch {
		// Not UTF-8: shown as bytes.
	}
	return { kind: "hex", text: Array.from(bytes, byte => byte.toString(16).padStart(2, "0")).join(" "), cut };
}
