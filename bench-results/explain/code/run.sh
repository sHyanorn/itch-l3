#!/bin/bash
# Runs one job of bench-results/explain/PLAN.md in WSL, in the work directory that build.sh made:
# scripts/precheck.sh of the tag (PROTOCOL.md 6.6) with the Windows half that job.sh wrote, the
# machine record, then every run of `explain.py schedule JOB`, each pinned to vCPU 2 under
# /usr/bin/time, each recorded by `explain.py record`. An invalid run of rounds 1 to 10 is repeated
# at the end of its round, at most twice per configuration in the job (PROTOCOL.md 6.7). Before
# every run the slot marker file must exist; if it is gone the job stops (exit 5) and is run again
# whole, in a new directory, in a later slot.
# Usage: run.sh JOB WINDOWS_TXT
# Exit status: 0 done, 2 usage, 3 precheck failed (nothing ran), 4 no slot marker, 5 stopped.
set -euo pipefail
[ $# -eq 2 ] || { sed -n '2,10p' "$0" >&2; exit 2; }
JOB=$1 WINDOWS=$2
# WORK_DIR and PRECHECK are overridden only by the test on a synthetic file.
WORK=${WORK_DIR:-$(cd "$(dirname "$0")/.." && pwd)}
MARKER=${MARKER:?the slot marker file}
PRECHECK=${PRECHECK:-clone/scripts/precheck.sh}
CPU=2
cd "$WORK"
OUT=explain/$JOB
[ ! -e "$OUT/runs" ] || { echo "run.sh: $OUT already holds runs" >&2; exit 2; }
[ -e "$MARKER" ] || { echo "run.sh: no slot marker" >&2; exit 4; }
explain() { python3 -I code/explain.py "$@"; }

mkdir -p "$OUT"
n=1
while [ -e "$OUT/precheck-windows-$n.txt" ]; do n=$((n + 1)); done
tr -d '\r' < "$WINDOWS" > "$OUT/precheck-windows-$n.txt"
bash "$PRECHECK" "$OUT" "$OUT/precheck-windows-$n.txt" || exit 3
mkdir -p "$OUT/runs"
explain schedule "$JOB" > "$OUT/schedule.txt"
{
  echo "# Job $JOB started $(date -u +%FT%TZ)"
  echo "precheck: $PRECHECK"
  echo "clone: $(git -C clone rev-parse HEAD), clean: $([ -z "$(git -C clone status --porcelain)" ] && echo yes || echo no)"
  echo "pinned to vCPU $CPU"
  uname -srvmo
  gcc --version | head -1
  echo "gcc -march=native passes: $(cat logs/march-native.txt)"
  grep -m1 '^flags' /proc/cpuinfo
  echo "transparent_hugepage: $(cat /sys/kernel/mm/transparent_hugepage/enabled)"
  free -m
  for f in $(awk '{print $6}' "$OUT/schedule.txt" | sort -u); do sha256sum "$f"; done
  lscpu
} > "$OUT/machine.txt"

declare -A ATTEMPT RERUNS
FAILED=()
# Runs one line of the schedule once; returns 0 if the run is valid.
run() {
  local round=$1 name=$2 kind=$3 pf=$4 bin=$5; shift 5
  [ -e "$MARKER" ] || { echo "# slot marker gone before $round $name, $(date -u +%FT%TZ)" >> "$OUT/machine.txt"; exit 5; }
  local key="$round-$name"
  ATTEMPT[$key]=$(( ${ATTEMPT[$key]:-0} + 1 ))
  local out
  out="$OUT/runs/r$(printf %02d "$round")-$name-${ATTEMPT[$key]}.json"
  local pre=()
  [ "$pf" = 1 ] && pre=(env LD_PRELOAD=bin/prefault.so)
  local start status=0
  start=$(date -u +%FT%TZ)
  if [ "$kind" = probe ]; then
    taskset -c "$CPU" /usr/bin/time -o "$out.time" -f '%e %U %S %M %R %F %c %w' \
      "${pre[@]}" "$bin" "$@" < /dev/null > "$out" 2> "$out.stderr" || status=$?
  else
    taskset -c "$CPU" /usr/bin/time -o "$out.time" -f '%e %U %S %M %R %F %c %w' \
      "${pre[@]}" "$bin" bench "$@" --out "$out" < /dev/null 2> "$out.stderr" || status=$?
  fi
  explain record "$JOB" "$round" "$name" "${ATTEMPT[$key]}" "$out" "$status" "$start" \
    "$(date -u +%FT%TZ)" < /dev/null
}

end_of_round() {
  local line round name rest
  for line in "${FAILED[@]}"; do
    read -r round name rest <<< "$line"
    while [ "${RERUNS[$name]:-0}" -lt 2 ]; do
      RERUNS[$name]=$(( ${RERUNS[$name]:-0} + 1 ))
      # shellcheck disable=SC2086 # rest is words from schedule.txt
      if run "$round" "$name" $rest; then break; fi
    done
  done
  FAILED=()
}

current=0
while read -r round name rest; do
  if [ "$round" != "$current" ]; then
    [ "$current" -eq 0 ] || end_of_round
    current=$round
  fi
  # shellcheck disable=SC2086
  if ! run "$round" "$name" $rest && [ "$round" -gt 0 ] && [ "$round" -le 10 ]; then
    FAILED+=("$round $name $rest")
  fi
done < "$OUT/schedule.txt"
end_of_round
# The lines that itchbook itself appended for runs on the final file (PROTOCOL.md 1.5).
[ ! -e clone/bench-results/final/runs.jsonl ] || cp clone/bench-results/final/runs.jsonl explain/itchbook-runlog.jsonl
echo "# Job $JOB ended $(date -u +%FT%TZ)" >> "$OUT/machine.txt"
