#!/usr/bin/env python3
"""What the itchl3 package gives, warns and raises on damaged files, at Ctrl-C and where memory runs out, to
compare two builds.

Usage: damaged.py DAY OUT.json --commit COMMIT [--package DIR]
       damaged.py --compare A.json B.json

itchl3 is that of the Python that runs this script, or DIR/itchl3. DAY is a gzip day. The files are made of its
first 60,000,000 bytes, unpacked, in a temporary directory:

  whole         the whole messages of them, which end before the day does
  cut_frame     without the last 9 bytes, so the stream ends inside a message; cut_plain the same, not gzip
  cut_gzip      the gzip file of `whole` without its last quarter
  damaged_gzip  the gzip file with one byte changed in the middle
  gap           without the messages 1,000,000 to 1,000,999
  no_start      without 50,000 messages after the first 40,000
  wrong_length  the message 1,500,000 one byte longer than its type
  wrong_side    the first Add Order after the message 1,500,000 with the side Z
  unknown_type  1,000 messages of the type z among the others
  two_locates   SPY announced again under another stock locate
  empty, text   a file of no bytes and one of text

For each file and each call the record has the rows of every step, a SHA-256 of every column over all steps, the
warnings, the error's type and text, that of the next call, and what the attributes then hold. --compare fails,
with exit status 1, if one of these differs.

  interrupt   SIGINT 0.02 to 0.3 seconds after a loop's start: the error of the loop, and that of the next call.
              --compare asks for a KeyboardInterrupt each time; where the signal came between two calls, the next
              one gives a table.
  memory      a loop where the process may map 400 to 1,060 MiB more than it has after the import, of which the book
              takes 768 at its start: all rows, by a hash, or an error and then the same error at the next call. The
              step at which memory runs out may differ between builds, so --compare asks only that each build ends
              in one of these two ways.
"""

import argparse
import gzip
import hashlib
import json
import os
import re
import resource
import signal
import subprocess
import sys
import tempfile
import threading
import warnings
from pathlib import Path

BYTES = 60_000_000
TWO = ["SPY", "QQQ"]
CALLS = {
    "reader": lambda i, f: i.Reader(f), "reader_small": lambda i, f: Steps(i.Reader(f), 70_001),
    "reader_book": lambda i, f: i.Reader(f, book=True), "advance": lambda i, f: Advance(i.Reader(f, book=True)),
    "levels": lambda i, f: i.top_levels(f, TWO, depth=3, market="B"),
    "levels_small": lambda i, f: i.top_levels(f, TWO, depth=3, market="B", n=70_001),
    "levels_every": lambda i, f: i.top_levels(f, TWO, depth=3, market="B", every=10**9, n=5_000),
    "trades": lambda i, f: i.trades(f), "trades_two": lambda i, f: i.trades(f, TWO, n=70_001),
    "orders": lambda i, f: i.orders(f), "orders_two": lambda i, f: i.orders(f, TWO, n=70_001)}
ATTRIBUTES = ("messages", "refused", "unknown_types", "symbols", "broken")


class Steps:
    """A Reader's batches of n messages."""

    def __init__(self, reader, n):
        self.reader, self.n = reader, n

    def __next__(self):
        batch = self.reader.read(self.n)
        if not batch:
            raise StopIteration
        return batch

    def __getattr__(self, name):
        return getattr(self.reader, name)


class Advance(Steps):
    """The numbers that advance returns, as tables without columns."""

    def __init__(self, reader):
        super().__init__(reader, 70_001)

    def __next__(self):
        n = self.reader.advance(self.n)
        if n == 0:
            raise StopIteration
        return {"advanced": n}


