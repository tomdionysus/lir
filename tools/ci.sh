#!/bin/sh
#
# Lir - The Message Broker
#
# Copyright (C) 2026 Tom Cully <mail@tomcully.com>
# Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
#
# One CI step on Debian 13 arm64, as the build nodes have it.
#
#   tools/ci.sh check      the header block on every source, and clang-format
#   tools/ci.sh release    g++ release build, warnings as errors, and the tests
#   tools/ci.sh client     only lir::mqtt and lir::client (LIR_BUILD_SERVER off), as a consumer builds them
#   tools/ci.sh clang      the same with clang++ (and -Wthread-safety)
#   tools/ci.sh asan       AddressSanitizer and UndefinedBehaviorSanitizer
#   tools/ci.sh tsan       ThreadSanitizer
#   tools/ci.sh coverage   a coverage build's tests; lcov report build-ci/coverage.info
#   tools/ci.sh fuzz       each libFuzzer target (lir/fuzz/) from its seeds, under ASan and UBSan,
#                          LIR_FUZZ_SECONDS each (default 60); a finding lands in build-ci/fuzz/findings/
#   tools/ci.sh tidy       clang-tidy's bugprone-use-after-move over Lir's every source, tests and fuzz
#                          targets included; configures, builds nothing
#   tools/ci.sh package    Lir installed to a prefix against the installed Dannan, and a consumer
#                          (test/package) built from the prefix and the system alone
#   tools/ci.sh deb        Lir's packages, its tests inside the build, and lintian (as root: it
#                          installs the build dependencies)
#
# Builds go under build-ci/ (LIR_CI_OUT to move it), one job per CPU
# (LIR_CI_JOBS to set it: 2 or fewer on the shared build nodes). Dannan is
# linked, never copied in: the installed libdannan-dev, of the minor
# CMakeLists.txt names, and Dagda the same way for the broker (libdagda-dev,
# or a prefix on CMAKE_PREFIX_PATH). The sanitizer and fuzz steps link a
# Dannan instrumented the same way, and the sanitizer steps a Dagda, built
# from their tags into an install prefix under build-ci/ (from the sibling
# checkouts when there are, else LIR_DANNAN_REPOSITORY and
# LIR_DAGDA_REPOSITORY), until the stack ships sanitized packages. Needs g++
# cmake ninja-build libdannan-dev libdagda-dev libgtest-dev openssl
# mosquitto-clients, and for its step clang, clang-format or lcov.

set -eu

top=$(cd "$(dirname "$0")/.." && pwd)
out=${LIR_CI_OUT:-$top/build-ci}
jobs=${LIR_CI_JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)}
step=${1:-}
# The pins, read where they are set.
dannan_tag=$(sed -n 's/^set(LIR_DANNAN_VERSION "\([0-9.]*\)".*/\1/p' "$top/CMakeLists.txt")
dagda_tag=$(sed -n 's/^set(LIR_DAGDA_VERSION "\([0-9.]*\)".*/\1/p' "$top/CMakeLists.txt")
lir_version=$(sed -n 's/^project(lir VERSION \([0-9.]*\).*/\1/p' "$top/CMakeLists.txt")
if [ -z "${LIR_DANNAN_REPOSITORY:-}" ]; then
  if [ -d "$top/../dannan/.git" ]; then
    LIR_DANNAN_REPOSITORY=$top/../dannan
  else
    LIR_DANNAN_REPOSITORY=https://github.com/tomdionysus/dannan.git
  fi
fi
if [ -z "${LIR_DAGDA_REPOSITORY:-}" ]; then
  if [ -d "$top/../dagda/.git" ]; then
    LIR_DAGDA_REPOSITORY=$top/../dagda
  else
    LIR_DAGDA_REPOSITORY=https://github.com/tomdionysus/dagda.git
  fi
fi

# Warnings are errors in every build but the sanitizers': instrumented, g++
# warns inside libstdc++ and Asio, not in Lir. The release and clang steps hold
# the warning gate.
configure() {
  dir="$1"
  shift
  cmake -S "$top" -B "$out/$dir" -G Ninja -DLIR_BUILD_TESTING=ON -DLIR_WARNINGS_AS_ERRORS=ON "$@"
  cmake --build "$out/$dir" -j "$jobs"
}

