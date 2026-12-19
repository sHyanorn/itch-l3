#!/usr/bin/env python3
"""Writes MeatPy 0.5.0's book after each book message of chosen symbols (PROTOCOL.md 5.1 to 5.4).

Usage: meatpy_dump.py FILE.gz --symbols S1,S2 --out DIR [--copy COPY]

Pass 1: MeatPy's ITCH50MessageReader reads the .gz and ITCH50Writer keeps the messages of the
symbols in DIR/intermediate.itch. With --copy it reads COPY in place of the .gz: the decompressed
copy that `itchl3 inflate FILE.gz --drop O` wrote, without the frames of type O, at which MeatPy
0.5.0 stops (PROTOCOL.md version 3, section 5.1). FILE.gz is still given, for the run log; the
guard checks COPY as it checks FILE.gz, and against the decompressed stream of each guarded day
too (kDecompressedDays in include/itchl3/guard.hpp). Pass 2: one ITCH50MarketProcessor per symbol runs over that
file. Per symbol it writes DIR/SYMBOL.csv in the row format of `itchl3 dump` without the
a2_crossed and a1 columns, DIR/SYMBOL.exceptions.jsonl, and a line of DIR/meatpy-runs.jsonl with the row
count, the exceptions by class and the wall time. The intermediate file, the rows and the
exceptions are row-level data and are deleted after the comparison (DATA.md).

The guard of PROTOCOL.md 1.4, the run log of 1.5 and the refusal of the held-out files of
2020-01-30 before the tag protocol-v2 and of the held-out file of 2025-11-28 before the tag
protocol-v3 apply as in `itchl3`.
"""

import argparse
import datetime
import gzip
import hashlib
import json
import os
import re
import subprocess
import sys
import time

# The final file's fingerprint; tools/test_tools.py checks it against include/itchl3/guard.hpp.
FINAL_SIZE = 3_524_013_057
FINAL_FIRST_MIB_SHA256 = "25cc37f670f9b742e5fe3837845a22272cbb1b983001b0693911196559d02d69"
# The held-out files of 2020-01-30 by name, size and the SHA-256 of the first MiB, never
# decompressed or decoded before the tag protocol-v2 (PROTOCOL.md version 2, section 1.4);
# tools/test_tools.py checks them against include/itchl3/guard.hpp.
HELD_OUT = {"01302020.NASDAQ_ITCH50.gz": 5_597_158_940, "20200130.BX_ITCH_50.gz": 721_906_618}
HELD_OUT_FIRST_MIB_SHA256 = {
    "01302020.NASDAQ_ITCH50.gz": "dc548ebe9347db57ebebb91d4f511905bd296e194e7860d572aa7c788b6ab1b9",
    "20200130.BX_ITCH_50.gz": "49cd0a8feceb3591b4682d2ad623977092ee2f20cf331d0be95fab1edc665078",
}
# The held-out file of 2025-11-28 by name and size, never decompressed or decoded before the tag
# protocol-v3 (PROTOCOL.md version 3, section 1.4). It has no first-MiB hash: the tag comes before
# its download. tools/test_tools.py checks it against include/itchl3/guard.hpp.
HELD_OUT_V3 = {"S112825-v50.txt.gz": 4_735_308_661}
REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def decompressed_days():
    """kDecompressedDays of include/itchl3/guard.hpp: the decompressed stream of each guarded gzip
    file, by that file's name, as (size, SHA-256 of the first MiB)."""
    with open(os.path.join(REPO, "include", "itchl3", "guard.hpp")) as f:
        block = re.search(r"kDecompressedDays\{(.*?)\};", f.read(), re.DOTALL).group(1)
    return {name: (int(size.replace("'", "")), digest)
            for name, size, digest in re.findall(r'\{"([^"]+)", \{([0-9\']+), "([0-9a-f]{64})"\}\}', block)}


DECOMPRESSED = decompressed_days()
RUN_LOG = os.path.join(REPO, "bench-results", "final", "runs.jsonl")
HELD_OUT_RUN_LOG = os.path.join(REPO, "bench-results", "held-out", "runs.jsonl")
HELD_OUT_V3_RUN_LOG = os.path.join(REPO, "bench-results", "held-out-v3", "runs.jsonl")
DEPTH = 5
BOOK_TYPES = frozenset(b"AFECXDU")


