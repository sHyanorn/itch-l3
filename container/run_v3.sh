#!/bin/bash
# The jobs of PROTOCOL.md version 3 on a rented pod (its section 10), each on one fresh Ubuntu
# 24.04 pod, as root, started by container/pod_start.sh from a clone of the public repository at
# the commit to run. Every job checks the machine and picks the benchmark CPU by the rule of
# version 3 section 10.3 (`container/run.sh cpu`), installs the packages below (GCC 13.3.0 and
# CMake 3.28.3 required), builds, fetches its files itself with scripts/fetch.sh and writes what
# is published under $WORK/out, at the path the records take in the repository:
#   p1  the pipeline of version 3 on the development BX file: `itchl3 check` with both indexes
#       and their agreement (I1), R-b with both references reading the copy without frames of
#       type O; and the .done files of the days $DONE_FORMAT_NAMES names, never the held-out
#       file's, for what such a file holds. Records: bench-results/v3-pipeline.
#   w1  bench-results/v3-explain/PLAN.md on the development main file, with the seed $SEED.
#       Records: bench-results/v3-explain/pod-$POD.
#   h   the held-out file of 2025-11-28: fetch, `itchl3 check` with both indexes, I1, R-b.
#       Records: bench-results/held-out-v3, or bench-results/held-out-v3/h-2 on the second pod H
#       (POD=2; version 3 section 1.6 allows no third). The tree must contain the tag protocol-v3.
#   w2  the slot of version 3 section 6 on the held-out file, with the seed $SEED. Records:
#       bench-results/held-out-v3/pod-$POD. The file's SHA-256 must be $EXPECT_SHA256, the one
#       job h recorded.
# Usage: [POD=1|2|3] [SEED=N] bash container/run_v3.sh p1|w1|h|w2
# The last line, also written to $WORK/result.txt, starts with "itch-l3 pod JOB: done" or
# "itch-l3 pod JOB: stopped". Step lines also go to file descriptor 3 where it is open. A job is
# not resumed: a pod that fails is read and deleted.
#
# The rows of R-b, the decompressed copy and the files never leave the pod (DATA.md): the rows'
# SHA-256, sizes and line counts are recorded and the rows deleted. A check report is about
# 2.5 MB; beside each, FILE.core.json holds it without its per-symbol lists, and the report's
# SHA-256 stands in container/logpack.py's manifest.
#
# Before its first download every job measures how fast the pod gets the start of the development
# file, and downloads nothing if its files would not arrive before the hard limit (step speed); for
# jobs h and w2, before the hard limit less the seconds of their later steps and the read window.
#
# Environment: WORK (default /work); POD_TYPE, POD_PRICE and POD_DC for the record; HARD_LIMIT_S
# and POD_BEGIN_S, the pod's hard limit and the second it started, as container/pod_start.sh
# exports them, for the record and for the step speed; ROUNDS for
# job w1 (default 10); DONE_FORMAT_NAMES for job p1 (default: three days of November and December
# 2025); DRY_RUN=1 prints the commands without running them. Tests on a computer
# without a pod: TEST_FILE=<local .gz> stands in for the job's file and skips the root check, the
# packages, the downloads and the expected counts, and with TEST_SPEED=1 still runs the step
# speed; REFS=<directory scripts/references.sh filled> skips the references' installation.
set -eEuo pipefail
umask 022

HERE=$(cd "$(dirname "$0")" && pwd)
CLONE=$(cd "$HERE/.." && pwd)
WORK=${WORK:-/work}
DRY=${DRY_RUN:-}
TEST=${TEST_FILE:-}
STATE=$WORK/state
REFS=${REFS:-}
X=$WORK/x
export ITCH_DATA=$WORK/data/development ITCH_FINAL=$WORK/data/final ITCH_HELD_OUT_V3=$WORK/data/held-out-v3
BX=$ITCH_DATA/20191230.BX_ITCH_50.gz
MAIN=$ITCH_FINAL/12302019.NASDAQ_ITCH50.gz
HELD_OUT=$ITCH_HELD_OUT_V3/S112825-v50.txt.gz
INDEX_PAGES=1048576  # version 3 section 5.4: the pages of the paged index in the second check

