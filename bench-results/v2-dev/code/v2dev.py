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

In slot 4 the label `tip` is decided by the slot's first job, s4-bx-levels: its build is that of
`window` if `window`'s rule keeps the recentring, else that of `huge`, and its level structure is
the one PROTOCOL.md 6.8 chooses from that job. Every later job reads it from SLOT/runs.jsonl when
it schedules and records its runs, and stops if s4-bx-levels cannot decide it.
"""

import functools
import hashlib
import json
import os
import sys

# tools/bench_summary.py of the first label's clone (unchanged since v1 in what is used here)
CLONES = os.path.join(os.getcwd(), "clones")
sys.path.insert(0, os.path.join(CLONES, min(os.listdir(CLONES)), "tools"))
import bench_summary as bs

LABELS = {
    "base": "801025c891c9b4fbdaaa28dc81f25a17bd2f2804",
    "split": "22e3c402c1aaef8fb6db00c6889a42171294f789",
    "inline": "7ac9d2d7cb3f99b4580d1fad5b9ba87d3f749f40",
    "noinline": "7661bd7f202fdd9e41a948e362be1ffca1ce6ec5",
    "search": "4fb133eb3abad2420676a34e6e05fbd0d87f6506",
    "huge": "05c01551e73e5c823bc40fb630051063224b1f5a",
    "prefetch": "9d9a4befce17aa7048b0c6c9917d4dd970ad7bd9",
    "window": "58bab7fe3b1e4031773404f3d9438998d2a596c8",
    "fixed": "9c61b338f8743f315db3c504937dc772ef4f1a34",
    "touch": "3d1cc292800556f80e4c3771067fb0a4353623b9",
}
FLAGS = {"portable": "-O2 -DNDEBUG", "native": "-O3 -march=native -DNDEBUG"}
BX = "data/20191230.BX_ITCH_50.gz"
MAIN = "data/12302019.NASDAQ_ITCH50.gz"
TAG = {BX: "bx", MAIN: "main"}
CHECKS = {BX: "check/bx.check.json", MAIN: "check/main.check.json"}
PEAK = {BX: 76126, MAIN: 1924078}


BOOK_MODES = ("handler", "latency", "handler-memory")


def cfg(mode, preset, label, peak=None, levels=None):
    """levels: the level structure of a mode with a book, `sorted` if not given."""
    name = f"{mode}-{preset}-{label}" + (f"-{levels}" if levels else "") + (f"-p{peak}" if peak else "")
    return {"name": name, "mode": mode, "preset": preset, "label": label, "peak": peak, "levels": levels}


def pair(mode, preset="native", labels=("base", "split")):
    return [cfg(mode, preset, l) for l in labels]


S2_DECODE = ("split", "inline", "noinline")  # noinline: measured, not kept (PLAN.md, inline)
S2_BOOK = ("split", "inline", "search")
S2_MAIN_DECODE = [cfg("decode", "native", l) for l in S2_DECODE] + [cfg("decode", "portable", "inline")]
S3 = ("search", "huge", "prefetch")
S3_PEAKS = (76126, 1924078)  # BX's own peak, and the main file's, whose index takes 64 MiB
S3_BX = [cfg(m, "native", l, p) for p in S3_PEAKS for m in ("handler", "latency") for l in S3]
# D009's comparison with `window`, and `array` at the kept commit before it.
S4_STRUCTURES = (("window", "map"), ("window", "sorted"), ("window", "array"), ("huge", "array"))
S4_LEVELS = [cfg(m, "native", l, levels=s) for m in ("handler", "latency") for l, s in S4_STRUCTURES]
S4 = ("base", "tip")
S5 = ("fixed", "touch")
# PLAN.md, `touch`: the mebibytes of level arena `touch` touches before the first message.
ARENA_TOUCH_MIB = {BX: 8, MAIN: 64}


ALL = range(11)
SLOTS = {
    "slot1": {
        "s1-bx": {"file": BX, "rounds": ALL, "configs": pair("handler") + pair("latency") + pair("decode") + pair("decode", "portable")},
        "s1-main-h1": {"file": MAIN, "rounds": range(6), "configs": pair("handler")},
        "s1-main-h2": {"file": MAIN, "rounds": range(6, 11), "configs": pair("handler")},
        "s1-main-l1": {"file": MAIN, "rounds": range(3), "configs": pair("latency")},
        "s1-main-l2": {"file": MAIN, "rounds": range(3, 6), "configs": pair("latency")},
    },
    "slot2": {
        "s2-bx": {
            "file": BX,
            "rounds": ALL,
            "configs": pair("decode", labels=S2_DECODE)
            + pair("decode", "portable", S2_DECODE)
            + pair("handler", labels=S2_BOOK)
            + pair("latency", labels=S2_BOOK),
        },
        "s2-main-d1": {"file": MAIN, "rounds": range(6), "configs": S2_MAIN_DECODE},
        "s2-main-d2": {"file": MAIN, "rounds": range(6, 11), "configs": S2_MAIN_DECODE},
        "s2-main-h1": {"file": MAIN, "rounds": range(6), "configs": pair("handler", labels=("inline", "search"))},
        "s2-main-h2": {"file": MAIN, "rounds": range(6, 11), "configs": pair("handler", labels=("inline", "search"))},
        "s2-main-l1": {"file": MAIN, "rounds": range(3), "configs": pair("latency", labels=("inline", "search"))},
        "s2-main-l2": {"file": MAIN, "rounds": range(3, 6), "configs": pair("latency", labels=("inline", "search"))},
    },
    "slot3": {
        "s3-bx": {"file": BX, "rounds": ALL, "configs": S3_BX},
        "s3-main-h1": {"file": MAIN, "rounds": range(4), "configs": pair("handler", labels=S3)},
        "s3-main-h2": {"file": MAIN, "rounds": range(4, 8), "configs": pair("handler", labels=S3)},
        "s3-main-h3": {"file": MAIN, "rounds": range(8, 11), "configs": pair("handler", labels=S3)},
        "s3-main-l1": {"file": MAIN, "rounds": range(3), "configs": pair("latency", labels=S3)},
        "s3-main-l2": {"file": MAIN, "rounds": range(3, 6), "configs": pair("latency", labels=S3)},
    },
    "slot4": {
        "s4-bx-levels": {"file": BX, "rounds": ALL, "configs": S4_LEVELS},
        "s4-bx-confirm": {
            "file": BX,
            "rounds": ALL,
            "configs": pair("handler", labels=S4) + pair("latency", labels=S4) + pair("decode", labels=S4),
        },
        "s4-main-decode": {"file": MAIN, "rounds": ALL, "configs": pair("decode", labels=S4)},
        "s4-main-h1": {"file": MAIN, "rounds": range(6), "configs": pair("handler", labels=S4)},
        "s4-main-h2": {"file": MAIN, "rounds": range(6, 11), "configs": pair("handler", labels=S4)},
        "s4-main-l1": {"file": MAIN, "rounds": range(3), "configs": pair("latency", labels=S4)},
        "s4-main-l2": {"file": MAIN, "rounds": range(3, 6), "configs": pair("latency", labels=S4)},
    },
    "slot5": {
        "s5-bx": {"file": BX, "rounds": ALL, "configs": pair("handler", labels=S5) + pair("latency", labels=S5)},
        "s5-main-h1": {"file": MAIN, "rounds": range(6), "configs": pair("handler", labels=S5)},
        "s5-main-h2": {"file": MAIN, "rounds": range(6, 11), "configs": pair("handler", labels=S5)},
        "s5-main-l1": {"file": MAIN, "rounds": range(3), "configs": pair("latency", labels=S5)},
        "s5-main-l2": {"file": MAIN, "rounds": range(3, 6), "configs": pair("latency", labels=S5)},
    },
}


def job_spec(slot, job):
    return SLOTS[slot][job]


def config(slot, job, name):
    return resolve(next(c for c in job_spec(slot, job)["configs"] if c["name"] == name))


def resolve(c):
    """A `tip` configuration with the build it runs (`clone`) and its level structure; any other
    with its own."""
    if c["label"] != "tip":
        return dict(c, clone=c["label"])
    t = tip()
    return dict(c, clone=t["clone"], levels=t["levels"] if c["mode"] in BOOK_MODES else None)


def binary(c):
    return f"clones/{c['clone']}/build/{c['preset']}/itchl3"


def args(f, c):
    a = [f, "--mode", c["mode"]]  # the file's name gives its market
    if c["mode"] in BOOK_MODES:
        a += ["--levels", c["levels"] or "sorted", "--peak", str(c["peak"] or PEAK[f])]
        if c["clone"] == "touch":
            a += ["--arena-touch", str(ARENA_TOUCH_MIB[f])]
    return a


def schedule(slot, job):
    spec = job_spec(slot, job)
    configs = [resolve(c) for c in spec["configs"]]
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
    levels = (c["levels"] or "sorted") if c["mode"] in BOOK_MODES else None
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
    expected = {"commit": LABELS[c["clone"]], "clean": True, "frozen": True, "flags": FLAGS[c["preset"]]}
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
    if run and "memory" in run:
        line["memory"] = run["memory"]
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
    mem = [e["memory"] for e in entries if e["file"] == tag and e["config"] == name and "memory" in e]
    if mem:
        out["every_run"]["loop_minor_faults"] = figure([m["loop_minor_faults"] for m in mem])
        out["every_run"]["huge_page_bytes"] = figure([m["huge_page_bytes"] for m in mem])
        # The least share of pool and index in huge pages over every run, per mille.
        out["every_run"]["huge_cover_per_mille_min"] = min(
            m["huge_page_bytes"] * 1000 // (m["pool_bytes"] + m["index_bytes"]) for m in mem
        )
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


def apart(a, b, key="messages_per_second"):
    """'overlaps or above' if b's range overlaps a's or lies above it, else 'below'."""
    if not (a and b and a.get("figures") and b.get("figures")):
        return {"verdict": "not run"}
    x, y = a[key], b[key]
    v = "overlaps or above" if bs.overlap(x, y) or y["median"] > x["median"] else "below"
    return {"a": x["median"], "b": y["median"], "verdict": v}


def chain(cf, out, tag, mode, a, b, slower, peak=None):
    """b against a in one mode: throughput, or each percentile of the time per message; a slower
    throughput, p50 or p99 goes into slower."""
    suffix = f"-p{peak}" if peak else ""
    x, y = cf.get(f"{tag}/{mode}-native-{a}{suffix}"), cf.get(f"{tag}/{mode}-native-{b}{suffix}")
    tag = tag + suffix.replace("-", "_")
    if mode == "latency":
        for p in bs.PERCENTILES:
            v = latency_compare(x, y, p)
            out[f"{tag}_latency_{p}"] = v
            if p in ("p50_ns", "p99_ns") and v["verdict"] == "slower":
                slower.append(f"{tag} latency {p}")
    else:
        v = compare(x, y)
        out[f"{tag}_{mode}"] = v
        if v["verdict"] == "slower":
            slower.append(f"{tag} {mode}")


def slot2_rule(cf):
    """PLAN.md, `inline` and `search`, each against the label before it; `noinline` against
    `inline`, measured and not kept."""
    inline, slower = {}, []
    for tag in ("bx", "main"):
        inline[f"{tag}_decode_native"] = compare(cf[f"{tag}/decode-native-split"], cf[f"{tag}/decode-native-inline"])
        inline[f"{tag}_native_against_portable"] = apart(cf[f"{tag}/decode-portable-inline"], cf[f"{tag}/decode-native-inline"])
        if inline[f"{tag}_decode_native"]["verdict"] == "slower":
            slower.append(f"{tag} decode native")
    inline["bx_decode_portable"] = compare(cf["bx/decode-portable-split"], cf["bx/decode-portable-inline"])
    if inline["bx_decode_portable"]["verdict"] == "slower":
        slower.append("bx decode portable")
    chain(cf, inline, "bx", "handler", "split", "inline", slower)
    chain(cf, inline, "bx", "latency", "split", "inline", slower)
    faster = all(inline[f"{t}_decode_native"]["verdict"] == "faster" for t in ("bx", "main"))
    above = all(inline[f"{t}_native_against_portable"]["verdict"] == "overlaps or above" for t in ("bx", "main"))
    shown = any(inline[f"{t}_decode_native"]["verdict"] == "faster" for t in ("bx", "main"))
    inline["mechanism"] = (
        "confirmed by intervention" if faster and above else "part of the gap" if shown else "not confirmed"
    )
    inline["slower"] = slower
    inline["keep"] = faster and not slower

    noinline = {}
    for tag, preset in (("bx", "native"), ("bx", "portable"), ("main", "native")):
        noinline[f"{tag}_decode_{preset}"] = compare(
            cf[f"{tag}/decode-{preset}-inline"], cf[f"{tag}/decode-{preset}-noinline"]
        )

    search, slower = {}, []
    chain(cf, search, "bx", "handler", "inline", "search", slower)
    chain(cf, search, "bx", "latency", "inline", "search", slower)
    chain(cf, search, "main", "handler", "inline", "search", slower)
    chain(cf, search, "main", "latency", "inline", "search", slower)
    search["slower"] = slower
    search["keep"] = not slower and all(
        search[k]["verdict"] != "not run" for k in ("bx_handler", "main_handler", "bx_latency_p50_ns", "main_latency_p50_ns")
    )
    return {"inline": inline, "noinline": noinline, "search": search}


def slot3_rule(cf):
    """PLAN.md, `huge` against `search` and `prefetch` against `huge`."""
    out = {}
    for a, b in (("search", "huge"), ("huge", "prefetch")):
        r, slower = {}, []
        for mode in ("handler", "latency"):
            for peak in S3_PEAKS:
                chain(cf, r, "bx", mode, a, b, slower, peak)
            chain(cf, r, "main", mode, a, b, slower)
        r["slower"] = slower
        out[b] = r
    huge = out["huge"]
    covers = {k: c["every_run"].get("huge_cover_per_mille_min") for k, c in cf.items() if "-huge" in k}
    huge["huge_cover_per_mille_min"] = covers
    huge["applied"] = all(v is not None and v >= 900 for v in covers.values())
    huge["keep"] = not huge["slower"]
    pre = out["prefetch"]
    bx_small = [s for s in pre["slower"] if s.startswith("bx_p76126")]
    pre["keep"] = pre["main_handler"]["verdict"] == "faster" and not bx_small
    return out


def window_rule(cf):
    """PLAN.md, `window`: keep the recentring if `array`'s `handler` on BX is not slower than at
    `huge` and the sorted array serves under 100 per mille of lookups (probe/, counted before the
    slot). keep is None while the `handler` runs lack figures."""
    out = {"bx_handler": compare(cf["bx/handler-native-huge-array"], cf["bx/handler-native-window-array"])}
    for p in bs.PERCENTILES:
        out[f"bx_latency_{p}"] = latency_compare(cf["bx/latency-native-huge-array"], cf["bx/latency-native-window-array"], p)
    out["probe"] = {label: load(os.path.join("probe", f"{label}.json")) for label in ("huge", "window")}
    out["sorted_per_mille"] = out["probe"]["window"]["sorted_per_mille"]
    verdict = out["bx_handler"]["verdict"]
    out["keep"] = None if verdict == "not run" else verdict != "slower" and out["sorted_per_mille"] < 100
    return out


def d009_rule(cf, array_at):
    """PROTOCOL.md 6.8 on BX: `map` and `sorted` at `window`, `array` at the kept code."""
    configs = {}
    for s, label in (("map", "window"), ("sorted", "window"), ("array", array_at)):
        configs["handler-" + s] = cf[f"bx/handler-native-{label}-{s}"]
        lat = cf[f"bx/latency-native-{label}-{s}"]
        configs["latency-" + s] = dict(lat, latency_ns={"all": lat["latency_ns"]}) if lat["figures"] else lat
    return dict(bs.choose_structure(configs), array_at=array_at)


def slot4_rule(cf):
    """`window`'s rule and D009's comparison decide `tip`; `base` against `tip` is reported, with
    no rule."""
    out = {"window": window_rule(cf)}
    keep = out["window"]["keep"]
    if keep is None:
        return out
    clone = "window" if keep else "huge"
    out["d009"] = d009_rule(cf, clone)
    out["tip"] = {"clone": clone, "levels": out["d009"]["chosen"]}
    confirm = {}
    for tag in ("bx", "main"):
        a, b = cf.get(f"{tag}/handler-native-base"), cf.get(f"{tag}/handler-native-tip")
        confirm[f"{tag}_handler"] = compare(a, b)
        confirm[f"{tag}_handler_digests_added"] = compare(a, b, "messages_per_second_digests_added")
        for p in bs.PERCENTILES:
            confirm[f"{tag}_latency_{p}"] = latency_compare(cf.get(f"{tag}/latency-native-base"), cf.get(f"{tag}/latency-native-tip"), p)
        confirm[f"{tag}_decode_native"] = compare(cf.get(f"{tag}/decode-native-base"), cf.get(f"{tag}/decode-native-tip"))
    out["base_against_tip"] = confirm
    return out


@functools.cache
def tip():
    """Slot 4's `tip`, from the runs of s4-bx-levels."""
    rule = slot4_rule(summaries("slot4", ("s4-bx-levels",)))
    if "tip" not in rule:
        raise SystemExit("v2dev.py: s4-bx-levels has no figures for array's handler runs; tip is undecided")
    return rule["tip"]