class GuardRefusal(Exception):
    def __init__(self, why):
        # Every refusal ends by saying how to get a tree that may read the file.
        super().__init__(why + ". To read it, run from a clean tree of a full git clone, which has "
                         "the protocol tags; a clone made with --depth 1 or a source archive has none")


def first_mib_sha256(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read(1 << 20)).hexdigest()


def is_decompressed_copy(path, names):
    """Whether path is the decompressed stream of one of the gzip files names, by its size or the
    first MiB's hash."""
    days = [fingerprint for name, fingerprint in DECOMPRESSED.items() if name in names]
    return (os.path.getsize(path) in [size for size, _ in days]
            or first_mib_sha256(path) in [digest for _, digest in days])


def is_final_file(path):
    """Either the size or the first MiB's hash is enough (PROTOCOL.md 1.4), of the file or of its
    decompressed stream."""
    if os.path.getsize(path) == FINAL_SIZE:
        return True
    if FINAL_FIRST_MIB_SHA256 is not None and first_mib_sha256(path) == FINAL_FIRST_MIB_SHA256:
        return True
    return is_decompressed_copy(path, ["12302019.NASDAQ_ITCH50.gz"])


def git(*args):
    return subprocess.run(["git", "-C", REPO, *args], capture_output=True, text=True, check=False)


def build_state(apart_from=None):
    """(commit, contains the tag protocol-freeze, clean tree); no git metadata lacks the tag.
    apart_from names one path of the tree that may differ from the commit."""
    apart = ["--untracked-files=all", "--", ".", f":(exclude){apart_from}"] if apart_from else []
    try:
        head = git("rev-parse", "HEAD")
        if head.returncode != 0:
            return "unknown", False, False
        frozen = git("merge-base", "--is-ancestor", "protocol-freeze", "HEAD").returncode == 0
        status = git("status", "--porcelain", *apart)
        return head.stdout.strip(), frozen, status.returncode == 0 and status.stdout == ""
    except OSError:
        return "unknown", False, False


def is_held_out(path):
    """By its name, its size or the first MiB's hash, or as a decompressed copy, by the name
    without .gz, its size or its first MiB's hash; reads at most the first MiB."""
    name = os.path.basename(path)
    return (name in HELD_OUT or name + ".gz" in HELD_OUT
            or os.path.getsize(path) in HELD_OUT.values()
            or first_mib_sha256(path) in HELD_OUT_FIRST_MIB_SHA256.values()
            or is_decompressed_copy(path, HELD_OUT))


def is_held_out_v3(path):
    """By its name or its size, or as a decompressed copy, by the name without .gz, its size or
    its first MiB's hash."""
    name = os.path.basename(path)
    return (name in HELD_OUT_V3 or name + ".gz" in HELD_OUT_V3
            or os.path.getsize(path) in HELD_OUT_V3.values() or is_decompressed_copy(path, HELD_OUT_V3))


def v2_tagged():
    """Whether HEAD contains the tag protocol-v2; no git metadata lacks it."""
    try:
        return git("merge-base", "--is-ancestor", "protocol-v2", "HEAD").returncode == 0
    except OSError:
        return False


def v3_tagged():
    """Whether HEAD contains the tag protocol-v3; no git metadata lacks it."""
    try:
        return git("merge-base", "--is-ancestor", "protocol-v3", "HEAD").returncode == 0
    except OSError:
        return False


def enforce_guard(path):
    """Returns whether path is the final file; refuses it unless the tree is tagged and clean.
    Refuses a held-out file unless the tree contains its tag, protocol-v2 or protocol-v3, and is
    clean."""
    if is_held_out_v3(path):
        # Its run log is written into the tree by the runs before this one (version 3, 1.4).
        commit, _, clean = build_state(os.path.relpath(HELD_OUT_V3_RUN_LOG, REPO))
        tagged = v3_tagged()
        if not (tagged and clean):
            raise GuardRefusal(
                f"{path} is the held-out file of 2025-11-28; this tree (commit {commit}, "
                f"{'clean' if clean else 'dirty'}, {'contains' if tagged else 'lacks'} the tag "
                "protocol-v3) may not read it (PROTOCOL.md version 3, 1.4)")
    if is_held_out(path):
        commit, _, clean = build_state()
        tagged = v2_tagged()
        if not (tagged and clean):
            raise GuardRefusal(
                f"{path} is a held-out file of 2020-01-30; this tree (commit {commit}, "
                f"{'clean' if clean else 'dirty'}, {'contains' if tagged else 'lacks'} the tag "
                "protocol-v2) may not read it (PROTOCOL.md version 2, 1.4)")
    if not is_final_file(path):
        return False
    commit, frozen, clean = build_state()
    if not (frozen and clean):
        raise GuardRefusal(
            f"{path} is the final file; this tree (commit {commit}, "
            f"{'clean' if clean else 'dirty'}, {'contains' if frozen else 'lacks'} the tag "
            "protocol-freeze) may not read it (PROTOCOL.md 1.4)")
    return True


