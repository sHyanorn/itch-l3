#!/bin/bash
# Runs martinobdl/ITCH once per symbol on the decompressed copy written by `itchl3 inflate`
# (PROTOCOL.md 5.1): `BookConstructor DIR/raw.itch DIR/ DIR/ 5 SYMBOL`. Its wrapper script is not
# used. Usage: scripts/martinobdl.sh ITCHL3 BOOKCONSTRUCTOR SOURCE.gz DIR SYMBOL...
# The script writes the copy itself, so the copy always comes from SOURCE.gz through the guard of
# `itchl3`. Each run's exit status and wall time go to DIR/martinobdl-runs.jsonl, its console
# output to DIR/SYMBOL.log. If SOURCE.gz is the final file (by its size or the first-MiB hash in
# include/itchl3/guard.hpp), the tree must contain the tag protocol-freeze and be clean, and the
# runs are logged in bench-results/final/runs.jsonl (PROTOCOL.md 1.4 and 1.5). If it is a held-out
# file (by its name, size or first-MiB hash in kHeldOutFiles), the tree must contain the tag
# protocol-v2 and be clean, and the runs are logged in bench-results/held-out/runs.jsonl
# (PROTOCOL.md version 2, sections 1.4 and 1.5).
set -euo pipefail

[ $# -ge 5 ] || { echo "usage: $0 ITCHL3 BOOKCONSTRUCTOR SOURCE.gz DIR SYMBOL..." >&2; exit 2; }
ARGS=("$@")
IB=$1; BIN=$2; SRC=$3; DIR=${4%/}; shift 4
RAW=$DIR/raw.itch
REPO=$(cd "$(dirname "$0")/.." && pwd)
LOG=$REPO/bench-results/final/runs.jsonl
HELD_OUT_LOG=$REPO/bench-results/held-out/runs.jsonl

fingerprint=$(grep -o "kFinalFile{[^}]*}" "$REPO/include/itchl3/guard.hpp")
final_size=$(echo "$fingerprint" | sed -E "s/kFinalFile\{([0-9']+),.*/\1/; s/'//g")
final_hash=$(echo "$fingerprint" | grep -oE '[0-9a-f]{64}' || true)
final=0
if [ "$(stat -c %s "$SRC")" = "$final_size" ]; then
  final=1
elif [ -n "$final_hash" ] && [ "$(head -c 1048576 "$SRC" | sha256sum | cut -d' ' -f1)" = "$final_hash" ]; then
  final=1
fi

held_out=0
src_name=$(basename "$SRC") src_size=$(stat -c %s "$SRC")
src_mib=$(head -c 1048576 "$SRC" | sha256sum | cut -d' ' -f1)
while read -r name size hash; do
  if [ "$name" = "$src_name" ] || [ "$size" = "$src_size" ] || [ "$hash" = "$src_mib" ]; then
    held_out=1
  fi
done < <(grep -oE '\{"[^"]+", \{[0-9'"'"']+, ("[0-9a-f]{64}"|std::nullopt)\}\}' "$REPO/include/itchl3/guard.hpp" |
  tr -d "{}\"',")

json_string() { local s=${1//\\/\\\\}; printf '"%s"' "${s//\"/\\\"}"; }
utc() { date -u +%FT%TZ; }

logged=0
if [ $final = 1 ]; then
  logged=1 tag=protocol-freeze what="the final file"
elif [ $held_out = 1 ]; then
  logged=1 tag=protocol-v2 what="a held-out file" LOG=$HELD_OUT_LOG
fi
if [ $logged = 1 ]; then
  commit=$(git -C "$REPO" rev-parse HEAD 2>/dev/null || echo unknown)
  if ! git -C "$REPO" merge-base --is-ancestor "$tag" HEAD 2>/dev/null ||
    [ -n "$(git -C "$REPO" status --porcelain 2>/dev/null || echo dirty)" ]; then
    echo "martinobdl.sh: $SRC is $what; this tree (commit $commit) lacks the tag $tag" \
      "or is dirty (PROTOCOL.md 1.4)" >&2
    exit 3
  fi
  start=$(utc)
  cmd=$(json_string scripts/martinobdl.sh)
  for a in "${ARGS[@]}"; do cmd+=,$(json_string "$a"); done
  mkdir -p "$(dirname "$LOG")"
  printf '{"event":"start","commit":"%s","start_utc":"%s","command":[%s]}\n' \
    "$commit" "$start" "$cmd" >> "$LOG"
fi

mkdir -p "$DIR"
outputs=("$DIR/martinobdl-runs.jsonl")
: > "$DIR/martinobdl-runs.jsonl"
status=0
inflated=1
"$IB" inflate "$SRC" --out "$RAW" || { inflated=0; status=1; }
for sym in "$@"; do
  book=$DIR/raw.itch_${sym}_book_5.csv
  message=$DIR/raw.itch_${sym}_message.csv
  rm -f "$book" "$message"  # no earlier run's rows may stand in for this one's
  rc=1
  t0=$(date +%s.%N)
  if [ $inflated = 1 ]; then
    rc=0
    "$BIN" "$RAW" "$DIR/" "$DIR/" 5 "$sym" > "$DIR/$sym.log" 2>&1 || rc=$?
  fi
  t1=$(date +%s.%N)
  [ $rc = 0 ] || status=1
  printf '{"symbol":%s,"exit_status":%d,"seconds":%s}\n' "$(json_string "$sym")" "$rc" \
    "$(echo "$t0 $t1" | awk '{printf "%.3f", $2 - $1}')" >> "$DIR/martinobdl-runs.jsonl"
  outputs+=("$book" "$message")
done

if [ $logged = 1 ]; then
  outs=""
  for o in "${outputs[@]}"; do
    h=null
    [ -f "$o" ] && h=\"$(sha256sum "$o" | cut -d' ' -f1)\"
    outs+="${outs:+,}{\"path\":$(json_string "$o"),\"sha256\":$h}"
  done
  printf '{"event":"end","commit":"%s","start_utc":"%s","end_utc":"%s","exit_status":%d,"outputs":[%s]}\n' \
    "$commit" "$start" "$(utc)" "$status" "$outs" >> "$LOG"
fi
exit $status
