#!/usr/bin/env python3
"""Wall time, CPU time and peak memory of itchl3 3.1.0 with parts of its work changed or taken away, to
tell which part costs what. The builds are rough: they show a gain and are in no release.

Usage: parts.py FILE OUT.json --builds DIR --commit COMMIT [--rounds N] [--only JOB] [--cpus LIST]
                [--itch-book PYTHON]

DIR/NAME/itchl3 is the package of the build NAME: python/itchl3 of COMMIT, with the module that CMake
builds from python/ with the flags below, and but for `start` after `patch -p1` with
bench-results/python/r7/rough.patch. The Python that runs this script has itchl3 installed, for its
version, and polars. All builds are by one compiler.

  start     -O2, nothing changed
  blocks    -O2 -DX_NOHELPER: the columns of a table share one count and one capacity, and a batch
            starts with room for the rows of the one before, in place of a std::vector a column
  o3        the same with -O3
  thread    -O3: and a Reader with its book fills the columns of each block on a second thread
  prefetch  -O3 -DX_AHEAD=8: as thread, and the index slot of each order message is asked for 8
            messages ahead
  local     -O3 -DX_LOCAL=2: as thread, and four neighbouring references share a place in the index
  row       -O3 -DX_ROW: as o3, and TopRows uses one row object again in place of a new one for each
            message, which holds 32 pointers
  nofill    -O3 -DX_NOFILL: rows of top_levels go to a window of 8,192 rows over and over, not into a
            batch: what the fresh memory of the rows costs, no usable build
  turn      -O3 -DX_NOHELPER -DX_ROW -DX_FILL -DX_INLINE -DX_ROWS=1024 -DX_TURN=256: as row, on one thread;
            the rows of a table wait in a block, 1,024 of top_levels and 256 of the others, and a full
            block is spread over the columns one column after the other
  turn_o2   the same with -O2
  turn_two  -O3 -DX_ROW -DX_FILL -DX_TURN=256: as turn, but a second thread spreads the blocks of
            top_levels, 2,048 rows each, and fills the columns of a Reader with its book as in thread

The jobs each run with the builds that JOBS names, or those of --build, all in turn in each round, the
first changing from round to round. A ratio is that to the first of them in the same round. The time is that of the job, after
the imports. The last ones ask the same question in another way:

  levels_all    top_levels of every symbol at depth 1, and levels_five at depth 5
  best_trades   the program of jobs.py, which reads the file for trades and again for top_levels
  best_one      the same rows from one reading: top_levels of every symbol, with TradeRows beside it
  best_threads  the two iterators in two threads of Python
  bars          the example of README.md, which reads the file for System Events and again for trades
  bars_one      the same from one reading: trades with the numbers of the System Events beside `broken`
  file_trades   `python -m itchl3 convert`; o3 reads once, and again only if a trade was broken
  file_orders   the same with --table orders; ahead_orders reads the next batch while one is written

--itch-book, the Python of an environment with that package, polars and pyarrow, puts the program that
jobs.py has for itch-book into the same rounds, for the jobs that both name.

--cpus holds every run to these CPUs, such as 0,1. The lines for a change are those of jobs.py.
"""

import argparse
import json
import os
import platform
import re
import resource
import runpy
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from jobs import THEIR_COMMANDS, THEIRS

TEN = ["SPY", "QQQ", "TQQQ", "GDX", "UVXY", "IWF", "USB", "KR", "RPAI", "ZYME"]
README = Path(__file__).resolve().parents[3] / "README.md"
JOBS = {"messages_book": ("start", "blocks", "o3", "thread", "turn", "turn_o2", "turn_two"),
        "levels_all": ("start", "blocks", "o3", "row", "turn", "turn_o2", "turn_two"),
        "levels_five": ("start", "blocks", "turn", "turn_two"), "orders": ("start", "blocks", "turn", "turn_o2"),
        "best_trades": ("start", "turn"), "best_one": ("turn", "turn_two"), "bars": ("start",),
        "bars_one": ("turn",), "file_trades": ("start", "turn"), "file_orders": ("start", "turn"),
        "ahead_orders": ("turn",), "levels_ten": ("start", "turn"), "trades": ("start", "turn"),
        "messages": ("start", "turn"), "book": ("start", "turn"), "best_threads": ()}
