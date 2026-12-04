#!/bin/bash
# Runs jobs of one slot of PLAN.md one after the other with job.sh, in the order given. A job
# whose precheck failed three times is tried again once after 10 minutes; a job stopped because
# the slot marker file is gone ends the slot.
# Usage: slot.sh SLOT JOB...
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
SLOT=$1; shift
for job in "$@"; do
  for try in 1 2; do
    bash "$HERE/job.sh" "$SLOT" "$job"
    status=$?
    echo "slot.sh: $job try $try exit $status, $(date -u +%FT%TZ)"
    [ "$status" -eq 3 ] && [ "$try" -eq 1 ] && { sleep 600; continue; }
    break
  done
  case $status in
    4 | 5) exit "$status" ;;
  esac
done
