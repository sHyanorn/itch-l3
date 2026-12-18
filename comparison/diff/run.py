"""Runs the all-symbol comparison on one file (PROTOCOL.md version 4, section 2).

    run.py run FILE --check CHECK.json --bin BIN --out OUT [--market Q|B] [--timing]
                    [--plant-e LOCATE] [--plant-drop NAME:LOCATE:N]
    run.py export FILE --bin BIN --out OUT [--window-frames R] [--market Q|B]

`run` starts the three drivers with their records going to named pipes and the comparator reading
the pipes, so that no record and no decompressed byte is written to disk. It writes OUT/run.json
with the comparator's report, each driver's report and each process's peak resident memory, and is
skipped when OUT/run.json exists. This book's driver also writes OUT/k3.txt, the E messages that
wait on K3 (section 3), with the market code taken from the file's name as `itchl3 check` takes it
unless --market gives it. With --timing each driver first runs alone with --no-depth, so
the time of the depth reads can be compared. A planted build replaces one driver (section 2.4).

`export` is the second pass: for every symbol with disagreeing rows it takes a window around each
run of them (R frames before and after) and has each driver write its levels
for the rows of those windows. The exports hold rows of the file and stay with OUT, which is never
committed (DATA.md).
"""

import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

DRIVERS = ("itchl3", "groovg", "itchcpp")
ORDER_TYPES = "AFECXDU"


def expect_text(check):
    """The counts the comparator requires, from a report of `itchl3 check`."""
    by_type = check["messages_by_type"]
    total = sum(by_type.get(t, 0) for t in ORDER_TYPES)
    lines = [f"total {total}"]
    for s in check["symbols"]:
        n = sum(s.get("by_type", {}).get(t, 0) for t in ORDER_TYPES)
        if n:
            lines.append(f"{s['locate']} {n}")
    return "\n".join(lines) + "\n"


def wait_all(procs, ok=None):
    """Waits for every process; returns name -> (exit status, peak resident bytes, seconds).

    When one exits with a status outside ok[name] ((0,) by default), the others are killed: a driver that stops before it
    opens its pipe would otherwise leave the comparator waiting for it."""
    out = {}
    pending = {p.pid: name for name, (p, _) in procs.items()}
    while pending:
        pid, status, usage = os.wait4(-1, 0)
        if pid not in pending:
            continue
        name = pending.pop(pid)
        start = procs[name][1]
        code = os.waitstatus_to_exitcode(status)
        out[name] = (code, usage.ru_maxrss * 1024, round(time.monotonic() - start, 3))
        if code not in (ok or {}).get(name, (0,)):
            for other in pending.values():
                procs[other][0].kill()
    return out


def market(args):
    if args.market:
        return args.market
    name = os.path.basename(args.file)  # as src/app.cpp, market_of()
    if "BX_ITCH" in name:
        return "B"
    if "NASDAQ_ITCH" in name or re.fullmatch(r"S[0-9]{6}-v50\.txt\.gz", name):
        return "Q"
    sys.exit(f"cannot tell the market from {name}; give --market Q or B")


def driver_argv(bin_dir, name, args, rest):
    """The command of one driver on args.file: its planted build where one is asked for."""
    if name == "itchl3":
        rest = [*rest, "--market", market(args)]
    if args.plant_e is not None and name == "itchl3":
        return [str(bin_dir / "diff-itchl3-plant-e"), args.file, *rest, "--plant-locate",
                str(args.plant_e)]
    if args.plant_drop:
        who, locate, every = args.plant_drop.split(":")
        if who == name:
            return [str(bin_dir / f"diff-{name}-plant-drop"), args.file, *rest,
                    "--plant-locate", locate, "--plant-every", every]
    return [str(bin_dir / f"diff-{name}"), args.file, *rest]


