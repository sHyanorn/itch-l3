#!/usr/bin/env python3
"""The slots of bench-results/v2-dev/PLAN.md: their schedules, the record of each run and the
summary with the values that the keep rules read.

Usage (from the work directory that code/build.sh made, in WSL):
  v2dev.py schedule SLOT JOB
  v2dev.py record SLOT JOB ROUND CONFIG ATTEMPT OUT EXIT_STATUS START_UTC END_UTC
  v2dev.py summary SLOT

`schedule` prints one line per run, "ROUND CONFIG BINARY ARGS...", for run.sh: round 0 is the
warm-up, rounds 1 to 10 follow, `latency` only in rounds 1 to 5, each round the configuration
list rotated by one position (as tools/bench_summary.py does for PROTOCOL.md 6.5). A job runs the
rounds the table below gives it; a configuration's rounds may span several jobs of one slot.

`record` checks a run against PROTOCOL.md 6.7 with `invalid_reason` of tools/bench_summary.py, for
the commit and flags of its label's build, reads the resource use that /usr/bin/time wrote to
OUT.time, and appends one line to SLOT/runs.jsonl. Exit status 0 if the run is valid, 1 if not.

`summary` writes SLOT/summary.json: per configuration the median, minimum and maximum over valid
rounds (8 of 10, 4 of 5), `handler` throughput also with the digests' cycles added back to the
timed cycles, the digest times, resource use, and the values of the slot's rule. Integers only.
"""

import hashlib
import json
import os
import sys

# tools/bench_summary.py of the clone of the last label (unchanged since v1 in what is used here)
sys.path.insert(0, os.path.join(os.getcwd(), "clones", "split", "tools"))
import bench_summary as bs

LABELS = {
    "base": "801025c891c9b4fbdaaa28dc81f25a17bd2f2804",
    "split": "22e3c402c1aaef8fb6db00c6889a42171294f789",
}
FLAGS = {"portable": "-O2 -DNDEBUG", "native": "-O3 -march=native -DNDEBUG"}
BX = "data/20191230.BX_ITCH_50.gz"
MAIN = "data/12302019.NASDAQ_ITCH50.gz"
TAG = {BX: "bx", MAIN: "main"}
CHECKS = {BX: "check/bx.check.json", MAIN: "check/main.check.json"}
PEAK = {BX: 76126, MAIN: 1924078}


def cfg(mode, preset, label, peak=None):
    name = f"{mode}-{preset}-{label}" + (f"-p{peak}" if peak else "")
    return {"name": name, "mode": mode, "preset": preset, "label": label, "peak": peak}


def pair(mode, preset="native", labels=("base", "split")):
    return [cfg(mode, preset, l) for l in labels]


ALL = range(0, 11)
SLOTS = {
    "slot1": {
        "s1-bx": {"file": BX, "rounds": ALL, "configs": pair("handler") + pair("latency") + pair("decode") + pair("decode", "portable")},
        "s1-main-h1": {"file": MAIN, "rounds": range(0, 6), "configs": pair("handler")},
        "s1-main-h2": {"file": MAIN, "rounds": range(6, 11), "configs": pair("handler")},
        "s1-main-l1": {"file": MAIN, "rounds": range(0, 3), "configs": pair("latency")},
        "s1-main-l2": {"file": MAIN, "rounds": range(3, 6), "configs": pair("latency")},
    },
}


def job_spec(slot, job):
    return SLOTS[slot][job]


def config(slot, job, name):
    return next(c for c in job_spec(slot, job)["configs"] if c["name"] == name)


def binary(c):
    return f"clones/{c['label']}/build/{c['preset']}/itchl3"


def args(f, c):
    a = [f, "--mode", c["mode"]]  # the file's name gives its market
    if c["mode"] in ("handler", "latency", "handler-memory"):
        a += ["--levels", "sorted", "--peak", str(c["peak"] or PEAK[f])]
    return a


