#!/usr/bin/env python3
"""Where itch-book spends the time of a day: its work with parts switched off through its own interface.

Usage: itch_book_parts.py FILE OUT.json [--rounds N]

itch-book is the one of the Python that runs this script. FILE is a gzip day; the script unpacks it once
beside OUT.json, under its name without .gz, and removes that copy at its end. Each run is a process of its
own and times the job after the import; a round runs every case, the first changing from round to round.

  gunzip          its generator of unpacked chunks alone, read to the end
  book            the table of symbols alone, so parsing and the books
  best_trades     bbo and trades, prices as floats, its default
  best_fixed      the same with price_type="fixed", which leaves out the division of the prices
  plain_book, plain_best_trades  book and best_trades on the unpacked copy, without the unpacking
"""

import argparse
import json
import os
import resource
import shutil
import statistics
import subprocess
import sys
import time
from importlib.metadata import version
from pathlib import Path

CASES = ("gunzip", "book", "best_trades", "best_fixed", "plain_book", "plain_best_trades")


def one(case, path):
    import itch_book

    start = time.perf_counter()
    if case == "gunzip":
        chunks = itch_book._chunks(path, 8 << 20)
    else:
        feed = itch_book.open(path, price_type="fixed" if case == "best_fixed" else "float")
        chunks = feed.batches(tables=("symbols",) if case.endswith("book") else ("bbo", "trades"))
    for _ in chunks:
        pass
    wall, used = time.perf_counter() - start, resource.getrusage(resource.RUSAGE_SELF)
    return {"wall_s": round(wall, 3), "cpu_s": round(used.ru_utime + used.ru_stime, 3),
            "peak_rss_kib": used.ru_maxrss}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("file")
    parser.add_argument("out")
    parser.add_argument("--rounds", type=int, default=5)
    parser.add_argument("--one", choices=CASES, help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.one:
        print(json.dumps(one(args.one, args.file)))
        return
    import gzip

    plain = Path(args.out).resolve().parent / Path(args.file).name.removesuffix(".gz")
    runs = []
    try:
        with gzip.open(args.file) as source, open(plain, "xb") as target:
            shutil.copyfileobj(source, target, 1 << 20)
        for r in range(args.rounds):
            k = r % len(CASES)
            for case in CASES[k:] + CASES[:k]:
                path = str(plain) if case.startswith("plain") else args.file
                done = subprocess.run([sys.executable, "-I", __file__, path, args.out, "--one", case],
                                      capture_output=True, text=True, check=True,
                                      env=dict(os.environ, OPENBLAS_NUM_THREADS="1"))
                runs.append({"round": r, "case": case, **json.loads(done.stdout)})
    finally:
        plain.unlink(missing_ok=True)
    medians = {case: {key: statistics.median(run[key] for run in runs if run["case"] == case)
                      for key in ("wall_s", "cpu_s", "peak_rss_kib")} for case in CASES}
    report = {"file": Path(args.file).name, "itch-book": version("itch-book"), "rounds": args.rounds,
              "medians": medians, "runs": runs}
    Path(args.out).write_text(json.dumps(report, indent=1) + "\n")
    print(json.dumps(medians, indent=1))


if __name__ == "__main__":
    main()