def cmd_run(args):
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    result = out / "run.json"
    if result.exists():
        stored = json.loads(result.read_text())
        if stored["file"] != os.path.basename(args.file):
            sys.exit(f"{result} holds a run on {stored['file']}; give another --out")
        print(f"{result} exists; nothing to do")
        return stored["cmp_exit"]
    bin_dir = Path(args.bin)
    check = json.loads(Path(args.check).read_text())
    (out / "expect.txt").write_text(expect_text(check))
    run = {"file": os.path.basename(args.file), "start_utc": utc()}

    if args.timing:
        run["alone"] = {}
        for name in DRIVERS:
            rep = out / f"{name}.alone.json"
            if not rep.exists():
                t0 = time.monotonic()
                p = subprocess.Popen(driver_argv(bin_dir, name, args,
                                                 ["--no-depth", "--report", str(rep)]))
                res = wait_all({name: (p, t0)})[name]
                if res[0] != 0:
                    sys.exit(f"{name} --no-depth exited with {res[0]}")
            run["alone"][name] = json.loads(rep.read_text())

    with tempfile.TemporaryDirectory(dir=out) as tmp:
        procs = {}
        for name in DRIVERS:
            fifo = Path(tmp) / f"{name}.rec"
            os.mkfifo(fifo)
        cmp_args = [str(bin_dir / "diff-cmp")]
        for name in DRIVERS:
            cmp_args += ["--stream", f"{name}={Path(tmp) / (name + '.rec')}"]
        cmp_args += ["--expect", str(out / "expect.txt"), "--out", str(out / "cmp.json"),
                     "--rows", str(out / "rows.txt")]
        procs["cmp"] = (subprocess.Popen(cmp_args), time.monotonic())
        for name in DRIVERS:
            rest = ["--records", str(Path(tmp) / f"{name}.rec"), "--report",
                    str(out / f"{name}.json")]
            if name == "itchl3":
                rest += ["--k3", str(out / "k3.txt")]
            argv = driver_argv(bin_dir, name, args, rest)
            run.setdefault("argv", {})[name] = argv
            procs[name] = (subprocess.Popen(argv), time.monotonic())
        done = wait_all(procs, ok={"cmp": (0, 3)})
    run["end_utc"] = utc()
    run["processes"] = {name: {"exit": e, "peak_resident_bytes": rss, "seconds": s}
                        for name, (e, rss, s) in done.items()}
    for name in DRIVERS:
        if done[name][0] != 0:
            sys.exit(f"{name} exited with {done[name][0]}")
        run[name] = json.loads((out / f"{name}.json").read_text())
    cmp = json.loads((out / "cmp.json").read_text())
    run["cmp_exit"] = done["cmp"][0]
    run["cmp"] = {k: v for k, v in cmp.items() if k != "by_symbol"}
    result.write_text(json.dumps(run, indent=1) + "\n")
    print(json.dumps({k: run["cmp"][k] for k in ("valid", "invalid", "rows", "by_class",
                                                  "symbols", "symbols_disagreeing")}))
    return run["cmp_exit"]


def windows(rows_path, cmp_path, around):
    """Windows of frames around the disagreeing rows of each symbol, merged where they meet."""
    by_locate = {}
    with open(rows_path) as f:
        for line in f:
            frame, locate = line.split()[:2]
            by_locate.setdefault(int(locate), []).append(int(frame))
    out = []
    for locate, frames in sorted(by_locate.items()):
        frames.sort()
        lo, hi = frames[0], frames[0]
        for fr in frames[1:]:
            if fr - hi > around:
                out.append((locate, max(0, lo - around), hi + around))
                lo = fr
            hi = fr
        out.append((locate, max(0, lo - around), hi + around))
    return out


def cmd_export(args):
    out = Path(args.out)
    w = windows(out / "rows.txt", out / "cmp.json", args.window_frames)
    (out / "windows.txt").write_text("".join(f"{a} {b} {c}\n" for a, b, c in w))
    procs = {}
    for name in DRIVERS:
        rep = out / f"{name}.export.json"
        argv = [str(Path(args.bin) / f"diff-{name}"), args.file, "--no-depth", "--report",
                str(rep), "--export", str(out / "windows.txt"), "--export-out",
                str(out / f"{name}.export.txt")]
        if name == "itchl3":
            argv += ["--market", market(args)]
        procs[name] = (subprocess.Popen(argv), time.monotonic())
    done = wait_all(procs)
    bad = {n: e for n, (e, _, _) in done.items() if e != 0}
    if bad:
        sys.exit(f"export failed: {bad}")
    print(f"{len(w)} windows exported")
    return 0


def utc():
    return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())


def main():
    p = argparse.ArgumentParser()
    sub = p.add_subparsers(dest="cmd", required=True)
    r = sub.add_parser("run")
    r.add_argument("file")
    r.add_argument("--check", required=True)
    r.add_argument("--bin", required=True)
    r.add_argument("--out", required=True)
    r.add_argument("--market", choices=("Q", "B"))
    r.add_argument("--timing", action="store_true")
    r.add_argument("--plant-e", type=int)
    r.add_argument("--plant-drop")
    e = sub.add_parser("export")
    e.add_argument("file")
    e.add_argument("--bin", required=True)
    e.add_argument("--out", required=True)
    e.add_argument("--window-frames", type=int, default=2000)
    e.add_argument("--market", choices=("Q", "B"))
    args = p.parse_args()
    return cmd_run(args) if args.cmd == "run" else cmd_export(args)


if __name__ == "__main__":
    sys.exit(main())