def schedule(slot, job):
    spec = job_spec(slot, job)
    configs = spec["configs"]
    lines = []
    for r in spec["rounds"]:
        shift = (r - 1) % len(configs) if r > 0 else 0
        for c in configs[shift:] + configs[:shift]:
            if r > bs.LATENCY_ROUNDS and c["mode"] == "latency":
                continue
            lines.append(" ".join([str(r), c["name"], binary(c)] + args(spec["file"], c)))
    return lines


def load(path):
    with open(path) as f:
        return json.load(f)


def register(c):
    """Lets tools/bench_summary.py's invalid_reason judge this configuration."""
    levels = "sorted" if c["mode"] in ("handler", "latency", "handler-memory") else None
    bs.BY_NAME[c["name"]] = (c["name"], c["preset"], c["mode"], levels)


def resources(path):
    """/usr/bin/time -f '%e %U %S %M %R %F %c %w': seconds as centiseconds, KiB, counts."""
    try:
        with open(path) as f:
            fields = f.read().split("\n")[-2].split()
    except (OSError, IndexError):
        return None
    cs = [int(x.replace(".", "")) for x in fields[:3]]
    n = [int(x) for x in fields[3:]]
    keys = ["elapsed_cs", "user_cs", "sys_cs", "maxrss_kib", "minflt", "majflt", "nivcsw", "nvcsw"]
    return dict(zip(keys, cs + n))


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def digest_cycles(run):
    return sum(d["cycles"] for d in run.get("digest_times", []))


def record(slot, job, rnd, name, attempt, out, exit_status, start, end):
    spec = job_spec(slot, job)
    c = config(slot, job, name)
    check = load(CHECKS[spec["file"]])
    try:
        run = load(out)
    except (OSError, ValueError):
        run = None
    register(c)
    expected = {"commit": LABELS[c["label"]], "clean": True, "frozen": True, "flags": FLAGS[c["preset"]]}
    reason = bs.invalid_reason(name, run, exit_status, check, expected)
    line = {
        "job": job,
        "file": TAG[spec["file"]],
        "round": rnd,
        "config": name,
        "attempt": attempt,
        "start_utc": start,
        "end_utc": end,
        "command": [binary(c), "bench"] + args(spec["file"], c) + ["--out", out],
        "result": os.path.relpath(out, slot),
        "sha256": sha256(out) if os.path.exists(out) else None,
        "exit": exit_status,
        "valid": reason is None,
        "resources": resources(out + ".time"),
    }
    if reason:
        line["reason"] = reason
    elif c["mode"] != "inflate":
        line["messages_per_second"] = bs.throughput(run, check)
        if "digest_times" in run:
            line["digest_cycles"] = digest_cycles(run)
            hz = bs.hz(run)
            line["messages_per_second_digests_added"] = run["messages"] * hz // (run["cycles"] + line["digest_cycles"])
    with open(os.path.join(slot, "runs.jsonl"), "a") as f:
        f.write(json.dumps(line) + "\n")
    print(f"{job} {name} round {rnd} attempt {attempt}: {reason or 'valid'}")
    return reason is None


def figure(values):
    return bs.figure(values) if values else None


def summarise(slot, key, c, entries):
    tag, name = key.split("/")
    mine = [e for e in entries if e["file"] == tag and e["config"] == name and 1 <= e["round"] <= bs.ROUNDS]
    valid = {}
    for e in mine:
        if e["valid"] and e["round"] not in valid:
            valid[e["round"]] = e
    rounds = bs.rounds_of(c["mode"])
    out = {"valid_rounds": len(valid), "rounds": rounds, "figures": len(valid) >= bs.MIN_VALID[rounds]}
    out["invalid"] = [{"round": e["round"], "attempt": e["attempt"], "reason": e["reason"]} for e in mine if not e["valid"]]
    every = [e["resources"] for e in entries if e["file"] == tag and e["config"] == name and e["resources"]]
    out["every_run"] = {k: figure([r[k] for r in every]) for k in ("minflt", "majflt", "maxrss_kib")}
    if not out["figures"]:
        return out
    es = [valid[r] for r in sorted(valid)]
    out["messages_per_second"] = figure([e["messages_per_second"] for e in es])
    added = [e.get("messages_per_second_digests_added", e["messages_per_second"]) for e in es]
    out["messages_per_second_digests_added"] = figure(added)
    runs = [load(os.path.join(slot, e["result"])) for e in es]
    if c["mode"] == "latency":
        out["latency_ns"] = {p: figure([r["latency"]["all"][p] for r in runs]) for p in bs.PERCENTILES}
        out["system_event_max_ns"] = figure([r["latency"]["by_type"]["S"]["max_ns"] for r in runs])
    if runs and "digest_times" in runs[0]:
        events = [d["event"] for d in runs[0]["digest_times"]]
        out["digest_ns"] = {ev: figure([r["digest_times"][i]["ns"] for r in runs]) for i, ev in enumerate(events)}
    return out


