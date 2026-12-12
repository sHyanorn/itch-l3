#!/usr/bin/env python3
"""Fails if a running process's arguments look like a credential (PROTOCOL.md version 3, section
10.4): a slot records the list of processes with their arguments, and that record leaves the pod.

Usage: proc_scan.py [--public FILE]...

Reads the arguments of every process in /proc. A process is found if its arguments name a
credential (token, passw, secret or api key, then `=`, `:` or the next argument), or hold the
value, of 8 characters or more, of a variable of this process's environment whose name contains
key, token, secret or pass. Prints the process ids, never an argument or a value, and exits with
status 1; status 0 if none is found.

The text of each FILE is taken out of the arguments first. A pod's start command is `bash -c`
with the whole text of container/pod_start.sh as its argument: that text is public, names the
variable of the pod's key and holds no value.
"""

import argparse
import os
import re
import sys

NAMED = re.compile(r"(token|passw|secret|api[_-]?key)[a-z_]*[=: ]", re.IGNORECASE)
HOLDER = re.compile(r"key|token|secret|pass", re.IGNORECASE)
MIN_VALUE = 8


def arguments(proc="/proc"):
    """{process id: its arguments joined by spaces} of every process that has any."""
    found = {}
    for name in os.listdir(proc):
        if not name.isdigit():
            continue
        try:
            with open(os.path.join(proc, name, "cmdline"), "rb") as f:
                raw = f.read()
        except OSError:  # the process ended meanwhile
            continue
        if raw:
            found[int(name)] = " ".join(a.decode("utf-8", "replace") for a in raw.split(b"\0") if a)
    return found


def findings(args, public=(), env=None):
    """(the ids of the processes whose arguments name a credential, {variable: the ids of those
    whose arguments hold its value}); public texts are taken out of the arguments first."""
    env = os.environ if env is None else env
    texts = [t.strip() for t in public if t.strip()]
    named, held = [], {}
    for pid, text in sorted(args.items()):
        for t in texts:
            text = text.replace(t, "")
        if NAMED.search(text):
            named.append(pid)
        for var, value in env.items():
            if HOLDER.search(var) and len(value) >= MIN_VALUE and value in text:
                held.setdefault(var, []).append(pid)
    return named, held


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--public", action="append", default=[])
    a = ap.parse_args()
    public = []
    for path in a.public:
        with open(path) as f:
            public.append(f.read())
    named, held = findings(arguments(), public)
    problems = []
    if named:
        problems.append(f"processes {' '.join(map(str, named))} have an argument that looks like a "
                        "credential")
    problems += [f"the arguments of processes {' '.join(map(str, pids))} hold the value of ${var}"
                 for var, pids in sorted(held.items())]
    if problems:
        print("; ".join(problems) + "; stop them first", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