SAME = {"best_one": "best_trades", "best_threads": "best_trades", "bars_one": "bars", "ahead_orders": "file_orders"}


def drain(batches):
    for _ in batches:
        pass


def example():
    examples = re.findall(r"^```python\n(.*?)^```$", README.read_text(encoding="utf-8"), re.MULTILINE | re.DOTALL)
    (bars,) = [example for example in examples if "bars = " in example]
    return bars.replace('"sample.itch.gz"', "day")


def their_job(name, day, scratch):
    if name in THEIR_COMMANDS:
        words = {"DAY": day, "OUT": f"{scratch}/out"}
        sys.argv = ["itch2parquet", *(words.get(word, word) for word in THEIR_COMMANDS[name][2:])]
        try:
            runpy.run_module("itch_book", run_name="__main__")
        except SystemExit as end:
            if end.code:
                raise
    else:
        exec(THEIRS["messages" if name == "messages_book" else name], {"day": day})  # noqa: S102


def job(name, day, scratch):
    import itchl3

    def best(symbols):
        return itchl3.top_levels(day, symbols, depth=1, market="B")

    def announced():
        return list(dict.fromkeys(s.decode().strip() for s in next(itchl3.Reader(day))["R"]["stock"].tolist()))

    def convert(table):
        sys.argv = ["itchl3", "convert", day, f"{scratch}/out.parquet", "--table", table]
        runpy.run_module("itchl3", run_name="__main__")

    if name == "book":
        itchl3.Reader(day, book=True).advance(1 << 62)
    elif name in ("messages", "messages_book"):
        drain(itchl3.Reader(day, book=name == "messages_book"))
    elif name in ("trades", "orders"):
        drain(getattr(itchl3, name)(day))
    elif name == "levels_ten":
        drain(best(TEN))
    elif name == "levels_five":
        drain(itchl3.top_levels(day, announced(), market="B"))
    elif name in ("levels_all", "best_one"):
        if name == "best_one":
            os.environ["FUSE"] = "1"
        drain(best(announced()))
    elif name == "best_trades":
        trades = itchl3.trades(day)
        drain(trades)
        drain(best(list(trades.symbols.values())))
    elif name == "best_threads":
        from concurrent.futures import ThreadPoolExecutor

        with ThreadPoolExecutor() as pool:
            for done in [pool.submit(drain, itchl3.trades(day)), pool.submit(drain, best(announced()))]:
                done.result()
    elif name in ("bars", "bars_one"):
        code = example()
        if name == "bars_one":
            code = re.sub(r"^events = .*\n^start, end = .*\n", "", code, flags=re.MULTILINE)
            code = code.replace("price, cross = ", 'start, end = trades.events["Q"], trades.events["M"]\nprice, cross = ')
        exec(code, {"day": day})  # noqa: S102  README.md of this repository
    else:
        if name == "ahead_orders":
            os.environ["AHEAD"] = "1"
        convert("trades" if name == "file_trades" else "orders")


