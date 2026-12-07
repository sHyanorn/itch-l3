#!/usr/bin/env python3
"""The slot of bench-results/v3-dev/PLAN.md: its schedules, the record of each run and the summary
with the values that the rule for the default index reads. Copied from bench-results/v2-dev/code/
v2dev.py and cut to this plan's one slot; labels carry an order index.

Usage (from the work directory that code/build.sh made, in WSL):
  v3dev.py schedule SLOT JOB
  v3dev.py record SLOT JOB ROUND CONFIG ATTEMPT OUT EXIT_STATUS START_UTC END_UTC
  v3dev.py summary SLOT

`schedule` prints one line per run, "ROUND CONFIG BINARY ARGS...", for run.sh: round 0 is the
warm-up, rounds 1 to 10 follow, `latency` only in rounds 1 to 5, each round the configuration
list rotated by one position (as tools/bench_summary.py does for PROTOCOL.md 6.5). A job runs the
rounds the table below gives it; a configuration's rounds may span several jobs of the slot.

`record` checks a run against PROTOCOL.md 6.7 with `invalid_reason` of tools/bench_summary.py, for
the commit and flags of its label's build, and that a run with a book reports its label's index
(`base` reports none); reads the resource use that /usr/bin/time wrote to OUT.time, and appends
one line to SLOT/runs.jsonl. A v3 build counts the type `O`, which the correctness reports of
`base` do not list: they are read with `"O": 0` added for it. Exit status 0 if the run is valid,
1 if not.

`summary` writes SLOT/summary.json: per configuration the median, minimum and maximum over valid
rounds (8 of 10, 4 of 5), `handler` throughput also with the digests' cycles added back, resource
use, and the values of the rule for the default index. Integers only.
"""

import hashlib
import json
import os
import sys

# tools/bench_summary.py of the first label's clone, `base` (unchanged since v1 in what is used)
CLONES = os.path.join(os.getcwd(), "clones")
sys.path.insert(0, os.path.join(CLONES, min(os.listdir(CLONES)), "tools"))
import bench_summary as bs

# The commit of each clone; `v3` is written here, as the commit measured, before the slot. The
# test on a synthetic file (smoke.sh) gives it in V3_COMMIT instead.
V3 = "024fd7b64c52a4aa730c804d0d088e7f1595222e"
LABELS = {
    "base": "84b222829a40b7fcde75c6afa019b3ec273a5c35",
    "v3": os.environ.get("V3_COMMIT") or V3,
}
CLONE = {"base": "base", "open": "v3", "paged": "v3", "v3": "v3"}
INDEX = {"base": None, "open": "open", "paged": "paged", "v3": None}
FLAGS = {"portable": "-O2 -DNDEBUG", "native": "-O3 -march=native -DNDEBUG"}
BX = "data/20191230.BX_ITCH_50.gz"
MAIN = "data/12302019.NASDAQ_ITCH50.gz"
TAG = {BX: "bx", MAIN: "main"}
CHECKS = {BX: "check/bx.check.json", MAIN: "check/main.check.json"}
PEAK = {BX: 76126, MAIN: 1924078}
# Pages of the paged index at the peak, from `itchl3 check --index paged` on each file
# (bench-results/v3-dev/verify/); the probe's count for 512 references per page is the same.
PEAK_PAGES = {BX: 25723, MAIN: 262674}
ARENA_TOUCH_MIB = {BX: 8, MAIN: 64}  # PROTOCOL.md version 2, section 6.3
BOOK_MODES = ("handler", "latency", "handler-memory")
MAX_RESIDENT_KIB = 2 << 20  # the rule's ceiling for `paged` on the main file: 2 GiB


def cfg(mode, label, preset="native"):
    return {"name": f"{mode}-{preset}-{label}", "mode": mode, "preset": preset, "label": label}


def of(mode, labels):
    return [cfg(mode, label) for label in labels]


BOOK = ("base", "open", "paged")
DECODE = ("base", "v3")
ALL = range(11)
SLOTS = {
    "v3": {
        "bx": {"file": BX, "rounds": ALL, "configs": of("handler", BOOK) + of("latency", BOOK) + of("decode", DECODE)},
        "main-h1": {"file": MAIN, "rounds": range(4), "configs": of("handler", BOOK)},
        "main-h2": {"file": MAIN, "rounds": range(4, 8), "configs": of("handler", BOOK)},
        "main-h3": {"file": MAIN, "rounds": range(8, 11), "configs": of("handler", BOOK)},
        "main-l1": {"file": MAIN, "rounds": range(3), "configs": of("latency", BOOK)},
        "main-l2": {"file": MAIN, "rounds": range(3, 6), "configs": of("latency", BOOK)},
        "main-decode": {"file": MAIN, "rounds": ALL, "configs": of("decode", DECODE)},
    },
}


def job_spec(slot, job):
    return SLOTS[slot][job]


def config(slot, job, name):
    return next(c for c in job_spec(slot, job)["configs"] if c["name"] == name)


def binary(c):
    return f"clones/{CLONE[c['label']]}/build/{c['preset']}/itchl3"


def args(f, c):
    a = [f, "--mode", c["mode"]]  # the file's name gives its market
    if c["mode"] in BOOK_MODES:
        a += ["--levels", "sorted", "--peak", str(PEAK[f]), "--arena-touch", str(ARENA_TOUCH_MIB[f])]
        index = INDEX[c["label"]]
        if index:
            a += ["--index", index]
        if index == "paged":
            a += ["--peak-pages", str(PEAK_PAGES[f])]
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
    levels = "sorted" if c["mode"] in BOOK_MODES else None
    bs.BY_NAME[c["name"]] = (c["name"], c["preset"], c["mode"], levels)


