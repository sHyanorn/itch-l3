#!/bin/bash
# The files a release attaches, in DIR: exactly the fifteen wheels of wheels.yml, a cp310, a cp311
# and a cp312-abi3 wheel for each of five systems, and the sdist, each of the version in
# CMakeLists.txt. ci.yml runs it on every push, release.yml before it creates the release. README.md
# and docs/API.md name these files; a change to a wheel's tags changes them too.
# Usage: scripts/check_assets.sh DIR   (from the repository root). Exit status 1 if they differ.
set -euo pipefail
dir=${1:?usage: scripts/check_assets.sh DIR}
v=$(sed -n 's/^project(itchl3 VERSION \([0-9.]*\) .*/\1/p' CMakeLists.txt)
diff -u --label expected --label "$dir" <(
  {
    echo "itchl3-$v.tar.gz"
    for abi in cp310-cp310 cp311-cp311 cp312-abi3; do
      for system in macosx_11_0_arm64 macosx_11_0_x86_64 manylinux_2_26_aarch64.manylinux_2_28_aarch64 \
                    manylinux_2_27_x86_64.manylinux_2_28_x86_64 win_amd64; do
        echo "itchl3-$v-$abi-$system.whl"
      done
    done
  } | LC_ALL=C sort
) <(find "$dir" -mindepth 1 -maxdepth 1 -printf '%f\n' | LC_ALL=C sort)