# Dannan at the pinned tag, built with its sanitizer switch ($2: address or
# thread) and the caller's compiler, installed to $out/$1/prefix, which the
# step puts on CMAKE_PREFIX_PATH; with $3 = dagda, Dagda at its pinned tag
# the same way, on that Dannan, for the broker. Built once a build tree; one
# directory a step, as g++ and clang++ bring different sanitizer runtimes.
sanitized_dannan() {
  prefix="$out/$1/prefix"
  if [ ! -f "$prefix/.done" ]; then
    rm -rf "${out:?}/$1"
    git clone --quiet --depth 1 --branch "$dannan_tag" "$LIR_DANNAN_REPOSITORY" "$out/$1/src"
    cmake -S "$out/$1/src" -B "$out/$1/build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DDANNAN_BUILD_TOOLS=OFF \
      -DDANNAN_SANITIZE="$2" -DCMAKE_INSTALL_PREFIX="$prefix"
    cmake --build "$out/$1/build" -j "$jobs"
    cmake --install "$out/$1/build"
    if [ "${3:-}" = dagda ]; then
      git clone --quiet --depth 1 --branch "$dagda_tag" "$LIR_DAGDA_REPOSITORY" "$out/$1/dagda-src"
      cmake -S "$out/$1/dagda-src" -B "$out/$1/dagda" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DDANNAN_SANITIZE="$2" \
        -DCMAKE_PREFIX_PATH="$prefix" -DCMAKE_INSTALL_PREFIX="$prefix"
      cmake --build "$out/$1/dagda" -j "$jobs"
      cmake --install "$out/$1/dagda"
    fi
    touch "$prefix/.done"
  fi
}

# Fails unless the sanitizer build's libdannan calls the runtime: a gate that
# links an uninstrumented Dannan checks only Lir.
instrumented() {
  library=$(find "$out/$1" -name 'libdannan.so.*' -type f | head -n 1)
  count=$(nm -D --undefined-only "$library" | grep -c "$2" || true)
  echo "$library: $count $2 symbols"
  [ "$count" -gt 0 ]
}

