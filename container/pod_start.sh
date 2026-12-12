#!/bin/bash
# The start command of a rented pod of PROTOCOL.md version 3, section 10: this file's whole text is
# the pod's command (`bash -c`), and the pod's environment names the work:
#   REPO_URL      the public repository, https
#   COMMIT        the commit to run, 40 hexadecimal digits
#   JOB           the job of container/run_v3.sh, with POD and SEED as it says
#   HARD_LIMIT_S  seconds after the start at which the pod asks to be stopped whatever it is
#                 doing, and after which it prints no record (default 7200)
#   WINDOW_S      seconds the records stay readable in the log after the job (default 3600)
#   EMIT          the levels of container/logpack.py's packs, in the order printed (default
#                 "full core"); the last one is the one printed again
#   CHANNEL_TEST_BYTES  if set, that many random bytes are printed once as lines of the same form,
#                 named channel-test, to learn how much of a log is read back whole
# In order: starts the timer of the hard limit; asks the pod API to stop the pod 300 s after the
# hard limit (the platform's `stopAt`), which holds if nothing below can stop it; clones REPO_URL
# at COMMIT into $WORK/itch-l3; runs the job, whose output goes to $WORK/run.log and whose step
# lines go to this log; prints the job's last line; prints the records as the lines of
# container/logpack.py, the last level again every 15 minutes of the window; when the window ends
# or the hard limit comes, whichever is first, stops the pod. The pod is deleted by whoever read
# the records, before the window ends if they were read whole.
#
# A stopped pod keeps neither its files nor this log, so the records count as taken only where
# the lines were read while the pod ran and gave the SHA-256 they state. Stopping asks three ways,
# 30 s apart: `runpodctl pod stop`, `runpodctl stop pod`, and the POST of the pod API with the key
# the pod was given, which is never printed. At the hard limit the three are asked again every 10
# minutes for as long as the pod still runs; the job is not ended, and whatever it writes after
# the limit is not printed. Nothing here fails for want of runpodctl at the start: a pod can get
# it after its first seconds. The command ends in `sleep infinity`, as a pod whose command exits
# is started again. A pod started again runs no job twice: it prints what the first run left, if
# the disk still holds it and the hard limit, counted from the new start, has not come, and stops
# as above.
#
# Tests: STOP_GAP_S (default 30), STOP_AGAIN_S (default 600) and BEAT_S (default 60) shorten the
# waits; NO_SLEEP_AT_END=1 returns in place of the last sleep.
set -uo pipefail
WORK=${WORK:-/work}
CLONE=$WORK/itch-l3
BEGIN=$(date +%s)
HARD=${HARD_LIMIT_S:-}
[[ $HARD =~ ^[0-9]+$ ]] || HARD=7200
WINDOW=${WINDOW_S:-}
[[ $WINDOW =~ ^[0-9]+$ ]] || WINDOW=3600
export HARD_LIMIT_S=$HARD WINDOW_S=$WINDOW  # container/run_v3.sh records them
LIMIT=$((BEGIN + HARD))
GAP=${STOP_GAP_S:-30}
AGAIN=${STOP_AGAIN_S:-600}
BEAT=${BEAT_S:-60}

say() { echo "$(date -u +%FT%TZ) pod: $*"; }

# The pod API with the key the pod was given. The key goes to curl on its standard input, so no
# process's arguments hold it. Prints the HTTP status.
api() {
  local method=$1 path=$2 body=$3
  printf 'header = "Authorization: Bearer %s"\n' "${RUNPOD_API_KEY:-}" |
    curl -sS -m 30 -K - -o /dev/null -w '%{http_code}' -X "$method" \
      -H 'Content-Type: application/json' -d "$body" \
      "https://api.runpod.io/v2/pods/${RUNPOD_POD_ID:-}$path" 2> /dev/null
}

stop_self() {
  local id=${RUNPOD_POD_ID:-} code
  say "stopping: $1"
  runpodctl pod stop "$id" > /dev/null 2>&1
  say "stop 1 of 3, runpodctl pod stop: status $?"
  sleep "$GAP"
  runpodctl stop pod "$id" > /dev/null 2>&1
  say "stop 2 of 3, runpodctl stop pod: status $?"
  sleep "$GAP"
  code=$(api POST /action '{"action":"stop"}')
  say "stop 3 of 3, POST to the pod API: HTTP ${code:-none}"
}

say "start: job ${JOB:-none}, pod ${POD:-none}, commit ${COMMIT:-none}"
say "hard limit $HARD s, window $WINDOW s; pod id ${RUNPOD_POD_ID:-UNSET}; key $([ -n "${RUNPOD_API_KEY:-}" ] && echo set || echo UNSET)"
(
  sleep "$HARD"
  while :; do
    stop_self "the hard limit of $HARD s"
    sleep "$AGAIN"
  done
) &
TIMER=$!
STOP_AT=$(date -u -d "@$((LIMIT + 300))" +%Y-%m-%dT%H:%M:%SZ)
say "platform stop time $STOP_AT, PATCH to the pod API: HTTP $(api PATCH "" "{\"stopAt\":\"$STOP_AT\"}" || true)"

