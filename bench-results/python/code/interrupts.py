#!/usr/bin/env python3
"""How many interrupts lose a batch without an error at the next call (D072), with several builds.

Usage: interrupts.py DAY OUT.json [--trials N] NAME=DIR...

DIR/itchl3 is a build of the package, for the Python that runs this script. A trial reads one batch, then sends
SIGINT from a thread that gets to run when the next call releases the GIL, as python/tests/test_interrupts.py
does. An interrupt that came after the call had returned, or before it took a message, is not counted. A batch is
lost where the call raised KeyboardInterrupt and the one after it gave messages.
"""

import argparse
import contextlib
import json
import signal
import subprocess
import sys
import threading
from pathlib import Path

CALLS = {"read": (lambda i, day: i.Reader(day), lambda t, n: t.read(n)),
         "read_book": (lambda i, day: i.Reader(day, book=True), lambda t, n: t.read(n)),
         "advance_book": (lambda i, day: i.Reader(day, book=True), lambda t, n: t.advance(n)),
         "trades": (lambda i, day: i.trades(day, n=5_000), lambda t, n: next(t)),
         "levels": (lambda i, day: i.top_levels(day, ["SPY"], market="B", n=5_000), lambda t, n: next(t))}


def count(package, day, trials):
    sys.path.insert(0, package)
    import itchl3

    signal.signal(signal.SIGINT, signal.default_int_handler)
    sys.setswitchinterval(10)  # so that the thread does not run before the call releases the GIL
    found = {}
    for name, (make, call) in CALLS.items():
        during = lost = 0
        for _ in range(trials):
            tables, ended, ready = make(itchl3, day), False, threading.Event()
            call(tables, 1)
            thread = threading.Thread(target=lambda go=ready: go.wait() and signal.raise_signal(signal.SIGINT))
            thread.start()
            with contextlib.suppress(KeyboardInterrupt):
                ready.set()
                call(tables, 5_000)
                ended = True
                thread.join()
            thread.join()
            if ended:
                continue
            during += 1
            try:
                call(tables, 1)
                lost += 1
            except KeyboardInterrupt:
                pass
        found[name] = {"interrupted": during, "lost": lost}
    return found


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("day")
    parser.add_argument("out")
    parser.add_argument("builds", nargs="+")
    parser.add_argument("--trials", type=int, default=200)
    parser.add_argument("--one", action="store_true")
    args = parser.parse_args()
    if args.one:
        print(json.dumps(count(args.builds[0], args.day, args.trials)))
        return
    report = {}
    for build in args.builds:
        name, _, package = build.partition("=")
        done = subprocess.run([sys.executable, __file__, args.day, "-", "--one", "--trials", str(args.trials), package],
                              capture_output=True, text=True, check=True)
        report[name] = json.loads(done.stdout)
        print(name, report[name], flush=True)
    Path(args.out).write_text(json.dumps({"trials": args.trials, "builds": report}, indent=1) + "\n")


if __name__ == "__main__":
    main()
