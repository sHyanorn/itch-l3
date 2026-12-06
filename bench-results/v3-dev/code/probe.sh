#!/bin/bash
# Runs itchl3_ref_probe (PLAN.md, step 1) from a clean clone's native build: on the synthetic day of
# probe_synth.py, checked against its counts by hand, then on BX and on the main file, each under
# /usr/bin/time. Writes probe/ in the current directory.
# Usage: probe.sh CLONE DATA_DIR
set -euo pipefail
[ $# -eq 2 ] || { sed -n '2,5p' "$0" >&2; exit 2; }
C=$1 DATA=$2
P=$C/build/native/itchl3_ref_probe
mkdir -p probe && cd probe
python3 "$C/bench-results/v3-dev/code/probe_synth.py" write synth.gz
nice -n 19 "$P" synth.gz --out synth.json
python3 "$C/bench-results/v3-dev/code/probe_synth.py" check synth.json
for f in 20191230.BX_ITCH_50.gz 12302019.NASDAQ_ITCH50.gz; do
  echo "== $f $(date -u +%FT%TZ)"
  nice -n 19 /usr/bin/time -v "$P" "$DATA/$f" --out "$f.json" 2> "$f.time"
done
echo "== end $(date -u +%FT%TZ)"
