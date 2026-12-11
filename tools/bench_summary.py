#!/usr/bin/env python3
"""The benchmark slots of the development file and of the final file (PROTOCOL.md sections 6.5,
6.7 and 6.8, TASKS.md M5), of version 2 (PROTOCOL.md version 2, sections 6 and 10) and of
version 3 (PROTOCOL.md version 3, section 6).

Usage:
  bench_summary.py schedule CHECK_JSON [final|v2|v3]
  bench_summary.py build SLOT_DIR COMMIT [final|v2|v3]
  bench_summary.py record SLOT_DIR CHECK_JSON ROUND CONFIG ATTEMPT RUN_JSON EXIT_STATUS
  bench_summary.py summary SLOT_DIR CHECK_JSON
  bench_summary.py i1 CHECK_JSON PAGED_CHECK_JSON

Without a kind, the development file's slot; with `final`, the final file's; with `v2`, a slot of
version 2 on one file: the final file's list, `handler` and `latency` with the level arena's first
mebibytes touched (64 on a main-market file, 8 on a BX file, by the name in CHECK_JSON). A `v2`
slot runs pinned to vCPU $ITCHL3_CPU (default 2) and, with ITCHL3_BUSY_CHECK=0, without the check
of the other vCPUs' busy time (the container of version 2 section 10); `build` records both in
build.json. `record` and `summary` take the slot from SLOT_DIR/build.json.

With `v3`, a slot of version 3 on one file: the list of `v2` and, if $ITCHL3_PEAK_PAGES is set,
`handler` and `latency` of the native build with the paged order index sized to that peak of
pages. Every configuration runs in rounds 1 to 10, each round in the order of the SHA-256 of
"SEED:ROUND:CONFIG" with SEED from $ITCHL3_SEED; `build` records the seed and the peak. A run
whose control group counted a throttled period is invalid (RUN_JSON.host, written by
scripts/bench_slot.sh). `summary` adds the paired comparisons of the paged index with the open one.

`i1` compares `itchl3 check`'s report with the paged index against the correctness run's: prints
{"i1": "met", "peak_index_pages": N} and exits 0 if they differ in nothing but the index's name
and the peak of pages; otherwise prints what differs and exits 1.

`schedule` prints one line per run, "ROUND CONFIG BUILD ARGS...", for scripts/bench_slot.sh:
round 0 is the warm-up; rounds 1 to 5 run every configuration, rounds 6 to 10 every one but
those of `latency` mode, each in the slot's list rotated by one position per round (`v3`: see above). BUILD is
native, packed or zlib in the development file's slot, portable or native in the final file's.
CHECK_JSON is `itchl3 check`'s report on the same file.

`build` writes SLOT_DIR/build.json, what every run's build must report: COMMIT, a clean tree and
the flags of the native preset in CMakePresets.json; in the final file's slot, those of the
portable and the native preset, each for its own build.

`record` checks one run of `itchl3 bench` against section 6.7, appends it to
SLOT_DIR/runs.jsonl and exits 0 if it is valid, 1 if not.

`summary` reads runs.jsonl, checks every run again and writes SLOT_DIR/summary.json: per
configuration the median, minimum and maximum over valid rounds, whether it has figures, and
the choices of section 6.8 (development file only). Integers only (D004).
"""

import hashlib
import json
import os
import re
import sys

ROUNDS = 10
LATENCY_ROUNDS = 5
MIN_VALID = {ROUNDS: 8, LATENCY_ROUNDS: 4}
PINNED_VCPU = 2  # taskset -c 2 (6.5)
BUSY_PERCENT = 5  # other vCPUs busy for more than this share of the run's wall time (6.7)
PERCENTILES = ["p50_ns", "p90_ns", "p99_ns", "p99_9_ns", "p99_99_ns", "max_ns"]
STRUCTURES = ["sorted", "array", "map"]  # the order of the last tie-break of section 6.8

