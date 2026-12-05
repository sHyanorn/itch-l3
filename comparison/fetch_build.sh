#!/bin/bash
# Fetches the outside implementations of docs/COMPARE.md at their pinned commits, builds each as
# its own build files publish, builds this repository with the native preset, and builds the
# drivers (COMPARE.md sections 2 and 3).
# Usage: comparison/fetch_build.sh EXT_DIR   (from the root of a clone of this repository)
# EXT_DIR, outside the repository, receives the clones, logs/ with every build's output, bin/ with
# the drivers, and build.txt with one line per implementation and driver: "built", or "failed"
# with the first error line of its log. A failed build does not stop the script; its entries are
# not run. cmake and g++ must be on PATH. Every repository is cloned at the commit in
# comparison/pins.txt; a clone already there is checked against it, never fetched again.
set -euo pipefail
[ $# -eq 1 ] || { sed -n '2,10p' "$0" >&2; exit 2; }
REPO=$(pwd)
[ -f "$REPO/comparison/pins.txt" ] || { echo "run from the root of the repository" >&2; exit 2; }
mkdir -p "$1"
EXT=$(cd "$1" && pwd)
case "$EXT/" in "$REPO"/*) echo "EXT_DIR must be outside the repository" >&2; exit 2 ;; esac
mkdir -p "$EXT/logs" "$EXT/bin" "$EXT/obj"
STATUS=$EXT/build.txt
: > "$STATUS"

die() { echo "fetch_build.sh: $*" >&2; exit 1; }

# pin NAME: prints "URL COMMIT" from pins.txt.
pin() {
  local line
  line=$(awk -v n="$1" '$1 == n { print $2, $4 }' "$REPO/comparison/pins.txt")
  [ -n "$line" ] || die "no pin for $1"
  echo "$line"
}

clone() {  # clone URL DIR COMMIT
  [ -d "$2/.git" ] || git clone --quiet "$1" "$2"
  git -C "$2" -c advice.detachedHead=false checkout --quiet "$3"
  [ "$(git -C "$2" rev-parse HEAD)" = "$3" ] || die "$2 is not at $3"
}

# The layout `gil update` makes from .gitlinks files (CppTrader's README, "Setup repository"):
# each repository named is cloned once, at its first path, and every later path that names it is a
# symbolic link to that clone. Here every repository is checked out at its pinned commit.
declare -A CLONED
gitlinks() {
  local dir=$1 name path url branch fresh=()
  [ -f "$dir/.gitlinks" ] || return 0
  while read -r name path url branch; do
    case "$name" in '' | '#'*) continue ;; esac
    local p
    read -r -a p <<< "$(pin "$name")"
    [ "$url" = "${p[0]}" ] || die "$dir/.gitlinks gives $url for $name, pins.txt ${p[0]}"
    if [ -n "${CLONED[$name]:-}" ]; then
      [ -e "$dir/$path" ] ||
        ln -s "$(realpath --relative-to="$(dirname "$dir/$path")" "${CLONED[$name]}")" "$dir/$path"
    else
      clone "$url" "$dir/$path" "${p[1]}"
      CLONED[$name]=$dir/$path
      fresh+=("$dir/$path")
    fi
  done < "$dir/.gitlinks"
  for path in "${fresh[@]}"; do gitlinks "$path"; done
}

# build NAME COMMAND...: runs the published build in EXT/NAME, logs it, records the outcome.
build() {
  local name=$1; shift
  local log=$EXT/logs/$name.log status=0
  echo "# $(date -u +%FT%TZ) $*" > "$log"
  (cd "$EXT/$name" && nice -n 19 "$@") >> "$log" 2>&1 || status=$?
  echo "# $(date -u +%FT%TZ) exit $status" >> "$log"
  if [ $status -eq 0 ]; then
    echo "$name: built" >> "$STATUS"
  else
    echo "$name: failed: $(first_error "$log" || echo "exit $status")" >> "$STATUS"
  fi
  return 0
}
built() { grep -qx "$1: built" "$STATUS"; }
# first_error LOG: the first line of a compiler, CMake or make error, with paths relative to
# EXT_DIR and to the repository.
first_error() {
  grep -m1 -E ': (fatal )?error:|CMake Error|\*\*\* ' "$1" | sed "s#$EXT/##g; s#$REPO/##g"
}

for name in cpptrader charles-cooper groovg itchcpp; do
  read -r -a p <<< "$(pin "$name")"
  clone "${p[0]}" "$EXT/$name" "${p[1]}"
done
gitlinks "$EXT/cpptrader"

# The published builds. charles-cooper's build.sh calls clang++ first and then g++, without
# stopping at an error; its g++ line is the build.
build cpptrader bash -c 'cd build && ./unix.sh'
build charles-cooper bash -c 'bash build.sh && test -x a.out'
build groovg bash -c 'cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build &&
  ctest --test-dir build'
build itchcpp bash -c 'cmake -S . -B build -DITCH_CXX_STANDARD=23 -DCMAKE_BUILD_TYPE=Release &&
  cmake --build build --config Release'

# This repository, with its native preset (COMPARE.md section 2).
status=0
{ nice -n 19 cmake --preset native && nice -n 19 cmake --build --preset native; } \
  > "$EXT/logs/itchl3.log" 2>&1 || status=$?
if [ $status -eq 0 ]; then echo "itchl3: built" >> "$STATUS"; else
  echo "itchl3: failed: $(first_error "$EXT/logs/itchl3.log")" >> "$STATUS"
  exit 1
fi

# target_flags BUILD_DIR TARGET: the compile options CMake gave TARGET (defines, include
# directories, flags), without warning options, which only decide what a compiler reports.
target_flags() {
  local f
  f=$(find "$1" -path "*/CMakeFiles/$2.dir/flags.make" | head -1)
  [ -n "$f" ] || die "no flags.make for $2 under $1"
  sed -n 's/^CXX_DEFINES = //p; s/^CXX_INCLUDES = //p; s/^CXX_FLAGS = //p' "$f" |
    tr -s ' \n' '\n\n' | grep -v '^-W' | tr '\n' ' '
}
# target_libs BUILD_DIR TARGET: the libraries of TARGET's link line, static and shared, by path or
# by -l, and its -Wl options (a shared library found by CMake, such as CppCommon's libbfd and
# libuuid, comes as a path).
target_libs() {
  local f dir t
  f=$(find "$1" -path "*/CMakeFiles/$2.dir/link.txt" | head -1)
  [ -n "$f" ] || die "no link.txt for $2 under $1"
  dir=$(dirname "$(dirname "$(dirname "$f")")")
  for t in $(cat "$f"); do
    case "$t" in
      *.a | *.so | *.so.*) (cd "$dir" && realpath "$t") ;;
      -l* | -pthread | -Wl,*) echo "$t" ;;
    esac
  done | tr '\n' ' '
}

