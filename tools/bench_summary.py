#!/usr/bin/env python3
"""The benchmark slots of the development file and of the final file (PROTOCOL.md sections 6.5,
6.7 and 6.8, TASKS.md M5), and of version 2 (PROTOCOL.md version 2, sections 6 and 10).

Usage:
  bench_summary.py schedule CHECK_JSON [final|v2]
  bench_summary.py build SLOT_DIR COMMIT [final|v2]
  bench_summary.py record SLOT_DIR CHECK_JSON ROUND CONFIG ATTEMPT RUN_JSON EXIT_STATUS
  bench_summary.py summary SLOT_DIR CHECK_JSON

Without a kind, the development file's slot; with `final`, the final file's; with `v2`, a slot of
version 2 on one file: the final file's list, `handler` and `latency` with the level arena's first
mebibytes touched (64 on a main-market file, 8 on a BX file, by the name in CHECK_JSON). A `v2`
slot runs pinned to vCPU $ITCHL3_CPU (default 2) and, with ITCHL3_BUSY_CHECK=0, without the check
of the other vCPUs' busy time (the container of version 2 section 10); `build` records both in
build.json. `record` and `summary` take the slot from SLOT_DIR/build.json.

`schedule` prints one line per run, "ROUND CONFIG BUILD ARGS...", for scripts/bench_slot.sh:
round 0 is the warm-up; rounds 1 to 5 run every configuration, rounds 6 to 10 every one but
those of `latency` mode, each in the slot's list rotated by one position per round. BUILD is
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

import json
import os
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
BY_NAME = {c[0]: c for c in CONFIGS + FINAL_CONFIGS}
# What each build must report: the decoding variant and the decompression library.
BUILDS = {
    "native": ("memcpy", "zlib-ng "),
    "packed": ("packed", "zlib-ng "),
    "zlib": ("memcpy", "zlib "),
    "portable": ("memcpy", "zlib-ng "),
}
FINAL_PRESETS = ["portable", "native"]  # the final file's builds, each from its preset (6.2)
# The mebibytes of level arena touched before the first message in a v2 slot, by the market in the
# file's name (PROTOCOL.md version 2, section 6.3).
V2_ARENA_TOUCH_MIB = {"NASDAQ_ITCH": 64, "BX_ITCH": 8}
SLOT_KINDS = ("final", "v2")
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
    if kind == "v2":
        out["cpu"] = int(os.environ.get("ITCHL3_CPU", PINNED_VCPU))
        out["busy_check"] = os.environ.get("ITCHL3_BUSY_CHECK", "1") != "0"
    return out


def is_final(build):
    """Whether the slot runs the final file's list in both builds."""
    return build.get("slot") in SLOT_KINDS


def arena_touch_mib(check):
    """The arena touch of a v2 slot on the file that check reports on."""
    name = os.path.basename(check["file"])
    for market, mib in V2_ARENA_TOUCH_MIB.items():
        if market in name:
            return mib
    raise ValueError(f"cannot tell the market of {name}")


def rules_of(build, check):
    """What a run is checked against besides its build: its vCPU, whether the other vCPUs' busy
    time counts, and the arena touch of its configurations with a book (None: no touch)."""
    return {
        "cpu": build.get("cpu", PINNED_VCPU),
        "busy_check": build.get("busy_check", True),
        "arena_touch_mib": arena_touch_mib(check) if build.get("slot") == "v2" else None,
    }


def configs_of(build):
    return FINAL_CONFIGS if is_final(build) else CONFIGS


def expected_of(build, name):
    """What a run of configuration name must report about its build, from build.json."""
    return build["builds"][BY_NAME[name][1]] if is_final(build) else build


def rounds_of(mode):
    return LATENCY_ROUNDS if mode == "latency" else ROUNDS


def schedule(check, configs=CONFIGS, kind=None):
    peak = check["r_a"]["peak_live_orders"]
    touch = arena_touch_mib(check) if kind == "v2" else None
    lines = []
    for r in range(ROUNDS + 1):
        shift = (r - 1) % len(configs) if r > 0 else 0
        for name, build, mode, levels in configs[shift:] + configs[:shift]:
            if r > LATENCY_ROUNDS and mode == "latency":
                continue
            args = ["--mode", mode]
            if levels:
                args += ["--levels", levels, "--peak", str(peak)]
                if touch is not None:
                    args += ["--arena-touch", str(touch)]
            lines.append(" ".join([str(r), name, build] + args))
    return lines


def hz(run):
    return (run["timer"]["hz_before"] + run["timer"]["hz_after"]) // 2


def throughput(run, check):
    """Whole messages per second; inflate counts no messages and takes the correctness run's."""
    messages = check["messages"] if run["mode"] == "inflate" else run["messages"]
    return messages * hz(run) // run["cycles"]


def invalid_reason(config, run, exit_status, check, expected, rules=None):
    """Why a run is invalid under section 6.7, or None if it is valid. expected is expected_of()'s,
    rules rules_of()'s (default: vCPU 2, the busy check, no arena touch)."""
    rules = rules or {"cpu": PINNED_VCPU, "busy_check": True, "arena_touch_mib": None}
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
    reason = invalid_reason(config, run, exit_status, check, expected, rules_of(build, check))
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
    invalid = []
    for e in entries:
        path = os.path.join(slot, e["file"])
        try:
            run = load(path)
        except (OSError, ValueError):
            run = None
        reason = invalid_reason(name, run, e["exit"], check, expected_of(build, name), rules_of(build, check))
        if reason is None and e["round"] not in valid:
            valid[e["round"]] = run
        elif reason is not None:
            invalid.append({"round": e["round"], "attempt": e["attempt"], "reason": reason})
    rounds = rounds_of(mode)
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
    return out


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
    if n == 3 and argv[1] == "schedule":
        print("\n".join(schedule(load(argv[2]), FINAL_CONFIGS if kind else CONFIGS, kind)))
        return 0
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
        print(json.dumps(shown, sort_keys=True))
        return 0
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