JOB=${1:-}
usage() {
  awk 'NR > 1 && !/^#/ { exit } NR > 1' "$0" >&2
  exit 2
}
[ $# -eq 1 ] || usage
numbered() {
  [[ ${POD:-} =~ ^[123]$ ]] || { echo "run_v3.sh: job $JOB needs POD, 1 to 3" >&2; exit 2; }
  [[ ${SEED:-} =~ ^[0-9]+$ ]] || { echo "run_v3.sh: job $JOB needs SEED, a whole number" >&2; exit 2; }
}
PRESETS=(native)
EXTRA_PACKAGES=()
# FETCH_BYTES: the bytes of the files the job downloads (DATA.md), for the step speed.
# AFTER_S, jobs h and w2: the longest that the job's steps after its download take, by the times
# that the pods of p1 and w1 recorded and, for what they did not run, the pod of 2026-12-05
# (version 3 section 10.1): the requests of the .done and the .md5sum file, the hashes, the two
# runs of itchl3 check, then R-b (h) or the slot (w2). The step speed keeps these seconds and the
# read window free before the hard limit, so that a job that downloads still ends a whole window
# before it. From the same times section 10.1 sets the hard limits: 14,400 s for pod H and
# 16,367 s for a timing pod.
AFTER_S=
READ_WINDOW_S=3600  # version 3 section 10.1; WINDOW_S is not read here
case $JOB in
  p1) DIR=bench-results/v3-pipeline NEED_GB=15 INPUT=$BX FETCH_BYTES=390561039 EXTRA_PACKAGES=(python3.12-venv) ;;
  w1) numbered; DIR=bench-results/v3-explain/pod-$POD NEED_GB=15 INPUT=$MAIN FETCH_BYTES=$((390561039 + 3524013057)) ;;
  h)
    [[ ${POD:-1} =~ ^[12]$ ]] || { echo "run_v3.sh: job h takes POD 1 or 2" >&2; exit 2; }
    DIR=bench-results/held-out-v3 NEED_GB=40 INPUT=$HELD_OUT FETCH_BYTES=4735308661 EXTRA_PACKAGES=(python3.12-venv)
    AFTER_S=2502
    [ "${POD:-1}" = 1 ] || DIR=$DIR/h-2
    ;;
  w2)
    numbered
    DIR=bench-results/held-out-v3/pod-$POD NEED_GB=15 INPUT=$HELD_OUT FETCH_BYTES=4735308661 PRESETS=(portable native)
    AFTER_S=12270
    ;;
  *) usage ;;
esac
OUT=$WORK/out/$DIR
[ -z "$TEST" ] || INPUT=$TEST

# As container/run.sh: the packages are not pinned, the compiler and CMake must be the versions
# of version 2 section 6.1, and every installed version is recorded.
PACKAGES=(gcc-13 g++-13 gcc g++ make cmake git curl ca-certificates python3 procps)
declare -A UPSTREAM=([gcc-13]=13.3.0 [g++-13]=13.3.0 [cmake]=3.28.3)

# SHA-256 of the development files (DATA.md). The counts are those of the committed reports:
# bench-results/container/dev-bx/check.json and bench-results/final/check.json; the peak of index
# pages and the rows of R-b on the BX file are in bench-results/v3-dev/verify/v3.json.
declare -A SHA=(
  [20191230.BX_ITCH_50.gz]=b7a56dafeaa8300308e24828b21f5595909b0fff3b5182b5c2f160917f76302f
  [12302019.NASDAQ_ITCH50.gz]=ef03df46a27e6bda4dead017f84c2e3979df7211f02c7868b51d53fceb99c689
)
MAIN_PEAK_PAGES=262674
BX_RB_ROWS=2029579

STEP=start
BEGIN_S=${POD_BEGIN_S:-}
[[ $BEGIN_S =~ ^[0-9]+$ ]] || BEGIN_S=$(date +%s)
now() { date -u +%FT%TZ; }
note() {
  echo "$(now) $*"
  [ -n "$DRY" ] && return
  echo "$(now) $*" >> "$OUT/steps.txt"
  { echo "$(now) $JOB: $*" >&3; } 2> /dev/null || true
}
finish() {
  echo "itch-l3 pod $JOB: $*"
  [ -n "$DRY" ] || echo "itch-l3 pod $JOB: $*" > "$WORK/result.txt"
}
fail() {
  trap - ERR
  note "$STEP: $*"
  leave || true
  finish "stopped at $STEP: $*"
  exit 1
}
trap 'fail "command failed with status $? at line $LINENO: $BASH_COMMAND"' ERR