# The development file's list of configurations: name, build, mode, levels.
CONFIGS = [
    ("decode-memcpy", "native", "decode", None),
    ("decode-packed", "packed", "decode", None),
    ("inflate-zlib-ng", "native", "inflate", None),
    ("inflate-zlib", "zlib", "inflate", None),
    ("handler-map", "native", "handler", "map"),
    ("handler-sorted", "native", "handler", "sorted"),
    ("handler-array", "native", "handler", "array"),
    ("latency-map", "native", "latency", "map"),
    ("latency-sorted", "native", "latency", "sorted"),
    ("latency-array", "native", "latency", "array"),
    ("handler-memory-map", "native", "handler-memory", "map"),
    ("handler-memory-sorted", "native", "handler-memory", "sorted"),
    ("handler-memory-array", "native", "handler-memory", "array"),
]
# The final file's list: the four modes in both builds (section 6.8's last sentence, TASKS.md M5),
# with the choices of section 6.8: memcpy decoding, zlib-ng and the sorted array.
FINAL_CONFIGS = [
    ("inflate-portable", "portable", "inflate", None),
    ("decode-portable", "portable", "decode", None),
    ("handler-portable", "portable", "handler", "sorted"),
    ("latency-portable", "portable", "latency", "sorted"),
    ("inflate-native", "native", "inflate", None),
    ("decode-native", "native", "decode", None),
    ("handler-native", "native", "handler", "sorted"),
    ("latency-native", "native", "latency", "sorted"),
]
# Version 3 adds the paged order index in the native build (PROTOCOL.md version 3, section 6.4).
PAGED_CONFIGS = [
    ("handler-native-paged", "native", "handler", "sorted"),
    ("latency-native-paged", "native", "latency", "sorted"),
]
PAGED = {c[0] for c in PAGED_CONFIGS}
BY_NAME = {c[0]: c for c in CONFIGS + FINAL_CONFIGS + PAGED_CONFIGS}
# The paired comparisons of a v3 slot: the paged configuration, the open one, the figure.
COMPARISONS = [
    ("handler-native-paged", "handler-native", "messages_per_second"),
    ("latency-native-paged", "latency-native", "p50_ns"),
    ("latency-native-paged", "latency-native", "p99_ns"),
]
# What each build must report: the decoding variant and the decompression library.
BUILDS = {
    "native": ("memcpy", "zlib-ng "),
    "packed": ("packed", "zlib-ng "),
    "zlib": ("memcpy", "zlib "),
    "portable": ("memcpy", "zlib-ng "),
}
FINAL_PRESETS = ["portable", "native"]  # the final file's builds, each from its preset (6.2)
# The mebibytes of level arena touched before the first message in a v2 or v3 slot, by the market
# in the file's name (PROTOCOL.md version 2, section 6.3); a name of the form SMMDDYY-v50.txt.gz is
# a main-market file (version 3, section 1.1).
V2_ARENA_TOUCH_MIB = {"NASDAQ_ITCH": 64, "BX_ITCH": 8}
NASDAQ_DATE_NAME = re.compile(r"S\d{6}-v50\.txt\.gz")
SLOT_KINDS = ("final", "v2", "v3")
TOUCHED = ("v2", "v3")  # the slots that touch the level arena
REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def load(path):
    with open(path) as f:
        return json.load(f)


def slot_build(commit, preset="native"):
    """A slot's build (sections 6.1 and 6.2): one commit, a clean tree and the preset's flags,
    joined as CMakeLists.txt joins them into ITCHL3_CXX_FLAGS."""
    presets = load(os.path.join(REPO, "CMakePresets.json"))["configurePresets"]
    v = next(p for p in presets if p["name"] == preset)["cacheVariables"]
    build_type = v["CMAKE_BUILD_TYPE"]
    flags = f"{v.get('CMAKE_CXX_FLAGS', '')} {v.get('CMAKE_CXX_FLAGS_' + build_type.upper(), '')}".strip()
    return {"commit": commit, "clean": True, "flags": flags}


def build_json(commit, kind):
    """SLOT_DIR/build.json: the development file's slot keeps the one build's form it had."""
    if kind is None:
        return slot_build(commit)
    out = {"slot": kind, "builds": {p: slot_build(commit, p) for p in FINAL_PRESETS}}
    if kind in TOUCHED:
        out["cpu"] = int(os.environ.get("ITCHL3_CPU", PINNED_VCPU))
        out["busy_check"] = os.environ.get("ITCHL3_BUSY_CHECK", "1") != "0"
    if kind == "v3":
        out["seed"], out["peak_index_pages"] = v3_environment()
    return out


