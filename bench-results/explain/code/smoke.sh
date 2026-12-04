#!/bin/bash
# Tests the whole chain of PLAN.md on a synthetic file (tools/synth_a1.py of the tag), before any
# run on real data: every job of explain.py through run.sh, with a fake slot marker and a precheck
# that always passes, then the summary. Uses the binaries that build.sh made; writes only to
# WORK-smoke beside the work directory. The figures it produces mean nothing.
# Usage: smoke.sh, from the work directory
set -euo pipefail
WORK=$PWD  # the work directory that build.sh made
S=$WORK-smoke
rm -rf "$S"
mkdir -p "$S"/{check,data,explain,logs}
cd "$S"
ln -s "$WORK/clone" clone
ln -s "$WORK/bin" bin
cp -r "$WORK/code" code
cp "$WORK/logs/march-native.txt" logs/
python3 -I clone/tools/synth_a1.py synth.gz
clone/build/native/itchbook check synth.gz --market B --out check/bx.check.json || true
cp check/bx.check.json check/final.check.json
ln -s ../synth.gz data/20191230.BX_ITCH_50.gz
ln -s ../synth.gz data/12302019.NASDAQ_ITCH50.gz
touch MARKER
printf '#!/bin/bash\necho "smoke precheck: pass" >> "$1/precheck.txt"\n' > ok.sh
echo "utc: none" > windows.txt
export WORK_DIR=$S MARKER=$S/MARKER PRECHECK=$S/ok.sh
for job in probe final-latency final-handler final-decode bx; do
  nice -n 19 bash code/run.sh "$job" windows.txt > "logs/$job.log" 2>&1 || { echo "$job: exit $?"; tail -5 "logs/$job.log"; }
  echo "$job: $(grep -c . explain/runs.jsonl) lines, $(grep -c '"valid": false' explain/runs.jsonl || true) invalid"
done
python3 -I code/explain.py summary
python3 -I - <<'EOF'
import json
s = json.load(open("explain/summary.json"))
print("e1:", json.dumps(s["e1"])[:300])
print("e3_bx verdict:", s["e3_bx"].get("verdict"), "e3_final verdict:", s["e3_final"].get("verdict"))
print("e2c p99_99:", json.dumps(s.get("e2c", {}).get("p99_99_ns")))
print("once:", sorted(s["once"]))
p = s["once"]["probe/probe-final-p1924078"][0]["probe"]
print("probe keys:", sorted(p)[:12], "events:", len(p["system_events"]))
for e in open("explain/runs.jsonl"):
    j = json.loads(e)
    if not j["valid"]:
        print("invalid:", j["job"], j["config"], j["round"], j["reason"])
        break
EOF
grep -h prefault explain/final-latency/runs/*-pf-*.stderr | head -2
