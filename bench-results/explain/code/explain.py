#!/usr/bin/env python3
"""The jobs of bench-results/explain/PLAN.md: their schedules, the record of each run and the
summary with the quantities that the decision rules read.

Usage (from the work directory that code/build.sh made, in WSL):
  explain.py schedule JOB
  explain.py record JOB ROUND CONFIG ATTEMPT OUT EXIT_STATUS START_UTC END_UTC
  explain.py summary

`schedule` prints one line per run, "ROUND CONFIG KIND PRELOAD BINARY ARGS...", for run.sh:
round 0 is the warm-up, rounds 1 to 10 follow, `latency` only in rounds 1 to 5, each round the
job's list rotated by one position (as tools/bench_summary.py does for PROTOCOL.md 6.5); round 11
holds the runs made once (memory and probe runs). KIND is bench or probe; PRELOAD is 1 when
bin/prefault.so is preloaded.

`record` checks a bench run against PROTOCOL.md 6.7 with tools/bench_summary.py of the tag
(invalid_reason), reads the resource use that /usr/bin/time wrote to OUT.time, and appends one
line to explain/runs.jsonl. Exit status 0 if the run is valid, 1 if not.

`summary` writes explain/summary.json: per configuration the median, minimum and maximum over
valid rounds (8 of 10, 4 of 5), resource use, the probes' counts and the values of the decision
rules. Integers only.
"""

import hashlib
import json
import os
import sys

# tools/bench_summary.py of the clone at the tag protocol-freeze
sys.path.insert(0, os.path.join(os.getcwd(), "clone", "tools"))
import bench_summary as bs

COMMIT = "416edacad1434192fbdb8d4df7802b4f96cafb02"
FLAGS = {
    "portable": "-O2 -DNDEBUG",
    "native": "-O3 -march=native -DNDEBUG",
    "o2native": "-O2 -march=native -DNDEBUG",
    "o3": "-O3 -DNDEBUG",
    "o2tune": "-O2 -mtune=native -DNDEBUG",
    "o2isa": "-O2 -march=native -mtune=generic -DNDEBUG",
}
BX = "data/20191230.BX_ITCH_50.gz"
FINAL = "data/12302019.NASDAQ_ITCH50.gz"
CHECKS = {BX: "check/bx.check.json", FINAL: "check/final.check.json"}
MARKET = {BX: "B", FINAL: "Q"}
BX_PEAK, FINAL_PEAK = 76126, 1924078
ONCE = 11  # the round of runs made once


def bench(build, mode, peak=None, pf=False, file=None):
    name = f"{mode}-{build}" + (f"-p{peak}" if peak else "") + ("-pf" if pf else "")
    return {"name": name, "kind": "bench", "build": build, "mode": mode, "peak": peak, "pf": pf, "file": file}


def probe(file, peak):
    tag = "bx" if file == BX else "final"
    return {"name": f"probe-{tag}-p{peak}", "kind": "probe", "build": "native", "mode": "probe", "peak": peak, "pf": False, "file": file}


DECODE4 = [bench(b, "decode") for b in ("portable", "native", "o2native", "o3")]
JOBS = {
    "bx": {
        "file": BX,
        "configs": [bench("native", "handler", p, pf) for pf in (False, True) for p in (BX_PEAK, FINAL_PEAK)]
        + [bench("native", "latency", p, pf) for pf in (False, True) for p in (BX_PEAK, FINAL_PEAK)]
        + DECODE4,
        "once": [],
    },
    "e3b": {"file": BX, "configs": [bench(b, "decode") for b in ("portable", "o2tune", "o2isa", "o2native")], "once": []},
    "final-decode": {"file": FINAL, "configs": DECODE4, "once": []},
    "final-handler": {
        "file": FINAL,
        "configs": [bench("native", "handler", FINAL_PEAK)],
        "once": [
            bench("portable", "inflate"),
            bench("native", "inflate"),
            bench("portable", "handler", FINAL_PEAK),
            bench("portable", "latency", FINAL_PEAK),
        ],
    },
    "final-latency": {"file": FINAL, "configs": [bench("native", "latency", FINAL_PEAK, pf) for pf in (False, True)], "once": []},
    "probe": {"file": FINAL, "configs": [], "once": [probe(FINAL, FINAL_PEAK), probe(BX, BX_PEAK), probe(BX, FINAL_PEAK)]},
}
RUNS = "explain/runs.jsonl"