def v3_environment():
    """The seed of a v3 slot's order and the paged index's peak of pages (None: the paged
    configurations are not run), from $ITCHL3_SEED and $ITCHL3_PEAK_PAGES."""
    seed = os.environ.get("ITCHL3_SEED", "")
    pages = os.environ.get("ITCHL3_PEAK_PAGES", "")
    if not seed.isdigit():
        raise ValueError("a v3 slot needs ITCHL3_SEED, a whole number")
    if pages and (not pages.isdigit() or int(pages) == 0):
        raise ValueError(f"ITCHL3_PEAK_PAGES is {pages!r}, not a count of pages")
    return int(seed), int(pages) if pages else None


def v3_configs(peak_index_pages):
    return FINAL_CONFIGS + (PAGED_CONFIGS if peak_index_pages is not None else [])


def is_final(build):
    """Whether the slot runs the final file's list in both builds."""
    return build.get("slot") in SLOT_KINDS


def arena_touch_mib(check):
    """The arena touch of a v2 or v3 slot on the file that check reports on."""
    name = os.path.basename(check["file"])
    for market, mib in V2_ARENA_TOUCH_MIB.items():
        if market in name:
            return mib
    if NASDAQ_DATE_NAME.fullmatch(name):
        return V2_ARENA_TOUCH_MIB["NASDAQ_ITCH"]
    raise ValueError(f"cannot tell the market of {name}")


def rules_of(build, check):
    """What a run is checked against besides its build: its vCPU, whether the other vCPUs' busy
    time counts, the arena touch of its configurations with a book (None: no touch), and whether
    the slot is one of version 3 (the order index is checked, a throttled run is invalid)."""
    return {
        "cpu": build.get("cpu", PINNED_VCPU),
        "busy_check": build.get("busy_check", True),
        "arena_touch_mib": arena_touch_mib(check) if build.get("slot") in TOUCHED else None,
        "v3": build.get("slot") == "v3",
    }


def configs_of(build):
    if build.get("slot") == "v3":
        return v3_configs(build["peak_index_pages"])
    return FINAL_CONFIGS if is_final(build) else CONFIGS


def expected_of(build, name):
    """What a run of configuration name must report about its build, from build.json."""
    return build["builds"][BY_NAME[name][1]] if is_final(build) else build


def rounds_of(mode, v3=False):
    return LATENCY_ROUNDS if mode == "latency" and not v3 else ROUNDS


def order_key(seed, rnd, name):
    return hashlib.sha256(f"{seed}:{rnd}:{name}".encode()).hexdigest()


def schedule(check, configs=CONFIGS, kind=None, seed=None, peak_index_pages=None):
    """seed and peak_index_pages are those of a v3 slot (v3_environment())."""
    peak = check["r_a"]["peak_live_orders"]
    touch = arena_touch_mib(check) if kind in TOUCHED else None
    lines = []
    for r in range(ROUNDS + 1):
        if kind == "v3" and r > 0:
            ordered = sorted(configs, key=lambda c: order_key(seed, r, c[0]))
        else:
            shift = (r - 1) % len(configs) if r > 0 else 0
            ordered = configs[shift:] + configs[:shift]
        for name, build, mode, levels in ordered:
            if r > rounds_of(mode, kind == "v3"):
                continue
            args = ["--mode", mode]
            if levels:
                args += ["--levels", levels, "--peak", str(peak)]
                if touch is not None:
                    args += ["--arena-touch", str(touch)]
                if name in PAGED:
                    args += ["--index", "paged", "--peak-pages", str(peak_index_pages)]
            lines.append(" ".join([str(r), name, build] + args))
    return lines


def hz(run):
    return (run["timer"]["hz_before"] + run["timer"]["hz_after"]) // 2


def throughput(run, check):
    """Whole messages per second; inflate counts no messages and takes the correctness run's."""
    messages = check["messages"] if run["mode"] == "inflate" else run["messages"]
    return messages * hz(run) // run["cycles"]


def host_of(run_path):
    """What scripts/bench_slot.sh v3 wrote beside a run: the control group's count of throttled
    periods before and after it (None: the control group shows none) and the load average before
    it, in hundredths. None if there is no such file."""
    try:
        with open(run_path + ".host") as f:
            words = dict(line.split(None, 1) for line in f if line.strip())
    except OSError:
        return None

    def count(key):
        value = words.get(key, "").strip()
        return int(value) if value.isdigit() else None

    load = re.fullmatch(r"(\d+)\.(\d\d)", words.get("loadavg_1m", "").strip())
    return {
        "nr_throttled_before": count("nr_throttled_before"),
        "nr_throttled_after": count("nr_throttled_after"),
        "load_1m_hundredths": int(load[1]) * 100 + int(load[2]) if load else None,
    }


