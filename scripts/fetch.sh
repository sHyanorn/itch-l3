#!/bin/bash
# Fetches one sample file from Nasdaq's sample directory.
# Usage: scripts/fetch.sh development   (into $ITCH_DATA)
#        scripts/fetch.sh final         (into $ITCH_FINAL; only after the development file passed)
#        scripts/fetch.sh held-out-bx   (into $ITCH_HELD_OUT: 20200130.BX_ITCH_50.gz)
#        scripts/fetch.sh held-out-main (into $ITCH_HELD_OUT: 01302020.NASDAQ_ITCH50.gz; only after
#                                        held-out-bx's size matched)
#        scripts/fetch.sh held-out-v3   (into $ITCH_HELD_OUT_V3: S112825-v50.txt.gz; only from a
#                                        tree that contains the tag protocol-v3)
# The held-out files of 2020-01-30 are only fetched and hashed here; nothing decompresses or
# decodes them before the tag protocol-v2 (PROTOCOL.md version 2, section 1). The held-out file of
# 2025-11-28 is not fetched before the tag protocol-v3 (PROTOCOL.md version 3, section 1).
# One whole-file HTTPS GET: no range request, no retry; any HTTP status other than 200 for the data
# file stops the script. Before it, one GET for the checksum file the directory lists beside it
# (.md5sum): with 200, the MD5 it states must be the one computed here, or the download is deleted
# and the script stops; 404, which the host answered for the BX file's on 2026-12-03, is recorded
# and the script goes on; any other status stops it. The size must equal the one in docs/DATA.md and
# the directory listing's, the MD5, SHA-256 and first-MiB SHA-256 computed here are recorded beside
# the file, and `itchl3 check` verifies every gzip member's CRC-32 and length (C2). For
# held-out-v3 one more GET comes first, for the .done file the directory lists beside the data file
# (at most 4 KiB; any status other than 200 stops the script): it is kept, its size and SHA-256 are
# recorded, and every string of 32 or 64 hexadecimal digits in it must be the MD5 or the SHA-256
# computed here, or the download is deleted and the script stops. The final file
# is requested only once the development file's
# `itchl3 check --out $ITCH_DATA/20191230.BX_ITCH_50.check.json` reported completeness met.
set -euo pipefail

BASE=https://emi.nasdaq.com/ITCH
DONE_NAME=
case "${1:-}" in
  development)
    DIR=${ITCH_DATA:?set ITCH_DATA}
    NAME=20191230.BX_ITCH_50.gz
    URL="$BASE/Nasdaq%20BX%20ITCH/$NAME"
    SIZE=390561039
    ;;
  final)
    DIR=${ITCH_FINAL:?set ITCH_FINAL}
    NAME=12302019.NASDAQ_ITCH50.gz
    URL="$BASE/Nasdaq%20ITCH/$NAME"
    SIZE=3524013057
    DEV=${ITCH_DATA:?set ITCH_DATA}
    grep -q '^size: match$' "$DEV/20191230.BX_ITCH_50.gz.fetch.txt" 2>/dev/null &&
      grep -q '"completeness":"met"' "$DEV/20191230.BX_ITCH_50.check.json" 2>/dev/null ||
      { echo "fetch and check the development file first" >&2; exit 1; }
    ;;
  held-out-bx)
    DIR=${ITCH_HELD_OUT:?set ITCH_HELD_OUT}
    NAME=20200130.BX_ITCH_50.gz
    URL="$BASE/Nasdaq%20BX%20ITCH/$NAME"
    SIZE=721906618
    ;;
  held-out-main)
    DIR=${ITCH_HELD_OUT:?set ITCH_HELD_OUT}
    NAME=01302020.NASDAQ_ITCH50.gz
    URL="$BASE/Nasdaq%20ITCH/$NAME"
    SIZE=5597158940
    grep -q '^size: match$' "$DIR/20200130.BX_ITCH_50.gz.fetch.txt" 2>/dev/null ||
      { echo "fetch the held-out BX file first" >&2; exit 1; }
    ;;
  held-out-v3)
    DIR=${ITCH_HELD_OUT_V3:?set ITCH_HELD_OUT_V3}
    NAME=S112825-v50.txt.gz
    URL="$BASE/Nasdaq%20ITCH/$NAME"
    SIZE=4735308661
    DONE_NAME=S112825-v50.txt.done
    REPO=$(cd "$(dirname "$0")/.." && pwd)
    git -C "$REPO" merge-base --is-ancestor protocol-v3 HEAD 2>/dev/null ||
      { echo "this tree lacks the tag protocol-v3; the held-out file of 2025-11-28 is not fetched before it" >&2; exit 1; }
    ;;
  *)
    echo "usage: fetch.sh development|final|held-out-bx|held-out-main|held-out-v3" >&2
    exit 2
    ;;
esac

mkdir -p "$DIR"
cd "$DIR"
if [ -e "$NAME" ] || [ -e "$NAME.part" ] || [ -e "$NAME.md5sum.part" ] ||
  { [ -n "$DONE_NAME" ] && [ -e "$DONE_NAME.part" ]; }; then
  echo "$DIR/$NAME or a .part of it exists; not fetching again" >&2
  exit 1
