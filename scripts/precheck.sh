#!/bin/bash
# The preconditions of a benchmark slot (PROTOCOL.md section 6.6), in WSL: the 1-minute load
# average below 0.50, compared in hundredths, read after WSL has been up for at least 300 s (a
# younger load average covers less than a minute and boot work may still be running), and the
# result of scripts/precheck.ps1, written on Windows at most 3 minutes before and not after.
# Appends the attempt, with WSL's list of processes, to SLOT_DIR/precheck.txt; every attempt of a
# slot stays there.
# Usage: scripts/precheck.sh SLOT_DIR WINDOWS_TXT
# Exit status: 0 every check passes, 1 one fails, 2 usage. $PRECHECK_PROC replaces /proc in tests.
set -euo pipefail
[ $# -eq 2 ] || { sed -n '2,9p' "$0" >&2; exit 2; }
SLOT=$1 WINDOWS=$2
PROC=${PRECHECK_PROC:-/proc}
mkdir -p "$SLOT"
now=$(date -u +%s)

read -r up _ < "$PROC/uptime"
uptime_s=${up%%.*}
uptime_ok=0; [ "$uptime_s" -ge 300 ] && uptime_ok=1

read -r load _ < "$PROC/loadavg"
whole=${load%%.*} fraction=${load#*.}
load_hundredths=$(( 10#$whole * 100 + 10#${fraction:0:2} ))
load_ok=0; [ "$load_hundredths" -lt 50 ] && load_ok=1

windows_ok=0 windows_note="missing"
if [ -r "$WINDOWS" ]; then
  written=$(tr -d '\r' < "$WINDOWS" | sed -n 's/^utc: //p')
  age=$(( now - $(date -u -d "${written:-@0}" +%s 2>/dev/null || echo 0) ))
  if [ -z "$written" ]; then
    windows_note="no utc line"
  elif [ "$age" -lt 0 ]; then
    windows_note="written $(( -age )) s after this check"
  elif [ "$age" -gt 180 ]; then
    windows_note="written $age s ago, more than 180 s"
  elif grep -qx 'result: PASS' <<< "$(tr -d '\r' < "$WINDOWS")"; then
    windows_ok=1 windows_note="PASS, written $age s ago"
  else
    windows_note="FAIL, written $age s ago"
  fi
fi

result=FAIL; [ $uptime_ok -eq 1 ] && [ $load_ok -eq 1 ] && [ $windows_ok -eq 1 ] && result=PASS
{
  echo "# precheck $(date -u -d "@$now" +%FT%TZ)"
  echo "wsl uptime: $uptime_s s (pass at 300 or more)"
  echo "wsl load average 1 min: $load ($load_hundredths hundredths; pass below 50)"
  echo "windows: $windows_note"
  [ -r "$WINDOWS" ] && tr -d '\r' < "$WINDOWS" | sed 's/^/  /'
  echo "result: $result"
  echo "## processes"
  ps -eo pid,ppid,stat,pcpu,etimes,comm
  echo
} >> "$SLOT/precheck.txt"
echo "precheck: $result (uptime $uptime_s s, load $load, windows $windows_note)"
[ "$result" = PASS ]
