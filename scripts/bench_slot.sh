#!/bin/bash
# The benchmark slots of the development file and of the final file (PROTOCOL.md sections 6.5 to
# 6.8, TASKS.md M5), of version 2 and of version 3.
# Usage: scripts/bench_slot.sh SLOT_DIR INPUT CHECK_JSON NATIVE PACKED ZLIB WINDOWS_TXT
#        scripts/bench_slot.sh final|v2 SLOT_DIR INPUT CHECK_JSON CLONE WINDOWS_TXT
#        scripts/bench_slot.sh v3 SLOT_DIR INPUT CHECK_JSON CLONE PAGED_CHECK_JSON
# Development file: NATIVE, PACKED and ZLIB are git clones of one commit, each built with the
# native preset: as is, with -DITCHL3_DECODE_PACKED=ON, and with -DITCHL3_INFLATE_LIB=zlib;
# clones at different commits are refused. Final file: CLONE is one git clone built with the
# portable and the native preset (build/portable and build/native). CHECK_JSON is the report of
# `itchl3 check` on INPUT from the native build. WINDOWS_TXT is what scripts/precheck.ps1 wrote
# just before. First scripts/precheck.sh (section 6.6): if it fails, the slot runs nothing and
# exits 3; SLOT_DIR then holds precheck.txt only, and a later call with the same SLOT_DIR appends
# its attempt there. Then writes SLOT_DIR/machine.txt, build.json (what each run's build must
# report), runs/ with every run's JSON and stderr, runs.jsonl listing every attempt and its
# validity, schedule.txt, the microbenchmarks' JSON (development file only) and summary.json.
# Every run is pinned with taskset to vCPU 2 (section 6.5). $PRECHECK replaces
# scripts/precheck.sh in tests; machine.txt names the precheck that ran. v2 runs the final file's
# list as PROTOCOL.md version 2 section 6 says, pinned to vCPU $ITCHL3_CPU (default 2); on the
# container of its section 10, PRECHECK=scripts/precheck_container.sh, ITCHL3_BUSY_CHECK=0 and
# WINDOWS_TXT /dev/null. v3 runs the list of PROTOCOL.md version 3 section 6 on a container, in
# the order that $ITCHL3_SEED gives (required), with scripts/precheck_container.sh unless
# $PRECHECK names another: PAGED_CHECK_JSON is the report of `itchl3 check --index paged` on
# INPUT; SLOT_DIR/i1.json holds its comparison with CHECK_JSON, and the two configurations with
# the paged index run only if it says met (a file that does not exist: not run). Beside every
# run's JSON, FILE.host holds the control group's count of throttled periods before and after the
# run ($CGROUP_DIR/cpu.stat, default /sys/fs/cgroup; "none" if it shows no count) and the load
# average before it.
set -euo pipefail
usage() { sed -n '2,28p' "$0" >&2; exit 2; }
declare -A CLONE BIN
if [ "${1:-}" = final ] || [ "${1:-}" = v2 ] || [ "${1:-}" = v3 ]; then
  [ $# -eq 6 ] || usage
  KIND=("$1") SLOT=$2 INPUT=$3 CHECK=$4 WINDOWS=$6
  NAMES=(portable native)
  CLONE=([portable]=$5 [native]=$5)
  BIN=([portable]=$5/build/portable/itchl3 [native]=$5/build/native/itchl3)
else
  [ $# -eq 7 ] || usage
  KIND=() SLOT=$1 INPUT=$2 CHECK=$3 WINDOWS=$7
  NAMES=(native packed zlib)
  CLONE=([native]=$4 [packed]=$5 [zlib]=$6)
  BIN=([native]=$4/build/native/itchl3 [packed]=$5/build/native/itchl3 [zlib]=$6/build/native/itchl3)
fi
CPU=2
if [ "${KIND[*]}" = v2 ] || [ "${KIND[*]}" = v3 ]; then CPU=${ITCHL3_CPU:-2}; fi
HERE=$(cd "$(dirname "$0")" && pwd)
if [ "${KIND[*]}" = v3 ]; then
  PAGED_CHECK=$WINDOWS WINDOWS=/dev/null
  PRECHECK=${PRECHECK:-$HERE/precheck_container.sh}
  [[ ${ITCHL3_SEED:-} =~ ^[0-9]+$ ]] || { echo "bench_slot.sh: v3 needs ITCHL3_SEED, a whole number" >&2; exit 2; }
  unset ITCHL3_PEAK_PAGES
fi
PRECHECK=${PRECHECK:-$HERE/precheck.sh}
TOOLS=$(cd "$HERE/../tools" && pwd)
summary() { python3 -I "$TOOLS/bench_summary.py" "$@"; }

[ ! -e "$SLOT/runs" ] || { echo "bench_slot.sh: $SLOT already holds runs" >&2; exit 2; }
for b in "${NAMES[@]}"; do
  [ -x "${BIN[$b]}" ] || { echo "bench_slot.sh: no build ${BIN[$b]}" >&2; exit 2; }
done
COMMIT=$(git -C "${CLONE[${NAMES[0]}]}" rev-parse HEAD)
for b in "${NAMES[@]:1}"; do
  at=$(git -C "${CLONE[$b]}" rev-parse HEAD)
  [ "$at" = "$COMMIT" ] || { echo "bench_slot.sh: $b is at $at, ${NAMES[0]} at $COMMIT" >&2; exit 2; }
done
bash "$PRECHECK" "$SLOT" "$WINDOWS" || exit 3
mkdir -p "$SLOT/runs"
if [ "${KIND[*]}" = v3 ]; then
  if [ ! -e "$PAGED_CHECK" ]; then
    echo '{"i1": "not run"}' > "$SLOT/i1.json"
  elif summary i1 "$CHECK" "$PAGED_CHECK" > "$SLOT/i1.json"; then
    ITCHL3_PEAK_PAGES=$(python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1]))["peak_index_pages"])' "$SLOT/i1.json")
    export ITCHL3_PEAK_PAGES
  fi
  cat "$SLOT/i1.json"