fi

# The downloads land in .part files, which are removed unless they pass; only a complete file of
# the listed size, with the MD5 its checksum file states if the host has one, carries the name.
trap 'rm -f "$NAME.part" "$NAME.md5sum.part" ${DONE_NAME:+"$DONE_NAME.part"}' EXIT
START=$(date -u +%FT%TZ)
if [ -n "$DONE_NAME" ]; then
  DONE_STATUS=$(curl --silent --show-error --proto '=https' --max-filesize 4096 --output "$DONE_NAME.part" --write-out '%{http_code}' "${URL%/*}/$DONE_NAME")
  if [ "$DONE_STATUS" != 200 ]; then
    echo "HTTP $DONE_STATUS for ${URL%/*}/$DONE_NAME; stopped" >&2
    exit 1
  fi
fi
MD5_STATUS=$(curl --silent --show-error --proto '=https' --max-filesize 4096 --output "$NAME.md5sum.part" --write-out '%{http_code}' "$URL.md5sum")
case "$MD5_STATUS" in
  200) ;;
  404) rm -f "$NAME.md5sum.part" ;;
  *)
    echo "HTTP $MD5_STATUS for $URL.md5sum; stopped" >&2
    exit 1
    ;;
esac
STATUS=$(curl --silent --show-error --proto '=https' --output "$NAME.part" --write-out '%{http_code}' "$URL")
if [ "$STATUS" != 200 ]; then
  echo "HTTP $STATUS for $URL; stopped" >&2
  exit 1
fi
BYTES=$(stat -c %s "$NAME.part")
if [ "$BYTES" != "$SIZE" ]; then
  echo "$BYTES bytes, the directory lists $SIZE; deleted and stopped" >&2
  exit 1
fi
MD5=$(md5sum "$NAME.part" | cut -d' ' -f1)
SHA=$(sha256sum "$NAME.part" | cut -d' ' -f1)
SHA_MIB=$(head -c 1048576 "$NAME.part" | sha256sum | cut -d' ' -f1)
for h in "$MD5" "$SHA" "$SHA_MIB"; do
  [ -n "$h" ] || { echo "a hash could not be computed; stopped" >&2; exit 1; }
done
HOST_MD5=none
MD5_MATCH="not checked (HTTP $MD5_STATUS)"
if [ "$MD5_STATUS" = 200 ]; then
  # The file must state one MD5, as 32 hexadecimal digits, and it must be the one computed here.
  HOST_MD5=$(grep -oiE '\b[0-9a-f]{32}\b' "$NAME.md5sum.part" | tr 'A-F' 'a-f' | sort -u | paste -sd' ' || true)
  if [ "$HOST_MD5" != "$MD5" ]; then
    echo "the checksum file states MD5 '$HOST_MD5', computed $MD5; deleted and stopped" >&2
    exit 1
  fi
  MD5_MATCH=match
  mv "$NAME.md5sum.part" "$NAME.md5sum"
fi
if [ -n "$DONE_NAME" ]; then
  # Every string of 32 or 64 hexadecimal digits the .done file holds is taken as the data file's
  # MD5 or SHA-256 and must be the one computed here.
  DONE_BYTES=$(stat -c %s "$DONE_NAME.part")
  DONE_SHA=$(sha256sum "$DONE_NAME.part" | cut -d' ' -f1)
  DONE_DIGESTS=$(grep -aoiE '\b([0-9a-f]{32}|[0-9a-f]{64})\b' "$DONE_NAME.part" | tr 'A-F' 'a-f' | sort -u | paste -sd' ' || true)
  DONE_MATCH="no digest stated"
  for d in $DONE_DIGESTS; do
    if [ "$d" != "$MD5" ] && [ "$d" != "$SHA" ]; then
      echo "$DONE_NAME states '$d', computed MD5 $MD5 and SHA-256 $SHA; deleted and stopped" >&2
      exit 1
    fi
    DONE_MATCH=match
  done
  mv "$DONE_NAME.part" "$DONE_NAME"
fi
mv "$NAME.part" "$NAME"
trap - EXIT

cat > "$NAME.fetch.txt" <<EOT
file: $NAME
url: $URL
requested_utc: $START
http_status: $STATUS
bytes: $BYTES (directory listing: $SIZE)
size: match
md5: $MD5
md5sum_http_status: $MD5_STATUS
md5sum_md5: $HOST_MD5
md5sum: $MD5_MATCH
sha256: $SHA
sha256_first_mib: $SHA_MIB
EOT
if [ -n "$DONE_NAME" ]; then
  cat >> "$NAME.fetch.txt" <<EOT
done_file: $DONE_NAME
done_http_status: $DONE_STATUS
done_bytes: $DONE_BYTES
done_sha256: $DONE_SHA
done_digests: ${DONE_DIGESTS:-none}
done: $DONE_MATCH
commit: $(git -C "$REPO" rev-parse HEAD)
EOT
fi
cat "$NAME.fetch.txt"
