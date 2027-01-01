#!/usr/bin/env python3
"""How long a call is open to a Ctrl-C that loses its batch without an error at the next call (D072).

Usage: interrupt_window.py DAY OUT.json [--rounds N] [--trials N] NAME=DIR...

The builds, the calls and what counts as lost are those of interrupts.py, but a timer sends the signal, at a
time drawn evenly from 50 microseconds after the start of the call to 1.5 times its usual length. The share of
the trials that lose a batch, times that range, is the length of the gap. Builds run in turns, a process each.
"""

import argparse
import contextlib
import json
import random
import signal
import statistics
import subprocess
import sys
import time
from pathlib import Path

from interrupts import CALLS

FIRST = 50e-6  # by then the call has begun


def count(package, day, trials, seed):
    sys.path.insert(0, package)
    import itchl3

    signal.signal(signal.SIGALRM, signal.default_int_handler)
    draw, found = random.Random(seed), {}
    for name, (make, call) in CALLS.items():
        usual = []
        for _ in range(50):
            tables = make(itchl3, day)
            call(tables, 1)
            start = time.perf_counter()
            call(tables, 5_000)
            usual.append(time.perf_counter() - start)
        length = statistics.median(usual)
        during = lost = 0
        for _ in range(trials):
            tables, ended = make(itchl3, day), False
            call(tables, 1)
            delay = draw.uniform(FIRST, 1.5 * length)
            with contextlib.suppress(KeyboardInterrupt):
                signal.setitimer(signal.ITIMER_REAL, delay)
                call(tables, 5_000)
                ended = True
                while True:  # the system may hand the signal to a thread of numpy's, which ends no sleep
                    time.sleep(1e-4)
            if ended:
                continue
            during += 1
            try:
                call(tables, 1)
                lost += 1
            except KeyboardInterrupt:
                pass
        found[name] = {"call_us": length * 1e6, "range_us": (1.5 * length - FIRST) * 1e6, "interrupted": during,
                       "lost": lost}
    return found


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("day")
    parser.add_argument("out")
    parser.add_argument("builds", nargs="+")
    parser.add_argument("--rounds", type=int, default=7)
    parser.add_argument("--trials", type=int, default=1000)
    parser.add_argument("--one", type=int)
    args = parser.parse_args()
    if args.one is not None:
        print(json.dumps(count(args.builds[0], args.day, args.trials, args.one)))
        return
    builds, runs = [build.partition("=")[::2] for build in args.builds], []
    for round_ in range(args.rounds):
        for k in range(len(builds)):
            name, package = builds[(k + round_) % len(builds)]
            done = subprocess.run([sys.executable, __file__, args.day, "-", "--one", str(round_), "--trials",
                                   str(args.trials), package], capture_output=True, text=True, check=True)
            runs.append({"round": round_, "build": name, "calls": json.loads(done.stdout)})
    report = {"trials": args.trials, "rounds": args.rounds, "builds": {}, "runs": runs}
    for name, _ in builds:
        report["builds"][name] = {}
        for call in CALLS:
            calls = [run["calls"][call] for run in runs if run["build"] == name]
            gaps = [c["lost"] / args.trials * c["range_us"] for c in calls]
            report["builds"][name][call] = {
                "call_us": round(statistics.median(c["call_us"] for c in calls), 1),
                "interrupted": sum(c["interrupted"] for c in calls), "lost": sum(c["lost"] for c in calls),
                "gap_us": round(statistics.mean(gaps), 2), "gap_us_rounds": [round(gap, 2) for gap in gaps]}
            print(name, call, report["builds"][name][call], flush=True)
    Path(args.out).write_text(json.dumps(report, indent=1) + "\n")


if __name__ == "__main__":
    main()