def file_of(job, c):
    return c["file"] or JOBS[job]["file"]


def config(job, name):
    spec = JOBS[job]
    return next(c for c in spec["configs"] + spec["once"] if c["name"] == name)


def binary(c):
    return "bin/probe" if c["kind"] == "probe" else f"clone/build/{c['build']}/itchbook"


def args(job, c):
    f = file_of(job, c)
    if c["kind"] == "probe":
        return [f, str(c["peak"]), MARKET[f]]
    a = [f, "--mode", c["mode"]]
    if c["peak"]:
        a += ["--levels", "sorted", "--peak", str(c["peak"])]
    return a


def command(job, c, out):
    pre = ["env", "LD_PRELOAD=bin/prefault.so"] if c["pf"] else []
    if c["kind"] == "probe":
        return pre + [binary(c)] + args(job, c)
    return pre + [binary(c), "bench"] + args(job, c) + ["--out", out]


def schedule(job):
    configs = JOBS[job]["configs"]
    lines = []
    if configs:
        for r in range(bs.ROUNDS + 1):
            shift = (r - 1) % len(configs) if r > 0 else 0
            for c in configs[shift:] + configs[:shift]:
                if r > bs.LATENCY_ROUNDS and c["mode"] == "latency":
                    continue
                lines.append((r, c))
    lines += [(ONCE, c) for c in JOBS[job]["once"]]
    return [" ".join([str(r), c["name"], c["kind"], "1" if c["pf"] else "0", binary(c)] + args(job, c)) for r, c in lines]


def load(path):
    with open(path) as f:
        return json.load(f)


def register(c):
    """Lets tools/bench_summary.py's invalid_reason judge this configuration."""
    bs.BY_NAME[c["name"]] = (c["name"], c["build"], c["mode"], "sorted" if c["peak"] else None)
    bs.BUILDS.setdefault(c["build"], ("memcpy", "zlib-ng "))


def probe_reason(run, exit_status, check):
    if exit_status != 0 or run is None:
        return f"crashed or stopped: exit status {exit_status}"
    if run["messages"] != check["messages"]:
        return f"{run['messages']} messages, correctness run {check['messages']}"
    got = [{"event": e["event"], "digest": e["digest"]} for e in run["system_events"]]
    if got != check["r_a"]["digests"]:
        return "state digests differ from the correctness run"
    return None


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


def record(job, rnd, name, attempt, out, exit_status, start, end):
    c = config(job, name)
    check = load(CHECKS[file_of(job, c)])
    try:
        run = load(out)
    except (OSError, ValueError):
        run = None
    if c["kind"] == "probe":
        reason = probe_reason(run, exit_status, check)
    else:
        register(c)
        expected = {"commit": COMMIT, "clean": True, "frozen": True, "flags": FLAGS[c["build"]]}
        reason = bs.invalid_reason(name, run, exit_status, check, expected)
    line = {
        "job": job,
        "round": rnd,
        "config": name,
        "attempt": attempt,
        "start_utc": start,
        "end_utc": end,
        "command": command(job, c, out),
        "file": os.path.relpath(out, "explain"),
        "sha256": sha256(out) if os.path.exists(out) else None,
        "exit": exit_status,
        "valid": reason is None,
        "resources": resources(out + ".time"),
    }
    if reason:
        line["reason"] = reason
    elif c["kind"] == "bench" and c["mode"] != "inflate":
        line["messages_per_second"] = bs.throughput(run, check)
    with open(RUNS, "a") as f:
        f.write(json.dumps(line) + "\n")
    print(f"{job} {name} round {rnd} attempt {attempt}: {reason or 'valid'}")
    return reason is None