L3=$REPO/build/native
read -r -a L3_FLAGS <<< "$(target_flags "$L3" itchl3_book)"
read -r -a L3_LIBS <<< "$(target_libs "$L3" itchl3)"
C=$REPO/comparison
g++ "${L3_FLAGS[@]}" -c "$C/harness.cpp" -o "$EXT/obj/harness.o"

# driver ENTRY SOURCE "COMPILE FLAGS" "LIBRARIES": compiles one driver with its implementation's
# flags and links it with the harness.
driver() {
  local entry=$1 source=$2 status=0
  local -a flags libs
  read -r -a flags <<< "$3"
  read -r -a libs <<< "$4"
  {
    g++ "${flags[@]}" -I"$C" -c "$C/drivers/$source" -o "$EXT/obj/$entry.o" &&
      g++ "$EXT/obj/$entry.o" "$EXT/obj/harness.o" "${L3_LIBS[@]}" "${libs[@]}" -o "$EXT/bin/$entry"
  } > "$EXT/logs/driver-$entry.log" 2>&1 || status=$?
  if [ $status -eq 0 ]; then echo "$entry: driver built" >> "$STATUS"; else
    echo "$entry: driver failed: $(first_error "$EXT/logs/driver-$entry.log")" >> "$STATUS"
  fi
}

driver itchl3-harness itchl3.cpp "${L3_FLAGS[*]}" ""
if built cpptrader; then
  T=$EXT/cpptrader/temp
  for entry in 1:market_manager:cpptrader-market-manager 2:market_manager_optimized:cpptrader-optimized \
    3:market_manager_optimized_aggressive:cpptrader-aggressive; do
    IFS=: read -r n target name <<< "$entry"
    driver "$name" cpptrader.cpp \
      "$(target_flags "$T" "cpptrader-performance-$target") -I$EXT/cpptrader -DCPPTRADER_ENTRY=$n" \
      "$(target_libs "$T" "cpptrader-performance-$target")"
  done
fi
if built charles-cooper; then
  # The flags of its build.sh's g++ line, which must still be the one read for COMPARE.md.
  grep -qx 'g++ -O3 -march=native -std=c++1y main.cpp bufferedreader.cpp' "$EXT/charles-cooper/build.sh" ||
    die "charles-cooper's build.sh changed"
  driver charles-cooper charles_cooper.cpp "-O3 -march=native -std=c++1y -I$EXT/charles-cooper" ""
fi
if built groovg; then
  driver groovg groovg.cpp "$(target_flags "$EXT/groovg/build" book_throughput)" \
    "$(target_libs "$EXT/groovg/build" book_throughput)"
fi
if built itchcpp; then
  driver itchcpp itchcpp.cpp "$(target_flags "$EXT/itchcpp/build" itch)" \
    "$(find "$EXT/itchcpp/build" -name libitch.a | head -1)"
fi
cat "$STATUS"