# x runs a command, or prints it under DRY_RUN; xo does the same with stdout to a file; chk runs
# a command that must succeed, naming what it checks.
x() {
  echo "+ $*"
  [ -n "$DRY" ] || "$@"
}
xo() {
  local file=$1; shift
  echo "+ $* > $file"
  [ -n "$DRY" ] || "$@" > "$file"
}
chk() {
  local what=$1; shift
  echo "+ check: $what"
  [ -n "$DRY" ] || "$@" || fail "not so: $what"
}
py() { python3 -I "$@"; }

step() {
  local name=$1; shift
  STEP=$name
  note "$name: start"
  "$@"
  note "$name: done"
}

# The control group's count of throttled periods, or "none" (cgroup v2, then v1).
throttled() {
  local dir=${CGROUP_DIR:-/sys/fs/cgroup} f n
  for f in "$dir/cpu.stat" "$dir/cpu/cpu.stat"; do
    n=$(awk '$1 == "nr_throttled" { print $2 }' "$f" 2> /dev/null) || continue
    if [ -n "$n" ]; then echo "$n"; return; fi
  done
  echo none
}

preflight() {
  [ -n "$TEST$DRY" ] || [ "$(id -u)" = 0 ] || fail "not root"
  grep -qx 'VERSION_ID="24.04"' /etc/os-release || fail "not Ubuntu 24.04"
  local flags f affinity cpus free stat cg=${CGROUP_DIR:-/sys/fs/cgroup}
  flags=$(grep -m1 '^flags' /proc/cpuinfo)
  for f in constant_tsc nonstop_tsc; do
    grep -qw "$f" <<< "$flags" || fail "no $f in /proc/cpuinfo; itchl3 bench would refuse every run"
  done
  # The rule of version 3 section 10.3 on the control group's list of CPUs: cgroup v2's file,
  # else cgroup v1's, else this process's affinity.
  local list source rule
  if [ -r "$cg/cpuset.cpus.effective" ]; then
    source=$cg/cpuset.cpus.effective
  elif [ -r "$cg/cpuset/cpuset.effective_cpus" ]; then
    source=$cg/cpuset/cpuset.effective_cpus
  else
    source=affinity
  fi
  affinity=$(taskset -pc $$ | sed 's/.*: //')
  rule=$(mktemp -d)
  if [ "$source" = affinity ]; then
    echo "$affinity" > "$rule/cpuset.cpus.effective"
  else
    cp "$source" "$rule/cpuset.cpus.effective"
  fi
  list=$(tr -d '[:space:]' < "$rule/cpuset.cpus.effective")
  CPU=$(CGROUP_DIR=$rule bash "$HERE/run.sh" cpu 2>&1) || fail "CPU rule on $source: $CPU"
  rm -rf "$rule"
  # The whole list first, then the search: grep -q leaves at its first match, and a writer that
  # still had CPUs to write would die of SIGPIPE and fail the pipeline (pipefail).
  cpus=$(tr ',' '\n' <<< "$affinity" | while IFS=- read -r a b; do seq "$a" "${b:-$a}"; done)
  grep -qx "$CPU" <<< "$cpus" || fail "CPU $CPU is outside this process's affinity $affinity"
  [ -z "$DRY" ] || { echo "+ check: benchmark CPU $CPU in the affinity $affinity, $NEED_GB GB free in $WORK"; return 0; }
  free=$(df -B1 --output=avail "$WORK" | tail -1 | tr -d ' ')
  [ -n "$TEST" ] || [ "$free" -ge $((NEED_GB * 1000000000)) ] || fail "$free bytes free in $WORK; the job needs $NEED_GB GB"
  echo "$CPU" > "$STATE/cpu"
  stat=$(cat "$cg/cpu.stat" 2> /dev/null || cat "$cg/cpu/cpu.stat" 2> /dev/null || true)  # cgroup v2, then v1
  {
    echo "# Pod $(now), job $JOB"
    echo "pod: ${POD:-1}; seed: ${SEED:-none}"
    echo "pod id: ${RUNPOD_POD_ID:-not given}"
    echo "pod type: ${POD_TYPE:-not given}; data centre: ${POD_DC:-${RUNPOD_DC_ID:-not given}}"
    echo "hourly price, USD: ${POD_PRICE:-not given}"
    echo "hard limit, s: ${HARD_LIMIT_S:-not given}; read window, s: ${WINDOW_S:-not given}"
    grep -m1 '^model name' /proc/cpuinfo
    grep '^PRETTY_NAME=' /etc/os-release
    uname -srvmo
    echo "nproc: $(nproc)"
    for f in cpuset.cpus.effective cpu.max memory.max; do
      echo "$f: $(cat "$cg/$f" 2> /dev/null || echo unreadable)"
    done
    echo "cpu.stat: $([ -n "$stat" ] && tr '\n' ';' <<< "$stat" || echo unreadable)"
    echo "count of throttled periods: $(throttled)"
    echo "loadavg: $(cat /proc/loadavg)"
    echo "transparent huge pages: $(cat /sys/kernel/mm/transparent_hugepage/enabled 2> /dev/null || echo unreadable)"
    echo "affinity: $affinity"
    echo "benchmark CPU (version 3 section 10.3): $CPU, from the list $list of $source"
    echo "free bytes in $WORK: $free"
  } > "$OUT/pod.txt"
}

