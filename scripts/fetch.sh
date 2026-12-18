#!/bin/bash
# Fetches one sample file from Nasdaq's sample directory.
# Usage: scripts/fetch.sh development   (into $ITCH_DATA)
#        scripts/fetch.sh final         (into $ITCH_FINAL; only after the development file passed)
#        scripts/fetch.sh held-out-bx   (into $ITCH_HELD_OUT: 20200130.BX_ITCH_50.gz)
#        scripts/fetch.sh held-out-main (into $ITCH_HELD_OUT: 01302020.NASDAQ_ITCH50.gz; only after
#                                        held-out-bx's size matched)
#        scripts/fetch.sh held-out-v3   (into $ITCH_HELD_OUT_V3: S112825-v50.txt.gz; only from a
#                                        tree that contains the tags protocol-v3 and protocol-v4)
#        scripts/fetch.sh held-out-v4   (into $ITCH_HELD_OUT_V4: S112825-v50.txt.gz as held-out-v3
#                                        fetches it; only from a clean tree that contains the tag
#                                        protocol-v4, PROTOCOL.md version 4, section 1.3)
#        scripts/fetch.sh done-format S<MMDDYY>-v50.txt.done   (into $ITCH_DATA/done-format: the
#                                        .done file of another day than 2025-11-28, and no data)
#        scripts/fetch.sh speed [BYTES [SECONDS]]   (into $ITCH_DATA/speed: how fast this
#                                        machine gets the start of the development file, and
#                                        whether BYTES more would arrive within SECONDS)
# The held-out files of 2020-01-30 are only fetched and hashed here; nothing decompresses or
# decodes them before the tag protocol-v2 (PROTOCOL.md version 2, section 1). The held-out file of
# 2025-11-28 is not fetched before the tag protocol-v3 (PROTOCOL.md version 3, section 1), and
# neither is its .done file: done-format refuses that name.
# One whole-file HTTPS GET: no range request, no retry; any HTTP status other than 200 for the data
# file stops the script. Before it, one GET for the checksum file the directory lists beside it
# (.md5sum): with 200, the MD5 it states must be the one computed here, or the download is deleted
# and the script stops; 404, which the host answered for the BX file's on 2026-12-03, is recorded
# and the script goes on; any other status stops it. The size must equal the one in docs/DATA.md and
# the directory listing's, the MD5, SHA-256 and first-MiB SHA-256 computed here are recorded beside
# the file, and `itchl3 check` verifies every gzip member's CRC-32 and length (C2). The final file
# is requested only once the development file's
# `itchl3 check --out $ITCH_DATA/20191230.BX_ITCH_50.check.json` reported completeness met.
#
# For held-out-v3 and held-out-v4 one more GET comes first, for the .done file the directory lists beside the data
# file (at most 4 KiB). With 200 it is kept, and before anything is compared its own .fetch.txt
# records its size, its SHA-256, its text and the digests it states: every longest run of
# hexadecimal digits that is 32 or 64 digits long. Each of them is compared with the MD5 and the
# SHA-256 of the download and, if it is neither, of its decompressed stream (the file is named
# after the .txt), and the record gives each its own line saying which it equals. One that equals
# none of the four is recorded as differing and the download is kept, if gzip decompresses it
# whole; if gzip does not, the download is deleted and the script stops. 404, which the host
# answered for the .done files of three other days on 2026-12-12, is recorded and the script goes
# on; any other status stops it.
# Whenever the script stops after its first request, FILE.fetch-failed.txt says where and holds
# what was known by then; the .done file and its record stay.
#
# speed makes one GET of its own, for the first 32 MiB of the development file (a range request)
# and for 30 s at most, and keeps none of the bytes. speed.fetch.txt records the bytes that came,
# the seconds they took and their quotient in whole bytes per second. With BYTES, the seconds that
# many bytes would take at that rate; with SECONDS too, the seconds left when the step began,
# whether they fit in those less this request's own seconds, rounded up. A rate is measured only
# from a request that ended whole, with at least the 32 MiB (a server that ignores the range sends
# the whole file), or at its 30 s; the record's line "measured" says yes, or no and why. Exit
# status 0: measured, and the bytes fit or nothing was asked; 1: not measured (curl ended another
# way, as when the connection broke; another answer than 200 or 206; an answer that ended with
# fewer bytes than asked for; or less than one byte per second); 3: measured, and the bytes do not
# fit. It is the only request of this script that asks for a range, and no file a result reads
# comes from it.
set -euo pipefail