def throttled_reason(host):
    """Why a run is invalid by the control group's count of throttled periods in host: read on one
    side of the run only, or risen during it (PROTOCOL.md version 3, section 6.7). None if
    neither."""
    before, after = host["nr_throttled_before"], host["nr_throttled_after"]
    if (before is None) != (after is None):
        return f"throttled periods read once only: {before} before, {after} after"
    if before is not None and after != before:
        return f"the control group's throttled periods went from {before} to {after}"
    return None


def invalid_reason(config, run, exit_status, check, expected, rules=None, host=None):
    """Why a run is invalid under section 6.7, or None if it is valid. expected is expected_of()'s,
    rules rules_of()'s (default: vCPU 2, the busy check, no arena touch, not version 3), host
    host_of()'s."""
    rules = {"cpu": PINNED_VCPU, "busy_check": True, "arena_touch_mib": None, "v3": False} | (rules or {})
    if exit_status != 0 or run is None:
        return f"crashed or stopped: exit status {exit_status}"
    _, build, mode, levels = BY_NAME[config]
    decode, library = BUILDS[build]
    if run["mode"] != mode or run.get("levels") != levels:
        return f"ran mode {run['mode']}, levels {run.get('levels')}"
    if run["build"]["decode"] != decode or not run["build"]["inflate_library"].startswith(library):
        return f"build has {run['build']['decode']} decoding and {run['build']['inflate_library']}"
    got = {k: run["build"].get(k) for k in expected}
    if got != expected:
        return f"build {got} is not the slot's {expected}"
    if rules["v3"]:
        index = "paged" if config in PAGED else "open"
        if levels and run.get("index") != index:
            return f"ran the {run.get('index')} order index, not the {index} one"
        if host is None:
            return "no record of the control group's throttled periods"
        reason = throttled_reason(host)
        if reason:
            return reason
    if levels and rules["arena_touch_mib"] is not None:
        touched = run.get("memory", {}).get("arena_touch_bytes")
        if touched != rules["arena_touch_mib"] << 20:
            return f"touched {touched} bytes of the level arena, not {rules['arena_touch_mib']} MiB"
    vcpus = run["vcpus"]
    if vcpus["pinned"] != [rules["cpu"]]:
        return f"not pinned to vCPU {rules['cpu']} alone: {vcpus['pinned']}"
    busy_ns = vcpus["other_busy_ticks"] * 1_000_000_000 // vcpus["ticks_per_second"]
    if rules["busy_check"] and busy_ns * 100 > BUSY_PERCENT * vcpus["run_ns"]:
        return f"other vCPUs busy for {busy_ns} ns of {vcpus['run_ns']} ns"
    before, after = run["timer"]["hz_before"], run["timer"]["hz_after"]
    if abs(before - after) * 1000 > min(before, after):
        return f"calibrations differ by more than 0.1%: {before} and {after} Hz"
    if run["cycles"] == 0:
        return "no cycles counted"
    if mode == "inflate":
        if run["stream_bytes"] != check["stream_bytes"]:
            return f"decompressed {run['stream_bytes']} bytes, correctness run {check['stream_bytes']}"
        return None
    if run["messages"] != check["messages"]:
        return f"{run['messages']} messages, correctness run {check['messages']}"
    if mode == "decode":
        if run["messages_by_type"] != check["messages_by_type"]:
            return "counts by type differ from the correctness run"
        return None
    if run["digests"] != check["r_a"]["digests"]:
        return "state digests differ from the correctness run"
    return None


def record(slot, check, rnd, config, attempt, run_path, exit_status):
    try:
        run = load(run_path)
    except (OSError, ValueError):
        run = None
    build = load(os.path.join(slot, "build.json"))
    expected = expected_of(build, config)
    reason = invalid_reason(config, run, exit_status, check, expected, rules_of(build, check), host_of(run_path))
    line = {
        "round": rnd,
        "config": config,
        "attempt": attempt,
        "file": os.path.relpath(run_path, slot),
        "exit": exit_status,
        "valid": reason is None,
    }
    if reason:
        line["reason"] = reason
    with open(os.path.join(slot, "runs.jsonl"), "a") as f:
        f.write(json.dumps(line) + "\n")
    print(f"{config} round {rnd} attempt {attempt}: {reason or 'valid'}")
    return reason is None


