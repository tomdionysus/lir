# Contributing to Lir

Everyone taking part in Lir follows the
[Code of Conduct](CODE_OF_CONDUCT.md).

## Read first

`TODO/ACTIVE.md` is the plan and `TODO/COMPLETED.md` is the record. Lir is
the event system, a hosted system on a stack with one set of conventions:
Dannan the network layer (`../dannan`), Dagda the store (`../dagda`) and
Lugh the directory (`../lugh`). `../dagda/TODO/2026-11-03-stack.md` says
what each owns. Hosted systems use Dannan as their network layer and Dagda
for what they persist, and no code is duplicated between the projects (the maintainer,
2026-11-03). Lir links Dannan now and Dagda as its nouns ship; the optional
Lugh plugin links Lugh's client library, and Lir builds without it (the
maintainer, 2026-11-14). Lir is an MQTT broker, clustered and distributed
on Dannan, rewritten from scratch on 2026-11-20 from the design in
`TODO/2026-11-20-rewrite-design.md` (the maintainer's original:
`TODO/archive/2026-11-03-lir-plan.md`, with `TODO/archive/2026-11-04-lir-sections.md`).

`../dannan/CONTRIBUTING.md` is the reference text for the conventions the
projects share. This file follows it in everything but the project's name,
its "Read first", how it is built and tested, and what Dannan alone has
(its packages and its ABI check).

Every change is checked against Lir's premise
(`TODO/2026-11-19-premise-and-audit.md`): no node is special; Lir replicates
and persists nothing itself, which is Dagda's; membership and placement are
Dannan's; nothing stands in for a primitive that has not shipped; nothing
acknowledges a guarantee it does not have. A change that cannot be made that
way yet is not made yet.

