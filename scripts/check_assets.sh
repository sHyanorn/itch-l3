#!/bin/bash
# The files a release attaches, in DIR: exactly the five wheels of wheels.yml and the sdist, each of
# the version in CMakeLists.txt. ci.yml runs it on every push, release.yml before it creates the
# release. README.md and docs/API.md name these files; a change to a wheel's tags changes them too.
# Usage: scripts/check_assets.sh DIR   (from the repository root). Exit status 1 if they differ.
set -euo pipefail
dir=${1:?usage: scripts/check_assets.sh DIR}
v=$(sed -n 's/^project(itchl3 VERSION \([0-9.]*\) .*/\1/p' CMakeLists.txt)
diff -u --label expected --label "$dir" <(
  printf '%s\n' "itchl3-$v.tar.gz" \
    "itchl3-$v-cp312-abi3-macosx_11_0_arm64.whl" \
    "itchl3-$v-cp312-abi3-macosx_11_0_x86_64.whl" \
    "itchl3-$v-cp312-abi3-manylinux_2_26_aarch64.manylinux_2_28_aarch64.whl" \
    "itchl3-$v-cp312-abi3-manylinux_2_27_x86_64.manylinux_2_28_x86_64.whl" \
    "itchl3-$v-cp312-abi3-win_amd64.whl" | LC_ALL=C sort
) <(find "$dir" -mindepth 1 -maxdepth 1 -printf '%f\n' | LC_ALL=C sort)
