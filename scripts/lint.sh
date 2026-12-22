#!/bin/bash
# The static checks of CI's lint and clang-tidy jobs, to run before a push: ruff, clang-format and,
# where clang-tidy-18 is installed, clang-tidy over the sources of a configured build directory.
# Usage: scripts/lint.sh [BUILD_DIR]   (from the repository root; BUILD_DIR defaults to
# build/portable). RUFF and CLANG_FORMAT name the tools if they are not on PATH; CI pins ruff
# 0.17.6 and clang-format 23.1.5. Exit status 1 if any check fails.
set -uo pipefail
build=${1:-build/portable}
status=0
echo "ruff: $("${RUFF:-ruff}" --version)"
"${RUFF:-ruff}" check . || status=1
echo "clang-format: $("${CLANG_FORMAT:-clang-format}" --version)"
git ls-files '*.cpp' '*.hpp' | xargs "${CLANG_FORMAT:-clang-format}" --dry-run --Werror || status=1
if command -v clang-tidy-18 > /dev/null && [ -f "$build/compile_commands.json" ]; then
  git ls-files '*.cpp' ':!tests/consumer' ':!examples' ':!bench-results' |
    xargs -P 4 -n 1 clang-tidy-18 -p "$build" --quiet || status=1
else
  echo "clang-tidy: not run (no clang-tidy-18, or no $build/compile_commands.json)"
fi
exit $status