upstream_of() {
  local v=${1#*:}
  echo "${v%-*}"
}

packages() {
  if [ -n "$TEST" ]; then
    note "packages: not installed in a test (TEST_FILE)"
    return
  fi
  export DEBIAN_FRONTEND=noninteractive
  x apt-get update -q
  local p v
  for p in "${!UPSTREAM[@]}"; do
    if [ -n "$DRY" ]; then
      echo "+ check: apt's candidate for $p is upstream version ${UPSTREAM[$p]}"
      continue
    fi
    v=$(apt-cache policy "$p" | awk '/Candidate:/ {print $2}')
    [ "$(upstream_of "$v")" = "${UPSTREAM[$p]}" ] || fail "apt offers $p at '$v'; ${UPSTREAM[$p]} is required"
  done
  x apt-get install -y -q --no-install-recommends "${PACKAGES[@]}" "${EXTRA_PACKAGES[@]}"
  [ -z "$DRY" ] || return 0
  dpkg-query -W -f='${Package} ${Version}\n' "${PACKAGES[@]}" "${EXTRA_PACKAGES[@]}" > "$OUT/packages.txt"
  for p in "${!UPSTREAM[@]}"; do
    v=$(dpkg-query -W -f='${Version}' "$p")
    [ "$(upstream_of "$v")" = "${UPSTREAM[$p]}" ] || fail "$p $v is installed; ${UPSTREAM[$p]} is required"
  done
}

# The clone that container/pod_start.sh made: at $COMMIT if that is set, with the tags the guard
# reads, and for the held-out file with the tag protocol-v3 among its ancestors.
tree() {
  [ -z "$DRY" ] || { echo "+ check: $CLONE is at ${COMMIT:-its commit} with the tags of the protocol"; return 0; }
  local head tag
  head=$(git -C "$CLONE" rev-parse HEAD)
  [ -z "${COMMIT:-}" ] || [ "$head" = "$COMMIT" ] || fail "the clone is at $head, not at $COMMIT"
  for tag in protocol-freeze protocol-v2; do
    git -C "$CLONE" rev-parse -q --verify "refs/tags/$tag" > /dev/null || fail "no tag $tag"
  done
  if [ -z "$TEST" ] && { [ "$JOB" = h ] || [ "$JOB" = w2 ]; }; then
    git -C "$CLONE" merge-base --is-ancestor protocol-v3 HEAD 2> /dev/null ||
      fail "the tree lacks the tag protocol-v3; the held-out file is not fetched before it"
  fi
  echo "clone: $head, $(git -C "$CLONE" status --porcelain | wc -l) changed files" >> "$OUT/pod.txt"
}

build() {
  local p
  for p in "${PRESETS[@]}"; do
    if [ -n "$TEST" ] && [ -x "build/$p/itchl3" ]; then
      note "build: build/$p of this tree is used in a test (TEST_FILE)"
      continue
    fi
    x cmake --preset "$p"
    x cmake --build --preset "$p"
    [ -n "$DRY" ] || [ -x "build/$p/itchl3" ] || fail "no build/$p/itchl3"
  done
  # The guard needs a build from a clean tree (version 1 section 1.4).
  [ -n "$DRY$TEST" ] || [ -z "$(git -C "$CLONE" status --porcelain)" ] || fail "the clone's tree is not clean after the build"
  xo "$OUT/machine_check.txt" bash scripts/machine_check.sh build/native
}

# The clone at 024fd7b and the probe of bench-results/v3-explain, in $X.
build_probe() {
  if [ -n "$TEST" ] && [ -x "$X/bin/probe" ]; then
    note "build-probe: $X/bin/probe is used in a test (TEST_FILE)"
    return
  fi
  x mkdir -p "$X"
  x env -C "$X" DEPS="$CLONE/build/native/_deps" bash "$CLONE/bench-results/v3-explain/code/build.sh" "$CLONE"
  [ -n "$DRY" ] || cp "$X/logs/march-native.txt" "$OUT/march-native.txt"
}

references() {
  if [ -n "$REFS" ]; then
    note "references: $REFS is used"
    return
  fi
  REFS=$WORK/refs
  xo "$OUT/references.txt" bash scripts/references.sh "$REFS"
}

# Before a job's first download: how fast this pod gets the start of the development file
# (scripts/fetch.sh speed), and whether the job's files would arrive at that rate in the seconds
# left before the pod's hard limit, less AFTER_S and the read window for jobs h and w2, and less
# the seconds of the measurement itself. If not, or if no rate was measured, nothing is downloaded
# and the job stops here. The seconds left count from the pod's start (POD_BEGIN_S, by
# container/pod_start.sh), else from this script's; without a hard limit the rate is only recorded.
speed() {
  local status=0 rate need why record=$ITCH_DATA/speed/speed.fetch.txt args=("$FETCH_BYTES") left="no hard limit"
  local keep=0 free
  if [ -n "$TEST" ] && [ -z "${TEST_SPEED:-}" ]; then
    note "speed: not measured in a test (TEST_FILE)"
    return
  fi
  if [ -n "$AFTER_S" ]; then
    keep=$((AFTER_S + READ_WINDOW_S))
    note "speed: $keep s are kept before the hard limit, $AFTER_S s for the steps after the downloads and $READ_WINDOW_S s for the read window"
  fi
  if [[ ${HARD_LIMIT_S:-} =~ ^[0-9]+$ ]]; then
    left=$((HARD_LIMIT_S - ($(date +%s) - BEGIN_S)))
    [ "$left" -ge 0 ] || left=0
    free=$((left - keep))
    [ "$free" -ge 0 ] || free=0
    args+=("$free")
    left="$left s left before the hard limit"
    [ "$keep" = 0 ] || left+=", $keep s of them kept"
  fi
  x bash scripts/fetch.sh speed "${args[@]}" || status=$?
  [ -z "$DRY" ] || return 0
  mkdir -p "$OUT/fetch"
  [ ! -e "$record" ] || cp "$record" "$OUT/fetch/"
  rate=$(sed -n 's/^bytes_per_second: //p' "$record" 2> /dev/null || true)
  need=$(sed -n 's/^downloads_seconds: //p' "$record" 2> /dev/null || true)
  why=$(sed -n 's/^measured: no, //p' "$record" 2> /dev/null || true)
  case $status in
    0) note "speed: $rate bytes per second; the downloads of $FETCH_BYTES bytes: about $need s; $left" ;;
    3) fail "at $rate bytes per second the downloads of $FETCH_BYTES bytes would take about $need s; $left; nothing is downloaded" ;;
    1) fail "no download speed was measured: ${why:-scripts/fetch.sh speed left no reason}; nothing is downloaded" ;;
    *) fail "scripts/fetch.sh speed ended with status $status; nothing is downloaded" ;;
  esac
}