def slot5_rule(cf):
    """PLAN.md, `touch`: keep if every `touch` run on the main file takes at least 20 fewer loop
    minor faults than the median `fixed` run of its mode, and no configuration is slower."""
    out, slower = {}, []
    for tag in ("bx", "main"):
        for mode in ("handler", "latency"):
            chain(cf, out, tag, mode, "fixed", "touch", slower)
    faults, removed = {}, True
    for tag in ("bx", "main"):
        for mode in ("handler", "latency"):
            a = cf[f"{tag}/{mode}-native-fixed"]["every_run"].get("loop_minor_faults")
            b = cf[f"{tag}/{mode}-native-touch"]["every_run"].get("loop_minor_faults")
            faults[f"{tag}_{mode}"] = {"fixed": a, "touch": b}
            if tag == "main":
                removed = removed and bool(a and b) and b["max"] + 20 <= a["median"]
    out["loop_minor_faults"] = faults
    out["faults_removed"] = removed
    out["slower"] = slower
    out["keep"] = removed and not slower and all(
        out[k]["verdict"] != "not run" for k in ("bx_handler", "main_handler", "bx_latency_p50_ns", "main_latency_p50_ns")
    )
    return out


RULES = {"slot1": slot1_rule, "slot2": slot2_rule, "slot3": slot3_rule, "slot4": slot4_rule, "slot5": slot5_rule}


def summaries(slot, jobs=None):
    """Each configuration of the slot's jobs (all if None), summarised over SLOT/runs.jsonl."""
    entries = []
    if os.path.exists(os.path.join(slot, "runs.jsonl")):
        with open(os.path.join(slot, "runs.jsonl")) as f:
            entries = [json.loads(line) for line in f if line.strip()]
    cf = {}
    for job, spec in SLOTS[slot].items():
        if jobs is not None and job not in jobs:
            continue
        for c in spec["configs"]:
            key = f"{TAG[spec['file']]}/{c['name']}"
            if key not in cf:
                cf[key] = summarise(slot, key, c, entries)
    return cf


def summary(slot):
    cf = summaries(slot)
    out = {"configs": cf}
    out["rule"] = RULES[slot](cf)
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