def utc_now():
    return datetime.datetime.now(datetime.UTC).strftime("%Y-%m-%dT%H:%M:%SZ")


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


class RunLog:
    """Start and end lines of PROTOCOL.md 1.5, in the format `itchl3` writes, to the log at path."""

    def __init__(self, command, path):
        self.path = path
        self.commit = build_state()[0]
        self.start = utc_now()
        self._append({"event": "start", "commit": self.commit, "start_utc": self.start,
                      "command": command})

    def finish(self, exit_status, outputs):
        out = []
        for p in outputs:
            entry = {"path": p, "sha256": sha256_file(p) if os.path.exists(p) else None}
            out.append(entry)
        self._append({"event": "end", "commit": self.commit, "start_utc": self.start,
                      "end_utc": utc_now(), "exit_status": exit_status, "outputs": out})

    def _append(self, record):
        os.makedirs(os.path.dirname(self.path), exist_ok=True)
        with open(self.path, "a") as f:
            f.write(json.dumps(record, separators=(",", ":")) + "\n")


class CountingFile:
    """Counts the decompressed bytes handed to MeatPy's reader."""

    def __init__(self, f):
        self.f = f
        self.bytes = 0
        self.eof = False

    def read(self, n=-1):
        data = self.f.read(n)
        self.bytes += len(data)
        self.eof = self.eof or not data or (n > 0 and len(data) < n)
        return data


def write_intermediate(path, symbols, intermediate, copy=None):
    """Pass 1, over the .gz at path or, if copy is given, over that decompressed copy. Returns
    what MeatPy's reader got through: messages, the bytes they span, the decompressed bytes read,
    and whether the input ended with BinaryFILE's end frame (C4)."""
    from meatpy.itch50 import ITCH50MessageReader, ITCH50Writer

    messages = consumed = 0
    end_frame = False
    opener = open if copy else gzip.open
    with opener(copy or path, "rb") as raw, ITCH50Writer(intermediate, symbols=symbols) as writer:
        stream = CountingFile(raw)
        try:
            # The reader's own framing over the decompressed stream; counting needs the handle.
            for message in ITCH50MessageReader()._read_messages(stream):
                messages += 1
                consumed += 2 + message.message_size
                writer.process_message(message)
        except ValueError:
            # MeatPy raises on a payload of length zero (PROTOCOL.md 5.2): the end frame only if
            # nothing follows it.
            if not (stream.f.read(1) == b"" and stream.bytes == consumed + 2):
                raise
            end_frame = True
            consumed += 2
    return {"messages": messages, "message_bytes": consumed, "stream_bytes": stream.bytes,
            "end_frame": end_frame}


def levels_of(lob):
    fields = []
    bids = lob.bid_levels[:DEPTH] if lob is not None else []
    asks = lob.ask_levels[:DEPTH] if lob is not None else []
    for k in range(DEPTH):
        for side in (bids, asks):
            if k < len(side):
                fields += [str(side[k].price), str(side[k].volume)]
            else:
                fields += ["", ""]
    return fields


def exception_record(e, position, row):
    rec = {"position": position, "row": row, "class": type(e).__name__,
           "message": str(e.args[1] if len(e.args) > 1 else e)[:300]}
    if type(e).__name__ == "ExecutionPriorityExceptionList" and len(e.args) > 1:
        # Each held error carries the timestamp and the order reference (meatpy/level.py).
        rec["held"] = [[str(x.args[2]), x.args[3]] if len(x.args) > 3 else [str(x)]
                       for x in e.args[1]]
    return rec