BASE=https://emi.nasdaq.com/ITCH
DONE_NAME=
HELD_OUT_V3_DONE=S112825-v50.txt.done
SPEED_BYTES=33554432  # 32 MiB
SPEED_S=30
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
  held-out-v3 | held-out-v4)
    NAME=S112825-v50.txt.gz
    URL="$BASE/Nasdaq%20ITCH/$NAME"
    SIZE=4735308661
    DONE_NAME=$HELD_OUT_V3_DONE
    REPO=$(cd "$(dirname "$0")/.." && pwd)
    if [ "$1" = held-out-v3 ]; then
      DIR=${ITCH_HELD_OUT_V3:?set ITCH_HELD_OUT_V3}
      git -C "$REPO" merge-base --is-ancestor protocol-v3 HEAD 2>/dev/null ||
        { echo "this tree lacks the tag protocol-v3; the held-out file of 2025-11-28 is not fetched before it" >&2; exit 1; }
      # Version 3's reads of the file are done; until the tag protocol-v4, version 4 forbids any.
      git -C "$REPO" merge-base --is-ancestor protocol-v4 HEAD 2>/dev/null ||
        { echo "this tree lacks the tag protocol-v4; version 4 does not fetch the file of 2025-11-28 before it" >&2; exit 1; }
    else
      DIR=${ITCH_HELD_OUT_V4:?set ITCH_HELD_OUT_V4}
      git -C "$REPO" merge-base --is-ancestor protocol-v4 HEAD 2>/dev/null ||
        { echo "this tree lacks the tag protocol-v4; version 4 does not fetch the file of 2025-11-28 before it" >&2; exit 1; }
      [ -z "$(git -C "$REPO" status --porcelain)" ] ||
        { echo "this tree is not clean; version 4 fetches the file of 2025-11-28 from a clean clone only" >&2; exit 1; }
    fi
    ;;
  done-format)
    DIR=${ITCH_DATA:?set ITCH_DATA}/done-format
    NAME=${2:-}
    [[ $NAME =~ ^S[0-9]{6}-v50\.txt\.done$ ]] ||
      { echo "usage: fetch.sh done-format S<MMDDYY>-v50.txt.done" >&2; exit 2; }
    [ "$NAME" != "$HELD_OUT_V3_DONE" ] ||
      { echo "$NAME belongs to the held-out file of 2025-11-28; only held-out-v3 and held-out-v4 request it" >&2; exit 1; }
    URL="$BASE/Nasdaq%20ITCH/$NAME"
    ;;
  speed)
    DIR=${ITCH_DATA:?set ITCH_DATA}/speed
    NAME=20191230.BX_ITCH_50.gz
    URL="$BASE/Nasdaq%20BX%20ITCH/$NAME"
    WANT=${2:-} LEFT=${3:-}
    [[ $# -le 3 && $WANT =~ ^([1-9][0-9]*)?$ && $LEFT =~ ^[0-9]*$ ]] && { [ -n "$WANT" ] || [ -z "$LEFT" ]; } ||
      { echo "usage: fetch.sh speed [BYTES [SECONDS]]" >&2; exit 2; }
    ;;
  *)
    echo "usage: fetch.sh development|final|held-out-bx|held-out-main|held-out-v3|held-out-v4|done-format NAME|speed [BYTES [SECONDS]]" >&2
    exit 2
    ;;
esac

# What a .done file says: its size, its SHA-256, the digests it states (every longest run of
# hexadecimal digits that is 32 or 64 digits long) and its text, on one line, with a backslash
# before n, r and t for those characters and ? for every other byte that does not print.
done_lines() {
  local digests
  digests=$(LC_ALL=C grep -aoiE '[0-9a-f]+' "$1" | awk 'length($0) == 32 || length($0) == 64' |
    tr 'A-F' 'a-f' | sort -u | paste -sd' ' || true)
  echo "done_bytes: $(stat -c %s "$1")"
  echo "done_sha256: $(sha256sum "$1" | cut -d' ' -f1)"
  echo "done_digests: ${digests:-none}"
  echo "done_text: $(LC_ALL=C sed -z 's/\\/\\\\/g; s/\n/\\n/g; s/\r/\\r/g; s/\t/\\t/g' "$1" | LC_ALL=C tr -c ' -~' '?')"
}

# The record of the .done file $1, requested at $2 with the HTTP status $3; what it says with 200.
done_record() {
  echo "file: $1"
  echo "url: $2"
  echo "requested_utc: $START"
  echo "http_status: ${3:-none}"
  [ "$3" != 200 ] || done_lines "$1"
}

# One GET of $2 into the file $1, with the further options of curl after them; prints the HTTP
# status, and how curl ended if it failed.
get() {
  local out=$1 url=$2
  shift 2
  curl --silent --show-error --proto '=https' "$@" --output "$out" --write-out '%{http_code}' "$url" ||
    printf ', curl ended with status %s' "$?"
}

mkdir -p "$DIR"
cd "$DIR"

if [ "$1" = done-format ]; then
  [ ! -e "$NAME" ] && [ ! -e "$NAME.fetch.txt" ] || { echo "$DIR/$NAME exists; not fetching again" >&2; exit 1; }
  START=$(date -u +%FT%TZ)
  STATUS=$(get "$NAME" "$URL" --max-filesize 4096)
  done_record "$NAME" "$URL" "$STATUS" > "$NAME.fetch.txt"
  cat "$NAME.fetch.txt"
  [ "$STATUS" = 200 ] || { rm -f "$NAME"; exit 1; }
  exit 0
fi

if [ "$1" = speed ]; then
  [ ! -e speed.fetch.txt ] || { echo "$DIR/speed.fetch.txt exists; not measuring again" >&2; exit 1; }
  START=$(date -u +%FT%TZ)
  ENDED=0
  GOT=$(curl --silent --show-error --proto '=https' --range "0-$((SPEED_BYTES - 1))" --max-time "$SPEED_S" \
    --output speed.part --write-out '%{http_code} %{size_download} %{time_total}' "$URL") || ENDED=$?
  rm -f speed.part
  read -r STATUS BYTES TOOK <<< "$GOT" || true
  # Only a request that ended whole or at its time limit measures a rate: a connection that broke
  # or a short answer says nothing of how long the files would take.
  RATE=none WHY=
  if [ "$ENDED" != 0 ] && [ "$ENDED" != 28 ]; then
    WHY="curl ended with status $ENDED, neither whole nor at its $SPEED_S s"
  elif ! [[ $STATUS =~ ^20[06]$ && $BYTES =~ ^[0-9]+$ && $TOOK =~ ^[0-9]+(\.[0-9]+)?$ ]]; then
    WHY="the answer was HTTP ${STATUS:-none}"
  elif [ "$ENDED" = 0 ] && [ "$BYTES" -lt "$SPEED_BYTES" ]; then
    WHY="the answer ended after $BYTES of $SPEED_BYTES bytes"
  else
    RATE=$(awk -v b="$BYTES" -v t="$TOOK" 'BEGIN { printf "%d", (t > 0) ? b / t : 0 }')
    [ "$RATE" -ge 1 ] || WHY="less than one byte per second"
  fi
  FITS="not asked"
  {
    echo "file: $NAME, bytes 0 to $((SPEED_BYTES - 1)), $SPEED_S s at most"
    echo "url: $URL"
    echo "requested_utc: $START"
    echo "http_status: ${STATUS:-none}"
    echo "curl_status: $ENDED"
    echo "bytes: ${BYTES:-none}"
    echo "seconds: ${TOOK:-none}"
    echo "bytes_per_second: $RATE"
    echo "measured: ${WHY:+no, }${WHY:-yes}"
    if [[ -z $WHY && -n $WANT ]]; then
      NEED=$(((WANT + RATE - 1) / RATE))
      echo "downloads_bytes: $WANT"
      echo "downloads_seconds: $NEED"
      if [ -n "$LEFT" ]; then
        # This request's own seconds, rounded up, are no longer left.
        AFTER=$((LEFT - $(awk -v t="$TOOK" 'BEGIN { s = int(t); print (s < t) ? s + 1 : s }')))
        FITS=yes
        [ "$NEED" -le "$AFTER" ] || FITS=no
        echo "seconds_left: $LEFT"
        echo "seconds_left_after_measuring: $AFTER"
      fi
      echo "fits: $FITS"
    fi
  } > speed.fetch.txt
  cat speed.fetch.txt
  [ -z "$WHY" ] || exit 1
  [ "$FITS" != no ] || exit 3
  exit 0
fi

if [ -e "$NAME" ] || [ -e "$NAME.part" ] || [ -e "$NAME.md5sum.part" ] ||
  { [ -n "$DONE_NAME" ] &&
    { [ -e "$DONE_NAME" ] || [ -e "$DONE_NAME.part" ] || [ -e "$DONE_NAME.fetch.txt" ]; }; }; then
  echo "$DIR/$NAME or a .part of it exists; not fetching again" >&2
  exit 1
fi

# The downloads land in .part files, which are removed unless they pass; only a complete file of
# the listed size, with the MD5 its checksum file states if the host has one, carries the name.
trap 'rm -f "$NAME.part" "$NAME.md5sum.part" ${DONE_NAME:+"$DONE_NAME.part"}' EXIT
START=$(date -u +%FT%TZ)
STATUS= BYTES= MD5= SHA= MD5_STATUS= DONE_STATUS= STREAM_MD5= STREAM_SHA=
DONE_DIGESTS=()

# Stops the script: the reason goes to standard error and, with what is known by now, to
# FILE.fetch-failed.txt.
stop() {
  echo "$1" >&2
  {
    echo "file: $NAME"
    echo "url: $URL"
    echo "requested_utc: $START"
    echo "stopped: $1"
    echo "http_status: ${STATUS:-not requested}"
    echo "bytes: ${BYTES:-unknown} (directory listing: $SIZE)"
    echo "md5: ${MD5:-not computed}"
    echo "md5sum_http_status: ${MD5_STATUS:-not requested}"
    echo "sha256: ${SHA:-not computed}"
    if [ -n "$DONE_NAME" ]; then
      echo "done_file: $DONE_NAME"
      echo "done_http_status: ${DONE_STATUS:-none}"
      [ ! -e "$DONE_NAME" ] || done_lines "$DONE_NAME"
      [ "${#DONE_DIGESTS[@]}" = 0 ] || printf '%s\n' "${DONE_DIGESTS[@]}"
      echo "stream_md5: ${STREAM_MD5:-not computed}"
      echo "stream_sha256: ${STREAM_SHA:-not computed}"
      echo "commit: $(git -C "$REPO" rev-parse HEAD)"
    fi
  } > "$NAME.fetch-failed.txt"
  exit 1
}

if [ -n "$DONE_NAME" ]; then
  DONE_STATUS=$(get "$DONE_NAME.part" "${URL%/*}/$DONE_NAME" --max-filesize 4096)
  case "$DONE_STATUS" in
    200) mv "$DONE_NAME.part" "$DONE_NAME" ;;
    404) rm -f "$DONE_NAME.part" ;;
    *) stop "HTTP ${DONE_STATUS:-none} for ${URL%/*}/$DONE_NAME; stopped" ;;
  esac
  # Recorded before anything is compared with it.
  done_record "$DONE_NAME" "${URL%/*}/$DONE_NAME" "$DONE_STATUS" > "$DONE_NAME.fetch.txt"
