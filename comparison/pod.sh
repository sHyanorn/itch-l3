#!/bin/bash
# The comparison of docs/COMPARE.md inside the comparison pod (section 7): run as root in a fresh
# container of the image ubuntu:24.04, detached from the connection that starts it. It uses nothing
# from the image beyond its base system: it installs what it needs. It takes no credential: the
# repositories and the files are public, and nothing secret appears in its arguments, its
# environment or its records. Each step leaves a marker in WORK/state, and a second call skips the
# steps that finished, so the script resumes after a dropped connection or a stop.
# Usage: bash pod.sh WORK   (WORK: an empty directory on the container disk)
# Steps: install the packages; clone the public repository at $COMPARE_REF (default the tag
# compare-v1); fetch and build the implementations and the drivers (comparison/fetch_build.sh);
# fetch the four files with scripts/fetch.sh in the order it requires, each checked against the
# SHA-256 in docs/DATA.md, and check the development BX file with itchl3; one slot on each file in
# that order (comparison/slot.sh with scripts/precheck_container.sh and no busy check); pack
# WORK/out into WORK/compare-pod.tar.gz after checking that it holds no market data; delete the
# data files. The last line it prints is "compare pod: done PACK SHA256".
# COMPARE_POD_TEST=1, the test of section 8: COMPARE_REF must name the commit to test; only the
# development BX file is fetched, and its slot runs a warm-up and one round; the pack is
# WORK/compare-pod-test.tar.gz and the last line "compare pod test: done PACK SHA256".
# To test this script outside a pod: COMPARE_POD_URL replaces the repository's URL,
# COMPARE_POD_NO_INSTALL=1 skips the installation, and in the test mode COMPARE_POD_DEV_FILE names a
# local copy of the development BX file to use in place of the download. COMPARE_POD_DRY=1 prints
# each step instead of running it.
set -euo pipefail
[ $# -eq 1 ] || { sed -n '2,22p' "$0" >&2; exit 2; }
mkdir -p "$1"
WORK=$(cd "$1" && pwd)
TEST=${COMPARE_POD_TEST:-0}
if [ "$TEST" = 1 ] && [ -z "${COMPARE_REF:-}" ]; then
  echo "the test mode needs COMPARE_REF, the commit to test" >&2
  exit 2
fi
REF=${COMPARE_REF:-compare-v1}
URL=${COMPARE_POD_URL:-https://github.com/sHyanorn/itch-l3.git}
REPO=$WORK/itch-l3
OUT=$WORK/out
DRY=${COMPARE_POD_DRY:-0}
export ITCH_DATA=$WORK/data ITCH_FINAL=$WORK/final ITCH_HELD_OUT=$WORK/held-out
mkdir -p "$WORK/state" "$OUT"
log() { echo "[$(date -u +%FT%TZ)] $*" | tee -a "$OUT/pod.log"; }

# step NAME COMMAND...: runs COMMAND once; a marker records that it finished.
step() {
  local name=$1
  shift
  if [ -e "$WORK/state/$name.done" ]; then
    log "$name: done before"
    return 0
  fi
  log "$name: start"
  if [ "$DRY" = 1 ]; then
    echo "  $*"
    return 0
  fi
  "$@"
  touch "$WORK/state/$name.done"
  log "$name: done"
}

# The build tools, git and curl for the sources and the files, python3 for the runner, procps
# for the process list of each slot's record, and CppTrader's published prerequisites
# binutils-dev and uuid-dev (its README.md:58-61).
PACKAGES=(build-essential cmake git curl ca-certificates python3 gzip util-linux procps
  binutils-dev uuid-dev)

packages() {
  if [ "${COMPARE_POD_NO_INSTALL:-0}" != 1 ]; then
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -q
    apt-get install -y -q --no-install-recommends "${PACKAGES[@]}"
  fi
  # Outside a pod, without the installation, the packages missing here are listed as such.
  dpkg-query -W "${PACKAGES[@]}" gcc g++ > "$OUT/packages.txt" 2>&1 ||
    [ "${COMPARE_POD_NO_INSTALL:-0}" = 1 ]
  # docs/COMPARE.md section 3: GCC 13.3.0, Ubuntu 24.04's compiler.
  local gcc
  gcc=$(gcc -dumpfullversion)
  [ "$gcc" = 13.3.0 ] || { echo "gcc $gcc, not 13.3.0" >&2; exit 1; }
  {
    echo "# pod $(date -u +%FT%TZ)"
    grep PRETTY_NAME /etc/os-release
    uname -srvmo
    nproc
    grep -E '^(MemTotal|SwapTotal):' /proc/meminfo
    for f in cpuset.cpus.effective cpu.max memory.max; do
      echo "$f: $(cat "/sys/fs/cgroup/$f" 2> /dev/null || echo unreadable)"
    done
    df -h "$WORK"
    lscpu
  } > "$OUT/pod.txt"
}

clone() {
  rm -rf "$REPO"
  git clone --quiet "$URL" "$REPO"
  git -C "$REPO" -c advice.detachedHead=false checkout --quiet "$REF"
  git -C "$REPO" rev-parse HEAD > "$OUT/commit.txt"
}

build() {
  (cd "$REPO" && bash comparison/fetch_build.sh "$WORK/ext")
  cp "$WORK/ext/build.txt" "$OUT/"
}

# The SHA-256 docs/DATA.md lists for a file (PROTOCOL.md version 2, section 10.1).
data_md_sha() {
  grep -F "| \`$1\` |" "$REPO/docs/DATA.md" | grep -oE '\b[0-9a-f]{64}\b' | head -1
}

# A fetched file whose SHA-256 is not DATA.md's is not used.
same_as_data_md() {
  local dir=$1 name=$2 want got
  want=$(data_md_sha "$name")
  got=$(sed -n 's/^sha256: //p' "$dir/$name.fetch.txt")
  if [ -z "$want" ] || [ "$want" != "$got" ]; then
    echo "$name: SHA-256 $got, DATA.md $want" >&2
    exit 1
  fi
  cp "$dir/$name.fetch.txt" "$OUT/"
}

development() {
  local name=20191230.BX_ITCH_50.gz
  if [ -n "${COMPARE_POD_DEV_FILE:-}" ]; then
    mkdir -p "$ITCH_DATA"
    ln -sf "$COMPARE_POD_DEV_FILE" "$ITCH_DATA/$name"
    local got
    got=$(sha256sum < "$ITCH_DATA/$name" | cut -d' ' -f1)
    [ "$got" = "$(data_md_sha "$name")" ] || { echo "$name: SHA-256 $got differs from DATA.md" >&2; exit 1; }
    echo "local copy, sha256: $got" > "$OUT/$name.local.txt"
  else
    bash scripts/fetch.sh development
    same_as_data_md "$ITCH_DATA" "$name"
  fi
  # scripts/fetch.sh final reads this check of the development file.
  build/native/itchl3 check "$ITCH_DATA/$name" --market B --out "$ITCH_DATA/20191230.BX_ITCH_50.check.json"
  grep -q '"completeness":"met"' "$ITCH_DATA/20191230.BX_ITCH_50.check.json"
}

fetch() {
  cd "$REPO"
  development
  [ "$TEST" = 1 ] && return 0
  bash scripts/fetch.sh final
  same_as_data_md "$ITCH_FINAL" 12302019.NASDAQ_ITCH50.gz
  bash scripts/fetch.sh held-out-bx
  same_as_data_md "$ITCH_HELD_OUT" 20200130.BX_ITCH_50.gz
  bash scripts/fetch.sh held-out-main
  same_as_data_md "$ITCH_HELD_OUT" 01302020.NASDAQ_ITCH50.gz
}

# PROTOCOL.md version 2 section 10.3: CPU 2 if the container may run on it, otherwise the
# second-lowest CPU it may run on, or the only one.
cpu() {
  python3 -c 'import os; c = sorted(os.sched_getaffinity(0)); print(2 if 2 in c else c[min(1, len(c) - 1)])'
}

# slot NAME FILE CHECK: one slot; a slot that started and did not end is summarised as it stands
# and not run again (docs/COMPARE.md section 6).
slot() {
  local dir=$OUT/$1
  cd "$REPO"
  if [ -e "$dir/runs" ]; then
    python3 -I comparison/slot.py summary "$dir" "$3"
    return 0
  fi
  local rounds=10
  [ "$TEST" = 0 ] || rounds=1
  PRECHECK=scripts/precheck_container.sh COMPARE_BUSY_CHECK=0 COMPARE_CPU=$(cpu) \
    COMPARE_ROUNDS=$rounds bash comparison/slot.sh "$dir" "$2" "$3" "$WORK/ext" /dev/null
}

PACK=$WORK/compare-pod.tar.gz
[ "$TEST" = 0 ] || PACK=$WORK/compare-pod-test.tar.gz

# Nothing in the pack may hold market data: no file named as a data file or a decompressed copy
# of one, and no file over 16 MiB (the largest a slot writes, a run's JSON, is a few KiB).
pack() {
  local bad
  bad=$(find "$OUT" -type f \( -name '*.gz' -o -name '*_ITCH50' -o -name '*_ITCH_50' -o -size +16M \))
  [ -z "$bad" ] || { echo "not packed, these files may hold data: $bad" >&2; exit 1; }
  tar -czf "$PACK" -C "$OUT" .
}

delete_data() { rm -rf "$ITCH_DATA" "$ITCH_FINAL" "$ITCH_HELD_OUT"; }

step packages packages
step clone clone
step build build
step fetch fetch
step slot-20191230 slot 20191230.BX "$ITCH_DATA/20191230.BX_ITCH_50.gz" \
  "$REPO/bench-results/dev-slot-1/slot.check.json"
if [ "$TEST" = 0 ]; then
  step slot-20200130 slot 20200130.BX "$ITCH_HELD_OUT/20200130.BX_ITCH_50.gz" \
    "$REPO/bench-results/held-out/bx/check.json"
  step slot-12302019 slot 12302019.NASDAQ "$ITCH_FINAL/12302019.NASDAQ_ITCH50.gz" \
    "$REPO/bench-results/final/check.json"
  step slot-01302020 slot 01302020.NASDAQ "$ITCH_HELD_OUT/01302020.NASDAQ_ITCH50.gz" \
    "$REPO/bench-results/held-out/main/check.json"
fi
step pack pack
step delete-data delete_data
if [ "$DRY" = 1 ]; then
  echo "compare pod: dry run"
  exit 0
fi
label="compare pod"
[ "$TEST" = 0 ] || label="compare pod test"
echo "$label: done $PACK $(sha256sum "$PACK" | cut -d' ' -f1)"
