#!/usr/bin/env python3
"""Runs and summarises the experiments of bench-results/v3-explain/PLAN.md on one machine.

Usage: explain.py run OUT --file FILE --check CHECK_JSON --paged-check PAGED_CHECK_JSON --seed N
                  --cpu C --probe PROBE --itchl3 ITCHL3 [--rounds R]
       explain.py summary OUT
       explain.py combine SUMMARY_JSON SUMMARY_JSON SUMMARY_JSON

run: X1 (the probe's `attribute`, once with the open index and once with the paged one), X2 (the
probe's `latency` with open, paged and paged-tc: a warm-up round, then R rounds, default 10), and
the anchor (ITCHL3's `bench --mode handler` with open and paged: a warm-up round, then R rounds).
From round 1 on, the order within a round is that of sha256("SEED:ROUND:NAME"). Every run is
pinned to vCPU C and appends one line to OUT/runs.jsonl; an invalid run is repeated at the end of
its round, at most twice per configuration. The reports are the correctness runs of FILE, by the
build the probe is linked against, with the open and the paged index. ITCHL3 is run from its
clone, so that its run log lands there.

summary: writes OUT/summary.json, whole numbers only, and prints it. combine: the three machines'
summaries against the rule of PLAN.md.

A run is valid if it exits 0, is pinned to vCPU C alone, its two timer calibrations differ by at
most 0.1%, its messages and state digests equal the correctness run's, the control group's count
of throttled periods did not rise during it, and the transparent huge pages it reports cover its
pool, index and touched arena. A probe run also has to name the build it is linked against, clean.
"""

import argparse
import json
import os
import re
import subprocess
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "tools"))
import bench_summary as bs

LIBRARY_COMMIT = "024fd7b64c52a4aa730c804d0d088e7f1595222e"
X1 = ["x1-open", "x1-paged"]
X2 = ["open", "paged", "paged-tc"]
ANCHOR = ["handler-native", "handler-native-paged"]
INDEX = {"x1-open": "open", "x1-paged": "paged", "open": "open", "paged": "paged", "paged-tc": "paged-tc",
         "handler-native": "open", "handler-native-paged": "paged"}
POOLS = ["below_2_12", "2_12_to_2_18", "2_18_and_above"]
ALPHA_PERCENT = 5  # a paired test finds a difference if p is below this
RERUNS = 2


def throttled():
    """The control group's count of throttled periods, or None if it shows none."""
    root = os.environ.get("CGROUP_DIR", "/sys/fs/cgroup")
    for path in (os.path.join(root, "cpu.stat"), os.path.join(root, "cpu", "cpu.stat")):
        try:
            with open(path) as f:
                found = re.search(r"^nr_throttled (\d+)$", f.read(), re.MULTILINE)
        except OSError:
            continue
        if found:
            return int(found[1])
    return None


def load_1m_hundredths():
    with open("/proc/loadavg") as f:
        whole, cents = f.read().split()[0].split(".")
    return int(whole) * 100 + int(cents[:2].ljust(2, "0"))


def command(name, a, out):
    """The command of one run and the directory it runs in."""
    peak = str(a.check["r_a"]["peak_live_orders"])
    pages = str(a.paged_check["r_a"]["peak_index_pages"])
    touch = str(bs.arena_touch_mib(a.check))
    index = INDEX[name]
    paged = ["--peak-pages", pages] if index != "open" else []
    if name in ANCHOR:
        args = [a.itchl3, "bench", a.file, "--mode", "handler", "--levels", "sorted", "--peak", peak,
                "--arena-touch", touch, "--index", index, *paged, "--out", out]
        return args, os.path.dirname(os.path.dirname(os.path.dirname(a.itchl3)))
    mode = "attribute" if name in X1 else "latency"
    args = [a.probe, mode, a.file, "--index", index, "--peak", peak, *paged, "--arena-touch", touch,
            "--market", a.market, "--out", out]
    return args, None