def compare(a, b, key="messages_per_second", higher_is_better=True):
    """b against a: 'faster' or 'slower' when the ranges are apart, else 'no difference shown'."""
    if not (a and b and a.get("figures") and b.get("figures")):
        return {"verdict": "not run"}
    x, y = a[key], b[key]
    if bs.overlap(x, y):
        v = "no difference shown"
    else:
        better = y["median"] > x["median"] if higher_is_better else y["median"] < x["median"]
        v = "faster" if better else "slower"
    return {"a": x["median"], "b": y["median"], "verdict": v}


def latency_compare(a, b, p):
    if not (a and b and a.get("figures") and b.get("figures")):
        return {"verdict": "not run"}
    return compare({"figures": True, "x": a["latency_ns"][p]}, {"figures": True, "x": b["latency_ns"][p]}, "x", higher_is_better=False)


def slot1_rule(cf):
    out = {}
    slower = []
    for tag in ("bx", "main"):
        h = compare(cf[f"{tag}/handler-native-base"], cf[f"{tag}/handler-native-split"], "messages_per_second_digests_added")
        out[f"{tag}_handler_digests_added"] = h
        out[f"{tag}_handler_as_measured"] = compare(cf[f"{tag}/handler-native-base"], cf[f"{tag}/handler-native-split"])
        if h["verdict"] == "slower":
            slower.append(f"{tag} handler")
        for p in bs.PERCENTILES:
            v = latency_compare(cf[f"{tag}/latency-native-base"], cf[f"{tag}/latency-native-split"], p)
            out[f"{tag}_latency_{p}"] = v
            if p in ("p50_ns", "p99_ns") and v["verdict"] == "slower":
                slower.append(f"{tag} latency {p}")
    for preset in ("native", "portable"):
        out[f"bx_decode_{preset}"] = compare(cf[f"bx/decode-{preset}-base"], cf[f"bx/decode-{preset}-split"])
    out["slower"] = slower
    out["split_lands"] = not slower and all(
        out[k]["verdict"] != "not run" for k in ("bx_handler_digests_added", "main_handler_digests_added", "bx_latency_p50_ns", "main_latency_p50_ns")
    )
    return out


def summary(slot):
    with open(os.path.join(slot, "runs.jsonl")) as f:
        entries = [json.loads(line) for line in f if line.strip()]
    cf = {}
    for job, spec in SLOTS[slot].items():
        for c in spec["configs"]:
            key = f"{TAG[spec['file']]}/{c['name']}"
            if key not in cf:
                cf[key] = summarise(slot, key, c, entries)
    out = {"configs": cf}
    if slot == "slot1":
        out["rule"] = slot1_rule(cf)
    with open(os.path.join(slot, "summary.json"), "w") as f:
        json.dump(out, f, indent=1, sort_keys=True)
        f.write("\n")


def main(argv):
    if len(argv) == 4 and argv[1] == "schedule":
        print("\n".join(schedule(argv[2], argv[3])))
        return 0
    if len(argv) == 11 and argv[1] == "record":
        _, _, slot, job, rnd, name, attempt, out, status, start, end = argv
        return 0 if record(slot, job, int(rnd), name, int(attempt), out, int(status), start, end) else 1
    if len(argv) == 3 and argv[1] == "summary":
        summary(argv[2])
        return 0
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
