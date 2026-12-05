#!/bin/bash
# The comparison of docs/COMPARE.md on the two main-market files, inside the comparison pod
# (section 7): run as root in a fresh Ubuntu 24.04 container, detached from the connection that
# starts it. Each step leaves a marker in WORK/state, and a second call skips the steps that
# finished, so the script resumes after a dropped connection or a stop.
# Usage: bash pod.sh WORK   (WORK: an empty directory on the container disk, 30 GB or more)
# Steps: install the packages; clone the public repository at $COMPARE_REF (default the tag
# compare-v1); fetch and build the implementations and the drivers (comparison/fetch_build.sh); fetch
# the four files with scripts/fetch.sh in the order it requires, each checked against the SHA-256 in
# docs/DATA.md; one slot on 12302019.NASDAQ_ITCH50.gz, then one on 01302020.NASDAQ_ITCH50.gz
# (comparison/slot.sh with scripts/precheck_container.sh, no busy check); pack WORK/out into
# WORK/compare-pod.tar.gz after checking that it holds no market data; delete the data files.
# The last line it prints is "compare pod: done PACK SHA256". With COMPARE_POD_DRY=1 it prints each
# step instead of running it.
set -euo pipefail
[ $# -eq 1 ] || { sed -n '2,13p' "$0" >&2; exit 2; }
mkdir -p "$1"
WORK=$(cd "$1" && pwd)
REF=${COMPARE_REF:-compare-v1}
URL=https://github.com/sHyanorn/itch-l3.git
REPO=$WORK/itch-l3
OUT=$WORK/out
DRY=${COMPARE_POD_DRY:-0}
export ITCH_DATA=$WORK/data ITCH_FINAL=$WORK/final ITCH_HELD_OUT=$WORK/held-out
mkdir -p "$WORK/state" "$OUT"
log() { echo "[$(date -u +%FT%TZ)] $*" | tee -a "$OUT/pod.log"; }

# step NAME COMMAND...: runs COMMAND once; a marker records that it finished.
step() {
  local name=$1; shift
  if [ -e "$WORK/state/$name.done" ]; then log "$name: done before"; return 0; fi
  log "$name: start"
  if [ "$DRY" = 1 ]; then echo "  $*"; return 0; fi
  "$@"
  touch "$WORK/state/$name.done"
  log "$name: done"
}

packages() {
  export DEBIAN_FRONTEND=noninteractive
  apt-get update -q
  apt-get install -y -q --no-install-recommends build-essential cmake git curl ca-certificates \
    python3 gzip util-linux
  dpkg-query -W build-essential cmake git curl gcc g++ python3 gzip util-linux > "$OUT/packages.txt"
  # docs/COMPARE.md section 3: GCC 13.3.0, Ubuntu 24.04's compiler, on both machines.
  [ "$(gcc -dumpfullversion)" = 13.3.0 ] || { echo "gcc $(gcc -dumpfullversion), not 13.3.0" >&2; exit 1; }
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

build() { (cd "$REPO" && bash comparison/fetch_build.sh "$WORK/ext") && cp "$WORK/ext/build.txt" "$OUT/"; }

# The SHA-256 of a fetched file must be the one docs/DATA.md lists for it (PROTOCOL.md version 2,
# section 10.1).
same_as_data_md() {
  local dir=$1 name=$2 want got
  want=$(grep -F "| \`$name\` |" "$REPO/docs/DATA.md" | grep -oE '\b[0-9a-f]{64}\b' | head -1)
  got=$(sed -n 's/^sha256: //p' "$dir/$name.fetch.txt")
  [ -n "$want" ] && [ "$want" = "$got" ] || { echo "$name: SHA-256 $got, DATA.md $want" >&2; exit 1; }
  cp "$dir/$name.fetch.txt" "$OUT/"
}

fetch() {
  cd "$REPO"
  bash scripts/fetch.sh development
  same_as_data_md "$ITCH_DATA" 20191230.BX_ITCH_50.gz
  # scripts/fetch.sh final reads this check of the development file.
  build/native/itchl3 check "$ITCH_DATA/20191230.BX_ITCH_50.gz" --market B \
    --out "$ITCH_DATA/20191230.BX_ITCH_50.check.json"
  bash scripts/fetch.sh final
  same_as_data_md "$ITCH_FINAL" 12302019.NASDAQ_ITCH50.gz
  bash scripts/fetch.sh held-out-bx
  same_as_data_md "$ITCH_HELD_OUT" 20200130.BX_ITCH_50.gz
  bash scripts/fetch.sh held-out-main
  same_as_data_md "$ITCH_HELD_OUT" 01302020.NASDAQ_ITCH50.gz
  rm -f "$ITCH_DATA/20191230.BX_ITCH_50.gz" "$ITCH_HELD_OUT/20200130.BX_ITCH_50.gz"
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
  PRECHECK=scripts/precheck_container.sh COMPARE_BUSY_CHECK=0 COMPARE_CPU=$(cpu) \
    bash comparison/slot.sh "$dir" "$2" "$3" "$WORK/ext" /dev/null
}

# Nothing in the pack may hold market data: no file named as a data file or a decompressed copy
# of one, and no file over 16 MiB (the largest a slot writes, a run's JSON, is a few KiB).
pack() {
  local bad
  bad=$(find "$OUT" -type f \( -name '*.gz' -o -name '*_ITCH50' -o -name '*_ITCH_50' -o -size +16M \))
  [ -z "$bad" ] || { echo "not packed, these files may hold data: $bad" >&2; exit 1; }
  tar -czf "$WORK/compare-pod.tar.gz" -C "$OUT" .
}

delete_data() { rm -rf "$ITCH_DATA" "$ITCH_FINAL" "$ITCH_HELD_OUT"; }

step packages packages
step clone clone
step build build
step fetch fetch
step slot-12302019 slot 12302019.NASDAQ "$ITCH_FINAL/12302019.NASDAQ_ITCH50.gz" \
  "$REPO/bench-results/final/check.json"
step slot-01302020 slot 01302020.NASDAQ "$ITCH_HELD_OUT/01302020.NASDAQ_ITCH50.gz" \
  "$REPO/bench-results/held-out/main/check.json"
step pack pack
step delete-data delete_data
if [ "$DRY" = 1 ]; then echo "compare pod: dry run"; exit 0; fi
echo "compare pod: done $WORK/compare-pod.tar.gz $(sha256sum "$WORK/compare-pod.tar.gz" | cut -d' ' -f1)"