The four laws and five disciplines (`docs/principles-and-laws.md`, a verbatim copy
of Macha's) govern every change here, cited by number. A change that touches
scheduling, admission, priority, retry or recovery says which law it serves and
which discipline it follows.

## Branches

- `main` is the last stable state. Nothing is committed to it directly; stable
  states reach it by merging `develop`.
- `develop` is where work happens.
- Work that needs isolation branches off `develop` as `feature/<short-name>` and
  merges back into `develop`.

## Tags and releases

- Tags are exactly `x.y.z` semver: annotated, no `v` prefix, no suffix, cut from
  `main`.
- The tag, the CMake `project(... VERSION ...)` and `--version` are the same
  number.
- `0.1.0` is the codec alone; `0.2.0` adds `lir::client`. The broker that
  serves clients across nodes is the next minor, `0.3.0`. The release procedure is in
  `TODO/ACTIVE.md`, "How work is done"; packaging is `docs/packaging.md`.
- No release, a patch included, is tagged before `LLMS.yaml` has been brought up
  to date with it and rationalised.

## Commits

- Subjects are short imperative prose. No emoji, no ticket prefixes.
- Keep unrelated changes in separate commits: a move, a rename, a fix and a feature
  are four commits. A commit that moves files does not change their content.
- A commit message ends with its last line of prose. No tool attribution trailers.

## Building and testing

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DLIR_BUILD_TESTING=ON \
  -DLIR_WARNINGS_AS_ERRORS=ON
cmake --build build -j8
./build/lir_tests
```

Dannan is linked, never copied in: `find_package(dannan <pin> CONFIG)`,
the release `CMakeLists.txt` pins (`LIR_DANNAN_VERSION`), from the installed
`libdannan-dev` or a prefix on `CMAKE_PREFIX_PATH`. Building Lir never
touches `../dannan`. `-DLIR_BUILD_SERVER=OFF` builds only `lir::mqtt` and
`lir::client`. `-DLIR_LUGH=ON` adds the Lugh plugin, on
Lugh's installed client package (`find_package(lugh)`).

Run the test binary rather than `ctest`. `tools/ci.sh <step>` is one CI step
on Debian 13, as the nodes have it: `check` (the header block and the
format), `release`, `client` (the codec alone), `clang`, `asan`, `tsan`
(both with Dannan instrumented through `DANNAN_SANITIZE`), `coverage`,
`fuzz`, `tidy`, `package` (install and link a consumer) and `deb`. The
sanitizer and fuzz steps build Dannan from its tag, instrumented, into a
prefix under `build-ci/`. Every gate runs on the build nodes, on arm64.

Hosted CI (`.github/workflows/ci.yml`) runs the `release` step on an arm64
runner, in a Debian 13 container with Dannan from the apt repository, for a
push to `develop` or `main` that changes code. It is no release gate. The
version `CMakeLists.txt` pins must be published on apt before the pin reaches
`develop`, or the job cannot install it.

The project's own sessions build and test on the shared build servers
only, never on the workstation (the maintainer, 2026-11-14): claim cores on the board
(`deploy/test-cluster/README.md`), run `tools/ci.sh <step>` with `LIR_CI_JOBS`
no more than the cores claimed, under `nice 19`, and release the claim when
the job ends. Branches, merges and patch releases get a release build and
the test suite there. The full matrix
(sanitizers, fuzzing, coverage, tidy, packages) runs once, for an `x.y.0`
release, a finding rerun by the configuration that found it until fixed;
sanitizers otherwise only to hunt a bug that cannot be pinned any other way
(the maintainer, 2026-12-01). A test is repeated only for a stated reason
(odd behaviour, or a fix), and never more than 10 times: no `--gtest_repeat`
over 10 and no loops of runs. A suspected flaky test is found by reading the
code and making its cause deterministic (injected time, explicit ordering, a
forced interleaving), never by running it until it fails (the maintainer,
2026-12-01).

`-DLIR_BUILD_FUZZING=ON` (clang only) builds the libFuzzer targets in
`lir/fuzz/`, one for each parser of untrusted bytes, with the whole build
instrumented. They run at the release gate, each for a bounded time.

Lir has no compose bed. Its proof on real machines is the standing cluster
(`deploy/test-cluster/`), upgraded by hand and only with the maintainer's approval.

Write tests from the design and the laws, not from the current behaviour. A
test is never deleted, unless the code it tests leaves Lir, and the record
says so.

## Dependencies

Dannan, and Dagda as its nouns ship, both linked as installed packages,
never copied in; Boost (Asio, and Beast and JSON, which are part of it),
OpenSSL 3 and yaml-cpp come with Dannan, at the versions it was built with.
GoogleTest for the test build. The optional
Lugh plugin adds Lugh's installed client package. The tests require `mosquitto_pub`
and `mosquitto_sub`, a real MQTT client. Prefer writing something by hand
over adding a library, and say so if a dependency really is the right call.

## Layout

One layout for all the projects, as `../dannan/CONTRIBUTING.md` "Layout"
gives it, with `<p>` = `lir`: the library target `lir` in `lir/`, public
headers in `lir/include/lir/`, subsystems in `lir/<subsystem>/`,
interfaces in `lir/contract/`, tests in `lir/test/` (one binary
`lir_tests`, fixtures in `lir/test/fixtures/`), fuzz targets in `lir/fuzz/`,
tools in `tools/`. No presets. Lir adds `lir_mqtt` (the codec, its own
target, in `lir/mqtt/`) and `lir_client` (the client library, its own
target, in `lir/client/`); the broker's subsystems are `lir/broker/`,
`lir/edge/`, `lir/auth/` and `lir/system/`, and `tools/lir_node.cpp` is the
node. `config/config.yaml` and `deploy/lir.service.in` are the `lir`
package's; `deploy/test-cluster/` is the standing cluster's unit, config and
install script. There is no `test/compose/`.

## Shared code

What more than one project needs lives once, in the lowest project that
needs it, and the others link it. Lir links Dannan's crypto primitives,
durable files, byte codec, thread-safety contract, time sources, logging (a
logger from `Context::logger`), settings reader, listeners and connectors,
Status surface and test fixtures, and, as they ship, Dagda's logs, spaces,
objects, claims and leases. It writes none of its own. When Lir finds itself
writing something another project has, or needs, it asks that project's
session instead.

## Errors

An operation that could not happen throws (`std::invalid_argument` for a
caller's mistake, `std::runtime_error` or a named subclass for bytes or a
system that refused). An operation that happened returns its result, and one
that happened on more than one node returns its evidence (who answered, what
failed and why), never a bare boolean. A read that finds nothing succeeds
with an empty value.

## Style

- Formatting is `.clang-format` (Google base, 160 columns): run `clang-format -i`
  on the files you changed. Two-space indent, `#pragma once`, braces on the same
  line, headers `.h`.
- `snake_case` for functions, methods, variables and files; `PascalCase` for
  types; private and protected members prefixed with `_`. Namespaces are
  `<project>::<subsystem>`.
- Every source file starts with the Lir header block (`CLAUDE.md` has it;
  `tools/ci.sh check` checks it).
- No emoji anywhere.
- Dependency injection over globals; the only process global is the io context.
- Each component logs through its own scoped logger.
- Thread-safety annotations on every guarded member; contracts declare their waits
  and thread safety beside each operation.
- Comments are sparse and explain intent, not mechanics.

## Plan

`TODO/ACTIVE.md` is the plan and `TODO/COMPLETED.md` is the record. Move items
across as they land, with the gate counts.
