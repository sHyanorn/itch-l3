#!/bin/bash
# Tests the whole chain of PLAN.md on a synthetic day (synth_day.py), before any timed run: the two
# correctness runs by the build the probe is linked against, then explain.py's run with 2 rounds
# and its summary. Uses the work directory that build.sh made; writes only to WORK-smoke beside
# it. The figures it produces mean nothing.
# Usage: smoke.sh ITCHL3, from the work directory (ITCHL3: the binary of the anchor, in the
#        build/native directory of its clone; environment: CPU, the vCPU to pin to, default 2)
set -euo pipefail
[ $# -eq 1 ] || { sed -n '2,7p' "$0" >&2; exit 2; }
ITCHL3=$1
WORK=$PWD
CODE=$(cd "$(dirname "$0")" && pwd)
S=$WORK-smoke
rm -rf "$S"
mkdir -p "$S"
cd "$S"
python3 -I "$CODE/synth_day.py" synth.NASDAQ_ITCH50.gz
"$WORK/clone/build/native/itchl3" check synth.NASDAQ_ITCH50.gz --market Q --out check.json > /dev/null
"$WORK/clone/build/native/itchl3" check synth.NASDAQ_ITCH50.gz --market Q --index paged --out check-paged.json > /dev/null
python3 -I "$CODE/explain.py" run out --file synth.NASDAQ_ITCH50.gz --check check.json --paged-check check-paged.json \
  --seed 1 --cpu "${CPU:-2}" --probe "$WORK/bin/probe" --itchl3 "$ITCHL3" --rounds 2 > run.log
python3 -I "$CODE/explain.py" summary out > /dev/null
python3 -I - out <<'PY'
import json, sys
out = sys.argv[1]
lines = [json.loads(l) for l in open(out + "/runs.jsonl")]
s = json.load(open(out + "/summary.json"))
bad = [l for l in lines if not l["valid"]]
print("runs:", len(lines), "invalid:", len(bad), bad[0]["reason"] if bad else "")
print("x2 valid rounds:", {k: v["valid_rounds"] for k, v in s["x2"]["configs"].items()})
print("x2 rise:", s["x2"]["rise"].get("exists"), "s:", s["x2"].get("s"))
print("x2 p50:", s["x2"]["p50"]["direction"], "pairs:", s["x2"]["p50"]["test"]["pairs"])
print("x1 D:", {k: v["count"] for k, v in s["x1"]["D"].items() if isinstance(v, dict) and "count" in v},
      "freed pages:", s["x1"]["freed_pages"])
print("anchor:", {k: v["valid_rounds"] for k, v in s["anchor"]["configs"].items()},
      s["anchor"].get("paged_per_thousand_of_open"))
sys.exit(1 if bad or len(lines) != 2 + 3 * 3 + 2 * 3 else 0)
PY