# One file by scripts/fetch.sh; its SHA-256 must be the one given (DATA.md, or job h's record).
# What the script recorded leaves the pod whether it passed or stopped: the file's record, the
# record of the .done file beside the held-out file, and the record of a stop.
fetch() {
  local what=$1 path=$2 sha=$3 status=0 f
  if [ -n "$TEST" ]; then
    note "fetch-$what: not fetched in a test (TEST_FILE)"
    return
  fi
  x bash scripts/fetch.sh "$what" || status=$?
  [ -z "$DRY" ] || { echo "+ check: sha256 in $path.fetch.txt is ${sha:-recorded}"; return 0; }
  mkdir -p "$OUT/fetch"
  for f in "$path.fetch.txt" "$path.fetch-failed.txt" "${path%.gz}.done.fetch.txt"; do
    [ ! -e "$f" ] || cp "$f" "$OUT/fetch/"
  done
  [ "$status" = 0 ] || fail "scripts/fetch.sh $what ended with status $status"
  [ -z "$sha" ] || grep -qx "sha256: $sha" "$path.fetch.txt" ||
    fail "$(basename "$path"): $(grep '^sha256:' "$path.fetch.txt"), expected $sha; the file is not used"
}

# The .done files of other days than the held-out file's, read for what such a file holds
# (version 3 section 3); scripts/fetch.sh refuses the held-out file's own here. An answer other
# than 200 is recorded and the job goes on.
done_format() {
  local name status
  if [ -n "$TEST" ]; then
    note "done-format: not fetched in a test (TEST_FILE)"
    return
  fi
  for name in ${DONE_FORMAT_NAMES:-S120825-v50.txt.done S112625-v50.txt.done S120125-v50.txt.done}; do
    status=0
    x bash scripts/fetch.sh done-format "$name" || status=$?
    [ -n "$DRY" ] || note "done-format $name: status $status"
  done
  [ -z "$DRY" ] || return 0
  mkdir -p "$OUT/fetch"
  for name in "$ITCH_DATA"/done-format/*.fetch.txt; do
    [ ! -e "$name" ] || cp "$name" "$OUT/fetch/"
  done
}

# The development BX file comes first: scripts/fetch.sh gives the final file only after it.
fetch_bx() {
  fetch development "$BX" "${SHA[20191230.BX_ITCH_50.gz]}"
}
check_bx_for_fetch() {
  [ -z "$TEST" ] || return 0
  x build/native/itchl3 check "$BX" --out "$ITCH_DATA/20191230.BX_ITCH_50.check.json"
}

# The report without its per-symbol lists.
core_report() {
  [ -z "$DRY" ] || { echo "+ write ${1%.json}.core.json, the report without its per-symbol lists"; return 0; }
  py - "$1" "${1%.json}.core.json" << 'EOF'
import json, sys
report = json.load(open(sys.argv[1]))
def trim(value):
    if isinstance(value, dict):
        return {k: trim(v) for k, v in value.items()}
    if isinstance(value, list) and len(value) > 64:
        return {"entries_left_out": len(value)}
    return value
with open(sys.argv[2], "w") as f:
    json.dump(trim(report), f, indent=1)
    f.write("\n")
EOF
}

# The correctness run and the run with the paged index, by BINARY from its clone DIR, and their
# agreement (I1). A run that fails is recorded and the job goes on: what it means is the reader's.
# A correctness run that ends with status 4, completeness not met, does not end the job either
# (version 3 section 1.6).
checks() {
  local dir=$1 bin=$2 status; shift 2
  local paged=("$@")
  status=0
  echo "+ (cd $dir && $bin check $INPUT --out $OUT/check.json)"
  [ -n "$DRY" ] || (cd "$dir" && "$bin" check "$INPUT" --out "$OUT/check.json" 2> "$OUT/check.stderr") || status=$?
  note "check: status $status"
  [ -z "$DRY" ] && [ ! -s "$OUT/check.json" ] || core_report "$OUT/check.json"
  [ "$status" = 0 ] || [ "$status" = 4 ] || fail "the correctness run ended with status $status"
  status=0
  echo "+ (cd $dir && $bin check $INPUT --index paged ${paged[*]} --out $OUT/check-paged.json)"
  [ -n "$DRY" ] || (cd "$dir" && "$bin" check "$INPUT" --index paged "${paged[@]}" --out "$OUT/check-paged.json" \
    2> "$OUT/check-paged.stderr") || status=$?
  note "check with the paged index: status $status"
  [ -z "$DRY" ] && [ ! -s "$OUT/check-paged.json" ] || core_report "$OUT/check-paged.json"
  [ -z "$DRY" ] || { echo "+ tools/bench_summary.py i1 > $OUT/i1.json"; return 0; }
  if [ -e "$OUT/check-paged.json" ]; then
    py tools/bench_summary.py i1 "$OUT/check.json" "$OUT/check-paged.json" > "$OUT/i1.json" || true
  else
    echo '{"i1": "not run"}' > "$OUT/i1.json"
  fi
  note "i1: $(cat "$OUT/i1.json")"
}

# The report agrees with a committed report of the same file in its count, peak and digests.
same_as_committed() {
  chk "$OUT/check.json has the messages, the peak of live orders and the digests of $1" py - "$OUT/check.json" "$1" << 'EOF'
import json, sys
here, committed = (json.load(open(p)) for p in sys.argv[1:3])
key = lambda r: (r["completeness"], r["messages"], r["r_a"]["peak_live_orders"], r["r_a"]["digests"])
sys.exit(key(here) != key(committed) or here["completeness"] != "met")
EOF
}
i1_met() {
  chk "I1 is met${1:+ with $1 index pages at the peak}" py -c '
import json, sys
i1 = json.load(open(sys.argv[1]))
sys.exit(i1.get("i1") != "met" or (len(sys.argv) > 2 and i1["peak_index_pages"] != int(sys.argv[2])))' "$OUT/i1.json" "$@"
}

# R-b as version 3 section 5 says: this book's rows of the ranked symbols from the file, both
# references' from the copy without frames of type O. The rows stay in $WORK/rows until their
# hashes are recorded.
rb() {
  local rows=$WORK/rows symbols status
  [ -n "$DRY" ] && symbols=SYMBOLS || symbols=$(py -c '
import json, sys
print(",".join(c["symbol"] for c in json.load(open(sys.argv[1]))["ranking"]["compared"]))' "$OUT/check.json")
  x mkdir -p "$OUT/rb" "$rows"
  xo "$OUT/rb/dump.json" build/native/itchl3 dump "$INPUT" --symbols "$symbols" --out "$rows/ours"
  # A reference that ends with status 1 did not complete a run: tools/compare.py reports the
  # symbols it concerns as "not run" with the reason (version 3 section 5.1) and the job goes on.
  # Any other status is a run that did not start (the guard, the arguments). MeatPy's standard
  # error can quote a message, so it stays with the rows; only the class of its last line is noted.
  local err=/dev/null class
  [ -n "$DRY" ] || err=$rows/meatpy-stderr.txt
  status=0
  # shellcheck disable=SC2086 # the symbols are words
  x bash scripts/martinobdl.sh --drop-o build/native/itchl3 "$REFS/martinobdl/bin/BookConstructor" "$INPUT" \
    "$rows/martinobdl" ${symbols//,/ } || status=$?
  note "martinobdl.sh: status $status"
  [ "$status" -le 1 ] || fail "scripts/martinobdl.sh ended with status $status"
  status=0
  x "$REFS/venv/bin/python" tools/meatpy_dump.py "$INPUT" --symbols "$symbols" --out "$rows/meatpy" \
    --copy "$rows/martinobdl/raw.itch" 2> "$err" || status=$?
  class=$(tail -n 1 "$err" | grep -oE '^[A-Za-z_][A-Za-z0-9_.]*(Error|Exception)\b' || true)
  note "meatpy_dump.py: status $status${class:+, $class}"
  [ "$status" -le 1 ] || fail "tools/meatpy_dump.py ended with status $status"
  # shellcheck disable=SC2086
  x py tools/compare.py --check "$OUT/check.json" --dump "$OUT/rb/dump.json" --ours "$rows/ours" \
    --martinobdl "$rows/martinobdl" --meatpy "$rows/meatpy" --out "$OUT/rb/summary.json" \
    --details "$rows/details.txt" --drop-report "$rows/martinobdl/inflate-drop.json" ${symbols//,/ }
  [ -z "$DRY" ] || { echo "+ record the rows' hashes in $OUT/rb/rows.txt and delete $rows"; return 0; }
  local f
  for f in martinobdl/martinobdl-runs.jsonl martinobdl/inflate-drop.json meatpy/meatpy-runs.jsonl; do
    [ ! -s "$rows/$f" ] || cp "$rows/$f" "$OUT/rb/"
  done
  {
    echo "# SHA-256, bytes, lines and name of every file of the comparison, deleted after this list"
    find "$rows" -type f | LC_ALL=C sort | while read -r f; do
      case $f in
        */raw.itch | */intermediate.itch) lines=- ;;
        *) lines=$(wc -l < "$f") ;;
      esac
      echo "$(sha256sum "$f" | cut -d' ' -f1) $(stat -c %s "$f") $lines ${f#"$rows"/}"
    done
  } > "$OUT/rb/rows.txt"
  rm -rf "$rows"
  note "r_b: $(py -c '
