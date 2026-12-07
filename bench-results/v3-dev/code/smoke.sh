#!/bin/bash
# Tests the whole chain of one slot of PLAN.md on a synthetic file (tools/synth_a1.py), before any
# timed run: every job of the slot through run.sh, with a fake slot marker and a precheck that
# always passes, then the summary. Uses the builds that build.sh made; writes only to WORK-smoke
# beside the work directory. The figures it produces mean nothing.
# Usage: smoke.sh SLOT, from the work directory
set -euo pipefail
SLOT=$1
WORK=$PWD
S=$WORK-smoke
rm -rf "$S"
mkdir -p "$S"/{check,data,logs}
cd "$S"
ln -s "$WORK/clones" clones
cp -r "$WORK/code" code
[ ! -d "$WORK/probe" ] || cp -r "$WORK/probe" probe
cp "$WORK"/logs/march-native.txt "$WORK"/logs/runlog-lines-*.txt logs/
FIRST=$(ls -d clones/*/ | head -1)
python3 -I "${FIRST}tools/synth_a1.py" synth.gz
"${FIRST}build/native/itchl3" check synth.gz --market B --out check/bx.check.json > /dev/null || true
cp check/bx.check.json check/main.check.json
ln -s ../synth.gz data/20191230.BX_ITCH_50.gz
ln -s ../synth.gz data/12302019.NASDAQ_ITCH50.gz
touch MARKER
printf '#!/bin/bash\necho "smoke precheck: pass" >> "$1/precheck.txt"\n' > ok.sh
echo "utc: none" > windows.txt
export WORK_DIR=$S MARKER=$S/MARKER PRECHECK=$S/ok.sh V3_COMMIT=$(git -C clones/v3 rev-parse HEAD)
for job in $(python3 -I -c "import sys; sys.path.insert(0, 'code'); import v3dev; print(' '.join(v3dev.SLOTS['$SLOT']))"); do
  nice -n 19 bash code/run.sh "$SLOT" "$job" windows.txt > "logs/$job.log" 2>&1 || { echo "$job: exit $?"; tail -5 "logs/$job.log"; }
  echo "$job: $(grep -c . "$SLOT/runs.jsonl") lines, $(grep -c '"valid": false' "$SLOT/runs.jsonl" || true) invalid"
done
python3 -I code/v3dev.py summary "$SLOT"
python3 -I - "$SLOT" <<'PY'
import json, sys
s = json.load(open(sys.argv[1] + "/summary.json"))
print("configs:", {k: (v["valid_rounds"], v["figures"]) for k, v in s["configs"].items()})
print("rule:", json.dumps(s.get("rule"))[:900])
bad = [json.loads(l) for l in open(sys.argv[1] + "/runs.jsonl") if not json.loads(l)["valid"]]
print("invalid:", len(bad), bad[0]["reason"] if bad else "")
PY