def invalid_reason(name, run, host, check, cpu):
    if host["exit"] != 0 or run is None:
        return f"crashed or stopped: exit status {host['exit']}"
    before, after = host["nr_throttled_before"], host["nr_throttled_after"]
    if (before is None) != (after is None):
        return f"throttled periods read once only: {before} before, {after} after"
    if before is not None and after != before:
        return f"the control group's throttled periods went from {before} to {after}"
    anchor = name in ANCHOR
    if run.get("index") != INDEX[name]:
        return f"ran the {run.get('index')} order index, not the {INDEX[name]} one"
    if not anchor and run["library"] != {"commit": LIBRARY_COMMIT, "clean": True}:
        return f"the probe is linked against {run['library']}"
    pinned = run["vcpus"]["pinned"] if anchor else run["pinned"]
    if pinned != [cpu]:
        return f"not pinned to vCPU {cpu} alone: {pinned}"
    hz_before, hz_after = run["timer"]["hz_before"], run["timer"]["hz_after"]
    if abs(hz_before - hz_after) * 1000 > min(hz_before, hz_after):
        return f"calibrations differ by more than 0.1%: {hz_before} and {hz_after} Hz"
    if run["cycles"] == 0:
        return "no cycles counted"
    if run["messages"] != check["messages"]:
        return f"{run['messages']} messages, correctness run {check['messages']}"
    if run["digests"] != check["r_a"]["digests"]:
        return "state digests differ from the correctness run"
    m = run["memory"]
    touch = bs.arena_touch_mib(check) << 20
    if m["arena_touch_bytes"] != touch:
        return f"touched {m['arena_touch_bytes']} bytes of the level arena, not {touch}"
    need = m["pool_bytes"] + m["index_bytes"] + touch
    if m["huge_page_bytes"] < need:
        return f"{m['huge_page_bytes']} bytes on transparent huge pages, pool, index and arena take {need}"
    return None


def load(path):
    try:
        with open(path) as f:
            return json.load(f)
    except (OSError, ValueError):
        return None


def run_once(a, experiment, rnd, name, attempt):
    """Runs one configuration once, appends its line to runs.jsonl, returns whether it is valid."""
    rel = os.path.join("runs", f"{experiment}-r{rnd:02d}-{name}-{attempt}.json")
    out = os.path.join(a.out, rel)
    args, cwd = command(name, a, os.path.abspath(out))
    host = {"nr_throttled_before": throttled(), "load_1m_hundredths": load_1m_hundredths()}
    start = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
    began = time.monotonic_ns()
    with open(out + ".stderr", "w") as err:
        done = subprocess.run(["taskset", "-c", str(a.cpu), *args], cwd=cwd, stdin=subprocess.DEVNULL,
                              stdout=err, stderr=err, check=False)
    host |= {"wall_ms": (time.monotonic_ns() - began) // 1_000_000, "nr_throttled_after": throttled(),
             "exit": done.returncode}
    reason = invalid_reason(name, load(out), host, a.check, a.cpu)
    line = {"experiment": experiment, "round": rnd, "config": name, "attempt": attempt, "file": rel,
            "start_utc": start, "host": host, "valid": reason is None}
    if reason:
        line["reason"] = reason
    with open(os.path.join(a.out, "runs.jsonl"), "a") as f:
        f.write(json.dumps(line) + "\n")
    print(f"{start} {experiment} round {rnd} {name} attempt {attempt}: {reason or 'valid'}", flush=True)
    return reason is None


def run_experiment(a, experiment, names, rounds):
    reruns = dict.fromkeys(names, 0)
    for rnd in range(rounds + 1):
        order = names if rnd == 0 else sorted(names, key=lambda n: bs.order_key(a.seed, rnd, n))
        failed = [n for n in order if not run_once(a, experiment, rnd, n, 1)]
        for name in failed:
            attempt = 1
            while reruns[name] < RERUNS:
                reruns[name] += 1
                attempt += 1
                if run_once(a, experiment, rnd, name, attempt):
                    break


def run(a):
    if os.path.exists(os.path.join(a.out, "runs.jsonl")):
        print(f"explain.py: {a.out} already holds runs", file=sys.stderr)
        return 2
    a.check, a.paged_check = bs.load(a.check), bs.load(a.paged_check)
    peak_pages, differs = bs.index_agreement(a.check, a.paged_check)
    if differs:
        print(f"explain.py: the two correctness reports differ: {differs}", file=sys.stderr)
        return 1
    a.market = "B" if "BX_ITCH" in os.path.basename(a.file) else "Q"
    os.makedirs(os.path.join(a.out, "runs"))
    with open(os.path.join(a.out, "setup.json"), "w") as f:
        json.dump({"file": os.path.basename(a.file), "seed": a.seed, "cpu": a.cpu, "rounds": a.rounds,
                   "peak_live_orders": a.check["r_a"]["peak_live_orders"], "peak_index_pages": peak_pages,
                   "arena_touch_mib": bs.arena_touch_mib(a.check), "messages": a.check["messages"],
                   "throttled_periods_shown": throttled() is not None}, f, indent=1)
    run_experiment(a, "x1", X1, 0)
    run_experiment(a, "x2", X2, a.rounds)
    run_experiment(a, "anchor", ANCHOR, a.rounds)
    return 0


def valid_runs(out, experiment):
    """{config: {round: run}} of the first valid run of each round, and the invalid lines."""
    valid, invalid = {}, []
    with open(os.path.join(out, "runs.jsonl")) as f:
        for line in map(json.loads, f):
            if line["experiment"] != experiment:
                continue
            if not line["valid"]:
                invalid.append({k: line[k] for k in ("config", "round", "attempt", "reason")})
            elif line["round"] not in valid.setdefault(line["config"], {}):
                valid[line["config"]][line["round"]] = bs.load(os.path.join(out, line["file"]))
    return valid, invalid


