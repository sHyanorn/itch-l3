#!/usr/bin/env python3
"""The peak memory and the time of the books on files made to be hard on the order index, with two builds.

Usage: index_cases.py OUT.json --before DIR --after DIR [--rounds N]

DIR/itchl3 is a build of the package, for the Python that runs this script. Each file is a plain stream of
Add Orders of 100 shares at 20 prices of one symbol, and then of their deletes, so that all orders are live at
once. The files differ in the references of their N orders:

  dense      1, 2, 3, as a file of nothing but orders would have them
  like_day   one in six, rising, as on the main market's day, where an order takes 2 to 6 references
  lone       one in 64, so that each order has a page of 64 references to itself
  below      the last N below 2^32, which is where the table of pages ends
  behind     the first N from 2^32 on
  scattered  drawn from all below 2^32

Each run is a process of its own that reads the file through Reader(path, book=True).advance and takes its time
without the imports. A round runs every case with both builds in turns.
"""

import argparse
import json
import random
import resource
import statistics
import struct
import subprocess
import sys
import tempfile
import time
import warnings
from pathlib import Path

FAR = 1 << 32
REFERENCES = {
    "dense": lambda n: range(1, n + 1), "like_day": lambda n: range(1, 6 * n, 6), "lone": lambda n: range(1, 64 * n, 64),
    "below": lambda n: range(FAR - n, FAR), "behind": lambda n: range(FAR, FAR + n),
    "scattered": lambda n: random.Random(n).sample(range(1, FAR), n)}
CASES = [(name, n) for n in (1_000, 30_000, 1_000_000) for name in REFERENCES]


def write(path, references):
    def frame(kind, body):
        payload = kind + struct.pack(">HH", 1, 0) + (34_200_000_000_000).to_bytes(6, "big") + body
        return struct.pack(">H", len(payload)) + payload

    with open(path, "wb") as f:
        f.writelines(frame(b"A", struct.pack(">Qc", ref, b"B") + struct.pack(">I8sI", 100, b"ONE     ",
                                                                            1_000_000 + 100 * (k % 20)))
                     for k, ref in enumerate(references))
        f.writelines(frame(b"D", struct.pack(">Q", ref)) for ref in references)


def one(package, path, n):
    sys.path.insert(0, package)
    import itchl3

    warnings.simplefilter("ignore")
    reader = itchl3.Reader(path, book=True)
    start = time.perf_counter()
    taken = reader.advance(1 << 40)
    wall = time.perf_counter() - start
    if taken != 2 * n or any(reader.refused.values()):
        raise SystemExit(f"{taken} messages, refused {reader.refused}")
    return {"ms": round(wall * 1000, 1), "peak_mib": round(resource.getrusage(resource.RUSAGE_SELF).ru_maxrss / 1024, 1)}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("out")
    parser.add_argument("--before")
    parser.add_argument("--after")
    parser.add_argument("--rounds", type=int, default=5)
    parser.add_argument("--one", nargs=3, help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.one:
        print(json.dumps(one(args.one[0], args.one[1], int(args.one[2]))))
        return
    report = {"thp": Path("/sys/kernel/mm/transparent_hugepage/enabled").read_text().strip(), "rounds": args.rounds,
              "cases": {}}
    builds = {"before": args.before, "after": args.after}
    for name, n in CASES:
        with tempfile.TemporaryDirectory() as directory:
            path = f"{directory}/{name}"
            write(path, REFERENCES[name](n))
            runs = {build: [] for build in builds}
            for r in range(args.rounds):
                for build in sorted(builds, reverse=r % 2 == 0):
                    done = subprocess.run([sys.executable, __file__, "-", "--one", builds[build], path, str(n)],
                                          capture_output=True, text=True, check=True)
                    runs[build].append(json.loads(done.stdout))
        found = {build: {key: statistics.median(run[key] for run in of) for key in ("ms", "peak_mib")}
                 for build, of in runs.items()}
        report["cases"][f"{name} {n}"] = {**found, "runs": runs}
        print(f"{name:10} {n:9,}  before {found['before']['peak_mib']:7.1f} MiB {found['before']['ms']:8.1f} ms  "
              f"after {found['after']['peak_mib']:7.1f} MiB {found['after']['ms']:8.1f} ms", flush=True)
    Path(args.out).write_text(json.dumps(report, indent=1) + "\n")


if __name__ == "__main__":
    main()
