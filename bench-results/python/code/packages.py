#!/usr/bin/env python3
"""Wall time and peak memory of the itchl3 package at several commits and of the itch-book package,
on a day and on its start, with the machine and its load. Every round runs each case with each
package, the order of the packages turning from round to round.

Usage: packages.py FILE CHECK.json OUT.json --at NAME COMMIT DIR [--at ...] [--rounds N]

FILE is a day whose name gives its date to itch-book, and CHECK.json the report of `itchl3 check` on
it. DIR holds the commit's package, installed with `pip install --target DIR`; itch-book is the one
of the Python that runs this script. The start is the whole messages in the first 40 MiB of FILE,
compressed again at zlib's level 6, so that every package reads it to a clean end; it is written to
a temporary directory and removed. Each run is a Python process of its own and times one pass, from
the call to the last batch, which it drops as it reads:

  book        Reader(FILE, book=True), every message decoded and applied to its book, none returned
  levels_all  top_levels for every symbol the file announces, at depth 5; itch-book's depth table
  levels_ten  the same for the ten symbols of R-b (the report's ranking.compared)
  levels_one  the same for the first of them
  trades_all  trades for every symbol; itch-book's trades table

The two packages' tables differ: itch-book's depth table has a row for each message that changes the
five levels, with the orders of each level and prices as floats. It inflates in a thread of its own,
as itchl3 does since D052, so a wall time may be below the CPU time. OPENBLAS_NUM_THREADS=1 keeps
the threads that numpy starts, unused here, out of the CPU time. peak_rss_kib is the most resident
memory.
"""

import argparse
import gzip
import json
import os
import platform
import resource
import statistics
import subprocess
import sys
import tempfile
import time
import zlib
from importlib.metadata import version
from pathlib import Path

CASES = ("book", "levels_all", "levels_ten", "levels_one", "trades_all")
OTHER = "itch-book"
DEPTH = 5
START, BLOCK = 40 << 20, 1 << 18


def write_start(source, target):
    """Writes the whole messages in the first START bytes of a gzip file; returns their number. It
    holds a block at a time: on Linux a child's peak counts the memory of the process that started it."""
    inflate = zlib.decompressobj(wbits=31)
    tail, messages = b"", 0
    with open(source, "rb") as f, gzip.GzipFile(target, "wb", compresslevel=6, mtime=0) as out:
        for _ in range(START // BLOCK):
            stream, end = tail + inflate.decompress(f.read(BLOCK)), 0
            while (after := end + 2 + int.from_bytes(stream[end:end + 2], "big")) <= len(stream):
                end = after
                messages += 1
            out.write(stream[:end])
            tail = stream[end:]
    return messages


def one(case, package, path, symbols):
    """Runs one case in this process; returns its rows, times and peak memory."""
    rows = 0
    if package == OTHER:
        import itch_book

        start, cpu = time.perf_counter(), time.process_time()
        name = "trades" if case == "trades_all" else "depth"
        chosen = () if case.endswith("_all") else tuple(symbols)
        for batch in itch_book.open(path).batches(tables=(name,), depth=DEPTH, symbols=chosen):
            rows += len(getattr(batch, name)["seq"])
    else:
        import itchl3

        start, cpu = time.perf_counter(), time.process_time()
        if case == "book":
            itchl3.Reader(path, book=True).advance(1 << 62)
        else:
            tables = (itchl3.trades(path, symbols) if case == "trades_all" else
                      itchl3.top_levels(path, symbols, depth=DEPTH, market="B"))
            for table in tables:
                rows += len(table["index"])
    wall = time.perf_counter() - start
    return {"rows": rows, "wall_s": round(wall, 3), "cpu_s": round(time.process_time() - cpu, 3),
            "peak_rss_kib": resource.getrusage(resource.RUSAGE_SELF).ru_maxrss}


def machine():
    model = next((line.split(":", 1)[1].strip() for line in Path("/proc/cpuinfo").read_text().splitlines()
                  if line.startswith("model name")), platform.processor())
    return {"cpus": os.cpu_count(), "cpu_model": model, "system": platform.platform(),
            "python": platform.python_version()}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("file")
    parser.add_argument("check")
    parser.add_argument("out")
    parser.add_argument("--at", nargs=3, action="append", required=True, metavar=("NAME", "COMMIT", "DIR"))
    parser.add_argument("--rounds", type=int, default=3)
    parser.add_argument("--one", nargs=3, metavar=("CASE", "PACKAGE", "PATH"), help=argparse.SUPPRESS)
    args = parser.parse_args()
    report = json.loads(Path(args.check).read_text())
    ten = [s["symbol"] for s in report["ranking"]["compared"]]
    everything = [s["symbol"] for s in report["symbols"] if "symbol" in s]
    if args.one:
        case, package, path = args.one
        symbols = {"levels_ten": ten, "levels_one": ten[:1]}.get(case, everything)
        json.dump(one(case, package, path, symbols), sys.stdout)
        return

    directories = {name: directory for name, _, directory in args.at}
    packages = [*directories, OTHER]
    result = {
        "file": Path(args.file).name,
        "depth": DEPTH,
        "commits": {name: commit for name, commit, _ in args.at},
        OTHER: version(OTHER),
        "numpy": version("numpy"),
        "machine": machine(),
        "symbols": {"ten": ten, "all": len(everything)},
        "rounds": args.rounds,
        "inputs": {},
        "medians": {},
        "runs": [],
    }
    with tempfile.TemporaryDirectory() as directory:
        start = Path(directory) / Path(args.file).name
        inputs = {"start": start, "day": Path(args.file)}
        for which, messages in (("start", write_start(args.file, start)), ("day", report["messages"])):
            result["inputs"][which] = {"file_bytes": inputs[which].stat().st_size, "messages": messages}
        for r in range(args.rounds):
            for which, path in inputs.items():
                for case in CASES:
                    for i in range(len(packages)):
                        package = packages[(r + i) % len(packages)]
                        if (case, package) == ("book", OTHER):  # it gives no book without a table
                            continue
                        load = os.getloadavg()[0]
                        env = dict(os.environ, OPENBLAS_NUM_THREADS="1")
                        if package != OTHER:
                            env["PYTHONPATH"] = str(Path(directories[package]).resolve())
                        done = subprocess.run(
                            [sys.executable, __file__, args.file, args.check, args.out, "--at", "-", "-", "-",
                             "--one", case, package, str(path)],
                            env=env, capture_output=True, text=True, check=True)
                        result["runs"].append({"round": r, "input": which, "case": case, "package": package,
                                               "load_1min": round(load, 2), **json.loads(done.stdout)})
                        print(json.dumps(result["runs"][-1]), file=sys.stderr)
    for which in inputs:
        for case in CASES:
            for package in packages:
                runs = [run for run in result["runs"]
                        if (run["input"], run["case"], run["package"]) == (which, case, package)]
                if runs:
                    result["medians"].setdefault(which, {}).setdefault(case, {})[package] = {
                        key: statistics.median(run[key] for run in runs)
                        for key in ("rows", "wall_s", "cpu_s", "peak_rss_kib")}
    Path(args.out).write_text(json.dumps(result, indent=1) + "\n")


if __name__ == "__main__":
    main()
