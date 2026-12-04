#!/bin/bash
# For each label's two builds: which dispatch instantiations the compiler left out of line, their
# sizes, and the functions that call them, so a slot can say where each message pays a call
# (SLOT/objdump/dispatch.txt); and every call from the bench's loops to dispatch or a message
# decoder, by calling function (SLOT/objdump/calls.txt). It times nothing; run it before or after
# a slot.
# Usage: objdump.sh SLOT LABEL...   (from the work directory)
set -euo pipefail
SLOT=$1; shift
mkdir -p "$SLOT/objdump"
out=$SLOT/objdump/dispatch.txt
calls=$SLOT/objdump/calls.txt
: > "$out"
: > "$calls"
for label in "$@"; do
  for preset in portable native; do
    bin=clones/$label/build/$preset/itchl3
    dis=$(mktemp)
    objdump -d -C --no-show-raw-insn "$bin" > "$dis"
    head="== $label $preset ($(git -C "clones/$label" rev-parse --short HEAD))"
    {
      echo "$head"
      echo "out of line, with size in bytes:"
      nm -C -S --size-sort "$bin" | { grep -E ' [tTwW] .*dispatch<' || true; } |
        sed -E 's/^[0-9a-f]+ ([0-9a-f]+) . /\1 /; s/\(std::span.*//; s/\(unsigned char const\*.*//' |
        awk '{printf "  %d %s\n", strtonum("0x" $1), substr($0, index($0, " ") + 1)}' | cut -c1-160
      echo "callers (function: calls):"
      awk '/^[0-9a-f]+ <.*>:$/ {f = substr($0, index($0, "<") + 1); sub(/>:$/, "", f)}
           /call .*<[^>]*dispatch</ {n[substr(f, 1, 120)]++}
           END {for (k in n) printf "  %s: %d\n", k, n[k]}' "$dis" | sort
    } >> "$out"
    {
      echo "$head"
      echo "calls to dispatch or a decoder from the bench's loops and its dispatch (caller -> callee: calls):"
      awk '/^[0-9a-f]+ <.*>:$/ {f = substr($0, index($0, "<") + 1); sub(/>:$/, "", f);
             loop = f ~ /^itchl3::run_bench\(|time_decode\(|time_book<|dispatch<itchl3::(Study|Handler|\(anonymous namespace\)::time_decode)/ &&
                    f !~ /\[clone \.cold\]/}
           loop && /call / && /<[^>]*(dispatch<|decode_header<|::decode\()/ {
             g = $0; sub(/.*call +[0-9a-f]+ </, "", g); sub(/>$/, "", g)
             c = f; sub(/\((std::|itchl3::BenchResult|unsigned char).*/, "", c)
             sub(/\((std::|itchl3::BenchResult|unsigned char).*/, "", g)
             n["  " substr(c, 1, 100) " -> " substr(g, 1, 100)]++}
           END {for (k in n) printf "%s: %d\n", k, n[k]}' "$dis" | sort
    } >> "$calls"
    rm -f "$dis"
  done
done
cat "$out" "$calls"