def paired(a, b):
    """The paired test of a's figure minus b's in every round both have: {round: value} each."""
    rounds = sorted(set(a) & set(b))
    diffs = [a[r] - b[r] for r in rounds]
    test = bs.signed_rank(diffs)
    plus, minus = test["twice_rank_sum_positive"], test["twice_rank_sum_negative"]
    return {"rounds": rounds, "differences": diffs, "median_difference": bs.median(diffs) if diffs else None,
            "test": test, "differs": test["p_below_0_05"],
            "direction": "higher" if plus > minus else "lower" if minus > plus else "none"}


def by_round(runs, pick):
    return {r: pick(run) for r, run in sorted(runs.items()) if r > 0}


def band(numerator, denominator):
    """The band of s = numerator / denominator, denominator above 0 (PLAN.md, rule)."""
    if 2 * numerator >= denominator:
        return "H2 explains most"
    return "H2 explains part" if 100 * numerator >= 15 * denominator else "not H2"


def summarise_x2(out, rounds):
    valid, invalid = valid_runs(out, "x2")
    figures = {
        "all_p50_ns": lambda run: run["latency"]["all"]["p50_ns"],
        "all_p99_ns": lambda run: run["latency"]["all"]["p99_ns"],
        "d_p99_ns": lambda run: run["latency"]["by_type"]["D"]["p99_ns"],
        "e_p99_ns": lambda run: run["latency"]["by_type"]["E"]["p99_ns"],
        "x_p99_ns": lambda run: run["latency"]["by_type"]["X"]["p99_ns"],
    }
    series = {n: {k: by_round(valid.get(n, {}), pick) for k, pick in figures.items()} for n in X2}
    configs = {}
    for name in X2:
        got = series[name]["all_p99_ns"]
        configs[name] = {"valid_rounds": len(got), "rounds": rounds}
        if got:
            configs[name] |= {k: {"by_round": v, **bs.figure(list(v.values()))} for k, v in series[name].items()}
    res = {"configs": configs, "invalid": invalid}
    if not all(series[n]["all_p99_ns"] for n in X2):
        res["rise"] = {"exists": None, "note": "a configuration without a valid round"}
        return res
    rise = paired(series["paged"]["all_p99_ns"], series["open"]["all_p99_ns"])
    rise["exists"] = rise["differs"] and rise["direction"] == "higher"
    res["rise"] = rise
    med = {n: {k: configs[n][k]["median"] for k in figures} for n in X2}
    gap = med["paged"]["all_p99_ns"] - med["open"]["all_p99_ns"]
    res["gap_all_p99_ns"] = gap
    if not rise["exists"] or gap <= 0:
        res["s"] = None
        res["predictions"] = "not applicable: the rise of the p99 is not reproduced here"
        return res
    recovered = med["paged"]["all_p99_ns"] - med["paged-tc"]["all_p99_ns"]
    res["s"] = {"numerator_ns": recovered, "denominator_ns": gap, "thousandths": recovered * 1000 // gap,
                "band": band(recovered, gap)}
    d_gap = med["paged"]["d_p99_ns"] - med["open"]["d_p99_ns"]
    d_back = med["paged"]["d_p99_ns"] - med["paged-tc"]["d_p99_ns"]
    x_test = paired(series["paged-tc"]["x_p99_ns"], series["paged"]["x_p99_ns"])
    res["predictions"] = {
        "d_gap_p99_ns": d_gap,
        "paged_tc_lowers_d_p99_ns": d_back,
        "paged_tc_lowers_d_by_25_to_65_percent_of_the_gap": (
            "not applicable: D's p99 did not rise" if d_gap <= 0
            else "met" if 25 * d_gap <= 100 * d_back <= 65 * d_gap else "not met"),
        "paged_tc_minus_paged_x_p99": x_test,
        "paged_tc_leaves_x": "not met" if x_test["differs"] else "met",
    }
    return res


