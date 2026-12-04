#!/bin/bash
# For each label's two builds: which dispatch instantiations the compiler left out of line, their
# sizes, and the functions that call them, so a slot can say where each message pays a call. It
# times nothing; run it before or after a slot.
# Usage: objdump.sh SLOT LABEL...   (from the work directory; writes SLOT/objdump/dispatch.txt)
set -euo pipefail
SLOT=$1; shift
mkdir -p "$SLOT/objdump"
out=$SLOT/objdump/dispatch.txt
: > "$out"
for label in "$@"; do
  for preset in portable native; do
    bin=clones/$label/build/$preset/itchl3
    {
      echo "== $label $preset ($(git -C "clones/$label" rev-parse --short HEAD))"
      echo "out of line, with size in bytes:"
      nm -C -S --size-sort "$bin" | grep -E ' [tTwW] .*dispatch<' |
        sed -E 's/^[0-9a-f]+ ([0-9a-f]+) . /\1 /; s/\(std::span.*//; s/\(unsigned char const\*.*//' |
        awk '{printf "  %d %s\n", strtonum("0x" $1), substr($0, index($0, " ") + 1)}' | cut -c1-160
      echo "callers (function: calls):"
      objdump -d -C --no-show-raw-insn "$bin" |
        awk '/^[0-9a-f]+ <.*>:$/ {f = substr($0, index($0, "<") + 1); sub(/>:$/, "", f)}
             /call .*<[^>]*dispatch</ {n[substr(f, 1, 120)]++}
             END {for (k in n) printf "  %s: %d\n", k, n[k]}' | sort
    } >> "$out"
  done
done
cat "$out"
