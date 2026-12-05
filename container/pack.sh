#!/bin/bash
# Packs $WORK/out/bench-results/container for copying to the laptop (PROTOCOL.md version 2 section
# 10.1) and checks that the pack holds no data: every member is a regular file under
# bench-results/container/ named .txt, .json, .jsonl or .stderr, none starts with the gzip magic
# number, none is larger than 8 MiB (a check report is about 2.5 MB; a decompressed main file is
# 8 GB, a row file of R-b tens of MB), and none holds the value of an environment variable whose
# name looks like a credential's.
# Usage: [WORK=/work] bash pack.sh     writes $WORK/container-results.tar.gz and prints its SHA-256
set -euo pipefail
WORK=${WORK:-/work}
ROOT=$WORK/out
DIR=bench-results/container
PACK=$WORK/container-results.tar.gz
LIMIT=$((8 << 20))

[ -d "$ROOT/$DIR" ] || { echo "pack.sh: no $ROOT/$DIR" >&2; exit 1; }
fail() { echo "pack.sh: $*; nothing packed" >&2; rm -f "$PACK"; exit 1; }

bad=$(find "$ROOT/$DIR" ! -type f ! -type d)
[ -z "$bad" ] || fail "not a regular file: $bad"
while IFS= read -r -d '' f; do
  case $f in
    *.txt | *.json | *.jsonl | *.stderr) ;;
    *) fail "${f#"$ROOT"/} is not .txt, .json, .jsonl or .stderr" ;;
  esac
  [ "$(stat -c %s "$f")" -le "$LIMIT" ] || fail "${f#"$ROOT"/} is larger than 8 MiB"
  [ "$(head -c 2 "$f" | od -An -tx1 | tr -d ' ')" != 1f8b ] || fail "${f#"$ROOT"/} is gzip data"
done < <(find "$ROOT/$DIR" -type f -print0)

for var in $(compgen -e | grep -Ei 'key|token|secret|pass' || true); do
  val=${!var}
  [ "${#val}" -ge 8 ] || continue
  if grep -rqF -- "$val" "$ROOT/$DIR"; then
    fail "a file holds the value of \$$var"
  fi
done

tar -czf "$PACK" -C "$ROOT" "$DIR"
# The pack itself: every member under the directory, no member that is not a file or directory.
members=$(tar -tvzf "$PACK")
if grep -v "^[-d]" <<< "$members" | grep -q .; then fail "the pack holds a member that is not a file"; fi
if tar -tzf "$PACK" | grep -v "^$DIR/" | grep -q .; then fail "the pack holds a member outside $DIR"; fi
echo "files: $(tar -tzf "$PACK" | grep -vc '/$')"
echo "bytes: $(stat -c %s "$PACK")"
sha256sum "$PACK"
