#!/usr/bin/env python3
"""Wall time of trades, top_levels and orders at a commit beside those of 3.0.0, on a whole day.

Usage: orders_speed.py FILE OUT.json --base DIR --new DIR --commit COMMIT [--rounds N]

DIR holds a package installed with `pip install --target DIR`: 3.0.0, and the one of COMMIT. Each run
is a Python process of its own that times one pass, from the call to the last batch, which it drops
as it reads. A round runs every case once with each package, the two in turn and the first of them
changing from round to round:

  levels_one, levels_ten  top_levels at depth 5 for AAPL, and for the ten symbols of R-b on this day
  trades_one, trades_ten  trades for the same
  orders_one              orders for AAPL, with the new package alone, after its levels_one

The rules, set before any run and judged on at least five rounds: for each case of levels and trades,
the median over the rounds of the new package's time over that of 3.0.0 in the same round is at most
1.02; the median of orders_one over the new package's levels_one in the same round is at most 1.3.
The output holds every run, each ratio with its range and whether its rule is met.
"""

import argparse
import json
import os
import platform
import statistics
import subprocess
import sys
import time
from importlib.metadata import version
from pathlib import Path

TEN = ["SPY", "QQQ", "TQQQ", "GDX", "UVXY", "IWF", "USB", "KR", "RPAI", "ZYME"]
CASES = {"levels_one": ["AAPL"], "levels_ten": TEN, "trades_one": ["AAPL"], "trades_ten": TEN}
LIMIT, ORDERS_LIMIT = 1.02, 1.3


def one(case, path):
    import itchl3

    kind, symbols = case.split("_")[0], CASES.get(case, ["AAPL"])
    rows, start = 0, time.perf_counter()
    tables = (itchl3.top_levels(path, symbols, depth=5, market="B") if kind == "levels" else
              getattr(itchl3, kind)(path, symbols))
    for table in tables:
        rows += len(table["index"])
    return {"rows": rows, "wall_s": round(time.perf_counter() - start, 4), "version": itchl3.__version__}


def ratio(runs, new, old, limit):
    """The ratios of the rounds of new = (case, package) over old, against the limit."""
    wall = {(r["round"], r["case"], r["package"]): r["wall_s"] for r in runs}
    ratios = [wall[(n, *new)] / wall[(n, *old)] for n in sorted({r["round"] for r in runs})]
    median = statistics.median(ratios)
    return {"median": round(median, 4), "min": round(min(ratios), 4), "max": round(max(ratios), 4),
            "limit": limit, "met": len(ratios) >= 5 and median <= limit}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("file")
    parser.add_argument("out")
    parser.add_argument("--base")
    parser.add_argument("--new")
    parser.add_argument("--commit")
    parser.add_argument("--rounds", type=int, default=9)
    parser.add_argument("--one", help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.one:
        json.dump(one(args.one, args.file), sys.stdout)
        return
    runs = []

    def run(r, case, package):
        env = dict(os.environ, OPENBLAS_NUM_THREADS="1", PYTHONPATH=str(Path(getattr(args, package)).resolve()))
        load = round(os.getloadavg()[0], 2)
        done = subprocess.run([sys.executable, __file__, args.file, args.out, "--one", case], env=env,
                              capture_output=True, text=True, check=True)
        runs.append({"round": r, "case": case, "package": package, "load_1min": load, **json.loads(done.stdout)})

    for r in range(args.rounds):
        for case in CASES:
            for package in ("base", "new") if r % 2 == 0 else ("new", "base"):
                run(r, case, package)
            if case == "levels_one":
                run(r, "orders_one", "new")
    cpu = next(line.split(":", 1)[1].strip() for line in Path("/proc/cpuinfo").read_text().splitlines()
               if line.startswith("model name"))
    result = {"file": Path(args.file).name, "commit": args.commit, "base": "3.0.0", "rounds": args.rounds,
              "numpy": version("numpy"),
              "machine": {"cpus": os.cpu_count(), "cpu_model": cpu, "system": platform.platform(),
                          "python": platform.python_version()},
              "ratios": {f"{case}: new over 3.0.0": ratio(runs, (case, "new"), (case, "base"), LIMIT) for case in CASES}
              | {"orders_one over levels_one, new": ratio(runs, ("orders_one", "new"), ("levels_one", "new"),
                                                          ORDERS_LIMIT)},
              "runs": runs}
    Path(args.out).write_text(json.dumps(result, indent=1) + "\n")
    print(json.dumps(result["ratios"], indent=1))


if __name__ == "__main__":
    main()
