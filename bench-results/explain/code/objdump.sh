#!/bin/bash
# E3 of PLAN.md: disassembles, in each of the four builds, every function whose name holds
# time_decode (the timed decode loop of src/bench.cpp and what the compiler emitted out of line
# for it), writes the listing to explain/objdump/BUILD.txt and counts its instructions by mnemonic
# into explain/objdump/counts.txt. Run after the slot; it times nothing.
# Usage: objdump.sh   (from the work directory)
set -euo pipefail
mkdir -p explain/objdump
: > explain/objdump/counts.txt
for b in portable o2native o3 native; do
  objdump -d -C --no-show-raw-insn "clone/build/$b/itchbook" |
    awk '/^[0-9a-f]+ <.*time_decode.*>:$/ {on = 1} /^$/ {if (on) print ""; on = 0} on' \
    > "explain/objdump/$b.txt"
  # Where the per-message dispatch is called as a function rather than inlined.
  calls=$(objdump -d -C --no-show-raw-insn "clone/build/$b/itchbook" |
    awk '/^[0-9a-f]+ <.*>:$/ {f = $2} /call .*dispatch<itchbook::\(anonymous namespace\)::time_decode/ {print f}')
  {
    echo "== $b: $(grep -c '^ ' "explain/objdump/$b.txt") instructions in $(grep -c '>:$' "explain/objdump/$b.txt") functions"
    grep '>:$' "explain/objdump/$b.txt" | sed -E 's/^[0-9a-f]+ <//; s/\(itchbook::BenchResult.*//'
    echo "calls to an out-of-line dispatch<time_decode visitor>: $(grep -c . <<< "$calls"), from: ${calls:-none}"
    echo "movbe $(grep -c movbe "explain/objdump/$b.txt"), bswap $(grep -c bswap "explain/objdump/$b.txt")"
    grep '^ ' "explain/objdump/$b.txt" | awk '{print $2}' | sort | uniq -c | sort -rn | head -25
  } >> explain/objdump/counts.txt
done
