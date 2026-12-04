#!/bin/bash
# Builds probe.cpp against each clone's native build (its headers, libitchl3_book.a and zlib-ng)
# and runs it on BX, outside any slot. For a clone whose ArrayLevels has no in_window(), a copy of
# its levels.hpp with that query added comes ahead of its own headers; nothing else differs.
# Writes probe/LABEL.json in the work directory.
# Usage: probe.sh LABEL..., from the work directory that build.sh made
set -euo pipefail
[ $# -ge 1 ] || { sed -n '2,7p' "$0" >&2; exit 2; }
BX=data/20191230.BX_ITCH_50.gz
SIZE='  std::size_t size() const noexcept { return in_window_ + outside_.size(); }'
QUERY='  bool in_window(std::uint32_t price) const noexcept { return inside(tick(price)); }'
mkdir -p probe
for label in "$@"; do
  c=clones/$label
  extra=probe/include-$label
  rm -rf "$extra"
  mkdir -p "$extra/itchl3"
  added=false
  if ! grep -q 'bool in_window(' "$c/include/itchl3/levels.hpp"; then
    [ "$(grep -cxF "$SIZE" "$c/include/itchl3/levels.hpp")" = 1 ] || { echo "$label: size() not found once" >&2; exit 1; }
    while IFS= read -r line; do
      printf '%s\n' "$line"
      [ "$line" != "$SIZE" ] || printf '%s\n' "$QUERY"
    done < "$c/include/itchl3/levels.hpp" > "$extra/itchl3/levels.hpp"
    added=true
  fi
  nice -n 19 g++ -std=c++20 -O2 -DNDEBUG -I "$extra" -I "$c/include" code/probe.cpp \
    "$c/build/native/libitchl3_book.a" "$c/build/native/_deps/zlib-ng-build/libz.a" -o "probe/probe-$label"
  counts=$(nice -n 19 "probe/probe-$label" "$BX")
  printf '{"label": "%s", "commit": "%s", "file": "%s", "in_window_added": %s, %s\n' "$label" \
    "$(git -C "$c" rev-parse HEAD)" "$(basename "$BX")" "$added" "${counts#\{}" > "probe/$label.json"
  cat "probe/$label.json"
done
