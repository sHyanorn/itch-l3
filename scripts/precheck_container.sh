#!/bin/bash
# The record that stands in for the preconditions of a benchmark slot on the Linux container
# (PROTOCOL.md version 2, section 10.3): the container shares its host, whose load and CPU use it
# can neither see apart from its own nor exclude, so nothing is checked. Appends the time, uptime,
# load average, the control group's CPUs, CPU quota and memory limit, the size of /dev/shm and the
# list of processes to SLOT_DIR/precheck.txt, and passes.
# Usage: scripts/precheck_container.sh SLOT_DIR WINDOWS_TXT   (WINDOWS_TXT is not read)
set -euo pipefail
[ $# -eq 2 ] || { sed -n '2,7p' "$0" >&2; exit 2; }
SLOT=$1
mkdir -p "$SLOT"
cg=/sys/fs/cgroup
{
  echo "# container record $(date -u +%FT%TZ)"
  echo "uptime: $(cat /proc/uptime)"
  echo "loadavg: $(cat /proc/loadavg)"
  for f in cpuset.cpus.effective cpu.max memory.max; do
    echo "$f: $(cat "$cg/$f" 2>/dev/null || echo unreadable)"
  done
  echo "affinity: $(taskset -pc $$ | sed 's/.*: //')"
  df -B1 /dev/shm | tail -1
  ps -eo pid,ni,pcpu,etimes,args
} >> "$SLOT/precheck.txt"
