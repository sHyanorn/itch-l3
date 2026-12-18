#!/bin/bash
# Builds the drivers and the comparator of the all-symbol comparison (PROTOCOL.md version 4,
# section 2): groovg/itch-book and bbalouki/itchcpp cloned at the commits of comparison/pins.txt and
# configured as their own CMake files publish, each driver compiled with its implementation's
# flags, and this repository's library from an existing build directory.
# Usage: comparison/diff/build.sh EXT_DIR [BUILD_DIR]   (from the root of a clone; BUILD_DIR, by
# default build/native, must already be built)
# EXT_DIR, outside the repository, receives the clones, logs/ and bin/: diff-itchl3, diff-groovg,
# diff-itchcpp, diff-cmp, diff-test, and the planted builds diff-itchl3-plant-e (the first E of one
# locate takes one more share) and diff-groovg-plant-drop and diff-itchcpp-plant-drop (every N-th
# order message of one locate is not applied). Any failure stops the script.
set -euo pipefail
[ $# -ge 1 ] && [ $# -le 2 ] || { sed -n '2,12p' "$0" >&2; exit 2; }
REPO=$(pwd)
[ -f "$REPO/comparison/pins.txt" ] || { echo "run from the root of the repository" >&2; exit 2; }
mkdir -p "$1"
EXT=$(cd "$1" && pwd)
case "$EXT/" in "$REPO"/*) echo "EXT_DIR must be outside the repository" >&2; exit 2 ;; esac
L3=$(cd "${2:-build/native}" && pwd)
# The guard the drivers carry is the record of the tree BUILD_DIR was built from: it must be this one.
[ "$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "$L3/CMakeCache.txt")" = "$REPO" ] ||
  { echo "BUILD_DIR must be a build of this repository" >&2; exit 2; }
CXX=${CXX:-g++}
mkdir -p "$EXT/logs" "$EXT/bin" "$EXT/obj"
D=$REPO/comparison/diff

die() { echo "diff/build.sh: $*" >&2; exit 1; }

# clone NAME: the repository of NAME in pins.txt, checked out at its commit, into EXT/NAME.
clone() {
  local url commit
  read -r url commit <<< "$(awk -v n="$1" '$1 == n { print $2, $4 }' "$REPO/comparison/pins.txt")"
  [ -n "$commit" ] || die "no pin for $1"
  [ -d "$EXT/$1/.git" ] || git clone --quiet "$url" "$EXT/$1"
  git -C "$EXT/$1" -c advice.detachedHead=false checkout --quiet "$commit"
  [ "$(git -C "$EXT/$1" rev-parse HEAD)" = "$commit" ] || die "$1 is not at $commit"
  [ -z "$(git -C "$EXT/$1" status --porcelain --untracked-files=no)" ] ||
    die "$1 has changes to its files; the references run as published"
}

# step LOG COMMAND...: runs COMMAND with its output in logs/LOG; on failure prints the first error.
step() {
  local log=$EXT/logs/$1
  shift
  if ! "$@" > "$log" 2>&1; then
    grep -m1 -E ': (fatal )?error:|CMake Error|\*\*\* ' "$log" >&2 || tail -5 "$log" >&2
    die "failed: $*"
  fi
}

# target_flags BUILD_DIR TARGET: the compile options CMake gave TARGET, without warning options.
# The build directory's own target first: this repository's build also holds a copy of its targets
# under consumer/, which a build of the itchl3 target does not bring up to date.
target_flags() {
  local f=$1/CMakeFiles/$2.dir/flags.make
  [ -f "$f" ] || f=$(find "$1" -path "*/CMakeFiles/$2.dir/flags.make" | head -1)
  [ -n "$f" ] || die "no flags.make for $2 under $1"
  sed -n 's/^CXX_DEFINES = //p; s/^CXX_INCLUDES = //p; s/^CXX_FLAGS = //p' "$f" |
    tr -s ' \n' '\n\n' | grep -v '^-W' | tr '\n' ' '
}
# target_libs BUILD_DIR TARGET: the libraries of TARGET's link line, by path or by -l.
target_libs() {
  local f=$1/CMakeFiles/$2.dir/link.txt dir t
  [ -f "$f" ] || f=$(find "$1" -path "*/CMakeFiles/$2.dir/link.txt" | head -1)
  [ -n "$f" ] || die "no link.txt for $2 under $1"
  dir=$(dirname "$(dirname "$(dirname "$f")")")
  for t in $(cat "$f"); do
    case "$t" in
      *.a | *.so | *.so.*) (cd "$dir" && realpath "$t") ;;
      -l* | -pthread) echo "$t" ;;
    esac
  done | tr '\n' ' '
}

