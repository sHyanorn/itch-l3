#!/bin/bash
# Windows half of one job of bench-results/explain/PLAN.md, run from Git Bash as one background
# task: scripts/precheck.ps1 (PROTOCOL.md 6.6; unchanged since the tag), then run.sh in WSL. A
# failed precheck is tried again after 5 minutes, at most three attempts; after the third the job
# runs nothing. Nothing starts unless the slot marker file exists.
# Usage: job.sh JOB
set -uo pipefail
[ $# -eq 1 ] || { sed -n '2,6p' "$0" >&2; exit 2; }
export MSYS_NO_PATHCONV=1  # Git Bash must pass the WSL paths below unchanged
JOB=$1
# Environment: MARKER and MARKER_WSL, the slot marker file as Git Bash and as WSL see it; PRE and
# PRE_WSL, a directory for the Windows prechecks, likewise; WORK_WSL, the work directory in WSL.
MARKER=${MARKER:?} MARKER_WSL=${MARKER_WSL:?} PRE=${PRE:?} PRE_WSL=${PRE_WSL:?} WORK_WSL=${WORK_WSL:?}
WT=$(cd "$(dirname "$0")/../../.." && pwd -W)
mkdir -p "$PRE"
for attempt in 1 2 3; do
  [ -e "$MARKER" ] || { echo "job.sh: no slot marker" >&2; exit 4; }
  win="$PRE/$JOB-$attempt.txt"
  pwsh -NoProfile -File "$WT/scripts/precheck.ps1" -Out "$win"
  echo "job.sh: Windows precheck exit $?, $(date -u +%FT%TZ)"
  status=0
  wsl.exe -d Ubuntu-24.04 -- env MARKER="$MARKER_WSL" bash "$WORK_WSL/code/run.sh" "$JOB" \
    "$PRE_WSL/$JOB-$attempt.txt" || status=$?
  echo "job.sh: run.sh exit $status, $(date -u +%FT%TZ)"
  [ "$status" -eq 3 ] || exit "$status"
  [ "$attempt" -eq 3 ] || sleep 300
done
exit 3