fi
summary build "$SLOT" "$COMMIT" "${KIND[@]}"

{
  echo "# Benchmark slot $(date -u +%FT%TZ)"
  echo "precheck: $PRECHECK"
  for b in "${NAMES[@]}"; do
    echo "$b: ${CLONE[$b]} at $COMMIT"
  done
  echo "pinned to vCPU $CPU"
  [ "${KIND[*]}" != v3 ] || echo "seed $ITCHL3_SEED, paged index peak pages: ${ITCHL3_PEAK_PAGES:-not run}"
  uname -srvmo
  head -1 <<< "$(gcc --version)"  # not a pipe: head leaves early, and pipefail would fail the slot
  grep -m1 '^flags' /proc/cpuinfo
  sha256sum "$INPUT"
  lscpu
} > "$SLOT/machine.txt"

summary schedule "$CHECK" "${KIND[@]}" > "$SLOT/schedule.txt"

# The control group's count of throttled periods, or "none" (cgroup v2, then v1).
throttled() {
  local dir=${CGROUP_DIR:-/sys/fs/cgroup} f n
  for f in "$dir/cpu.stat" "$dir/cpu/cpu.stat"; do
    n=$(awk '$1 == "nr_throttled" { print $2 }' "$f" 2>/dev/null) || continue
    if [ -n "$n" ]; then echo "$n"; return; fi
  done
  echo none
}

declare -A RERUNS ATTEMPT
# Runs one configuration once; returns 0 if the run is valid (PROTOCOL.md 6.7).
run() {
  local round=$1 name=$2 build=$3; shift 3
  local key="$round-$name"
  ATTEMPT[$key]=$(( ${ATTEMPT[$key]:-0} + 1 ))
  local out
  out="$SLOT/runs/r$(printf %02d "$round")-$name-${ATTEMPT[$key]}.json"
  local status=0
  if [ "${KIND[*]}" = v3 ]; then
    { echo "nr_throttled_before $(throttled)"; echo "loadavg_1m $(cut -d' ' -f1 /proc/loadavg)"; } > "$out.host"
  fi
  taskset -c "$CPU" "${BIN[$build]}" bench "$INPUT" "$@" --out "$out" \
    < /dev/null 2> "$out.stderr" || status=$?
  [ "${KIND[*]}" != v3 ] || echo "nr_throttled_after $(throttled)" >> "$out.host"
  summary record "$SLOT" "$CHECK" "$round" "$name" "${ATTEMPT[$key]}" "$out" "$status" < /dev/null
}

# An invalid run is repeated at the end of its round, at most twice per configuration in the slot.
end_of_round() {
  local round=$1 line name build args
  for line in "${FAILED[@]}"; do
    read -r name build args <<< "$line"
    while [ "${RERUNS[$name]:-0}" -lt 2 ]; do
      RERUNS[$name]=$(( ${RERUNS[$name]:-0} + 1 ))
      # shellcheck disable=SC2086 # args are words from schedule.txt
      if run "$round" "$name" "$build" $args; then break; fi
    done
  done
  FAILED=()
}

FAILED=()
current=0
while read -r round name build args; do
  if [ "$round" != "$current" ]; then
    [ "$current" -eq 0 ] || end_of_round "$current"
    FAILED=()
    current=$round
  fi
  # shellcheck disable=SC2086
  if ! run "$round" "$name" "$build" $args && [ "$round" -gt 0 ]; then
    FAILED+=("$name $build $args")
  fi
done < "$SLOT/schedule.txt"
end_of_round "$current"

# Microbenchmarks (section 6.8), reported beside the slot and choosing nothing.
micro() {
  local build=$1; shift
  local status=0
  taskset -c "$CPU" "$(dirname "${BIN[$build]}")/itchl3_micro" --benchmark_repetitions=10 \
    --benchmark_enable_random_interleaving=true --benchmark_out="$SLOT/micro-$build.json" \
    --benchmark_out_format=json "$@" < /dev/null > "$SLOT/micro-$build.txt" 2>&1 || status=$?
  echo "micro $build: exit $status" | tee -a "$SLOT/machine.txt"
}
if [ ${#KIND[@]} -eq 0 ]; then
  micro native
  micro packed --benchmark_filter=BM_Decode
fi

summary summary "$SLOT" "$CHECK"
echo "# Slot ended $(date -u +%FT%TZ)" >> "$SLOT/machine.txt"