import json, sys
s = json.load(open(sys.argv[1]))
rows = sum(x["rows"] for x in s["symbols"])
print(s["r_b"] + "; r_a " + s["r_a"]["status"] + f"; rows {rows}, agreeing " + str(sum(x["agree"] for x in s["symbols"])))' "$OUT/rb/summary.json")"
}
rb_is() {
  chk "R-a and R-b are met with $1 rows, all agreeing" py -c '
import json, sys
s = json.load(open(sys.argv[1]))
rows = [sum(x[k] for x in s["symbols"]) for k in ("rows", "agree")]
sys.exit(s["r_b"] != "met" or s["r_a"]["status"] != "met" or rows != [int(sys.argv[2])] * 2)' "$OUT/rb/summary.json" "$1"
}

# Stops before a slot if a process's arguments look like a credential, as the slot records the
# list of processes (container/proc_scan.py). The text of container/pod_start.sh, the argument of
# the pod's first process, is public and is left out. Prints no value.
scan_processes() {
  [ -z "$DRY" ] || { echo "+ check: no process argument holds a credential"; return 0; }
  local found
  found=$(py container/proc_scan.py --public container/pod_start.sh 2>&1) || fail "$found"
}

explain() {
  local code=bench-results/v3-explain/code/explain.py
  scan_processes
  x py "$code" run "$OUT" --file "$INPUT" --check "$OUT/check.json" --paged-check "$OUT/check-paged.json" \
    --seed "$SEED" --cpu "$CPU" --probe "$X/bin/probe" --itchl3 "$CLONE/build/native/itchl3" \
    --rounds "${ROUNDS:-10}"
  xo /dev/null py "$code" summary "$OUT"
}

