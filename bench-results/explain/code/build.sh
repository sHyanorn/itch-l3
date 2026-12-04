#!/bin/bash
# Prepares the work directory of bench-results/explain/PLAN.md in WSL: a git clone at the tag
# protocol-freeze (416edac), the itchbook target built in one directory per flag set from the
# pinned dependency sources already on this machine (no download), at nice 19 with 4 jobs, then
# the prefault shim and the probe, the inputs as links and the two correctness reports. Builds
# happen here only: a run on the final file writes clone/bench-results/final/runs.jsonl, after
# which the tree is no longer clean and a rebuild would record that.
# Usage: build.sh REPO BRANCH_COMMIT, from the work directory (REPO: a git repository with the
#        tag; BRANCH_COMMIT: the commit whose bench-results/explain/code is used; environment:
#        DEPS, CMAKE_BIN, BX_FILE, FINAL_FILE, as the lines below say)
set -euo pipefail
[ $# -eq 2 ] || { sed -n '2,10p' "$0" >&2; exit 2; }
REPO=$1 CODE_COMMIT=$2
WORK=$PWD
DEPS=${DEPS:?the directory with the pinned sources of googletest, benchmark, zlib-ng and zlib}
TAG_COMMIT=416edacad1434192fbdb8d4df7802b4f96cafb02
export PATH=${CMAKE_BIN:?the bin directory of CMake 3.28 or later}:$PATH
mkdir -p "$WORK"/{bin,check,code,data,explain,logs}
cd "$WORK"

[ -d clone ] || git clone -q --no-checkout "$REPO" clone
git -C clone checkout -q --detach protocol-freeze
[ "$(git -C clone rev-parse HEAD)" = "$TAG_COMMIT" ] || { echo "clone is not at $TAG_COMMIT" >&2; exit 1; }
[ -z "$(git -C clone status --porcelain)" ] || { echo "clone is not clean" >&2; exit 1; }
[ ! -e clone/bench-results/final/runs.jsonl ] || { echo "clone already ran the final file" >&2; exit 1; }

git -C "$REPO" -c core.autocrlf=false archive "$CODE_COMMIT" bench-results/explain/code |
  tar -x --strip-components=3 -C code
git -C "$REPO" archive "$CODE_COMMIT" bench-results/dev-slot-1/slot.check.json | tar -x -O > check/bx.check.json
git -C "$REPO" archive "$CODE_COMMIT" bench-results/final/check.json | tar -x -O > check/final.check.json
ln -sfn "${BX_FILE:?the path of 20191230.BX_ITCH_50.gz}" data/20191230.BX_ITCH_50.gz
ln -sfn "${FINAL_FILE:?the path of 12302019.NASDAQ_ITCH50.gz}" data/12302019.NASDAQ_ITCH50.gz

build() {  # NAME PRESET [FLAGS]: FLAGS replace the preset's C and C++ release flags
  local name=$1 preset=$2 flags=${3:-}
  local extra=()
  [ -z "$flags" ] || extra=("-DCMAKE_C_FLAGS_RELEASE=$flags" "-DCMAKE_CXX_FLAGS_RELEASE=$flags")
  echo "== $name $(date -u +%FT%TZ)"
  (cd clone && nice -n 19 cmake --preset "$preset" -B "build/$name" -Wno-dev \
    -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=$DEPS/googletest \
    -DFETCHCONTENT_SOURCE_DIR_BENCHMARK=$DEPS/benchmark \
    -DFETCHCONTENT_SOURCE_DIR_ZLIB-NG=$DEPS/zlib-ng \
    -DFETCHCONTENT_SOURCE_DIR_ZLIB=$DEPS/zlib "${extra[@]}") > "logs/configure-$name.log" 2>&1
  nice -n 19 cmake --build "clone/build/$name" --target itchbook -j 4 > "logs/build-$name.log" 2>&1
  echo "warnings: $(grep -c 'warning:' "logs/build-$name.log" || true)"
}
build portable portable
build native native
build o2native portable "-O2 -march=native -DNDEBUG"
build o3 portable "-O3 -DNDEBUG"
build o2tune portable "-O2 -mtune=native -DNDEBUG"
build o2isa portable "-O2 -march=native -mtune=generic -DNDEBUG"
[ -z "$(git -C clone status --porcelain)" ] || { echo "clone not clean after building" >&2; exit 1; }

gcc -march=native -Q --help=target | grep -E '^ +-m(arch|tune)=' > logs/march-native.txt
nice -n 19 gcc -O2 -shared -fPIC -Wall -Wextra -o bin/prefault.so code/prefault.c
lib=clone/build/native
nice -n 19 g++ -std=c++20 -O3 -march=native -DNDEBUG -Wall -Wextra -Iclone/include code/probe.cpp \
  "$lib/libitchbook_core.a" "$(find "$lib/_deps" -name 'libz*.a' | head -1)" -o bin/probe
echo "== end $(date -u +%FT%TZ)"
