#!/usr/bin/env python3
"""The rounds of docs/COMPARE.md on one file and one machine (sections 5 and 6).

Usage:
  slot.py schedule ENTRY...
  slot.py run SLOT_DIR FILE CHECK_JSON BIN_DIR ITCHL3 --cpu N [--no-busy-check] [--rounds N]
  slot.py summary SLOT_DIR CHECK_JSON

`schedule` prints one line per run, "ROUND ENTRY": round 0 is the warm-up, in the list's order;
round r of 1 to 10 runs the list once, starting from its entry number ((r - 1) mod n) + 1 and
wrapping round.

`run` runs a slot. The entries are those of ENTRIES whose program exists: ITCHL3 (an `itchl3`
built with the native preset) for itchl3-book, BIN_DIR/ENTRY for the others, as
comparison/fetch_build.sh writes them. Every run is pinned with `taskset -c N`; its peak resident
memory is the child's ru_maxrss. SLOT_DIR receives slot.json (what the runs are checked against),
schedule.txt, runs/ with each run's JSON and standard error, runs.jsonl listing every attempt and
its validity, and summary.json. An invalid run in rounds 1 to 10 is repeated at the end of its
round, at most twice per entry in the slot; a warm-up run is never repeated, and an entry whose
warm-up run a capacity stopped is not run in the rounds.

`summary` checks every run again and writes SLOT_DIR/summary.json: per entry the median, minimum
and maximum of messages per second over valid rounds, with its peak memory, or "not run" with the
reason; and the pairs of entries whose ranges share no value. Integers only.
"""

import argparse
import importlib.util
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
ROUNDS = 10
MIN_VALID = 8
MAX_RERUNS = 2  # per entry in a slot
BUSY_PERCENT = 5
CAPACITY_EXIT = 4  # comparison/harness.hpp kCapacityExit
# The entries in their list order, each with its implementation (COMPARE.md section 2).
IMPLEMENTATION = {
    "itchl3-book": "itchl3",
    "itchl3-harness": "itchl3",
    "cpptrader-market-manager": "cpptrader",
    "cpptrader-optimized": "cpptrader",
    "cpptrader-aggressive": "cpptrader",
    "charles-cooper": "charles-cooper",
    "groovg": "groovg",
    "itchcpp": "itchcpp",
}
ENTRIES = list(IMPLEMENTATION)
ITCHL3_ENTRIES = ("itchl3-book", "itchl3-harness")


