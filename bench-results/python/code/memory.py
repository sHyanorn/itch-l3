#!/usr/bin/env python3
"""Peak memory and wall time of the Python package and `itchl3 check` at several commits, with the
machine and its load (D047). Each run is a process of its own, and every round runs each case at
every commit, the order of the commits turning from round to round.

Usage: memory.py OUT.json SAMPLE SYNTH BIG --at NAME COMMIT DIR [--at ...] [--rounds N]

SAMPLE is examples/sample.itch.gz, SYNTH the day `comparison/diff/synth_day.py SYNTH` writes
(30,018 messages) and BIG the day of `big_day.py BIG 6000000 1000` (6,002,006 messages). DIR holds
the commit's `itchl3` program, built with the portable preset, and its package, installed with
`pip install --target DIR/pkg`, which the Python cases import through PYTHONPATH with the numpy of
the Python that runs this script. The cases:

  py check(sample)   itchl3.check(SAMPLE)
  cli check(sample)  itchl3 check SAMPLE
  py Reader synth    Reader(SYNTH, book=True) reading every message
  py Reader big      the same on BIG
  cli check big      itchl3 check BIG

The peak is ru_maxrss of the run, read here through wait4: on Linux a child's peak counts the
memory of the process that started it, and this one holds little. The wall time runs from the start
of the process to its end. OUT.json holds every run and the medians.
"""

import argparse
import json
import os
import platform
import statistics
import subprocess
import sys
import time
from pathlib import Path

import numpy


def cases(sample, synth, big):
    def py(code):
        return lambda d: [sys.executable, "-c", f"import itchl3; {code}"]

    def cli(path):
        return lambda d: [str(Path(d) / "itchl3"), "check", path, "--market", "Q"]

    return {
        "py check(sample)": py(f"itchl3.check({sample!r}, market='Q')"),
        "cli check(sample)": cli(sample),
        "py Reader synth": py(f"itchl3.Reader({synth!r}, book=True).advance(1 << 40)"),
        "py Reader big": py(f"itchl3.Reader({big!r}, book=True).advance(1 << 40)"),
        "cli check big": cli(big),
    }


def run(command, directory):
    env = dict(os.environ, PYTHONPATH=str(Path(directory) / "pkg"))
    load = os.getloadavg()[0]
    start = time.perf_counter()
    child = subprocess.Popen(command, stdout=subprocess.DEVNULL, env=env)
    _, status, usage = os.wait4(child.pid, 0)
    wall = time.perf_counter() - start
    if os.waitstatus_to_exitcode(status) != 0:
        sys.exit(f"{command} exited with status {os.waitstatus_to_exitcode(status)}")
    return {"wall_s": round(wall, 3), "peak_mib": usage.ru_maxrss >> 10, "load_1min": round(load, 2)}


def machine():
    model = next((line.split(":", 1)[1].strip()
                  for line in Path("/proc/cpuinfo").read_text().splitlines()
                  if line.startswith("model name")), platform.processor())
    thp = Path("/sys/kernel/mm/transparent_hugepage/enabled")
    return {"cpus": os.cpu_count(), "cpu_model": model, "system": platform.platform(),
            "python": platform.python_version(), "numpy": numpy.__version__,
            "transparent_hugepage": thp.read_text().strip() if thp.exists() else None}


def main():
    p = argparse.ArgumentParser()
    p.add_argument("out")
    p.add_argument("sample")
    p.add_argument("synth")
    p.add_argument("big")
    p.add_argument("--at", nargs=3, action="append", required=True, metavar=("NAME", "COMMIT", "DIR"))
    p.add_argument("--rounds", type=int, default=5)
    args = p.parse_args()
    files = {"sample": args.sample, "synth": args.synth, "big": args.big}
    todo = cases(*files.values())
    names = [name for name, _, _ in args.at]
    runs = []
    for r in range(args.rounds):
        for case, command in todo.items():
            for i in range(len(args.at)):
                name, _, directory = args.at[(r + i) % len(args.at)]
                runs.append({"round": r, "case": case, "at": name,
                             **run(command(directory), directory)})
                print(json.dumps(runs[-1]), file=sys.stderr)
    loads = [x["load_1min"] for x in runs]
    result = {
        "files": {k: {"name": Path(v).name, "bytes": Path(v).stat().st_size} for k, v in files.items()},
        "commits": {name: commit for name, commit, _ in args.at},
        "machine": machine(),
        "rounds": args.rounds,
        "load_1min": {"min": min(loads), "median": statistics.median(loads), "max": max(loads)},
        "medians": {case: {name: {k: statistics.median(x[k] for x in runs
                                                         if x["case"] == case and x["at"] == name)
                                  for k in ("wall_s", "peak_mib")}
                           for name in names} for case in todo},
        "runs": runs,
    }
    Path(args.out).write_text(json.dumps(result, indent=1) + "\n")


if __name__ == "__main__":
    main()
