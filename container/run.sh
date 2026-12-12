#!/bin/bash
# The run on the Linux container of PROTOCOL.md version 2 section 10, on one fresh Ubuntu 24.04
# pod, as root. In order: checks the machine and picks the benchmark CPU (section 10.3); installs
# the packages below, GCC 13.3.0 and CMake 3.28.3 required; clones REPO_URL and checks out the tag
# protocol-v2, so the guard sees the tags; builds the portable and native presets; fetches the four
# files with scripts/fetch.sh in the order of section 10.1, with `itchl3 check` on the development
# BX file before the final file, and stops if a file's SHA-256 is not the one in DATA.md; runs
# scripts/machine_check.sh; runs `itchl3 check` on each main-market file for its peak; runs the
# two slots of section 10.3; runs `perf stat` if the counters open; collects the run log lines.
# Everything published goes to $WORK/out/bench-results/container (section 10.1).
#
# Usage: REPO_URL=https://github.com/OWNER/itch-l3.git [POD_TYPE=cpu3c] [POD_PRICE=0.12] \
#          setsid nohup bash run.sh > /work/run.log 2>&1 < /dev/null &
#        bash run.sh cpu      prints the CPU that the rule of section 10.3 picks, and exits
# The last line of the log, also written to $WORK/result.txt, starts with "itch-l3 container: done"
# or "itch-l3 container: stopped". Run again after a dropped connection or a restart: finished
# steps (markers in $WORK/state) are skipped. An interrupted download is requested again whole,
# once; an interrupted slot is kept as a partial slot and the next slot runs the whole list
# (section 1.6), once.
#
# Environment: WORK (default /work); DRY_RUN=1 prints each command without running it;
# CGROUP_DIR (default /sys/fs/cgroup) for tests of the CPU rule. Tests on a computer without a
# pod: TEST_DEV_BX=<local 20191230.BX_ITCH_50.gz> skips the root check, the packages and every
# download, and runs one slot on that file; EXTRA_CMAKE_ARGS is added to both configure steps.
set -eEuo pipefail
umask 022

WORK=${WORK:-/work}
DRY=${DRY_RUN:-}
TEST=${TEST_DEV_BX:-}
CGROUP_DIR=${CGROUP_DIR:-/sys/fs/cgroup}
CLONE=$WORK/itch-l3
STATE=$WORK/state
OUT=$WORK/out/bench-results/container
export ITCH_DATA=$WORK/data/development ITCH_FINAL=$WORK/data/final ITCH_HELD_OUT=$WORK/data/held-out
TAG=protocol-v2

# The packages are not pinned: noble-updates and noble-security keep one version of each, so an
# older one cannot be installed after an update. The compiler must be the laptop's, GCC 13.3.0
# (section 6.1), and CMake 3.28.3; the Ubuntu revision may differ. Every installed version is
# recorded in packages.txt.
PACKAGES=(gcc-13 g++-13 gcc g++ make cmake git curl ca-certificates python3 procps)
declare -A UPSTREAM=([gcc-13]=13.3.0 [g++-13]=13.3.0 [cmake]=3.28.3)
PERF_PACKAGE=linux-tools-generic

# SHA-256 of each file (DATA.md) and the message count of its laptop correctness run (DATA.md;
# bench-results/held-out/README.md).
declare -A SHA=(
  [20191230.BX_ITCH_50.gz]=b7a56dafeaa8300308e24828b21f5595909b0fff3b5182b5c2f160917f76302f
  [12302019.NASDAQ_ITCH50.gz]=ef03df46a27e6bda4dead017f84c2e3979df7211f02c7868b51d53fceb99c689
  [20200130.BX_ITCH_50.gz]=88441729b65575d518b3e9132925a91f994182af9b5b45b60218296be0c257a8
  [01302020.NASDAQ_ITCH50.gz]=8f5399155242f8d84338c36fdd78a47c0b0aa3df5707829b20c5158c258364c6
)
declare -A MESSAGES=(
  [20191230.BX_ITCH_50.gz]=29156757
  [12302019.NASDAQ_ITCH50.gz]=268744780
  [01302020.NASDAQ_ITCH50.gz]=423285709
)