def _bench_summary():
    """tools/bench_summary.py, for its median, figure, overlap and arena touch rules."""
    spec = importlib.util.spec_from_file_location("bench_summary", os.path.join(REPO, "tools", "bench_summary.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


BS = _bench_summary()


def load(path):
    with open(path) as f:
        return json.load(f)


def schedule(entries, rounds=ROUNDS):
    lines = [(0, e) for e in entries]
    for r in range(1, rounds + 1):
        shift = (r - 1) % len(entries)
        lines += [(r, e) for e in entries[shift:] + entries[:shift]]
    return lines


def command(entry, slot, binaries):
    """The command of one run of entry, without its --out."""
    s = slot
    if entry == "itchl3-book":
        return [binaries[entry], "bench", s["file"], "--mode", "book", "--levels", "sorted",
                "--peak", str(s["peak"]), "--arena-touch", str(s["arena_touch_mib"])]
    cmd = [binaries[entry], s["file"], "--stream-bytes", str(s["stream_bytes"])]
    if entry in ITCHL3_ENTRIES:
        cmd += ["--peak", str(s["peak"]), "--arena-touch", str(s["arena_touch_mib"])]
    return cmd


def invalid_reason(entry, run, exit_code, peak, check, slot):
    """Why a run is invalid (COMPARE.md section 5), or None if it is valid."""
    if exit_code == CAPACITY_EXIT and run is not None and "capacity" in run:
        return "capacity: " + run["capacity"]
    if exit_code < 0:
        reason = f"killed by signal {-exit_code}"
        if exit_code == -9 and slot.get("memory_bytes"):
            # The kernel kills a process that exceeds the memory limit with signal 9 (section 7).
            reason += f", as the kernel kills a run over the machine's {slot['memory_bytes'] // 10**9} GB"
        return reason
    if exit_code != 0 or run is None:
        return f"crashed or stopped: exit status {exit_code}"
    if not peak:
        return "no peak memory recorded"
    if run["messages"] != check["messages"]:
        return f"{run['messages']} messages, correctness run {check['messages']}"
    vcpus = run["vcpus"]
    if vcpus["pinned"] != [slot["cpu"]]:
        return f"not pinned to CPU {slot['cpu']} alone: {vcpus['pinned']}"
    busy_ns = vcpus["other_busy_ticks"] * 1_000_000_000 // vcpus["ticks_per_second"]
    if slot["busy_check"] and busy_ns * 100 > BUSY_PERCENT * vcpus["run_ns"]:
        return f"other CPUs busy for {busy_ns} ns of {vcpus['run_ns']} ns"
    if entry == "itchl3-book":
        # itchl3 bench times with the counter calibrated around the run (PROTOCOL.md 6.4, 6.7).
        if run["mode"] != "book" or run.get("levels") != "sorted":
            return f"ran mode {run['mode']}, levels {run.get('levels')}"
        if run["build"]["commit"] != slot["commit"] or not run["build"]["clean"]:
            return f"build {run['build']['commit']} clean {run['build']['clean']} is not {slot['commit']}"
        before, after = run["timer"]["hz_before"], run["timer"]["hz_after"]
        if abs(before - after) * 1000 > min(before, after):
            return f"calibrations differ by more than 0.1%: {before} and {after} Hz"
        if run["cycles"] == 0:
            return "no cycles counted"
        if run["digests"] != check["r_a"]["digests"]:
            return "state digests differ from the correctness run"
        touched = run.get("memory", {}).get("arena_touch_bytes")
        if touched != slot["arena_touch_mib"] << 20:
            return f"touched {touched} bytes of the level arena, not {slot['arena_touch_mib']} MiB"
    elif run["ns"] == 0:
        return "no time measured"
    return None


def load_run(path):
    try:
        return load(path)
    except (OSError, ValueError):
        return None


def execute(slot_dir, slot, binaries, rnd, entry, attempt):
    """Runs one attempt pinned to the slot's CPU; returns its runs.jsonl line without validity."""
    out = os.path.join(slot_dir, "runs", f"r{rnd:02d}-{entry}-{attempt}.json")
    cmd = ["taskset", "-c", str(slot["cpu"])] + command(entry, slot, binaries) + ["--out", out]
    with open(out + ".stderr", "w") as err:
        child = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=err, stderr=err)
        _, status, usage = os.wait4(child.pid, 0)
        child.returncode = os.waitstatus_to_exitcode(status)
    return {
        "round": rnd,
        "entry": entry,
        "attempt": attempt,
        "file": os.path.relpath(out, slot_dir),
        "exit": child.returncode,
        "peak_resident": usage.ru_maxrss * 1024,
        "major_faults": usage.ru_majflt,
    }


def run_rounds(entries, attempt_once, rounds=ROUNDS):
    """The warm-up and the 10 rounds. attempt_once(round, entry, attempt) runs and records one
    attempt and returns why it is invalid, or None. Returns the entries a capacity stopped."""
    reruns = {}
    skipped = set()
    for rnd in range(rounds + 1):
        failed = []
        for entry in [e for r, e in schedule(entries, rounds) if r == rnd and e not in skipped]:
            reason = attempt_once(rnd, entry, 1)
            if rnd == 0 and reason and reason.startswith("capacity"):
                skipped.add(entry)
            elif rnd > 0 and reason:
                failed.append(entry)
        for entry in failed:
            attempt = 1
            while reruns.get(entry, 0) < MAX_RERUNS:
                reruns[entry] = reruns.get(entry, 0) + 1
                attempt += 1
                if attempt_once(rnd, entry, attempt) is None:
                    break
    return skipped


def summarise(slot_dir, check):
    slot = load(os.path.join(slot_dir, "slot.json"))
    # A slot stopped before its first run ended has no runs.jsonl: no run.
    lines = []
    if os.path.exists(os.path.join(slot_dir, "runs.jsonl")):
        with open(os.path.join(slot_dir, "runs.jsonl")) as f:
            lines = [json.loads(line) for line in f if line.strip()]
    out = {
        "file": os.path.basename(slot["file"]),
        "check": {"messages": check["messages"], "stream_bytes": check["stream_bytes"]},
        "runs": len(lines),
        "entries": {},
    }
    for entry, reason in slot["missing"].items():
        out["entries"][entry] = {"figures": False, "not_run": reason}
    for entry in slot["entries"]:
        valid, invalid, capacity = {}, [], None
        for e in lines:
            if e["entry"] != entry:
                continue
            run = load_run(os.path.join(slot_dir, e["file"]))
            reason = invalid_reason(entry, run, e["exit"], e["peak_resident"], check, slot)
            if reason and reason.startswith("capacity"):
                capacity = reason
            if e["round"] == 0:
                continue
            if reason is None and e["round"] not in valid:
                valid[e["round"]] = (run, e)
            elif reason is not None:
                invalid.append({"round": e["round"], "attempt": e["attempt"], "reason": reason})
        result = {"valid_rounds": len(valid), "figures": len(valid) >= MIN_VALID, "invalid": invalid}
        if capacity:
            result["figures"] = False
            result["not_run"] = capacity
        elif not result["figures"]:
            reasons = "; ".join(sorted({i["reason"] for i in invalid}))
            result["not_run"] = f"{len(valid)} valid rounds of {slot.get('rounds', ROUNDS)}" + (f": {reasons}" if reasons else "")
        else:
            runs = [valid[r] for r in sorted(valid)]
            result["messages_per_second"] = BS.figure([run["messages_per_second"] for run, _ in runs])
            result["peak_resident"] = BS.figure([e["peak_resident"] for _, e in runs])
        out["entries"][entry] = result
    shown = [e for e in ENTRIES if out["entries"].get(e, {}).get("figures")]
    out["differences"] = [
        [a, b]
        for i, a in enumerate(shown)
        for b in shown[i + 1:]
        if not BS.overlap(out["entries"][a]["messages_per_second"], out["entries"][b]["messages_per_second"])
    ]
    return out


def write_json(path, value):
    with open(path, "w") as f:
        json.dump(value, f, indent=1, sort_keys=True)
        f.write("\n")


def memory_bytes():
    """The memory this machine gives the runs: the control group's limit, or else MemTotal."""
    try:
        with open("/sys/fs/cgroup/memory.max") as f:
            return int(f.read().strip())
    except (OSError, ValueError):
        pass
    with open("/proc/meminfo") as f:
        for line in f:
            if line.startswith("MemTotal:"):
                return int(line.split()[1]) * 1024
    return None


def run_slot(args):
    check = load(args.check)
    if os.path.basename(args.file) != os.path.basename(check["file"]):
        print(f"{args.check} reports on {check['file']}, not {args.file}", file=sys.stderr)
        return 2
    if os.path.exists(os.path.join(args.slot, "runs")):
        print(f"{args.slot} already holds runs", file=sys.stderr)
        return 2
    os.makedirs(args.slot, exist_ok=True)
    binaries = {e: os.path.join(args.bin, e) for e in ENTRIES}
    binaries["itchl3-book"] = args.itchl3
    entries = [e for e in ENTRIES if os.access(binaries[e], os.X_OK)]
    status = os.path.join(args.bin, os.pardir, "build.txt")
    built = {}
    if os.path.exists(status):
        with open(status) as f:
            built = dict(line.rstrip("\n").split(": ", 1) for line in f if ": " in line)
    missing = {
        e: "no program: " + built.get(e, built.get(IMPLEMENTATION[e], "not built")) for e in ENTRIES if e not in entries
    }
    commit = subprocess.run(["git", "-C", os.path.dirname(os.path.abspath(args.itchl3)), "rev-parse", "HEAD"],
                            check=False, capture_output=True, text=True).stdout.strip()
    slot = {
        "file": os.path.abspath(args.file),
        "stream_bytes": check["stream_bytes"],
        "messages": check["messages"],
        "peak": check["r_a"]["peak_live_orders"],
        "arena_touch_mib": BS.arena_touch_mib(check),
        "cpu": args.cpu,
        "busy_check": args.busy_check,
        "rounds": args.rounds,
        "memory_bytes": memory_bytes(),
        "commit": commit,
        "entries": entries,
        "missing": missing,
    }
    write_json(os.path.join(args.slot, "slot.json"), slot)
    os.makedirs(os.path.join(args.slot, "runs"))
    with open(os.path.join(args.slot, "schedule.txt"), "w") as f:
        f.writelines(f"{r} {e}\n" for r, e in schedule(entries, args.rounds))

    def attempt_once(rnd, entry, attempt):
        line = execute(args.slot, slot, binaries, rnd, entry, attempt)
        run = load_run(os.path.join(args.slot, line["file"]))
        reason = invalid_reason(entry, run, line["exit"], line["peak_resident"], check, slot)
        line["valid"] = reason is None
        if reason:
            line["reason"] = reason
        with open(os.path.join(args.slot, "runs.jsonl"), "a") as f:
            f.write(json.dumps(line) + "\n")
        print(f"round {rnd} {entry} attempt {attempt}: {reason or 'valid'}", flush=True)
        return reason

    run_rounds(entries, attempt_once, args.rounds)
    result = summarise(args.slot, check)
    write_json(os.path.join(args.slot, "summary.json"), result)
    print(json.dumps({e: r.get("messages_per_second", r.get("not_run")) for e, r in result["entries"].items()}))
    return 0


def main(argv):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("schedule")
    s.add_argument("entries", nargs="+")
    r = sub.add_parser("run")
    for name in ("slot", "file", "check", "bin", "itchl3"):
        r.add_argument(name)
    r.add_argument("--cpu", type=int, required=True)
    r.add_argument("--no-busy-check", dest="busy_check", action="store_false")
    r.add_argument("--rounds", type=int, default=ROUNDS, help="below 10 only in test runs (COMPARE.md section 8)")
    m = sub.add_parser("summary")
    m.add_argument("slot")
    m.add_argument("check")
    args = p.parse_args(argv[1:])
    if args.cmd == "schedule":
        print("\n".join(f"{r} {e}" for r, e in schedule(args.entries)))
        return 0
    if args.cmd == "run":
        return run_slot(args)
    result = summarise(args.slot, load(args.check))
    write_json(os.path.join(args.slot, "summary.json"), result)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