def check_for(c, path):
    """The correctness report, with `O` counted as 0 for a v3 build, which lists it."""
    check = load(path)
    if CLONE[c["label"]] == "v3":
        check["messages_by_type"] = dict(check["messages_by_type"], O=check["messages_by_type"].get("O", 0))
    return check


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


def invalid(c, run, exit_status, check):
    expected = {"commit": LABELS[CLONE[c["label"]]], "clean": True, "frozen": True, "flags": FLAGS[c["preset"]]}
    reason = bs.invalid_reason(c["name"], run, exit_status, check, expected)
    if reason is None and c["mode"] in BOOK_MODES and run.get("index") != INDEX[c["label"]]:
        reason = f"ran index {run.get('index')}, not {INDEX[c['label']]}"
    return reason


def record(slot, job, rnd, name, attempt, out, exit_status, start, end):
    spec = job_spec(slot, job)
    c = config(slot, job, name)
    check = check_for(c, CHECKS[spec["file"]])
    try:
        run = load(out)
    except (OSError, ValueError):
        run = None
    register(c)
    reason = invalid(c, run, exit_status, check)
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
    if run and "memory" in run:
        line["memory"] = run["memory"]
    if reason:
        line["reason"] = reason
    else:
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
    mem = [e["memory"] for e in entries if e["file"] == tag and e["config"] == name and "memory" in e]
    if mem:
        out["every_run"]["loop_minor_faults"] = figure([m["loop_minor_faults"] for m in mem])
        out["every_run"]["huge_page_bytes"] = figure([m["huge_page_bytes"] for m in mem])
        out["every_run"]["index_bytes"] = figure([m["index_bytes"] for m in mem])
    if not out["figures"]:
        return out
    es = [valid[r] for r in sorted(valid)]
    out["messages_per_second"] = figure([e["messages_per_second"] for e in es])
    added = [e.get("messages_per_second_digests_added", e["messages_per_second"]) for e in es]
    out["messages_per_second_digests_added"] = figure(added)
    runs = [load(os.path.join(slot, e["result"])) for e in es]
    if c["mode"] == "latency":
        out["latency_ns"] = {p: figure([r["latency"]["all"][p] for r in runs]) for p in bs.PERCENTILES}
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


def pair(cf, out, tag, mode, a, b, slower):
    """b against a in one mode: throughput, or p50 and p99 of the time per message; a slower one
    goes into slower."""
    x, y = cf.get(f"{tag}/{mode}-native-{a}"), cf.get(f"{tag}/{mode}-native-{b}")
    if mode == "latency":
        for p in ("p50_ns", "p99_ns"):
            v = latency_compare(x, y, p)
            out[f"{tag}_{b}_vs_{a}_latency_{p}"] = v
            if v["verdict"] == "slower":
                slower.append(f"{tag} {b} latency {p}")
    else:
        v = compare(x, y)
        out[f"{tag}_{b}_vs_{a}_{mode}"] = v
        if v["verdict"] == "slower":
            slower.append(f"{tag} {b} {mode}")


def v3_rule(cf):
    """PLAN.md: `paged` becomes the default if the main file's `handler` is faster, nothing is
    slower on either file and the main file's peak resident memory is at most 2 GiB. `open` or
    `v3` slower than `base` is to be traced and fixed before landing."""
    out, slower, regressions = {}, [], []
    for tag in ("bx", "main"):
        pair(cf, out, tag, "handler", "open", "paged", slower)
        pair(cf, out, tag, "latency", "open", "paged", slower)
        pair(cf, out, tag, "handler", "base", "open", regressions)
        pair(cf, out, tag, "latency", "base", "open", regressions)
        pair(cf, out, tag, "decode", "base", "v3", regressions)
    rss = (cf.get("main/handler-native-paged") or {}).get("every_run", {}).get("maxrss_kib")
    out["main_paged_maxrss_kib"] = rss
    within = bool(rss) and rss["max"] <= MAX_RESIDENT_KIB
    needed = [out["main_paged_vs_open_handler"]] + [out[f"{t}_paged_vs_open_{m}"] for t in ("bx", "main") for m in ("handler", "latency_p50_ns", "latency_p99_ns")]
    out["slower"] = slower
    out["regressions_against_base"] = regressions
    out["paged_default"] = (
        out["main_paged_vs_open_handler"]["verdict"] == "faster"
        and not slower
        and within
        and all(v["verdict"] != "not run" for v in needed)
    )
    return out


RULES = {"v3": v3_rule}


def summaries(slot):
    """Each configuration of the slot, summarised over SLOT/runs.jsonl."""
    entries = []
    if os.path.exists(os.path.join(slot, "runs.jsonl")):
        with open(os.path.join(slot, "runs.jsonl")) as f:
            entries = [json.loads(line) for line in f if line.strip()]
    cf = {}
    for spec in SLOTS[slot].values():
        for c in spec["configs"]:
            key = f"{TAG[spec['file']]}/{c['name']}"
            if key not in cf:
                cf[key] = summarise(slot, key, c, entries)
    return cf


def summary(slot):
    cf = summaries(slot)
    out = {"configs": cf, "rule": RULES[slot](cf)}
    with open(os.path.join(slot, "summary.json"), "w") as f:
        json.dump(out, f, indent=1, sort_keys=True)
        f.write("\n")


def main(argv):
    if not LABELS["v3"] and len(argv) > 1 and argv[1] in ("schedule", "record"):
        print("v3dev.py: V3 does not yet name the commit measured", file=sys.stderr)
        return 2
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
