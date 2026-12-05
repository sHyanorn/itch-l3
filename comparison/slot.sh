#!/bin/bash
# One slot of docs/COMPARE.md: every entry on one file and one machine (section 6).
# Usage: comparison/slot.sh SLOT_DIR FILE CHECK_JSON EXT_DIR WINDOWS_TXT   (from the root of a clone)
# First the preconditions: scripts/precheck.sh SLOT_DIR WINDOWS_TXT (PROTOCOL.md version 2 section
# 6.6), or the script $PRECHECK names: scripts/precheck_container.sh on the pod, which records and
# does not judge. If they fail, the slot runs nothing and exits 3. Then SLOT_DIR/machine.txt, and
# comparison/slot.py run with the programs that comparison/fetch_build.sh EXT_DIR built, pinned to CPU
# $COMPARE_CPU (default 2), with the check of the other CPUs' busy time unless
# COMPARE_BUSY_CHECK=0, and with $COMPARE_ROUNDS rounds (default 10; fewer only in a test, section
# 8). The lines itchl3 appends to the run logs of this tree during the slot are copied to
# SLOT_DIR/itchl3-runlog.jsonl.
set -euo pipefail
[ $# -eq 5 ] || { sed -n '2,11p' "$0" >&2; exit 2; }
SLOT=$1 FILE=$2 CHECK=$3 EXT=$4 WINDOWS=$5
REPO=$(pwd)
PRECHECK=${PRECHECK:-$REPO/scripts/precheck.sh}
CPU=${COMPARE_CPU:-2}
[ -f "$REPO/comparison/slot.py" ] || { echo "slot.sh: run from the root of the repository" >&2; exit 2; }
[ ! -e "$SLOT/runs" ] || { echo "slot.sh: $SLOT already holds runs" >&2; exit 2; }
bash "$PRECHECK" "$SLOT" "$WINDOWS" || exit 3

LOGS=("$REPO/bench-results/final/runs.jsonl" "$REPO/bench-results/held-out/runs.jsonl")
declare -A BEFORE
for log in "${LOGS[@]}"; do
  BEFORE[$log]=0
  [ ! -f "$log" ] || BEFORE[$log]=$(wc -l < "$log")
done
{
  echo "# Comparison slot $(date -u +%FT%TZ)"
  echo "precheck: $PRECHECK"
  echo "repository: $(git -C "$REPO" rev-parse HEAD), $(git -C "$REPO" status --porcelain | wc -l) changed paths"
  echo "pinned to CPU $CPU"
  cat "$EXT/build.txt"
  uname -srvmo
  gcc --version | head -1
  cmake --version | head -1
  grep -m1 '^flags' /proc/cpuinfo
  grep -E '^(MemTotal|SwapTotal):' /proc/meminfo
  sha256sum "$FILE"
  lscpu
} > "$SLOT/machine.txt"

busy=()
[ "${COMPARE_BUSY_CHECK:-1}" != 0 ] || busy=(--no-busy-check)
python3 -I "$REPO/comparison/slot.py" run "$SLOT" "$FILE" "$CHECK" "$EXT/bin" "$REPO/build/native/itchl3" \
  --cpu "$CPU" --rounds "${COMPARE_ROUNDS:-10}" "${busy[@]}"
for log in "${LOGS[@]}"; do
  [ ! -f "$log" ] || tail -n +$((BEFORE[$log] + 1)) "$log" >> "$SLOT/itchl3-runlog.jsonl"
done
echo "# Slot ended $(date -u +%FT%TZ)" >> "$SLOT/machine.txt"