def figure(values):
    return bs.figure(values) if values else None


def summarise(job, c, entries):
    mine = [e for e in entries if e["job"] == job and e["config"] == c["name"] and 1 <= e["round"] <= bs.ROUNDS]
    valid = {}
    for e in mine:
        if e["valid"] and e["round"] not in valid:
            valid[e["round"]] = e
    rounds = bs.rounds_of(c["mode"])
    out = {"valid_rounds": len(valid), "rounds": rounds, "figures": len(valid) >= bs.MIN_VALID[rounds]}
    out["invalid"] = [{"round": e["round"], "attempt": e["attempt"], "reason": e["reason"]} for e in mine if not e["valid"]]
    if not out["figures"]:
        return out
    es = [valid[r] for r in sorted(valid)]
    out["messages_per_second"] = figure([e["messages_per_second"] for e in es if "messages_per_second" in e])
    for k in ("minflt", "maxrss_kib", "majflt"):
        out[k] = figure([e["resources"][k] for e in es if e["resources"]])
    if c["mode"] == "latency":
        runs = [load(os.path.join("explain", e["file"])) for e in es]
        out["latency_ns"] = {p: figure([r["latency"]["all"][p] for r in runs]) for p in bs.PERCENTILES}
    return out


def ps(mps):
    """Picoseconds per message."""
    return 10**12 // mps


def different(a, b):
    return not bs.overlap(a, b)


def e1(cf):
    s, b = cf["bx/handler-native-p76126"], cf["bx/handler-native-p1924078"]
    spf, bpf = cf["bx/handler-native-p76126-pf"], cf["bx/handler-native-p1924078-pf"]
    f = cf["final-handler/handler-native-p1924078"]
    if not all(x["figures"] for x in (s, b, spf, bpf, f)):
        return {"note": "a configuration without figures"}
    m = {k: x["messages_per_second"] for k, x in (("s", s), ("b", b), ("spf", spf), ("bpf", bpf), ("f", f))}
    gap = ps(m["f"]["median"]) - ps(m["s"]["median"])
    out = {
        "ps_per_message": {k: ps(v["median"]) for k, v in m.items()},
        "gap_ps": gap,
        "share_permille_prefaulted": (ps(m["bpf"]["median"]) - ps(m["spf"]["median"])) * 1000 // gap,
        "share_permille_lazy": (ps(m["b"]["median"]) - ps(m["s"]["median"])) * 1000 // gap,
        "different_prefaulted": different(m["spf"], m["bpf"]),
        "different_lazy": different(m["s"], m["b"]),
        # at least half of the gap on a log scale: T_b^2 <= T_s * T_f
        "log_half_prefaulted": m["bpf"]["median"] ** 2 <= m["s"]["median"] * m["f"]["median"],
        "log_half_lazy": m["b"]["median"] ** 2 <= m["s"]["median"] * m["f"]["median"],
    }
    lat = {k: cf[f"bx/latency-native-{k}"] for k in ("p76126", "p1924078", "p76126-pf", "p1924078-pf")}
    lf = cf["final-latency/latency-native-p1924078"]
    if all(x["figures"] for x in list(lat.values()) + [lf]):
        out["latency"] = {}
        for p in ("p50_ns", "p99_ns"):
            v = {k: x["latency_ns"][p]["median"] for k, x in lat.items()}
            g = lf["latency_ns"][p]["median"] - v["p76126"]
            out["latency"][p] = {
                "bx": v,
                "final": lf["latency_ns"][p]["median"],
                "share_permille_prefaulted": (v["p1924078-pf"] - v["p76126-pf"]) * 1000 // g if g > 0 else None,
                "share_permille_lazy": (v["p1924078"] - v["p76126"]) * 1000 // g if g > 0 else None,
            }
    return out