def write_files(day, directory):
    with gzip.open(day) as f:
        stream = f.read(BYTES)
    starts, at = [], 0
    while at + 2 <= len(stream) and (end := at + 2 + int.from_bytes(stream[at:at + 2], "big")) <= len(stream):
        starts.append(at)
        at = end
    starts.append(at)
    whole = stream[:at]

    def without(first, last):
        return whole[:starts[first]] + whole[starts[last]:]

    def changed(message, offset, new):
        start = starts[message] + offset
        return whole[:start] + new + whole[start + len(new):]
    add = next(m for m in range(1_500_000, len(starts)) if whole[starts[m] + 2:starts[m] + 3] == b"A")
    long = whole[starts[1_500_000]:starts[1_500_001]]
    long = (len(long) - 1).to_bytes(2, "big") + long[2:] + b"\0"
    spy = next(m for m in range(len(starts)) if whole[starts[m] + 13:starts[m] + 21] == b"SPY     "
               and whole[starts[m] + 2:starts[m] + 3] == b"R")
    again = bytearray(whole[starts[spy]:starts[spy + 1]])
    again[3:5] = (60_000).to_bytes(2, "big")
    unknown = b"".join(whole[starts[m]:starts[m + 1]] + b"\0\3zzz" for m in range(1_200_000, 1_201_000))
    packed = gzip.compress(whole, 1, mtime=0)
    middle = len(packed) // 2
    files = {"whole": packed, "cut_frame": gzip.compress(whole[:-9], 1, mtime=0), "cut_plain": whole[:-9],
             "cut_gzip": packed[:len(packed) * 3 // 4],
             "damaged_gzip": packed[:middle] + bytes([packed[middle] ^ 0xFF]) + packed[middle + 1:],
             "gap": without(1_000_000, 1_001_000), "no_start": without(40_000, 90_000),
             "wrong_length": whole[:starts[1_500_000]] + long + whole[starts[1_500_001]:],
             "wrong_side": changed(add, 21, b"Z"),
             "unknown_type": whole[:starts[1_200_000]] + unknown + whole[starts[1_201_000]:],
             "two_locates": whole[:starts[1_300_000]] + bytes(again) + whole[starts[1_300_000]:],
             "empty": b"", "text": b"time,price\n" * 9_000}
    for name, data in files.items():
        (Path(directory) / name).write_bytes(data)
    return list(files)


def said(error, directory=None):
    text = f"{type(error).__name__}: {error}"
    return text.replace(str(directory), "DIR") if directory else text


def record(itchl3, call, path, directory):
    """What the call gives of the file until it stops, and after that."""
    hashes, steps, found = {}, [], {}
    with warnings.catch_warnings(record=True) as caught:
        warnings.simplefilter("always")
        try:
            tables = CALLS[call](itchl3, str(path))
            while True:
                batch = next(tables)
                typed = batch.items() if call.startswith("reader") else [("", batch)]
                rows = {}
                for kind, columns in typed:
                    for name, column in columns.items():
                        if isinstance(column, int):
                            rows[name] = column
                            continue
                        rows[kind] = len(column)
                        hashes.setdefault(f"{kind} {name} {column.dtype}", hashlib.sha256()).update(column)
                steps.append(rows)
        except Exception as error:  # noqa: BLE001  it is what the record is of
            found["error"] = said(error, directory)
        try:
            next(tables)
            found["next"] = "a table"
        except Exception as error:  # noqa: BLE001
            found["next"] = said(error, directory)
        for name in ATTRIBUTES:
            try:
                value = getattr(tables, name)
                found[name] = value.tolist() if hasattr(value, "tolist") else value
                if name == "symbols":
                    found[name] = hashlib.sha256(json.dumps(sorted(value.items())).encode()).hexdigest()
            except (AttributeError, UnboundLocalError):
                pass
            except Exception as error:  # noqa: BLE001
                found[name] = said(error, directory)
    found["warnings"] = [f"{w.category.__name__}: {w.message}".replace(str(directory), "DIR") for w in caught]
    return {"steps": steps, "columns": {name: h.hexdigest() for name, h in sorted(hashes.items())}, **found}


def interrupted(itchl3, call, path, delay):
    """The error of a loop that SIGINT stops, and that of the next call."""
    signal.signal(signal.SIGINT, signal.default_int_handler)  # a shell may start this with SIGINT ignored
    threading.Timer(delay, os.kill, (os.getpid(), signal.SIGINT)).start()
    try:
        while True:  # again where a loop ends before the signal
            tables = CALLS[call](itchl3, str(path))
            while next(tables, None) is not None:
                pass
    except KeyboardInterrupt as error:
        first = said(error)
    try:
        next(tables)
        return [first, "a table"]
    except BaseException as error:  # noqa: BLE001
        return [first, said(error)]


def short_of_memory(itchl3, call, path, mib):
    """All rows by a hash, or the error of the loop and that of the next call."""
    size = int(re.search(r"VmSize:\s+(\d+)", Path("/proc/self/status").read_text()).group(1)) << 10
    resource.setrlimit(resource.RLIMIT_AS, (size + (mib << 20), resource.RLIM_INFINITY))
    tables = None
    try:
        tables = CALLS[call](itchl3, str(path))
        whole = hashlib.sha256()
        for batch in iter(lambda: next(tables, None), None):
            for _, columns in batch.items() if call.startswith("reader") else [("", batch)]:
                for column in columns.values():
                    whole.update(column)
        result = ["all rows", whole.hexdigest()]
    except Exception as error:  # noqa: BLE001
        result = [said(error)]
        if tables is not None:
            try:
                next(tables)
                result.append("a table")
            except Exception as again:  # noqa: BLE001
                result.append(said(again))
    resource.setrlimit(resource.RLIMIT_AS, (resource.RLIM_INFINITY, resource.RLIM_INFINITY))
    return result


def compare(paths):
    a, b = reports = [json.loads(Path(path).read_text()) for path in paths]
    failed = 0
    for case in sorted(a["damaged"].keys() | b["damaged"].keys()):
        if a["damaged"].get(case) != b["damaged"].get(case):
            failed += 1
            print(f"{case}: {a['damaged'].get(case)} against {b['damaged'].get(case)}"[:600])
    for path, report in zip(paths, reports):
        stop, ways = "KeyboardInterrupt: ", {}
        for case, result in {**report["interrupt"], **report["memory"]}.items():
            if case in report["interrupt"]:
                good, way = result in ([stop, stop], [stop, "a table"]), f"interrupted, then {result[1]}"
            else:
                rows = result == report["memory"][f"{case.split()[0]} none"]
                good, way = rows or len(set(result)) == 1, "all rows" if rows else result[0]
            if not good:
                failed += 1
                print(f"{Path(path).name} {case}: {result}"[:600])
            ways[re.sub(r"\d+", "N", way)] = ways.get(re.sub(r"\d+", "N", way), 0) + 1
        print(f"{Path(path).name}: {ways}")
    print(f"{len(a['damaged'])} cases of damaged files, failed in all: {failed}")
    sys.exit(failed > 0)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("day", nargs="?")
    parser.add_argument("out", nargs="?")
    parser.add_argument("--commit")
    parser.add_argument("--package")
    parser.add_argument("--compare", nargs=2)
    parser.add_argument("--one", nargs=4, help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.compare:
        compare(args.compare)
    if args.package:
        sys.path.insert(0, args.package)
    import itchl3

    if args.one:  # memory in a process of its own
        call, path, mib, _ = args.one
        print(json.dumps(short_of_memory(itchl3, call, path, int(mib))))
        return
    report = {"file": Path(args.day).name, "commit": args.commit, "damaged": {}, "interrupt": {}, "memory": {}}
    with tempfile.TemporaryDirectory() as directory:
        for name in write_files(args.day, directory):
            path = Path(directory) / name
            for call in CALLS:
                report["damaged"][f"{name} {call}"] = record(itchl3, call, path, directory)
            report["damaged"][f"{name} check"] = said_check(itchl3, path, directory)
        for call in ("reader_book", "advance", "levels", "trades", "orders"):
            for delay in (0.02, 0.1, 0.3):
                report["interrupt"][f"{call} {delay}"] = interrupted(itchl3, call, Path(directory) / "whole", delay)
        for call in ("reader_book", "levels", "trades", "orders"):
            for mib in ("none", 400, *range(780, 1_061, 20)):
                run = subprocess.run([sys.executable, __file__, *(["--package", args.package] if args.package else []),
                                      "--one", call, str(Path(directory) / "whole"),
                                      "1000000" if mib == "none" else str(mib), "-"],
                                     capture_output=True, text=True, check=False,
                                     env=dict(os.environ, PYTHONWARNINGS="ignore", OPENBLAS_NUM_THREADS="1"))
                report["memory"][f"{call} {mib}"] = (json.loads(run.stdout) if run.returncode == 0 else
                                                     [f"status {run.returncode}", run.stderr[-300:]])
    Path(args.out).write_text(json.dumps(report, indent=1) + "\n")


def said_check(itchl3, path, directory):
    try:
        found = itchl3.check(str(path), market="B")
        found["file"] = found["file"].replace(str(directory), "DIR")
        return hashlib.sha256(json.dumps(found, sort_keys=True).encode()).hexdigest()
    except Exception as error:  # noqa: BLE001
        return said(error, directory)


if __name__ == "__main__":
    main()