STEP=start
DONE_LINE=
now() { date -u +%FT%TZ; }
note() {
  echo "$(now) $*"
  [ -n "$DRY" ] || echo "$(now) $*" >> "$OUT/steps.txt"
}
finish() {
  DONE_LINE="itch-l3 container: $*"
  echo "$DONE_LINE"
  [ -n "$DRY" ] || echo "$DONE_LINE" > "$WORK/result.txt"
}
fail() {
  note "$STEP: $*"
  finish "stopped at $STEP: $*"
  exit 1
}
on_error() { fail "command failed with status $1 at line $2: $3"; }
trap 'on_error $? $LINENO "$BASH_COMMAND"' ERR

# x runs a command, or prints it under DRY_RUN; xo does the same with stdout to a file.
x() {
  echo "+ $*"
  [ -n "$DRY" ] || "$@"
}
xo() {
  local file=$1; shift
  echo "+ $* > $file"
  [ -n "$DRY" ] || "$@" > "$file"
}

step() {
  local name=$1; shift
  STEP=$name
  if [ -e "$STATE/$name.done" ]; then
    echo "$(now) $name: done at $(cat "$STATE/$name.done"), skipped"
    return
  fi
  note "$name: start"
  "$@"
  [ -n "$DRY" ] || now > "$STATE/$name.done"
  note "$name: done"
}

# The CPUs of a cpuset list such as 0-3,8, one per line, in ascending order.
cpus_of() {
  [[ $1 =~ ^[0-9]+(-[0-9]+)?(,[0-9]+(-[0-9]+)?)*$ ]] || return 1
  local part IFS=,
  for part in $1; do
    if [[ $part == *-* ]]; then seq "${part%-*}" "${part#*-}"; else echo "$part"; fi
  done | sort -n
}

# Section 10.3: vCPU 2 if the control group's CPUs include it, otherwise the second-lowest CPU
# number among them, or the only one.
pick_cpu() {
  local file=$CGROUP_DIR/cpuset.cpus.effective list
  [ -r "$file" ] || { echo "cannot read $file" >&2; return 1; }
  list=$(cpus_of "$(tr -d '[:space:]' < "$file")") && [ -n "$list" ] ||
    { echo "$file holds no CPU list" >&2; return 1; }
  if grep -qx 2 <<< "$list"; then
    echo 2
  elif [ "$(wc -l <<< "$list")" -ge 2 ]; then
    sed -n 2p <<< "$list"
  else
    echo "$list"
  fi
}

if [ "${1:-}" = cpu ]; then
  trap - ERR
  pick_cpu
  exit