def summarise_x1(out):
    valid, invalid = valid_runs(out, "x1")
    res = {"invalid": invalid}
    runs = {n: valid.get(n, {}).get(0) for n in X1}
    if not all(runs.values()):
        res["note"] = "a run of X1 is missing"
        return res
    res["freed_pages"] = runs["x1-paged"]["attribution"]["freed_pages"]
    for mtype in "ECXDU":
        a, b = (runs[n]["attribution"][mtype] for n in X1)
        cells = {"all": (a["all"], b["all"])} | {p: (a["pooled"][p], b["pooled"][p]) for p in POOLS}
        res[mtype] = {
            key: {"count": o["count"], "open_p50_ns": o["p50_ns"], "paged_p50_ns": p["p50_ns"],
                  "open_p99_ns": o["p99_ns"], "paged_p99_ns": p["p99_ns"],
                  "paged_minus_open_p99_ns": p["p99_ns"] - o["p99_ns"]}
            for key, (o, p) in cells.items()}
        freed = [c for c in b["by_age"] if c["page_freed"]]
        res[mtype]["page_freed_count"] = sum(c["count"] for c in freed)
        ages = {}
        for name, cells_of in (("open", a["by_age"]), ("paged", b["by_age"])):
            for c in cells_of:
                key = f"{c['age_class']}{'-freed' if c['page_freed'] else ''}"
                ages.setdefault(key, {})[name] = {k: c[k] for k in ("count", "p50_ns", "p99_ns")}
        res[mtype]["by_age"] = ages
    d = res["D"]
    gap = d["all"]["paged_minus_open_p99_ns"]
    young, old = d["below_2_12"]["paged_minus_open_p99_ns"], d["2_18_and_above"]["paged_minus_open_p99_ns"]
    res["predictions"] = {
        "d_gap_p99_ns": gap,
        "d_below_2_12_gap_at_most_0": "met" if young <= 0 else "not met",
        "d_from_2_18_gap_at_least_6_tenths_of_the_gap": (
            "not applicable: D's p99 did not rise" if gap <= 0 else "met" if 10 * old >= 6 * gap else "not met"),
    }
    return res


def summarise_anchor(out, setup):
    valid, invalid = valid_runs(out, "anchor")
    check = {"messages": setup["messages"]}
    series = {n: by_round(valid.get(n, {}), lambda run: bs.throughput(run, check)) for n in ANCHOR}
    res = {"figure": "messages_per_second", "invalid": invalid,
           "configs": {n: {"valid_rounds": len(v), **({"by_round": v, **bs.figure(list(v.values()))} if v else {})}
                       for n, v in series.items()}}
    if all(series.values()):
        res["paged_minus_open"] = paired(series["handler-native-paged"], series["handler-native"])
        res["paged_per_thousand_of_open"] = (res["configs"]["handler-native-paged"]["median"] * 1000
                                             // res["configs"]["handler-native"]["median"])
    return res


def summary(out):
    setup = bs.load(os.path.join(out, "setup.json"))
    res = {"setup": setup, "x1": summarise_x1(out), "x2": summarise_x2(out, setup["rounds"]),
           "anchor": summarise_anchor(out, setup)}
    with open(os.path.join(out, "summary.json"), "w") as f:
        json.dump(res, f, indent=1)
        f.write("\n")
    json.dump(res, sys.stdout, indent=1)
    print()
    return 0


def combine(paths):
    """The conclusion over the three machines (PLAN.md, rule)."""
    machines = [bs.load(p) for p in paths]
    exists = [m["x2"]["rise"]["exists"] for m in machines]
    res = {"machines": len(machines), "rise_exists": exists}
    if None in exists:
        res["conclusion"] = "incomplete: a machine has a configuration without a valid round"
    elif not any(exists):
        res["conclusion"] = "not reproduced on this kind of CPU"
    else:
        scores = [m["x2"]["s"] for m in machines if m["x2"]["s"]]
        bands = sorted({s["band"] for s in scores})
        res["s_thousandths"] = [s["thousandths"] for s in scores]
        res["bands"] = bands
        if len(scores) < len(machines):
            res["conclusion"] = f"reproduced on {len(scores)} of {len(machines)} machines; varies with the host"
        elif len(bands) > 1:
            res["conclusion"] = "varies with the host"
        else:
            res["median_s_thousandths"] = bs.median(res["s_thousandths"])
            res["conclusion"] = bands[0]
    json.dump(res, sys.stdout, indent=1)
    print()
    return 0


def main(argv):
    p = argparse.ArgumentParser(usage=__doc__.replace("%", "%%"))
    sub = p.add_subparsers(dest="command", required=True)
    r = sub.add_parser("run")
    r.add_argument("out")
    for name in ("--file", "--check", "--paged-check", "--probe", "--itchl3"):
        r.add_argument(name, required=True)
    r.add_argument("--seed", type=int, required=True)
    r.add_argument("--cpu", type=int, required=True)
    r.add_argument("--rounds", type=int, default=10)
    sub.add_parser("summary").add_argument("out")
    sub.add_parser("combine").add_argument("summaries", nargs=3)
    a = p.parse_args(argv[1:])
    if a.command == "run":
        a.probe, a.itchl3 = os.path.abspath(a.probe), os.path.abspath(a.itchl3)
        a.file = os.path.abspath(a.file)
        return run(a)
    return summary(a.out) if a.command == "summary" else combine(a.summaries)


if __name__ == "__main__":
    sys.exit(main(sys.argv))