slot() {
  scan_processes
  x env ITCHL3_SEED="$SEED" ITCHL3_CPU="$CPU" ITCHL3_BUSY_CHECK=0 \
    bash scripts/bench_slot.sh v3 "$OUT/slot-1" "$INPUT" "$OUT/check.json" "$CLONE" "$OUT/check-paged.json"
}

# The lines a clone's run log gained here (version 1 section 1.5; version 3 section 1.5).
collect() {
  local from=$1 rel=$2 to=$3
  [ -z "$DRY" ] || { echo "+ copy the new lines of $from/$rel to $to"; return 0; }
  [ -e "$from/$rel" ] || return 0
  local skip
  # A log the commit does not hold has no line to skip.
  skip=$({ git -C "$from" show "HEAD:$rel" 2> /dev/null || true; } | wc -l)
  tail -n "+$((skip + 1))" "$from/$rel" > "$to"
  [ -s "$to" ] || rm -f "$to"
}

# What leaves the pod of the clones' run logs, whether the job ends or stops.
leave() {
  case $JOB in
    w1)
      collect "$X/clone" bench-results/final/runs.jsonl "$OUT/itchl3-runlog-024fd7b.jsonl"
      collect "$CLONE" bench-results/final/runs.jsonl "$OUT/itchl3-runlog.jsonl"
      ;;
    h | w2) collect "$CLONE" bench-results/held-out-v3/runs.jsonl "$OUT/runs.jsonl" ;;
  esac
}