fi
[ $# -eq 0 ] || { sed -n '2,25p' "$0" >&2; exit 2; }

preflight() {
  [ -n "$TEST$DRY" ] || [ "$(id -u)" = 0 ] || fail "not root"
  grep -qx 'VERSION_ID="24.04"' /etc/os-release || fail "not Ubuntu 24.04"
  local flags
  flags=$(grep -m1 '^flags' /proc/cpuinfo)
  for f in constant_tsc nonstop_tsc; do
    grep -qw "$f" <<< "$flags" || fail "no $f in /proc/cpuinfo; itchl3 bench would refuse every run (section 10.2)"
  done
  CPU=$(pick_cpu 2>&1) || fail "CPU rule: $CPU"
  local affinity
  affinity=$(taskset -pc $$ | sed 's/.*: //')
  grep -qx "$CPU" <<< "$(cpus_of "$affinity")" || fail "CPU $CPU is outside this process's affinity $affinity"
  [ -z "$DRY" ] || { echo "+ check: benchmark CPU $CPU, 15 GB free in $WORK"; return; }
  local free
  free=$(df -B1 --output=avail "$WORK" | tail -1 | tr -d ' ')
  [ -n "$TEST" ] || [ "$free" -ge 15000000000 ] || fail "$free bytes free in $WORK; the run needs 15 GB"
  echo "$CPU" > "$STATE/cpu"
  {
    echo "# Pod $(now)"
    echo "pod type: ${POD_TYPE:-not given}"
    echo "hourly price, USD: ${POD_PRICE:-not given}"
    grep -m1 '^model name' /proc/cpuinfo
    grep '^PRETTY_NAME=' /etc/os-release
    uname -srvmo
    echo "nproc: $(nproc)"
    for f in cpuset.cpus.effective cpu.max memory.max; do
      echo "$f: $(cat "$CGROUP_DIR/$f" 2>/dev/null || echo unreadable)"
    done
    echo "affinity: $affinity"
    echo "benchmark CPU (section 10.3): $CPU"
    echo "free bytes in $WORK: $free"
  } > "$OUT/pod.txt"
}

# The upstream part of a Debian version: without the epoch and the Debian revision.
upstream_of() {
  local v=${1#*:}
  echo "${v%-*}"
}

packages() {
  if [ -n "$TEST" ]; then
    note "packages: not installed in a test (TEST_DEV_BX)"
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
  x apt-get install -y -q --no-install-recommends "${PACKAGES[@]}"
  [ -z "$DRY" ] || return 0
  dpkg-query -W -f='${Package} ${Version}\n' "${PACKAGES[@]}" > "$OUT/packages.txt"
  for p in "${!UPSTREAM[@]}"; do
    v=$(dpkg-query -W -f='${Version}' "$p")
    [ "$(upstream_of "$v")" = "${UPSTREAM[$p]}" ] || fail "$p $v is installed; ${UPSTREAM[$p]} is required"
  done
}

clone() {
  [ -n "${REPO_URL:-}" ] || fail "REPO_URL is not set"
  [[ $REPO_URL != *@* ]] || fail "REPO_URL holds a user part; the repository is public"
  x rm -rf "$CLONE"
  x git clone -q "$REPO_URL" "$CLONE"
  x git -C "$CLONE" -c advice.detachedHead=false checkout -q "$TAG"
  [ -z "$DRY" ] || return 0
  local head tagged
  head=$(git -C "$CLONE" rev-parse HEAD)
  tagged=$(git -C "$CLONE" rev-parse "$TAG^{commit}")
  [ "$head" = "$tagged" ] || fail "HEAD $head is not $TAG ($tagged)"
  git -C "$CLONE" rev-parse -q --verify refs/tags/protocol-freeze > /dev/null || fail "no tag protocol-freeze"
  echo "clone: $TAG at $head" >> "$OUT/pod.txt"
}

build() {
  local p
  for p in portable native; do
    # shellcheck disable=SC2086 # EXTRA_CMAKE_ARGS is a list of words
    x cmake --preset "$p" ${EXTRA_CMAKE_ARGS:-}
    x cmake --build --preset "$p"
    [ -n "$DRY" ] || [ -x "build/$p/itchl3" ] || fail "no build/$p/itchl3"
  done
  # The guard needs a build from a clean tree (section 1.4).
  [ -n "$DRY" ] || [ -z "$(git -C "$CLONE" status --porcelain)" ] || fail "the clone's tree is not clean after the build"
}

# Fetches one file with scripts/fetch.sh and checks its SHA-256 against DATA.md (section 10.1).
fetch() {
  local what=$1 dir=$2 name=$3
  if [ -z "$DRY" ]; then
    local tries=$STATE/fetch-$what.attempts n
    n=$(cat "$tries" 2>/dev/null || echo 0)
    if [ "$n" -gt 0 ]; then
      if [ -e "$dir/$name.fetch.txt" ] && [ -e "$dir/$name" ]; then
        note "fetch-$what: the file arrived before the interruption; only its hash is checked"
        check_sha "$dir" "$name"
        return
      fi
      [ "$n" -lt 2 ] || fail "two attempts to fetch $name did not finish"
      note "fetch-$what: attempt $n did not finish; its partial files are deleted and the file is requested again whole"
      rm -f "$dir/$name" "$dir/$name.part" "$dir/$name.md5sum.part" "$dir/$name.fetch.txt"
    fi
    echo $((n + 1)) > "$tries"
  fi
  x bash "$CLONE/scripts/fetch.sh" "$what"
  check_sha "$dir" "$name"
}

check_sha() {
  local dir=$1 name=$2
  if [ -n "$DRY" ]; then
    echo "+ check: sha256 in $dir/$name.fetch.txt is ${SHA[$name]}"
    return
  fi
  grep -qx "sha256: ${SHA[$name]}" "$dir/$name.fetch.txt" ||
    fail "$name: $(grep '^sha256:' "$dir/$name.fetch.txt"), DATA.md gives ${SHA[$name]}; the file is not used"
  mkdir -p "$OUT/fetch"
  cp "$dir/$name.fetch.txt" "$OUT/fetch/"
}

# itchl3 check from the native build; the report must say completeness met and hold the count of
# the laptop's correctness run.
check_file() {
  local input=$1 report=$2 name
  name=$(basename "$input")
  x mkdir -p "$(dirname "$report")"
  x build/native/itchl3 check "$input" --out "$report"
  if [ -n "$DRY" ]; then
    echo "+ check: $report says completeness met and ${MESSAGES[$name]} messages"
    return
  fi
  python3 -I - "$report" "${MESSAGES[$name]}" <<'EOF' || fail "$report: completeness not met or messages not ${MESSAGES[$name]}"
import json, sys
r = json.load(open(sys.argv[1]))
sys.exit(not (r["completeness"] == "met" and r["messages"] == int(sys.argv[2])))
EOF
}

check_dev_bx() {
  check_file "$ITCH_DATA/20191230.BX_ITCH_50.gz" "$ITCH_DATA/20191230.BX_ITCH_50.check.json"
  x mkdir -p "$OUT/dev-bx"
  x cp "$ITCH_DATA/20191230.BX_ITCH_50.check.json" "$OUT/dev-bx/check.json"
}

test_data() {
  x mkdir -p "$ITCH_DATA"
  x ln -sfn "$TEST" "$ITCH_DATA/20191230.BX_ITCH_50.gz"
}

machine_check() {
  xo "$OUT/machine_check.txt" bash scripts/machine_check.sh build/native
}

# Stops before a slot if a process's arguments look like a credential: precheck_container.sh
# writes the list of processes into the slot's precheck.txt. Prints no value.
scan_processes() {
  [ -z "$DRY" ] || { echo "+ check: no process argument holds a credential"; return; }
  local procs hit var val
  procs=$(ps -eo pid=,args=)
  hit=$(grep -Ei '(token|passw|secret|api[_-]?key)[a-z_]*[=: ]' <<< "$procs" | awk '{print $1}' | paste -sd' ' || true)
  [ -z "$hit" ] || fail "processes $hit have an argument that looks like a credential; stop them first"
  for var in $(compgen -e | grep -Ei 'key|token|secret|pass' || true); do
    val=${!var}
    [ "${#val}" -ge 8 ] || continue
    if grep -qF -- "$val" <<< "$procs"; then
      fail "a process's arguments hold the value of \$$var; stop it first"
    fi
  done
}

# One slot of section 10.3. A slot directory with runs from an interrupted call is kept as a
# partial slot, and the next number runs the whole list (section 1.6).
slot() {
  local name=$1 input=$2 check=$3 n=1 dir
  scan_processes
  while [ -e "$OUT/$name-slot-$n/runs" ]; do
    [ -n "$DRY" ] && break
    note "slot $name-slot-$n was interrupted; it is kept as a partial slot"
    n=$((n + 1))
    [ "$n" -le 2 ] || fail "two slots on $name were interrupted"
  done
  dir=$OUT/$name-slot-$n
  local cpu
  cpu=$(cat "$STATE/cpu" 2>/dev/null || pick_cpu)
  x env ITCHL3_CPU="$cpu" ITCHL3_BUSY_CHECK=0 PRECHECK="$CLONE/scripts/precheck_container.sh" \
    bash scripts/bench_slot.sh v2 "$dir" "$input" "$check" "$CLONE" /dev/null
}

# Section 10.3: perf stat once per main-market file, if machine_check opened both counters.
perf_step() {
  local cpu name input check peak perf=/usr/lib/linux-tools/VERSION/perf status cmd
  if [ -n "$DRY" ]; then
    echo "+ if machine_check.txt shows cycles and instructions opened:"
    x apt-get install -y -q --no-install-recommends "$PERF_PACKAGE"
  else
    mkdir -p "$OUT/perf"
    if ! { grep -q '^perf_event_open cycles: opened' "$OUT/machine_check.txt" &&
      grep -q '^perf_event_open instructions: opened' "$OUT/machine_check.txt"; }; then
      { echo "perf stat not run: machine_check did not open both counters"
        grep '^perf_event_open' "$OUT/machine_check.txt"; } > "$OUT/perf/not-run.txt"
      return
    fi
    if [ -n "$TEST" ]; then
      perf=$(command -v perf || true)
    else
      apt-get install -y -q --no-install-recommends "$PERF_PACKAGE" || true
      # Ubuntu's /usr/bin/perf wants the tools of the running kernel; the container runs the host's
      # kernel, so the installed package's binary is called directly.
      perf=$(find /usr/lib -path '*linux-tools*' -name perf -type f -perm -u+x 2>/dev/null | head -1)
    fi
    if [ -z "$perf" ] || ! "$perf" --version > "$OUT/perf/version.txt" 2>&1; then
      { echo "perf stat not run: perf could not be installed or does not run ($PERF_PACKAGE)"
        cat "$OUT/perf/version.txt" 2>/dev/null || true; } > "$OUT/perf/not-run.txt"
      return
    fi
  fi
  cpu=$(cat "$STATE/cpu" 2>/dev/null || pick_cpu)
  for name in "${SLOTS[@]}"; do
    input=${SLOT_INPUT[$name]} check=${SLOT_CHECK[$name]} peak=PEAK
    [ -n "$DRY" ] || peak=$(python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1]))["r_a"]["peak_live_orders"])' "$check")
    cmd=("$perf" stat "-x," -o "$OUT/perf/$name.perf.txt"
      -e "cycles,instructions,LLC-load-misses,dTLB-load-misses"
      -- taskset -c "$cpu" build/native/itchl3 bench "$input" --mode handler --levels sorted
      --peak "$peak" --arena-touch 64 --out "$OUT/perf/$name.json")
    if [ -n "$DRY" ]; then
      x "${cmd[@]}"
      continue
    fi
    note "perf: ${cmd[*]}"
    status=0
    "${cmd[@]}" 2> "$OUT/perf/$name.stderr" || status=$?
    { echo "command: ${cmd[*]}"
      echo "exit status: $status"
      python3 -I - "$OUT/perf/$name.perf.txt" "$check" <<'EOF'
import json, sys
messages = json.load(open(sys.argv[2]))["messages"]
print(f"messages: {messages}")
for line in open(sys.argv[1]):
    f = line.strip().split(",")
    if len(f) > 2 and f[0].isdigit():
        n = int(f[0])
        print(f"{f[2]}: {n}, per message {n // messages}.{n * 1000 // messages % 1000:03d}")
    elif len(f) > 2:
        print(f"{f[2]}: {f[0]}")
EOF
    } > "$OUT/perf/$name.txt"
  done
}

