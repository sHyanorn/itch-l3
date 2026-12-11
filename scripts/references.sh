#!/bin/bash
# Fetches and builds the two reference implementations of PROTOCOL.md 5.1 into DIR.
# Usage: scripts/references.sh DIR   (UV names the uv binary; default: uv on PATH; where there is
#        none, Python's venv and its pip install the same two wheels)
#   DIR/martinobdl  martinobdl/ITCH at its pinned commit, built by its Makefile with GCC 13.3.0
#   DIR/venv        MeatPy 0.5.0 and pyarrow 26.0.1, installed from PyPI by hash
set -euo pipefail
[ $# = 1 ] || { echo "usage: $0 DIR" >&2; exit 2; }
DIR=$1
COMMIT=2c3ab0305ab51788ce3283d176e13d6b2910e62b
UV=${UV:-uv}
mkdir -p "$DIR"

M=$DIR/martinobdl
[ -d "$M/.git" ] || git clone --quiet https://github.com/martinobdl/ITCH "$M"
git -C "$M" -c advice.detachedHead=false checkout --quiet "$COMMIT"
[ "$(git -C "$M" rev-parse HEAD)" = "$COMMIT" ] && [ -z "$(git -C "$M" status --porcelain)" ] ||
  { echo "$M is not a clean checkout of $COMMIT" >&2; exit 1; }
# The Makefile's own CXXFLAGS plus -include cstdint: its include/utility.hpp uses uint64_t without
# including <cstdint>, which GCC 13's standard headers no longer include (PROTOCOL.md 5.1).
FLAGS="-Wall -std=c++11 -Werror -Wextra -Wconversion -Wno-deprecated -Winit-self -Wsign-conversion"
FLAGS+=" -Wredundant-decls -Wvla -Wshadow -Wctor-dtor-privacy -Wnon-virtual-dtor"
FLAGS+=" -Woverloaded-virtual -Winit-self -Wpointer-arith -Wcast-qual -Wcast-align"
FLAGS+=" -Wdouble-promotion -Wold-style-cast -Wno-error=old-style-cast -Wsign-promo -Wswitch-enum"
FLAGS+=" -Wswitch-default -MMD -O3 -include cstdint"
make -C "$M" clean > /dev/null
echo "make -C $M CXXFLAGS=\"$FLAGS\""
make -C "$M" CXXFLAGS="$FLAGS"
echo "g++ $(g++ -dumpfullversion); $(sha256sum "$M/bin/BookConstructor")"

cat > "$DIR/meatpy-requirements.txt" <<'EOF'
meatpy==0.5.0 --hash=sha256:449203dfddd238bcea4341112d329b57d1c9e426ca5a318044fc7b7564d3d1ad
pyarrow==26.0.1 --hash=sha256:c718bf97a92a6dea97fd1062c3b9f9e2e83cb9cc926e752289fa4ffff41738f9
EOF
if command -v "$UV" > /dev/null; then
  [ -d "$DIR/venv" ] || UV_PYTHON_DOWNLOADS=never "$UV" venv --quiet --python /usr/bin/python3 "$DIR/venv"
  "$UV" pip install --python "$DIR/venv/bin/python" --require-hashes --only-binary :all: \
    -r "$DIR/meatpy-requirements.txt"
  "$UV" pip freeze --python "$DIR/venv/bin/python"
else
  # Without uv, the same two wheels by the same hashes through the pip of Python's own venv. The
  # pyarrow wheel pinned is the one for Python 3.12, Ubuntu 24.04's.
  [ -d "$DIR/venv" ] || /usr/bin/python3.12 -m venv "$DIR/venv"
  "$DIR/venv/bin/python" -m pip install --quiet --disable-pip-version-check --require-hashes \
    --only-binary :all: -r "$DIR/meatpy-requirements.txt"
  "$DIR/venv/bin/python" -m pip freeze --disable-pip-version-check
fi
