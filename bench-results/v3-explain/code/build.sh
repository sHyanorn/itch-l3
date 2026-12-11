#!/bin/bash
# Prepares the work directory of bench-results/v3-explain/PLAN.md: a git clone at the commit whose
# latency is explained (024fd7b), its target itchl3 built in the preset native, then the probe of
# this directory linked against that build's libraries. The pinned dependency sources are
# downloaded by the build, or taken from DEPS when it names a directory holding googletest-src,
# benchmark-src and zlib-ng-src.
# Usage: build.sh REPO, from the work directory (REPO: a clone or a bundle holding the commit;
#        environment: DEPS, optional; JOBS, default 4)
set -euo pipefail
[ $# -eq 1 ] || { sed -n '2,8p' "$0" >&2; exit 2; }
REPO=$1
CODE=$(cd "$(dirname "$0")" && pwd)
COMMIT=024fd7b64c52a4aa730c804d0d088e7f1595222e
mkdir -p bin logs

[ -d clone ] || git clone -q --no-checkout "$REPO" clone
git -C clone checkout -q --detach "$COMMIT"
[ "$(git -C clone rev-parse HEAD)" = "$COMMIT" ] || { echo "clone is not at $COMMIT" >&2; exit 1; }
[ -z "$(git -C clone status --porcelain)" ] || { echo "clone is not clean" >&2; exit 1; }

deps=()
if [ -n "${DEPS:-}" ]; then
  deps=("-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=$DEPS/googletest-src"
        "-DFETCHCONTENT_SOURCE_DIR_BENCHMARK=$DEPS/benchmark-src"
        "-DFETCHCONTENT_SOURCE_DIR_ZLIB-NG=$DEPS/zlib-ng-src")
fi
echo "== native $(date -u +%FT%TZ)"
(cd clone && cmake --preset native -Wno-dev "${deps[@]}") > logs/configure-native.log 2>&1
cmake --build clone/build/native --target itchl3 -j "${JOBS:-4}" > logs/build-native.log 2>&1
echo "warnings: $(grep -c 'warning:' logs/build-native.log || true)"
[ -z "$(git -C clone status --porcelain)" ] || { echo "clone not clean after building" >&2; exit 1; }

# What -march=native expands to on this CPU (the options the compiler proper receives).
expanded=$(gcc -march=native -E -v - < /dev/null 2>&1)
grep -m1 cc1 <<< "$expanded" > logs/march-native.txt
lib=clone/build/native
zlib=$(find "$lib/_deps" -name 'libz*.a' | head -1)
[ -n "$zlib" ] || { echo "no zlib archive under $lib/_deps" >&2; exit 1; }
g++ -std=c++20 -O3 -march=native -DNDEBUG -Wall -Wextra -Iclone/include -I"$CODE" "$CODE/probe.cpp" \
  "$lib/libitchl3_tool.a" "$lib/libitchl3_study.a" "$lib/libitchl3_book.a" "$zlib" -o bin/probe \
  > logs/build-probe.log 2>&1 || { cat logs/build-probe.log >&2; exit 1; }
echo "probe warnings: $(grep -c 'warning:' logs/build-probe.log || true)"
bin/probe selftest
echo "== end $(date -u +%FT%TZ)"