def effect(cf, job, a, b):
    x, y = cf[f"{job}/decode-{a}"], cf[f"{job}/decode-{b}"]
    if not (x["figures"] and y["figures"]):
        return None
    mx, my = x["messages_per_second"], y["messages_per_second"]
    return {"a": a, "b": b, "median_a": mx["median"], "median_b": my["median"], "different": different(mx, my), "faster": a if mx["median"] > my["median"] else b}


def e3(cf, job):
    pairs = {
        "portable_vs_native": ("portable", "native"),
        "march_at_O2": ("portable", "o2native"),
        "march_at_O3": ("o3", "native"),
        "O3_without_march": ("portable", "o3"),
        "O3_with_march": ("o2native", "native"),
    }
    out = {k: effect(cf, job, a, b) for k, (a, b) in pairs.items()}
    if any(v is None for v in out.values()):
        return out

    def won(k, who):  # ranges apart and who has the higher median
        return out[k]["different"] and out[k]["faster"] == who

    # A flag is the cause when adding it alone slows decoding at both levels of the other flag.
    march = won("march_at_O2", "portable") and won("march_at_O3", "o3")
    o3 = won("O3_without_march", "portable") and won("O3_with_march", "o2native")
    if not won("portable_vs_native", "portable"):
        verdict = "not reproduced"
    elif march and not o3:
        verdict = "-march=native"
    elif o3 and not march:
        verdict = "-O3"
    elif march and o3:
        verdict = "both"
    else:
        verdict = "interaction"
    out["verdict"] = verdict
    return out


def summary():
    with open(RUNS) as f:
        entries = [json.loads(line) for line in f if line.strip()]
    cf = {}
    for job, spec in JOBS.items():
        for c in spec["configs"]:
            cf[f"{job}/{c['name']}"] = summarise(job, c, entries)
    once = {}
    for e in entries:
        if e["round"] == ONCE:
            key = f"{e['job']}/{e['config']}"
            item = {k: e.get(k) for k in ("valid", "resources", "messages_per_second", "reason")}
            if e["config"].startswith("probe") and e["valid"]:
                item["probe"] = load(os.path.join("explain", e["file"]))
            once.setdefault(key, []).append(item)
    out = {"configs": cf, "once": once, "e1": e1(cf), "e3_bx": e3(cf, "bx"), "e3_final": e3(cf, "final-decode")}
    if any(c["figures"] for k, c in cf.items() if k.startswith("e3b/")):
        out["e3b"] = {b: effect(cf, "e3b", "portable", b) for b in ("o2tune", "o2isa", "o2native")}
    e2c = [cf[f"final-latency/latency-native-p1924078{s}"] for s in ("", "-pf")]
    if all(x["figures"] for x in e2c):
        out["e2c"] = {
            p: {"lazy": e2c[0]["latency_ns"][p], "prefaulted": e2c[1]["latency_ns"][p], "different": different(e2c[0]["latency_ns"][p], e2c[1]["latency_ns"][p])}
            for p in bs.PERCENTILES
        }
        out["e2c"]["messages_per_second"] = {"lazy": e2c[0]["messages_per_second"], "prefaulted": e2c[1]["messages_per_second"]}
    with open("explain/summary.json", "w") as f:
        json.dump(out, f, indent=1, sort_keys=True)
        f.write("\n")


def main(argv):
    if len(argv) == 3 and argv[1] == "schedule":
        print("\n".join(schedule(argv[2])))
        return 0
    if len(argv) == 10 and argv[1] == "record":
        _, _, job, rnd, name, attempt, out, status, start, end = argv
        return 0 if record(job, int(rnd), name, int(attempt), out, int(status), start, end) else 1
    if len(argv) == 2 and argv[1] == "summary":
        summary()
        return 0
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
