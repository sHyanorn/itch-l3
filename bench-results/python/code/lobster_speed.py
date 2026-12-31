#!/usr/bin/env python3
"""Wall time and peak memory of `convert --table lobster` that reads the day four times for all the
symbols together, beside the one that read it four times for each symbol, and whether their files are
the same.

Usage: lobster_speed.py FILE OUT.json --new DIR --commit COMMIT [--old DIR] [--symbols N ...]
       [--rounds N]

DIR holds a package installed with `pip install --target DIR`: the one of COMMIT, and that of commit
0899c2e. The symbols are the N of FILE with the most order messages, five and then fifty without
--symbols. Each run is a Python process of its own that writes the files into a directory of its own,
which is removed. A round runs the first N with each package, the two in turn and the first of them
changing from round to round; the other N run with the new package alone, once a round, as does every
N without --old.

The rules, set before any run and judged on at least three rounds with --old:
  - in every round the two packages write the same files, by their SHA-256;
  - the median over the rounds of the new package's time over the old one's is at most 0.4;
  - no run of the new package takes more than 2 GiB of memory, fifty symbols included.
peak_rss_kib is the most resident memory of the process.
"""

import argparse
import hashlib
import json
import os
import platform
import statistics
import subprocess
import sys
import tempfile
import time
from importlib.metadata import version
from pathlib import Path

RATIO, PEAK_KIB = 0.4, 2 << 20


def most(path, n):
    """The n symbols with the most order messages."""
    import itchl3
    import numpy as np

    tables, counts = itchl3.orders(path), np.zeros(1 << 16, np.int64)
    for table in tables:
        counts += np.bincount(table["locate"], minlength=len(counts))
    return [tables.symbols[int(code)] for code in np.argsort(-counts, kind="stable")[:n]]


def convert(package, path, symbols):
    env = dict(os.environ, OPENBLAS_NUM_THREADS="1", PYTHONPATH=str(Path(package).resolve()))
    load = round(os.getloadavg()[0], 2)
    with tempfile.TemporaryDirectory() as out:
        start = time.perf_counter()
        child = subprocess.Popen([sys.executable, "-m", "itchl3", "convert", path, out, "--table", "lobster",
                                  "--symbols", ",".join(symbols)], env=env)
        _, status, usage = os.wait4(child.pid, 0)
        wall = time.perf_counter() - start
        child.returncode = os.waitstatus_to_exitcode(status)
        if child.returncode:
            sys.exit(f"convert ended with status {child.returncode}")
        digest, bytes_, rows = hashlib.sha256(), 0, 0
        for file in sorted(Path(out).iterdir()):
            digest.update(file.name.encode())
            with file.open("rb") as f:
                while block := f.read(1 << 20):
                    digest.update(block)
                    bytes_ += len(block)
                    rows += block.count(b"\n") if "_message_" in file.name else 0
    return {"load_1min": load, "wall_s": round(wall, 2), "cpu_s": round(usage.ru_utime + usage.ru_stime, 2),
            "peak_rss_kib": usage.ru_maxrss, "events": rows, "bytes": bytes_, "sha256": digest.hexdigest()}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("file")
    parser.add_argument("out")
    parser.add_argument("--new", required=True)
    parser.add_argument("--old")
    parser.add_argument("--commit", required=True)
    parser.add_argument("--symbols", type=int, nargs="+", default=[5, 50])
    parser.add_argument("--rounds", type=int, default=3)
    args = parser.parse_args()
    sys.path.insert(0, str(Path(args.new).resolve()))
    chosen, runs = most(args.file, max(args.symbols)), []
    for r in range(args.rounds):
        for n in args.symbols:
            both = [("old", args.old), ("new", args.new)] if args.old and n == args.symbols[0] else [("new", args.new)]
            for name, package in both[::-1] if r % 2 else both:
                runs.append({"round": r, "symbols": n, "package": name, **convert(package, args.file, chosen[:n])})
                print(json.dumps(runs[-1]), file=sys.stderr)
    news = [run for run in runs if run["package"] == "new"]
    peak = max(run["peak_rss_kib"] for run in news)
    rules = {"peak_rss_kib": {"max": peak, "limit": PEAK_KIB, "met": peak <= PEAK_KIB}}
    if args.old:
        pairs = [[next(run for run in runs if (run["round"], run["symbols"], run["package"])
                       == (r, args.symbols[0], name)) for name in ("new", "old")] for r in range(args.rounds)]
        ratios = [new["wall_s"] / old["wall_s"] for new, old in pairs]
        median = statistics.median(ratios)
        rules["same_files"] = {"met": all(new["sha256"] == old["sha256"] for new, old in pairs)}
        rules["new over old"] = {"median": round(median, 3), "min": round(min(ratios), 3), "max": round(max(ratios), 3),
                                 "limit": RATIO, "met": args.rounds >= 3 and median <= RATIO}
    cpu = next(line.split(":", 1)[1].strip() for line in Path("/proc/cpuinfo").read_text().splitlines()
               if line.startswith("model name"))
    result = {"file": Path(args.file).name, "commit": args.commit, "old": "0899c2e" if args.old else None,
              "symbols": chosen, "rounds": args.rounds,
              "machine": {"cpus": os.cpu_count(), "cpu_model": cpu, "system": platform.platform(),
                          "python": platform.python_version()},
              "numpy": version("numpy"), "polars": version("polars"), "rules": rules, "runs": runs}
    Path(args.out).write_text(json.dumps(result, indent=1) + "\n")
    print(json.dumps(rules, indent=1))


if __name__ == "__main__":
    main()
