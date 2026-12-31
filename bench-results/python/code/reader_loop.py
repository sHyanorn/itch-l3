#!/usr/bin/env python3
"""Wall time and peak memory of a Reader with its book over a whole day: the loop that gives every
message as numpy columns, beside advance, which returns none. No rule is set: the figures are given
as found.

Usage: reader_loop.py FILE OUT.json --commit COMMIT [--rounds N]

itchl3 is the one of the Python that runs this script. Each run is a Python process of its own and
times one pass, from the call to the end of the file, dropping each batch as it reads:

  loop     for batch in itchl3.Reader(FILE, book=True), the batches of 1,048,576 messages
  advance  itchl3.Reader(FILE, book=True).advance(1 << 62)

A round runs both in turn, the first of them changing from round to round. The ratio is that of the
loop's time to advance's in the same round, with its range over the rounds. peak_rss_kib is the most
resident memory of the process.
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
from importlib.metadata import version
from pathlib import Path

CASES = ("loop", "advance")


def one(case, path):
    import itchl3

    start, cpu = time.perf_counter(), time.process_time()
    reader = itchl3.Reader(path, book=True)
    if case == "advance":
        reader.advance(1 << 62)
    else:
        for _ in reader:
            pass
    return {"messages": reader.messages, "wall_s": round(time.perf_counter() - start, 3),
            "cpu_s": round(time.process_time() - cpu, 3),
            "peak_rss_kib": resource.getrusage(resource.RUSAGE_SELF).ru_maxrss}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("file")
    parser.add_argument("out")
    parser.add_argument("--commit")
    parser.add_argument("--rounds", type=int, default=9)
    parser.add_argument("--one", help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.one:
        json.dump(one(args.one, args.file), sys.stdout)
        return
    runs = []
    for r in range(args.rounds):
        for case in CASES if r % 2 == 0 else CASES[::-1]:
            load = round(os.getloadavg()[0], 2)
            done = subprocess.run([sys.executable, __file__, args.file, args.out, "--one", case],
                                  env=dict(os.environ, OPENBLAS_NUM_THREADS="1"), capture_output=True, text=True,
                                  check=True)
            runs.append({"round": r, "case": case, "load_1min": load, **json.loads(done.stdout)})
    medians = {case: {key: statistics.median(run[key] for run in runs if run["case"] == case)
                      for key in ("wall_s", "cpu_s", "peak_rss_kib")} for case in CASES}
    wall = {(run["round"], run["case"]): run["wall_s"] for run in runs}
    ratios = [wall[r, "loop"] / wall[r, "advance"] for r in range(args.rounds)]
    cpu = next(line.split(":", 1)[1].strip() for line in Path("/proc/cpuinfo").read_text().splitlines()
               if line.startswith("model name"))
    result = {"file": Path(args.file).name, "commit": args.commit, "rounds": args.rounds,
              "machine": {"cpus": os.cpu_count(), "cpu_model": cpu, "system": platform.platform(),
                          "python": platform.python_version()},
              "numpy": version("numpy"), "medians": medians,
              "loop over advance": {"median": round(statistics.median(ratios), 3), "min": round(min(ratios), 3),
                                    "max": round(max(ratios), 3)}, "runs": runs}
    Path(args.out).write_text(json.dumps(result, indent=1) + "\n")
    print(json.dumps({"medians": medians, "loop over advance": result["loop over advance"]}, indent=1))


if __name__ == "__main__":
    main()