case "$step" in
  check)
    cd "$top"
    # A copy without its .git lists nothing, and would pass unread.
    sources=$(git ls-files '*.h' '*.cpp' '*.h.in')
    formatted=$(git ls-files '*.h' '*.cpp')
    if [ -z "$sources" ] || [ -z "$formatted" ]; then
      echo "no sources listed: $top is not a git checkout" >&2
      exit 1
    fi
    missing=0
    for f in $sources; do
      if ! head -3 "$f" | grep -qx '// Lir - The Message Broker'; then
        echo "no header block: $f"
        missing=1
      fi
    done
    [ "$missing" = 0 ]
    echo "$formatted" | xargs clang-format --dry-run -Werror
    echo "checked: $(echo "$sources" | wc -l) headers, $(echo "$formatted" | wc -l) files' format"
    ;;
  release)
    configure release -DCMAKE_BUILD_TYPE=Release
    "$out/release/lir_tests"
    ;;
  client)
    configure client -DCMAKE_BUILD_TYPE=Release -DLIR_BUILD_SERVER=OFF
    ;;
  clang)
    CXX=clang++ configure clang -DCMAKE_BUILD_TYPE=Release
    "$out/clang/lir_tests"
    ;;
  asan)
    # Dannan instrumented the same way; the check proves it before the
    # suite runs.
    flags="-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined"
    sanitized_dannan dannan-asan address dagda
    configure asan -DCMAKE_BUILD_TYPE=RelWithDebInfo -DLIR_WARNINGS_AS_ERRORS=OFF -DCMAKE_PREFIX_PATH="$out/dannan-asan/prefix" -DCMAKE_CXX_FLAGS="$flags" \
      -DCMAKE_EXE_LINKER_FLAGS="$flags" -DCMAKE_SHARED_LINKER_FLAGS="$flags"
    instrumented dannan-asan __asan_
    ASAN_OPTIONS=detect_stack_use_after_return=1 UBSAN_OPTIONS=print_stacktrace=1 "$out/asan/lir_tests"
    ;;
  tsan)
    flags="-fsanitize=thread -fno-omit-frame-pointer"
    sanitized_dannan dannan-tsan thread dagda
    configure tsan -DCMAKE_BUILD_TYPE=RelWithDebInfo -DLIR_WARNINGS_AS_ERRORS=OFF -DCMAKE_PREFIX_PATH="$out/dannan-tsan/prefix" -DCMAKE_CXX_FLAGS="$flags" \
      -DCMAKE_EXE_LINKER_FLAGS="$flags" -DCMAKE_SHARED_LINKER_FLAGS="$flags"
    instrumented dannan-tsan __tsan_
    suppressions=$(cat "$out/tsan/tsan-suppressions.path")
    TSAN_OPTIONS="halt_on_error=1 second_deadlock_stack=1 suppressions=$suppressions" "$out/tsan/lir_tests"
    ;;
  coverage)
    configure coverage -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS=--coverage -DCMAKE_EXE_LINKER_FLAGS=--coverage -DCMAKE_SHARED_LINKER_FLAGS=--coverage
    find "$out/coverage" -name '*.gcda' -delete
    (cd "$out/coverage" && ./lir_tests)
    ignore=inconsistent,inconsistent,mismatch,negative,unused
    lcov --quiet --capture --directory "$out/coverage" --ignore-errors "$ignore" --output-file "$out/all.info"
    lcov --quiet --extract "$out/all.info" "$top/lir/*" --ignore-errors "$ignore" --output-file "$out/library.info"
    lcov --quiet --remove "$out/library.info" "$top/lir/test/*" --ignore-errors "$ignore" --output-file "$out/coverage.info"
    rm "$out/all.info" "$out/library.info"
    lcov --summary "$out/coverage.info" --ignore-errors "$ignore"
    ;;
  fuzz)
    # Only lir::mqtt: the parsers of what clients send.
    CXX=clang++ sanitized_dannan dannan-fuzz address
    CXX=clang++ configure fuzz -DCMAKE_BUILD_TYPE=RelWithDebInfo -DLIR_BUILD_TESTING=OFF -DLIR_BUILD_SERVER=OFF -DLIR_BUILD_FUZZING=ON \
      -DCMAKE_PREFIX_PATH="$out/dannan-fuzz/prefix"
    mkdir -p "$out/fuzz/findings"
    # The targets side by side, one process each: libFuzzer's -fork mode
    # leaks in its own driver, which would hide a leak in Lir's code.
    pids=""
    for target in packet properties topic; do
      # The seeds are read, never written: what the fuzzer finds goes to a
      # corpus of its own in the build tree.
      mkdir -p "$out/fuzz/corpus/$target"
      "$out/fuzz/lir_fuzz_$target" -max_total_time="${LIR_FUZZ_SECONDS:-60}" -max_len=4096 -timeout=10 \
        -artifact_prefix="$out/fuzz/findings/$target-" "$out/fuzz/corpus/$target" "$top/lir/fuzz/corpus/$target" \
        > "$out/fuzz/$target.log" 2>&1 &
      pids="$pids $!"
    done
    failed=0
    for pid in $pids; do
      wait "$pid" || failed=1
    done
    for target in packet properties topic; do
      echo "== $target"
      tail -n 3 "$out/fuzz/$target.log"
    done
    if [ "$failed" != 0 ]; then
      grep -h -A 30 '^==[0-9]*==ERROR\|deadly signal\|uncaught exception' "$out"/fuzz/*.log || true
      exit 1
    fi
    ;;
  tidy)
    # An argument moved from in the same call that reads it is read in an
    # order C++ leaves open; GCC on x86-64 reads it after the move (found in
    # Lugh, 2026-11-20). LIR_TIDY_CMAKE adds configure arguments.
    tidy=$(command -v run-clang-tidy || command -v run-clang-tidy-19)
    binary=$(command -v clang-tidy || command -v clang-tidy-19)
    # shellcheck disable=SC2086
    CXX=clang++ cmake -S "$top" -B "$out/tidy" -G Ninja -DLIR_BUILD_TESTING=ON -DLIR_BUILD_FUZZING=ON ${LIR_TIDY_CMAKE:-}
    "$tidy" -quiet -clang-tidy-binary "$binary" -p "$out/tidy" -j "$jobs" -checks='-*,bugprone-use-after-move' \
      -warnings-as-errors='*' "^$top/(lir|test)/"
    ;;
  package)
    rm -rf "$out/package"
    prefix="$out/package/prefix"
    cmake -S "$top" -B "$out/package/lir" -G Ninja -DCMAKE_BUILD_TYPE=Release -DLIR_WARNINGS_AS_ERRORS=ON -DCMAKE_INSTALL_PREFIX="$prefix"
    cmake --build "$out/package/lir" -j "$jobs"
    cmake --install "$out/package/lir"
    cmake -S "$top/test/package" -B "$out/package/consumer" -G Ninja -DCMAKE_PREFIX_PATH="$prefix" -DLIR_EXPECTED_VERSION="$lir_version"
    cmake --build "$out/package/consumer"
    LD_LIBRARY_PATH="$prefix/lib:$prefix/lib64:$prefix/lib/$(gcc -print-multiarch 2>/dev/null || true)" "$out/package/consumer/consumer"
    ;;
  deb)
    cd "$top"
    apt-get build-dep -y ./
    DEB_BUILD_OPTIONS="parallel=$jobs" tools/build-deb.sh
    lintian --fail-on error,warning build-deb/*.changes
    ;;
  *)
    echo "usage: tools/ci.sh check|release|client|clang|asan|tsan|coverage|fuzz|tidy|package|deb" >&2
    exit 2
    ;;
esac