# The clone's run log lines written here (section 1.5): held-out lines to runs.jsonl; lines on the
# development main file to itchl3-runlog.jsonl in the directory its --out path names.
collect() {
  [ -z "$DRY" ] || { echo "+ collect the run log lines of $CLONE/bench-results into $OUT"; return; }
  python3 -I - "$CLONE" "$OUT" <<'EOF'
import json, os, subprocess, sys
clone, out = sys.argv[1:3]
def new_lines(rel):
    path = os.path.join(clone, rel)
    if not os.path.exists(path):
        return []
    tagged = subprocess.run(["git", "-C", clone, "show", f"HEAD:{rel}"], capture_output=True)
    skip = tagged.stdout.count(b"\n") if tagged.returncode == 0 else 0
    return open(path).read().splitlines(keepends=True)[skip:]
held = new_lines("bench-results/held-out/runs.jsonl")
if held:
    open(os.path.join(out, "runs.jsonl"), "w").writelines(held)
by_dir, current = {}, "."
for line in new_lines("bench-results/final/runs.jsonl"):
    entry = json.loads(line)
    if entry["event"] == "start":
        current = "."
        for arg in entry["command"]:
            if arg.startswith(out + "/"):
                current = os.path.relpath(arg, out).split("/")[0]
    by_dir.setdefault(current, []).append(line)
for d, lines in by_dir.items():
    open(os.path.join(out, d, "itchl3-runlog.jsonl"), "w").writelines(lines)
EOF
}