def median(values):
    """For an even count, the mean of the two middle values, rounded down."""
    v = sorted(values)
    n = len(v)
    return v[n // 2] if n % 2 else (v[n // 2 - 1] + v[n // 2]) // 2


def figure(values):
    return {"median": median(values), "min": min(values), "max": max(values)}


def overlap(a, b):
    return a["min"] <= b["max"] and b["min"] <= a["max"]


def summarise_config(name, entries, slot, check):
    """entries: the runs.jsonl lines of this configuration in rounds 1 and later."""
    mode = BY_NAME[name][2]
    build = load(os.path.join(slot, "build.json"))
    valid = {}
    hosts = {}
    invalid = []
    for e in entries:
        path = os.path.join(slot, e["file"])
        try:
            run = load(path)
        except (OSError, ValueError):
            run = None
        host = host_of(path)
        reason = invalid_reason(name, run, e["exit"], check, expected_of(build, name), rules_of(build, check), host)
        if reason is None and e["round"] not in valid:
            valid[e["round"]] = run
            hosts[e["round"]] = host
        elif reason is not None:
            invalid.append({"round": e["round"], "attempt": e["attempt"], "reason": reason})
    v3 = build.get("slot") == "v3"
    rounds = rounds_of(mode, v3)
    out = {
        "mode": mode,
        "levels": BY_NAME[name][3],
        "rounds": rounds,
        "valid_rounds": len(valid),
        "figures": len(valid) >= MIN_VALID[rounds],
        "invalid": invalid,
    }
    if not out["figures"]:
        return out
    runs = [valid[r] for r in sorted(valid)]
    out["messages_per_second"] = figure([throughput(r, check) for r in runs])
    if mode == "latency":
        out["latency_ns"] = {"all": {p: figure([r["latency"]["all"][p] for r in runs]) for p in PERCENTILES}}
        types = sorted({t for r in runs for t in r["latency"]["by_type"]})
        out["latency_ns"]["by_type"] = {
            t: {p: figure([r["latency"]["by_type"][t][p] for r in runs if t in r["latency"]["by_type"]]) for p in PERCENTILES}
            for t in types
        }
    for key in ("empty_region_p50_ns", "empty_region_p99_ns"):
        out[key] = figure([r["timer"][key] for r in runs])
    if v3:
        out["by_round"] = {str(r): round_figures(valid[r], check) for r in sorted(valid)}
        loads = [hosts[r]["load_1m_hundredths"] for r in sorted(valid) if hosts[r]["load_1m_hundredths"] is not None]
        out["load_1m_hundredths"] = figure(loads) if loads else None
        out["throttled_periods_read"] = all(hosts[r]["nr_throttled_before"] is not None for r in valid)
    return out


def round_figures(run, check):
    """One valid round's figures that the paired comparisons of a v3 slot take."""
    out = {"messages_per_second": throughput(run, check)}
    if run["mode"] == "latency":
        out["p50_ns"] = run["latency"]["all"]["p50_ns"]
        out["p99_ns"] = run["latency"]["all"]["p99_ns"]
    return out


def signed_rank(differences):
    """The Wilcoxon signed-rank test of paired differences, two-sided and exact: zero differences
    are left out, equal absolute values share the mean of their ranks (kept doubled, so whole), and
    p is the share of the 2^n sign assignments whose smaller rank sum is at most the one seen.
    Integers only: p is p_numerator / p_denominator."""
    d = sorted((x for x in differences if x != 0), key=abs)
    n = len(d)
    ranks = [0] * n  # twice the rank
    i = 0
    while i < n:
        j = i
        while j < n and abs(d[j]) == abs(d[i]):
            j += 1
        for k in range(i, j):
            ranks[k] = i + j + 1  # twice the mean of ranks i+1 to j
        i = j
    total = sum(ranks)
    plus = sum(r for x, r in zip(d, ranks, strict=True) if x > 0)
    seen = min(plus, total - plus)
    # The number of subsets of the ranks with each sum: the distribution of the positive rank sum.
    ways = [1] + [0] * total
    for r in ranks:
        for s in range(total, r - 1, -1):
            ways[s] += ways[s - r]
    extreme = sum(w for s, w in enumerate(ways) if min(s, total - s) <= seen)
    return {
        "pairs": len(differences),
        "nonzero": n,
        "twice_rank_sum_positive": plus,
        "twice_rank_sum_negative": total - plus,
        "p_numerator": extreme,
        "p_denominator": 1 << n,
        "p_below_0_05": extreme * 20 < 1 << n,
    }


def compare_paged(configs):
    """The paired comparisons of a v3 slot (PROTOCOL.md version 3, section 6.8): per figure, the
    paged configuration's value minus the open one's in every round in which both are valid."""
    out = []
    for paged, opened, key in COMPARISONS:
        entry = {"paged": paged, "open": opened, "figure": key}
        a, b = configs.get(paged), configs.get(opened)
        if not (a and b and a["figures"] and b["figures"]):
            entry["note"] = "a configuration without figures takes no part"
            out.append(entry)
            continue
        rounds = sorted(set(a["by_round"]) & set(b["by_round"]), key=int)
        diffs = [a["by_round"][r][key] - b["by_round"][r][key] for r in rounds]
        entry["rounds"] = [int(r) for r in rounds]
        entry["paged_minus_open"] = diffs
        entry["median_difference"] = median(diffs)
        entry["test"] = signed_rank(diffs)
        plus, minus = entry["test"]["twice_rank_sum_positive"], entry["test"]["twice_rank_sum_negative"]
        entry["direction"] = "paged higher" if plus > minus else "paged lower" if minus > plus else "none"
        out.append(entry)
    return out


def index_agreement(check, paged):
    """I1 (PROTOCOL.md version 3, section 5.4): the report of `itchl3 check --index paged` against
    the correctness run's. Returns (peak_index_pages, []) if they differ in nothing but the index's
    name and the peak of pages, else (None, what differs)."""
    a, b = check["r_a"], paged["r_a"]
    differs = []
    if a.get("index") != "open":
        differs.append(f"the correctness run used the {a.get('index')} index")
    if b.get("index") != "paged":
        differs.append(f"the second run used the {b.get('index')} index")
    pages = b.get("peak_index_pages")
    if not isinstance(pages, int) or pages <= 0:
        differs.append(f"peak_index_pages is {pages!r}")
    differs += [f"{key} differs" for key in sorted(set(check) | set(paged)) if key != "r_a" and check.get(key) != paged.get(key)]
    ignored = {"index", "peak_index_pages"}
    differs += [f"r_a.{key} differs" for key in sorted((set(a) | set(b)) - ignored) if a.get(key) != b.get(key)]
    return (None, differs) if differs else (pages, [])


PAGED_CAPACITY = re.compile(r"order reference \d+ is at or above the order index's cap of \d+|order index of \d+ pages is full")


def index_verdict(check, paged):
    """The status of I1 (PROTOCOL.md version 3, section 5.4): "not run" if completeness is not met in
    the correctness run or the second run stopped at the paged index's capacity, else "met" or
    "not met" by index_agreement."""
    if check.get("completeness") != "met":
        return {"i1": "not run", "reason": f"completeness is {check.get('completeness')} in the correctness run"}
    if not paged.get("completed", True) and PAGED_CAPACITY.fullmatch(paged.get("stop_reason", "")):
        return {"i1": "not run", "reason": "the paged index's capacity: " + paged["stop_reason"]}
    pages, differs = index_agreement(check, paged)
    return {"i1": "not met", "differs": differs} if differs else {"i1": "met", "peak_index_pages": pages}


def choose_alternative(configs, default, alternative):
    """Section 6.8: the alternative replaces the default only if both have figures, its median
    throughput is higher and the ranges do not overlap."""
    d, a = configs[default], configs[alternative]
    out = {"default": default, "alternative": alternative, "chosen": default}
    if not (d["figures"] and a["figures"]):
        out["note"] = "a configuration without figures takes no part"
        return out
    dt, at = d["messages_per_second"], a["messages_per_second"]
    out["different"] = not overlap(dt, at)
    if at["median"] > dt["median"] and out["different"]:
        out["chosen"] = alternative
    return out


def choose_structure(configs):
    """Section 6.8 as entered before the slot (PROTOCOL.md section 8)."""
    part = [s for s in STRUCTURES if configs["handler-" + s]["figures"] and configs["latency-" + s]["figures"]]
    out = {"taking_part": part}
    if not part:
        out["chosen"] = "sorted"
        out["note"] = "no structure takes part; the default stays"
        return out
    tput = {s: configs["handler-" + s]["messages_per_second"] for s in part}
    top = max(tput[s]["median"] for s in part)
    best = [s for s in part if tput[s]["median"] == top]
    candidates = [s for s in part if s in best or any(overlap(tput[s], tput[b]) for b in best)]
    out["candidates"] = candidates
    p99 = {s: configs["latency-" + s]["latency_ns"]["all"]["p99_ns"]["median"] for s in candidates}
    out["median_p99_ns"] = p99
    if len(candidates) == 1:
        out["chosen"] = candidates[0]
        return out
    low = min(p99.values())
    tied = [s for s in candidates if p99[s] == low]
    fastest = max(tput[s]["median"] for s in tied)
    tied = [s for s in tied if tput[s]["median"] == fastest]
    out["chosen"] = tied[0]  # candidates keep the order of STRUCTURES
    return out


def summary(slot, check):
    with open(os.path.join(slot, "runs.jsonl")) as f:
        entries = [json.loads(line) for line in f if line.strip()]
    build = load(os.path.join(slot, "build.json"))
    configs = {}
    for name, _, _, _ in configs_of(build):
        mine = [e for e in entries if e["config"] == name and e["round"] > 0]
        configs[name] = summarise_config(name, mine, slot, check)
    out = {
        "check": {"messages": check["messages"], "stream_bytes": check["stream_bytes"]},
        "runs": len(entries),
        "configs": configs,
    }
    if build.get("slot") == "v3":
        out["seed"] = build["seed"]
        out["paged"] = "run" if build["peak_index_pages"] is not None else "not run"
        out["comparisons"] = compare_paged(configs)
    if is_final(build):
        return out  # the final file runs the choices of section 6.8 and makes none
    out["choices"] = {
        "decoding": choose_alternative(configs, "decode-memcpy", "decode-packed"),
        "decompression": choose_alternative(configs, "inflate-zlib-ng", "inflate-zlib"),
        "level_structure": choose_structure(configs),
    }
    return out


def main(argv):
    kind = argv[-1] if argv[-1] in SLOT_KINDS else None
    n = len(argv) - (kind is not None)
    if n == 3 and argv[1] == "schedule" and kind == "v3":
        seed, pages = v3_environment()
        print("\n".join(schedule(load(argv[2]), v3_configs(pages), kind, seed, pages)))
        return 0
    if n == 3 and argv[1] == "schedule":
        print("\n".join(schedule(load(argv[2]), FINAL_CONFIGS if kind else CONFIGS, kind)))
        return 0
    if len(argv) == 4 and argv[1] == "i1":
        verdict = index_verdict(load(argv[2]), load(argv[3]))
        print(json.dumps(verdict))
        return 0 if verdict["i1"] == "met" else 1
    if n == 4 and argv[1] == "build":
        with open(os.path.join(argv[2], "build.json"), "w") as f:
            json.dump(build_json(argv[3], kind), f, indent=1, sort_keys=True)
            f.write("\n")
        return 0
    if len(argv) == 9 and argv[1] == "record":
        _, _, slot, check, rnd, config, attempt, run_path, status = argv
        if config not in [c[0] for c in configs_of(load(os.path.join(slot, "build.json")))]:
            print(f"configuration {config} is not in this slot's list", file=sys.stderr)
            return 2
        return 0 if record(slot, load(check), int(rnd), config, int(attempt), run_path, int(status)) else 1
    if len(argv) == 4 and argv[1] == "summary":
        result = summary(argv[2], load(argv[3]))
        with open(os.path.join(argv[2], "summary.json"), "w") as f:
            json.dump(result, f, indent=1, sort_keys=True)
            f.write("\n")
        shown = result.get("choices") or {k: c["valid_rounds"] for k, c in result["configs"].items()}
        if "comparisons" in result:
            shown = {"valid_rounds": shown, "comparisons": result["comparisons"]}
        print(json.dumps(shown, sort_keys=True))
        return 0
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