def spread(values):
    return {"median": round(statistics.median(values), 3), "min": round(min(values), 3), "max": round(max(values), 3)}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("file")
    parser.add_argument("out")
    parser.add_argument("--builds", required=True)
    parser.add_argument("--commit")
    parser.add_argument("--rounds", type=int, default=5)
    parser.add_argument("--only", action="append", choices=JOBS)
    parser.add_argument("--build", action="append")
    parser.add_argument("--cpus")
    parser.add_argument("--itch-book", metavar="PYTHON")
    parser.add_argument("--one", nargs=2, help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.one:
        build, name = args.one
        if args.cpus:
            os.sched_setaffinity(0, {int(cpu) for cpu in args.cpus.split(",")})
        if build == "itch-book":
            import itch_book  # noqa: F401
        else:
            sys.path.insert(0, f"{args.builds}/{build}")
            import itchl3  # noqa: F401
        import polars  # noqa: F401

        with tempfile.TemporaryDirectory(dir=args.out) as scratch, open(os.devnull, "w") as nothing:
            out, sys.stdout = sys.stdout, nothing
            start, before = time.perf_counter(), resource.getrusage(resource.RUSAGE_SELF)
            (their_job if build == "itch-book" else job)(name, args.file, scratch)
            wall, used = time.perf_counter() - start, resource.getrusage(resource.RUSAGE_SELF)
            sys.stdout = out
        cpu = used.ru_utime + used.ru_stime - before.ru_utime - before.ru_stime
        print(json.dumps({"wall_s": round(wall, 3), "cpu_s": round(cpu, 3), "peak_rss_kib": used.ru_maxrss}))
        return

    if args.build:
        JOBS.update(dict.fromkeys(JOBS, args.build))
    cases = [[(name, build) for build in JOBS[name]] for name in args.only or [n for n in JOBS if n not in SAME]]
    for case in cases:
        case += [(name, build) for name, first in SAME.items() if first == case[0][0] for build in JOBS[name]]
        if args.itch_book and case[0][0] in {"messages_book", *THEIRS, *THEIR_COMMANDS}:
            case.append((case[0][0], "itch-book"))
    cpu = next(line.split(":", 1)[1].strip() for line in Path("/proc/cpuinfo").read_text().splitlines()
               if line.startswith("model name"))
    compiler = subprocess.run(["g++", "--version"], capture_output=True, text=True, check=True).stdout.split("\n")[0]
    report = {"file": Path(args.file).name, "commit": args.commit, "rounds": args.rounds, "held_to_cpus": args.cpus,
              "machine": {"cpus": os.cpu_count(), "cpu_model": cpu, "system": platform.platform(),
                          "python": platform.python_version()}, "compiler": compiler}
    runs, result = [], {}
    for case in cases:
        for r in range(args.rounds):
            k = r % len(case)
            for name, build in case[k:] + case[:k]:
                with tempfile.TemporaryDirectory() as scratch:
                    python = args.itch_book if build == "itch-book" else sys.executable
                    done = subprocess.run([python, __file__, os.path.abspath(args.file), scratch, "--builds",
                                           args.builds, *(["--cpus", args.cpus] if args.cpus else []), "--one", build,
                                           name], capture_output=True, text=True, check=False,
                                          env=dict(os.environ, OPENBLAS_NUM_THREADS="1"))
                if done.returncode != 0:
                    sys.exit(f"{name} {build}: {done.stderr}")
                runs.append({"round": r, "job": name, "build": build, "load_1min": round(os.getloadavg()[0], 2),
                             **json.loads(done.stdout)})
        of = {(run["round"], run["job"], run["build"]): run for run in runs}
        for name, build in case:
            mine = [of[r, name, build] for r in range(args.rounds)]
            ratios = [run["wall_s"] / of[(r, *case[0])]["wall_s"] for r, run in enumerate(mine)]
            of_case = {key: spread([run[key] for run in mine]) for key in ("wall_s", "cpu_s", "peak_rss_kib")}
            result[f"{name} {build}"] = {**of_case, "over": " ".join(case[0]), "ratio": spread(ratios)}
            print(f"{name:13} {build:9} {of_case['wall_s']['median']:6.2f} s  {statistics.median(ratios):.2f} "
                  f"({min(ratios):.2f} to {max(ratios):.2f})  cpu {of_case['cpu_s']['median']:5.1f}  "
                  f"MiB {of_case['peak_rss_kib']['median'] / 1024:.0f}", flush=True)
        Path(args.out).write_text(json.dumps({**report, "results": result, "runs": runs}, indent=1) + "\n")


if __name__ == "__main__":
    main()
