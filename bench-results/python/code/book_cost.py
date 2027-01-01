#!/usr/bin/env python3
"""The time of the book thread alone, or of the package's own jobs, with parts of the work made perfect or
changed: runs rough builds in turns.

Usage: book_cost.py DAY OUT.json --builds DIR --job JOB [--rounds N] [--messages N] CASE...
       book_cost.py DAY.gz OUT.json --packages DIR --job JOB [--rounds N] [--itch-book PYTHON] CASE...

With --builds, DAY is what `book_cost prepare` wrote, and a case runs DIR/BUILD/book_cost (book_cost.cpp).
With --packages it runs the job with the package DIR/BUILD/itchl3 in the Python that runs this script, and
--itch-book adds the case `itch-book` with the package of that Python. The time of a package's job is the wall
time after the imports.

A CASE is BUILD, or BUILD:NAME=VALUE,... with settings for its environment. The first case is the one the
others are compared with. A round runs every case, the first changing from round to round; a ratio is that of
two runs of one round. OUT.json keeps every run and is written after each, and a second call with the same
OUT.json, job and messages goes on where the first stopped.

A build is one compiler call for each source, with -std=c++20 -O2 -DNDEBUG and the switches of its name, and a
package the build of python/CMakeLists.txt with -O2. `base` and `start` are the package's own code, and every
other one that code after `patch -p1` with bench-results/python/r8/rough.patch, which says what each switch
does.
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

JOBS = ("decode", "book", "trades", "best_trades")
THEIRS = {"book": ("symbols",), "trades": ("trades",), "best_trades": ("bbo", "trades")}


def one(package, job, day):
    if package == "itch-book":
        import itch_book

        start = time.perf_counter()
        tables = itch_book.open(day).batches(tables=THEIRS[job])
    else:
        sys.path.insert(0, package)
        import itchl3

        start = time.perf_counter()
        if job == "book":
            itchl3.Reader(day, book=True).advance(1 << 62)
        tables = {"book": list, "trades": lambda: itchl3.trades(day),
                  "best_trades": lambda: itchl3.top_levels(day, depth=1, market="Q", trades=True)}[job]()
    for _ in tables:
        pass
    wall, used = time.perf_counter() - start, resource.getrusage(resource.RUSAGE_SELF)
    return {"seconds": round(wall, 3), "cpu_s": round(used.ru_utime + used.ru_stime, 3),
            "minor_faults": used.ru_minflt, "peak_rss_kib": used.ru_maxrss}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("day")
    parser.add_argument("out")
    parser.add_argument("--builds")
    parser.add_argument("--packages")
    parser.add_argument("--itch-book", metavar="PYTHON")
    parser.add_argument("--job", required=True, choices=JOBS)
    parser.add_argument("--rounds", type=int, default=3)
    parser.add_argument("--messages", type=int)
    parser.add_argument("--one", action="store_true", help=argparse.SUPPRESS)
    parser.add_argument("cases", nargs="+")
    args = parser.parse_args()
    if args.one:
        print(json.dumps(one(args.cases[0], args.job, args.day)))
        return
    out = Path(args.out)
    report = json.loads(out.read_text()) if out.exists() else {
        "day": Path(args.day).name, "job": args.job, "messages": args.messages,
        "what": "the package" if args.packages else "the book thread",
        "machine": {"cpus": os.cpu_count(), "system": platform.platform()}, "cases": {}, "runs": []}
    if (report["job"], report["messages"]) != (args.job, args.messages):
        raise SystemExit(f"{out} holds other runs")
    cases = args.cases + (["itch-book"] if args.itch_book else [])
    done = {(run["round"], run["case"]) for run in report["runs"]}
    for r in range(args.rounds):
        k = r % len(cases)
        for case in cases[k:] + cases[:k]:
            if (r, case) in done:
                continue
            build, _, settings = case.partition(":")
            env = dict(os.environ, **dict(item.split("=", 1) for item in settings.split(",") if item))
            if args.packages:
                theirs = case == "itch-book"
                command = [args.itch_book if theirs else sys.executable, __file__, args.day, args.out, "--job", args.job,
                           "--one", case if theirs else f"{args.packages}/{build}"]
            else:
                command = [f"{args.builds}/{build}/book_cost", args.job, args.day]
                if args.messages:
                    command.append(str(args.messages))
            run = subprocess.run(command, capture_output=True, text=True, check=True, env=env)
            found = json.loads(run.stdout)
            if "ns" in found:
                ns = found.pop("ns")
                found.update(seconds=round(ns / 1e9, 3), ns_per_message=round(ns / found["messages"], 1))
            report["runs"].append({"round": r, "case": case, **found})
            out.write_text(json.dumps(report, indent=1) + "\n")
    of = {(run["round"], run["case"]): run for run in report["runs"]}
    report["rounds"] = args.rounds
    for case in cases:
        mine = [of[r, case] for r in range(args.rounds)]
        ratios = [run["seconds"] / of[r, cases[0]]["seconds"] for r, run in enumerate(mine)]
        found = {"seconds": round(statistics.median(run["seconds"] for run in mine), 3),
                 "ratio": [round(value, 3) for value in (statistics.median(ratios), min(ratios), max(ratios))],
                 "peak_rss_mib": round(statistics.median(run["peak_rss_kib"] for run in mine) / 1024)}
        if not args.packages:
            found["ns_per_message"] = statistics.median(run["ns_per_message"] for run in mine)
            found["digest"] = sorted({run["digest"] for run in mine})
        report["cases"][case] = found
        print(f"{case:34} {found['seconds']:7.2f} s {found.get('ns_per_message', 0):6.1f} ns  {found['ratio'][0]:.3f} "
              f"({found['ratio'][1]:.3f} to {found['ratio'][2]:.3f})  {found['peak_rss_mib']:5} MiB  "
              f"{' '.join(found.get('digest', []))}")
    out.write_text(json.dumps(report, indent=1) + "\n")


if __name__ == "__main__":
    main()