fi
MD5_STATUS=$(get "$NAME.md5sum.part" "$URL.md5sum" --max-filesize 4096)
case "$MD5_STATUS" in
  200) ;;
  404) rm -f "$NAME.md5sum.part" ;;
  *) stop "HTTP ${MD5_STATUS:-none} for $URL.md5sum; stopped" ;;
esac
STATUS=$(get "$NAME.part" "$URL")
[ "$STATUS" = 200 ] || stop "HTTP ${STATUS:-none} for $URL; stopped"
BYTES=$(stat -c %s "$NAME.part")
[ "$BYTES" = "$SIZE" ] || stop "$BYTES bytes, the directory lists $SIZE; deleted and stopped"
MD5=$(md5sum "$NAME.part" | cut -d' ' -f1)
SHA=$(sha256sum "$NAME.part" | cut -d' ' -f1)
SHA_MIB=$(head -c 1048576 "$NAME.part" | sha256sum | cut -d' ' -f1)
for h in "$MD5" "$SHA" "$SHA_MIB"; do
  [ -n "$h" ] || stop "a hash could not be computed; stopped"
done
HOST_MD5=none
MD5_MATCH="not checked (HTTP $MD5_STATUS)"
if [ "$MD5_STATUS" = 200 ]; then
  # The file must state one MD5, as 32 hexadecimal digits, and it must be the one computed here.
  HOST_MD5=$(grep -oiE '\b[0-9a-f]{32}\b' "$NAME.md5sum.part" | tr 'A-F' 'a-f' | sort -u | paste -sd' ' || true)
  [ "$HOST_MD5" = "$MD5" ] || stop "the checksum file states MD5 '$HOST_MD5', computed $MD5; deleted and stopped"
  MD5_MATCH=match
  mv "$NAME.md5sum.part" "$NAME.md5sum"
