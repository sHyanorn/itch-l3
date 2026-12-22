#!/usr/bin/env python3
"""Rows per second of itchl3.top_levels on a whole day, at depth 5, at several commits, with the
machine and its load. Every round runs each case at every commit, the order of the commits turning
from round to round.

Usage: top_levels.py FILE CHECK.json OUT.json --at NAME COMMIT DIR [--at ...] [--rounds N]

CHECK.json is the report of `itchl3 check` on FILE. DIR holds the commit's package, installed with
`pip install --target DIR`, which each run imports through PYTHONPATH with the numpy of the Python
that runs this script. Each run is a Python process of its own and times one pass over the whole
file, from the call to the last batch:

  decode     Reader(FILE) reading every message, returning none: inflating and decoding
  book       Reader(FILE, book=True) the same, applying every message to its book
  none       top_levels for no symbol: decode, the study of `itchl3 dump` and TopRows, no row
  ten        top_levels for the ten symbols of R-b (the report's ranking.compared)
  all        top_levels for every symbol the file announces
  stepped    the loop top_levels replaces, on the file's first 1,048,576 messages: Reader.read(1)
             with book=True, then Reader.depth on both sides after each book message of the ten

Rows per second is rows over the wall time; a row is one book message of a chosen symbol. A batch is
one table (D049), and at the commits before D049 one for each symbol.
"""

import argparse
import json
import os
import platform
import resource
import statistics
import subprocess
import sys
import time
from pathlib import Path

CASES = ("decode", "book", "none", "ten", "all", "stepped")
DEPTH = 5
STEPPED_MESSAGES = 1 << 20


def one(case, path, symbols, file_messages):
    """Runs one case in this process; returns its counts and times."""
    import itchl3

    rows = messages = 0
    start, cpu = time.perf_counter(), time.process_time()
    if case in ("decode", "book"):
        messages = itchl3.Reader(path, book=case == "book").advance(1 << 62)
    elif case in ("none", "ten", "all"):
        messages = file_messages
        for batch in itchl3.top_levels(path, symbols, depth=DEPTH, market="B"):
            tables = [batch] if "timestamp" in batch else batch.values()
            rows += sum(len(table["timestamp"]) for table in tables)
    else:
        reader = itchl3.Reader(path, book=True)
        wanted = set(symbols)
        while messages < STEPPED_MESSAGES and (batch := reader.read(1)):
            messages += 1
            ((mtype, columns),) = batch.items()
            if mtype not in "AFECXDU":
                continue
            locate = int(columns["locate"][0])
            if reader.symbol(locate) in wanted:
                reader.depth(locate, "B", DEPTH)
                reader.depth(locate, "S", DEPTH)
                rows += 1
    wall = time.perf_counter() - start
    out = {"rows": rows, "wall_s": round(wall, 3), "cpu_s": round(time.process_time() - cpu, 3),
           "peak_rss_kib": resource.getrusage(resource.RUSAGE_SELF).ru_maxrss}
    if messages:
        out["messages"] = messages
        out["messages_per_s"] = round(messages / wall)
    if rows:
        out["rows_per_s"] = round(rows / wall)
    return out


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
    parser.add_argument("--one", choices=CASES, help=argparse.SUPPRESS)
    args = parser.parse_args()
    report = json.loads(Path(args.check).read_text())
    symbols = {"none": [], "ten": [s["symbol"] for s in report["ranking"]["compared"]],
               "all": [s["symbol"] for s in report["symbols"] if "symbol" in s]}
    if args.one:
        json.dump(one(args.one, args.file, symbols.get(args.one, symbols["ten"]), report["messages"]),
                  sys.stdout)
        return

    import numpy

    result = {
        "file": Path(args.file).name,
        "file_bytes": Path(args.file).stat().st_size,
        "messages_in_file": report["messages"],
        "depth": DEPTH,
        "commits": {name: commit for name, commit, _ in args.at},
        "numpy": numpy.__version__,
        "machine": machine(),
        "symbols": {"ten": symbols["ten"], "all": len(symbols["all"])},
        "rounds": args.rounds,
        "medians": {},
        "runs": [],
    }
    for r in range(args.rounds):
        for case in CASES:
            for i in range(len(args.at)):
                name, commit, directory = args.at[(r + i) % len(args.at)]
                load = os.getloadavg()[0]
                done = subprocess.run([sys.executable, __file__, args.file, args.check, args.out,
                                       "--at", name, commit, directory, "--one", case],
                                      env=dict(os.environ, PYTHONPATH=str(Path(directory).resolve())),
                                      capture_output=True, text=True, check=True)
                result["runs"].append({"round": r, "case": case, "at": name, "load_1min": round(load, 2),
                                       **json.loads(done.stdout)})
                print(json.dumps(result["runs"][-1]), file=sys.stderr)
    for case in CASES:
        for name in result["commits"]:
            runs = [run for run in result["runs"] if run["case"] == case and run["at"] == name]
            result["medians"].setdefault(case, {})[name] = {
                key: statistics.median(run[key] for run in runs)
                for key in ("wall_s", "cpu_s", "rows_per_s", "messages_per_s", "peak_rss_kib") if key in runs[0]}
    Path(args.out).write_text(json.dumps(result, indent=1) + "\n")


if __name__ == "__main__":
    main()
