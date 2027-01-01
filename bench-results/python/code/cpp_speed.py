#!/usr/bin/env python3
"""The C++ benchmarks of `itchl3 bench` with two builds in turns, to see whether a change slows them.

Usage: cpp_speed.py DAY.gz OUT.json --before ITCHL3 --after ITCHL3 --peak N --peak-pages N [--rounds N]
                    [--only CASE] [--cpu N]

--peak and --peak-pages are the peaks that `itchl3 check` reports for the day, for the open and the paged index.
The runs are held to one CPU. A ratio is that of the cycles of two runs of one round, after over before, for
`latency` that of the median time of a message. The digests of both builds have to be the same.
"""

import argparse
import json
import os
import statistics
import subprocess
import tempfile
from pathlib import Path

CASES = {"handler sorted open": ("handler", "sorted", "open"), "handler sorted paged": ("handler", "sorted", "paged"),
         "handler array open": ("handler", "array", "open"), "handler map open": ("handler", "map", "open"),
         "book sorted open": ("book", "sorted", "open"), "latency sorted open": ("latency", "sorted", "open")}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("day")
    parser.add_argument("out")
    parser.add_argument("--before", required=True)
    parser.add_argument("--after", required=True)
    parser.add_argument("--peak", required=True)
    parser.add_argument("--peak-pages", required=True)
    parser.add_argument("--rounds", type=int, default=7)
    parser.add_argument("--only", action="append", choices=CASES)
    parser.add_argument("--cpu", type=int, default=2)
    args = parser.parse_args()
    os.sched_setaffinity(0, {args.cpu})
    report = {"day": Path(args.day).name, "rounds": args.rounds, "cases": {}}
    for case in args.only or CASES:
        mode, levels, index = CASES[case]
        runs, digests = {"before": [], "after": []}, set()
        for r in range(args.rounds):
            for build in sorted(runs, reverse=r % 2 == 0):
                with tempfile.TemporaryDirectory() as directory:
                    out = f"{directory}/out.json"
                    command = [getattr(args, build), "bench", args.day, "--mode", mode, "--levels", levels, "--index", index,
                               "--peak", args.peak, "--out", out]
                    if index == "paged":
                        command += ["--peak-pages", args.peak_pages]
                    subprocess.run(command, check=True, capture_output=True)
                    found = json.loads(Path(out).read_text())
                digests.add(json.dumps(found.get("digests")))
                runs[build].append({key: found[key] for key in ("cycles", "messages_per_second", "latency") if key in found})
        if len(digests) != 1:
            raise SystemExit(f"{case}: the digests differ")

        def figure(run, mode=mode):
            return run["latency"]["all"]["p50_ns"] if mode == "latency" else run["cycles"]
        ratios = [figure(b) / figure(a) for a, b in zip(runs["before"], runs["after"])]
        report["cases"][case] = {"ratio": [round(v, 3) for v in (statistics.median(ratios), min(ratios), max(ratios))],
                                 **{f"{build}_messages_per_second": statistics.median(run["messages_per_second"] for run in of)
                                    for build, of in runs.items()}, "runs": runs}
        print(case, report["cases"][case]["ratio"], report["cases"][case]["before_messages_per_second"],
              report["cases"][case]["after_messages_per_second"], flush=True)
        Path(args.out).write_text(json.dumps(report, indent=1) + "\n")


if __name__ == "__main__":
    main()