def process_symbol(symbol, intermediate, out_dir):
    """Pass 2 for one symbol. Returns its line of meatpy-runs.jsonl."""
    from meatpy.itch50 import ITCH50MarketProcessor, ITCH50MessageReader

    start = time.monotonic()
    padded = f"{symbol:<8}".encode("ascii")
    # The date only offsets MeatPy's own timestamps; rows carry the messages' nanoseconds.
    processor = ITCH50MarketProcessor(symbol, datetime.datetime(1970, 1, 1))
    locate = None
    rows = 0
    counts = {}
    header = ["timestamp", "type", "ref"]
    for k in range(1, DEPTH + 1):
        header += [f"{k}_bid_price", f"{k}_bid_shares", f"{k}_ask_price", f"{k}_ask_shares"]
    with open(os.path.join(out_dir, symbol + ".csv"), "w") as rows_f, \
            open(os.path.join(out_dir, symbol + ".exceptions.jsonl"), "w") as exc_f:
        rows_f.write(",".join(header) + "\n")

        def record(e, position, row):
            counts[type(e).__name__] = counts.get(type(e).__name__, 0) + 1
            exc_f.write(json.dumps(exception_record(e, position, row)) + "\n")

        with ITCH50MessageReader(intermediate) as reader:
            for position, message in enumerate(reader):
                mtype = message.type
                if mtype == b"R" and message.stock == padded:
                    locate = message.stock_locate
                try:
                    processor.process_message(message)
                except Exception as e:  # noqa: BLE001  MeatPy raises bare Exception too; recorded
                    record(e, position, rows + 1 if mtype[0] in BOOK_TYPES else None)
                if mtype[0] not in BOOK_TYPES or message.stock_locate != locate:
                    continue
                ref = message.new_ref if mtype == b"U" else message.order_ref
                rows_f.write(",".join([str(message.timestamp), mtype.decode(), str(ref)]
                                      + levels_of(processor.current_lob)) + "\n")
                rows += 1
        if processor.current_lob is not None:
            try:
                processor.current_lob.end_of_day()
            except Exception as e:  # noqa: BLE001  as above
                record(e, "end of day", None)
    return {"symbol": symbol, "completed": locate is not None, "locate": locate, "rows": rows,
            "exceptions": counts, "seconds": round(time.monotonic() - start, 3)}


def run(path, symbols, out_dir, copy=None):
    os.makedirs(out_dir, exist_ok=True)
    intermediate = os.path.join(out_dir, "intermediate.itch")
    # ITCH50Writer appends; an earlier run's summary must not outlive a run that fails.
    for stale in (intermediate, os.path.join(out_dir, "meatpy-runs.jsonl")):
        if os.path.exists(stale):
            os.remove(stale)
    start = time.monotonic()
    pass1 = write_intermediate(path, symbols, intermediate, copy)
    pass1["seconds"] = round(time.monotonic() - start, 3)
    with open(os.path.join(out_dir, "meatpy-runs.jsonl"), "w") as runs:
        runs.write(json.dumps({"pass": 1, **pass1}) + "\n")
        print(json.dumps({"pass": 1, **pass1}), flush=True)
        for symbol in symbols:
            result = process_symbol(symbol, intermediate, out_dir)
            runs.write(json.dumps(result) + "\n")
            runs.flush()
            print(json.dumps(result), flush=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("file")
    ap.add_argument("--symbols", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--copy", help="the copy `itchl3 inflate FILE --drop O` wrote, read in place of FILE")
    args = ap.parse_args()
    symbols = args.symbols.split(",")
    inputs = [args.file, *([args.copy] if args.copy else [])]
    try:
        final = [enforce_guard(path) for path in inputs]
    except GuardRefusal as e:
        print(f"meatpy_dump: {e}", file=sys.stderr)
        return 3
    # A held-out file gets here only from a clean tree that contains its tag.
    log_path = None
    if any(final):
        log_path = RUN_LOG
    elif any(is_held_out_v3(path) for path in inputs):
        log_path = HELD_OUT_V3_RUN_LOG
    elif any(is_held_out(path) for path in inputs):
        log_path = HELD_OUT_RUN_LOG
    command = ["tools/meatpy_dump.py", *sys.argv[1:]]
    log = RunLog(command, log_path) if log_path else None
    outputs = [os.path.join(args.out, "meatpy-runs.jsonl")]
    for s in symbols:
        outputs += [os.path.join(args.out, s + ".csv"), os.path.join(args.out, s + ".exceptions.jsonl")]
    status = 3
    try:
        run(args.file, symbols, args.out, args.copy)
        status = 0
    finally:
        if log:
            log.finish(status, outputs)
    return status


if __name__ == "__main__":
    sys.exit(main())
