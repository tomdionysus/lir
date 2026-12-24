//
// Lir - The Message Broker
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

// Two builds into one directory, which the node's admin listener serves: the standalone page, and with
// `--mode plugin` the console's module and the manifest that names it. The version is the CMake
// project's and nowhere else.

import { readFileSync } from "node:fs";
import react from "@vitejs/plugin-react";
import type { Plugin } from "vite";
import { defineConfig } from "vitest/config";

// Where the node serves both (lir/edge/admin.cpp).
const BASE = "/admin/";

function projectVersion(): string {
	const text = readFileSync(new URL("../CMakeLists.txt", import.meta.url), "utf8");
	const version = /^project\([^)]*?\bVERSION\s+(\d+\.\d+\.\d+)/m.exec(text)?.[1];
	if (!version) throw new Error("no project version in CMakeLists.txt");
	return version;
}

function manifest(): Plugin {
	return {
		name: "lir-manifest",
		generateBundle(_, bundle) {
			const entry = Object.values(bundle).find(file => file.type === "chunk" && file.isEntry);
			if (!entry) this.error("the plugin build has no entry");
			this.emitFile({ type: "asset", fileName: ".well-known/tir-admin.json", source: JSON.stringify({ contract: 1, version: projectVersion(), entry: `${BASE}${entry.fileName}` }) });
		},
	};
}

export default defineConfig(({ mode }) => ({
	// The page alone: the module runs on the console's origin, where this path is not the node's.
	...(mode === "plugin" ? {} : { base: BASE }),
	plugins: mode === "plugin" ? [react(), manifest()] : [react()],
	// A library build leaves this for an importer to settle, and the console settles nothing.
	define: mode === "plugin" ? { "process.env.NODE_ENV": JSON.stringify("production") } : {},
	build:
		mode === "plugin"
			? { outDir: "../build/ui", emptyOutDir: false, lib: { entry: "src/plugin.tsx", formats: ["es"] }, rollupOptions: { output: { entryFileNames: "plugin-[hash].js" } } }
			: { outDir: "../build/ui", emptyOutDir: true },
	test: { environment: "jsdom", include: ["test/**/*.test.tsx"], setupFiles: ["./test/setup.ts"] },
}));