[ -z "$DRY" ] || echo "# DRY_RUN: commands are printed, not run"
if [ -z "$DRY" ]; then
  mkdir -p "$STATE" "$OUT"
  exec 9> "$WORK/run.lock"
  flock -n 9 || { echo "itch-l3 container: another run holds $WORK/run.lock" >&2; exit 1; }
  rm -f "$WORK/result.txt"
fi

declare -A SLOT_INPUT SLOT_CHECK
if [ -n "$TEST" ]; then
  SLOTS=(dev-bx)
  SLOT_INPUT=([dev-bx]=$ITCH_DATA/20191230.BX_ITCH_50.gz)
  SLOT_CHECK=([dev-bx]=$OUT/dev-bx/check.json)
else
  SLOTS=(dev-main held-out-main)
  SLOT_INPUT=([dev-main]=$ITCH_FINAL/12302019.NASDAQ_ITCH50.gz
    [held-out-main]=$ITCH_HELD_OUT/01302020.NASDAQ_ITCH50.gz)
  SLOT_CHECK=([dev-main]=$OUT/dev-main/check.json [held-out-main]=$OUT/held-out-main/check.json)
fi

step preflight preflight
step packages packages
step clone clone
if [ -z "$DRY" ]; then cd "$CLONE"; else echo "+ cd $CLONE"; fi
step build build
if [ -n "$TEST" ]; then
  step test-data test_data
  step check-dev-bx check_dev_bx
  step machine-check machine_check
else
  step fetch-development fetch development "$ITCH_DATA" 20191230.BX_ITCH_50.gz
  step check-dev-bx check_dev_bx
  step fetch-final fetch final "$ITCH_FINAL" 12302019.NASDAQ_ITCH50.gz
  step fetch-held-out-bx fetch held-out-bx "$ITCH_HELD_OUT" 20200130.BX_ITCH_50.gz
  step fetch-held-out-main fetch held-out-main "$ITCH_HELD_OUT" 01302020.NASDAQ_ITCH50.gz
  step machine-check machine_check
  step check-dev-main check_file "${SLOT_INPUT[dev-main]}" "${SLOT_CHECK[dev-main]}"
  step check-held-out-main check_file "${SLOT_INPUT[held-out-main]}" "${SLOT_CHECK[held-out-main]}"
fi
for s in "${SLOTS[@]}"; do
  step "slot-$s" slot "$s" "${SLOT_INPUT[$s]}" "${SLOT_CHECK[$s]}"
done
step perf perf_step
step collect collect
STEP=end
note "all steps done"
finish "done $(now)"