fi
if [ -n "$DONE_NAME" ]; then
  # Each digest the .done file states is compared with the MD5 and the SHA-256 computed here, of
  # the download and, when it is neither of those, of its decompressed stream; its own line says
  # which it equals. One that equals none of the four differs: the download is kept if gzip
  # decompresses it whole, checking every member's CRC-32 and length, and is deleted otherwise.
  # The summary says differs if one digest differs, else match (decompressed stream) if one
  # equals a digest of the stream, else match.
  DONE_MATCH="no digest stated"
  [ "$DONE_STATUS" = 200 ] || DONE_MATCH="not available (HTTP $DONE_STATUS)"
  n=0
  for d in $(sed -n 's/^done_digests: //p' "$DONE_NAME.fetch.txt"); do
    [ "$d" != none ] || continue
    n=$((n + 1))
    case $d in
      "$MD5") kind="the MD5 of the download" ;;
      "$SHA") kind="the SHA-256 of the download" ;;
      *)
        if [ -z "$STREAM_MD5" ]; then
          STREAM_MD5=$(gzip -dc "$NAME.part" 2>/dev/null | md5sum | cut -d' ' -f1) &&
            STREAM_SHA=$(gzip -dc "$NAME.part" 2>/dev/null | sha256sum | cut -d' ' -f1) ||
            STREAM_MD5="none: not a gzip stream" STREAM_SHA="none: not a gzip stream"
        fi
        case $d in
          "$STREAM_MD5") kind="the MD5 of the decompressed stream" ;;
          "$STREAM_SHA") kind="the SHA-256 of the decompressed stream" ;;
          *)
            [ "$STREAM_SHA" != "none: not a gzip stream" ] ||
              stop "$DONE_NAME states '$d', neither the MD5 $MD5 nor the SHA-256 $SHA of the download, and the download does not decompress whole; deleted and stopped"
            kind="none of the four"
            ;;
        esac
        ;;
    esac
    DONE_DIGESTS+=("done_digest_$n: $d, $kind")
  done
  case "${DONE_DIGESTS[*]}" in
    *", none of the four"*) DONE_MATCH=differs ;;
    *"of the decompressed stream"*) DONE_MATCH="match (decompressed stream)" ;;
    *"of the download"*) DONE_MATCH=match ;;
  esac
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
  {
    echo "done_file: $DONE_NAME"
    echo "done_http_status: $DONE_STATUS"
    [ ! -e "$DONE_NAME" ] || done_lines "$DONE_NAME"
    [ "${#DONE_DIGESTS[@]}" = 0 ] || printf '%s\n' "${DONE_DIGESTS[@]}"
    echo "done: $DONE_MATCH"
    echo "stream_md5: ${STREAM_MD5:-not computed}"
    echo "stream_sha256: ${STREAM_SHA:-not computed}"
    echo "commit: $(git -C "$REPO" rev-parse HEAD)"
  } >> "$NAME.fetch.txt"
fi
cat "$NAME.fetch.txt"