clone groovg
clone itchcpp
# groovg's CMake fetches fixed-decimal as GitHub's archive of one commit. The archive host is not
# reachable from every machine, so the same commit is cloned with git and given to FetchContent.
FD=$(grep -o 'groovg/fixed-decimal/archive/[0-9a-f]\{40\}' "$EXT/groovg/CMakeLists.txt" |
  sed 's#.*/##')
[ -n "$FD" ] || die "no fixed-decimal commit in groovg's CMakeLists.txt"
[ -d "$EXT/fixed-decimal/.git" ] ||
  git clone --quiet https://github.com/groovg/fixed-decimal.git "$EXT/fixed-decimal"
git -C "$EXT/fixed-decimal" -c advice.detachedHead=false checkout --quiet "$FD"
[ "$(git -C "$EXT/fixed-decimal" rev-parse HEAD)" = "$FD" ] || die "fixed-decimal is not at $FD"
[ -z "$(git -C "$EXT/fixed-decimal" status --porcelain --untracked-files=no)" ] ||
  die "fixed-decimal has changes to its files"
step groovg.log bash -c "cd '$EXT/groovg' && cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DFETCHCONTENT_SOURCE_DIR_FIXED_DECIMAL='$EXT/fixed-decimal' &&
  cmake --build build --target book_throughput"
step itchcpp.log bash -c "cd '$EXT/itchcpp' && cmake -S . -B build -DITCH_CXX_STANDARD=23 \
  -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release --target itch"

# The library again, so that its record of the commit and the tags (cmake/BuildInfo.cmake), which
# the drivers' guard reads, is that of the tree the drivers are compiled from.
step itchl3.log cmake --build "$L3" --target itchl3
read -r -a L3_FLAGS <<< "$(target_flags "$L3" itchl3_book)"
read -r -a L3_LIBS <<< "$(target_libs "$L3" itchl3)"
read -r -a G_FLAGS <<< "$(target_flags "$EXT/groovg/build" book_throughput)"
read -r -a C_FLAGS <<< "$(target_flags "$EXT/itchcpp/build" itch)"
C_LIB=$(find "$EXT/itchcpp/build" -name libitch.a | head -1)
[ -n "$C_LIB" ] || die "no libitch.a"
# The drivers read the file through this repository's GzipReader: its header and zlib's.
GZ_INC=()
for f in "${L3_FLAGS[@]}"; do case "$f" in -I*) GZ_INC+=("$f") ;; esac; done
for ((i = 0; i < ${#L3_FLAGS[@]}; i++)); do
  [ "${L3_FLAGS[$i]}" = -isystem ] && GZ_INC+=(-isystem "${L3_FLAGS[$((i + 1))]}")
done

# driver NAME SOURCE "DEFINES" FLAGS...: compiles a driver and links it with this repository's
# libraries, which give it GzipReader, and with LIBS (set before the call).
driver() {
  local name=$1 source=$2 defs=$3
  shift 3
  local -a d
  read -r -a d <<< "$defs"
  step "driver-$name.log" "$CXX" "$@" "${GZ_INC[@]}" "${d[@]}" -I"$D" "-DDIFF_BENCH_RESULTS=\"$REPO/bench-results\"" \
    "$D/$source" "${LIBS[@]}" "${L3_LIBS[@]}" -o "$EXT/bin/$name"
}

LIBS=()
driver diff-itchl3 itchl3_driver.cpp "" "${L3_FLAGS[@]}"
driver diff-itchl3-plant-e itchl3_driver.cpp "-DDIFF_PLANT_EXTRA_SHARE" "${L3_FLAGS[@]}"
driver diff-groovg groovg_driver.cpp "" "${G_FLAGS[@]}"
driver diff-groovg-plant-drop groovg_driver.cpp "-DDIFF_PLANT_DROP" "${G_FLAGS[@]}"
LIBS=("$C_LIB")
driver diff-itchcpp itchcpp_driver.cpp "" "${C_FLAGS[@]}"
driver diff-itchcpp-plant-drop itchcpp_driver.cpp "-DDIFF_PLANT_DROP" "${C_FLAGS[@]}"
LIBS=()
driver diff-cmp cmp_main.cpp "" "${L3_FLAGS[@]}"
driver diff-test test_cmp.cpp "" "${L3_FLAGS[@]}"
ls "$EXT/bin"