job() {
  if [ -e "$WORK/started" ]; then
    say "this pod started the job before, at $(cat "$WORK/started"); it is not run again"
    return 1
  fi
  mkdir -p "$WORK" && date -u +%FT%TZ > "$WORK/started" || return 1
  [[ ${COMMIT:-} =~ ^[0-9a-f]{40}$ ]] || { say "COMMIT is not 40 hexadecimal digits"; return 1; }
  [[ ${REPO_URL:-} == https://* && ${REPO_URL:-} != *@* ]] || { say "REPO_URL is not a plain https address"; return 1; }
  if ! command -v git > /dev/null; then
    say "installing git"
    { DEBIAN_FRONTEND=noninteractive apt-get update -q &&
      DEBIAN_FRONTEND=noninteractive apt-get install -y -q --no-install-recommends git ca-certificates
    } > "$WORK/git-install.log" 2>&1 || { say "git could not be installed"; tail -n 5 "$WORK/git-install.log"; return 1; }
  fi
  git clone -q "$REPO_URL" "$CLONE" > "$WORK/clone.log" 2>&1 &&
    git -C "$CLONE" -c advice.detachedHead=false checkout -q --detach "$COMMIT" >> "$WORK/clone.log" 2>&1 &&
    [ "$(git -C "$CLONE" rev-parse HEAD)" = "$COMMIT" ] ||
    { say "no clone at $COMMIT"; tail -n 5 "$WORK/clone.log"; return 1; }
  say "clone at $COMMIT"
  bash "$CLONE/container/run_v3.sh" "${JOB:-}" 3>&1 > "$WORK/run.log" 2>&1
}

job
status=$?
say "job ended with status $status after $(($(date +%s) - BEGIN)) s"
say "result: $(cat "$WORK/result.txt" 2> /dev/null || echo "no result line")"

# The records as log lines; the last lines of the job's output go with them if it failed. The
# first time every level of $EMIT is printed, later only the last.
LEVELS=${EMIT:-full core}
[[ $LEVELS =~ ^(core|full|all)(\ (core|full|all))*$ ]] || LEVELS="full core"
emit() {
  local first=$1 level tool=$CLONE/container/logpack.py
  [ -f "$tool" ] && [ -d "$WORK/out" ] || { say "no records to print"; return; }
  if [ -n "$first" ]; then
    if [ "$status" != 0 ] && [ -f "$WORK/run.log" ]; then
      mkdir -p "$WORK/out/diagnostic" && tail -n 60 "$WORK/run.log" > "$WORK/out/diagnostic/run-log-tail.txt"
    fi
    if [[ ${CHANNEL_TEST_BYTES:-} =~ ^[0-9]+$ ]]; then
      head -c "$CHANNEL_TEST_BYTES" /dev/urandom > "$WORK/channel-test.bin"
      python3 -I "$tool" emit "$WORK/channel-test.bin" --name channel-test
    fi
    for level in $LEVELS; do
      python3 -I "$tool" pack "$WORK/out" "$WORK/records-$level.tar.xz" --level "$level" ||
        say "the records of level $level could not be packed"
    done
  fi
  for level in $LEVELS; do
    [ -n "$first" ] || [ "$level" = "${LEVELS##* }" ] || continue
    [ -f "$WORK/records-$level.tar.xz" ] || continue
    python3 -I "$tool" emit "$WORK/records-$level.tar.xz" --name "${JOB:-job}-${POD:-1}-$level"
  done
}

# The window ends at the hard limit at the latest: from then on the timer above stops the pod, and
# nothing is printed of a job that ended after it.
end=$(($(date +%s) + WINDOW))
if [ "$end" -ge "$LIMIT" ]; then
  end=$LIMIT
  [ "$(date +%s)" -lt "$LIMIT" ] || say "the hard limit of $HARD s has passed; no records are printed"
fi
beat=0
while [ "$(date +%s)" -lt "$end" ]; do
  [ $((beat % 15)) != 0 ] || emit "$([ "$beat" != 0 ] || echo first)" 2>&1
  beat=$((beat + 1))
  say "window: $((end - $(date +%s))) s left; job status $status"
  sleep "$BEAT"
done
[ "$end" = "$LIMIT" ] || stop_self "the reading window of $WINDOW s ended"
if [ -n "${NO_SLEEP_AT_END:-}" ]; then
  pkill -P "$TIMER" 2> /dev/null
  kill "$TIMER" 2> /dev/null
  exit 0
fi
sleep infinity