[ -z "$DRY" ] || echo "# DRY_RUN: commands are printed, not run"
if [ -z "$DRY" ]; then
  [ ! -e "$OUT" ] || { echo "run_v3.sh: $OUT exists; a job is not run twice" >&2; exit 1; }
  mkdir -p "$STATE" "$OUT"
  rm -f "$WORK/result.txt"
fi
cd "$CLONE"
CPU=
step preflight preflight
step packages packages
# Every job but h scans here: a pod whose start trips the scan stops in its first minutes, not
# after its downloads, and p1 shows it for the pods that follow. Job h records no such list.
[ "$JOB" = h ] || step scan scan_processes
step tree tree
step build build
case $JOB in
  p1)
    step references references
    step speed speed
    step fetch-development fetch_bx
    step done-format done_format
    step check checks "$CLONE" build/native/itchl3 --index-pages "$INDEX_PAGES"
    [ -n "$TEST" ] || same_as_committed bench-results/container/dev-bx/check.json
    i1_met
    step r-b rb
    [ -n "$TEST" ] || rb_is "$BX_RB_ROWS"
    ;;
  w1)
    step build-probe build_probe
    step speed speed
    step fetch-development fetch_bx
    step check-development check_bx_for_fetch
    step fetch-final fetch final "$MAIN" "${SHA[12302019.NASDAQ_ITCH50.gz]}"
    step check checks "$X/clone" build/native/itchl3
    if [ -z "$TEST" ]; then
      same_as_committed bench-results/final/check.json
      i1_met "$MAIN_PEAK_PAGES"
    else
      i1_met
    fi
    step explain explain
    ;;
  h)
    step references references
    step speed speed
    step fetch-held-out fetch held-out-v3 "$HELD_OUT" ""
    step check checks "$CLONE" build/native/itchl3 --index-pages "$INDEX_PAGES"
    step r-b rb
    ;;
  w2)
    [ -n "$TEST$DRY" ] || [[ ${EXPECT_SHA256:-} =~ ^[0-9a-f]{64}$ ]] || fail "EXPECT_SHA256 is not set to the SHA-256 that job h recorded"
    step speed speed
    step fetch-held-out fetch held-out-v3 "$HELD_OUT" "${EXPECT_SHA256:-}"
    step check checks "$CLONE" build/native/itchl3 --index-pages "$INDEX_PAGES"
    step slot slot
    ;;
esac
STEP=end
leave
note "all steps done"
finish "done $(now)"
