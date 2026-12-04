#!/bin/bash
# Prepares the work directory of bench-results/v2-dev/PLAN.md in WSL: for each label a git clone
# at its commit, from a bundle of the branch with the tag protocol-freeze, built in the presets
# native and portable (target itchl3 only) from the pinned dependency sources already on this
# machine (no download), at nice 19 with 4 jobs; the inputs as links and the two correctness
# reports. Builds happen here only: a run on the main file appends to the clone's
# bench-results/final/runs.jsonl, after which the clone is no longer clean.
# Usage: build.sh BUNDLE LABEL=COMMIT..., from the work directory (the scripts of this directory
#        are in code/ beforehand; environment: DEPS, CMAKE_BIN, BX_FILE, MAIN_FILE, CHECKS, the
#        directory holding bx.check.json and main.check.json)
set -euo pipefail
[ $# -ge 2 ] || { sed -n '2,11p' "$0" >&2; exit 2; }
REPO=$1; shift
WORK=$PWD
DEPS=${DEPS:?the directory with the pinned sources of googletest, benchmark, zlib-ng and zlib}
export PATH=${CMAKE_BIN:?the bin directory of CMake 3.28 or later}:$PATH
mkdir -p "$WORK"/{check,clones,data,logs}
cp "${CHECKS:?}/bx.check.json" "$CHECKS/main.check.json" check/
ln -sfn "${BX_FILE:?the path of 20191230.BX_ITCH_50.gz}" data/20191230.BX_ITCH_50.gz
ln -sfn "${MAIN_FILE:?the path of 12302019.NASDAQ_ITCH50.gz}" data/12302019.NASDAQ_ITCH50.gz

for spec in "$@"; do
  label=${spec%%=*} commit=${spec#*=}
  c=clones/$label
  if [ ! -d "$c" ]; then
    git clone -q --no-checkout "$REPO" "$c"
    git -C "$c" fetch -q "$REPO" 'refs/tags/*:refs/tags/*'
  fi
  git -C "$c" checkout -q --detach "$commit"
  [ "$(git -C "$c" rev-parse HEAD)" = "$commit" ] || { echo "$c is not at $commit" >&2; exit 1; }
  [ -z "$(git -C "$c" status --porcelain)" ] || { echo "$c is not clean" >&2; exit 1; }
  git -C "$c" merge-base --is-ancestor protocol-freeze HEAD || { echo "$c lacks protocol-freeze" >&2; exit 1; }
  for preset in native portable; do
    echo "== $label $preset $(date -u +%FT%TZ)"
    (cd "$c" && nice -n 19 cmake --preset "$preset" -Wno-dev \
      -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST="$DEPS/googletest" \
      -DFETCHCONTENT_SOURCE_DIR_BENCHMARK="$DEPS/benchmark" \
      -DFETCHCONTENT_SOURCE_DIR_ZLIB-NG="$DEPS/zlib-ng" \
      -DFETCHCONTENT_SOURCE_DIR_ZLIB="$DEPS/zlib") > "logs/configure-$label-$preset.log" 2>&1
    nice -n 19 cmake --build "$c/build/$preset" --target itchl3 -j 4 > "logs/build-$label-$preset.log" 2>&1
    echo "warnings: $(grep -c 'warning:' "logs/build-$label-$preset.log" || true)"
  done
  [ -z "$(git -C "$c" status --porcelain)" ] || { echo "$c not clean after building" >&2; exit 1; }
  git -C "$c" show HEAD:bench-results/final/runs.jsonl | wc -l > "logs/runlog-lines-$label.txt"
done
# What -march=native expands to on this CPU (the options the compiler proper receives).
expanded=$(gcc -march=native -E -v - < /dev/null 2>&1)
grep -m1 cc1 <<< "$expanded" > logs/march-native.txt
echo "== end $(date -u +%FT%TZ)"
