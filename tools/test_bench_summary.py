"""Tests of tools/bench_summary.py and scripts/bench_slot.sh, the latter with stand-in builds whose
`itchl3` writes a fixed report, so nothing is timed.

Run: python3 -m unittest discover -s tools
"""

import copy
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import bench_summary as bs

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HZ = 3_000_000_000
DIGESTS = [{"event": e, "digest": f"{i:016x}"} for i, e in enumerate("OSQMEC")]
BY_TYPE = {t: 0 for t in "SRHYLVWKJhAFECXDUPQBINO"}
BY_TYPE.update({"S": 6, "A": 600, "D": 394})
CHECK = {
    "completeness": "met",
    "messages": 1000,
    "stream_bytes": 40_000,
    "messages_by_type": BY_TYPE,
    "r_a": {"peak_live_orders": 300, "digests": DIGESTS},
}
COMMIT = "a" * 40
V3_CHECK = dict(CHECK, file="/data/S112825-v50.txt.gz", r_a=dict(CHECK["r_a"], index="open"))
LATENCY = {"count": 1000, "p50_ns": 30, "p90_ns": 40, "p99_ns": 900, "p99_9_ns": 2000, "p99_99_ns": 9000, "max_ns": 20000}


def run_json(mode, levels=None, build="native", cycles=3_000_000, commit=COMMIT):
    decode, library = bs.BUILDS[build]
    preset = "portable" if build == "portable" else "native"
    r = {
        "mode": mode,
        "stream_bytes": CHECK["stream_bytes"],
        "build": {"decode": decode, "inflate_library": library + "1.0", **bs.slot_build(commit, preset)},
        "timer": {"hz_before": HZ, "hz_after": HZ, "empty_region_p50_ns": 13, "empty_region_p99_ns": 15},
        "cycles": cycles,
        "vcpus": {"pinned": [2], "other_busy_ticks": 0, "ticks_per_second": 100, "run_ns": 5_000_000_000},
    }
    if levels:
        r["levels"] = levels
    if mode != "inflate":
        r["messages"] = CHECK["messages"]
    if mode == "decode":
        r["messages_by_type"] = dict(BY_TYPE)
    if mode not in ("inflate", "decode"):
        r["digests"] = copy.deepcopy(DIGESTS)
    if mode == "latency":
        r["latency"] = {"all": dict(LATENCY), "by_type": {"A": dict(LATENCY)}}
    return r


class Arithmetic(unittest.TestCase):
    def test_median_of_an_even_count_is_the_mean_of_the_middle_two_rounded_down(self):
        self.assertEqual(bs.median([4, 1, 3, 2]), 2)
        self.assertEqual(bs.median([1, 2, 4, 9]), 3)
        self.assertEqual(bs.median([5, 1, 3]), 3)

    def test_ranges_that_touch_overlap(self):
        self.assertTrue(bs.overlap({"min": 1, "max": 5}, {"min": 5, "max": 9}))
        self.assertFalse(bs.overlap({"min": 1, "max": 4}, {"min": 5, "max": 9}))

    def test_throughput_rounds_down_and_inflate_takes_the_check_count(self):
        r = run_json("handler", "sorted", cycles=7)
        self.assertEqual(bs.throughput(r, CHECK), 1000 * HZ // 7)
        r = run_json("inflate", cycles=HZ)
        self.assertEqual(bs.throughput(r, CHECK), 1000)


class Schedule(unittest.TestCase):
    def test_rounds_rotate_and_latency_runs_in_rounds_1_to_5(self):
        lines = [line.split() for line in bs.schedule(CHECK)]
        n = len(bs.CONFIGS)
        self.assertEqual(len(lines), n + 5 * n + 5 * (n - 3))
        names = [c[0] for c in bs.CONFIGS]
        by_round = {}
        for line in lines:
            by_round.setdefault(int(line[0]), []).append(line[1])
        self.assertEqual(by_round[0], names)
        self.assertEqual(by_round[1], names)
        self.assertEqual(by_round[2], names[1:] + names[:1])
        self.assertEqual(by_round[6], [x for x in names[5:] + names[:5] if not x.startswith("latency")])
        handler = next(line for line in lines if line[1] == "handler-map")
        self.assertEqual(handler[2:], ["native", "--mode", "handler", "--levels", "map", "--peak", "300"])
        zlib = next(line for line in lines if line[1] == "inflate-zlib")
        self.assertEqual(zlib[2:], ["zlib", "--mode", "inflate"])

    def test_the_final_file_runs_four_modes_in_both_builds_with_the_choices_of_6_8(self):
        lines = [line.split() for line in bs.schedule(CHECK, bs.FINAL_CONFIGS)]
        n = len(bs.FINAL_CONFIGS)
        self.assertEqual(n, 8)
        self.assertEqual(len(lines), n + 5 * n + 5 * (n - 2))
        runs = {(line[2], line[4], tuple(line[5:])) for line in lines}
        for build in ("portable", "native"):
            for mode in ("inflate", "decode"):
                self.assertIn((build, mode, ()), runs)
            for mode in ("handler", "latency"):
                self.assertIn((build, mode, ("--levels", "sorted", "--peak", "300")), runs)
        self.assertEqual(len(runs), 8)


class V2(unittest.TestCase):
    """The slots of PROTOCOL.md version 2: the final file's list with the arena touched by market."""

    def test_the_schedule_touches_the_arena_by_the_files_market(self):
        for name, mib in (("01302020.NASDAQ_ITCH50.gz", "64"), ("20200130.BX_ITCH_50.gz", "8")):
            lines = bs.schedule(dict(CHECK, file="/data/" + name), bs.FINAL_CONFIGS, "v2")
            book = [line for line in lines if " --levels " in line]
            self.assertEqual(len(book), 4 + 2 * 5 + 2 * 10)  # warm-up, latency in 5 rounds, handler in 10
            self.assertTrue(all(line.endswith(" --arena-touch " + mib) for line in book))
            self.assertFalse(any("--arena-touch" in line for line in lines if line not in book))
        self.assertFalse(any("--arena-touch" in line for line in bs.schedule(CHECK, bs.FINAL_CONFIGS, "final")))
        with self.assertRaises(ValueError):
            bs.schedule(dict(CHECK, file="x.gz"), bs.FINAL_CONFIGS, "v2")

    def test_the_build_records_the_vcpu_and_the_busy_check(self):
        with mock.patch.dict(os.environ, {"ITCHL3_CPU": "5", "ITCHL3_BUSY_CHECK": "0"}):
            b = bs.build_json(COMMIT, "v2")
        self.assertEqual((b["slot"], b["cpu"], b["busy_check"]), ("v2", 5, False))
        self.assertEqual(set(b["builds"]), set(bs.FINAL_PRESETS))
        with mock.patch.dict(os.environ, {}, clear=True):
            self.assertEqual((bs.build_json(COMMIT, "v2")["cpu"], bs.build_json(COMMIT, "v2")["busy_check"]), (2, True))
        self.assertNotIn("cpu", bs.build_json(COMMIT, "final"))

    def test_a_run_is_checked_for_its_arena_touch_vcpu_and_busy_time_as_built(self):
        check = dict(CHECK, file="/data/20200130.BX_ITCH_50.gz")
        rules = bs.rules_of({"slot": "v2", "cpu": 5, "busy_check": False}, check)
        expected = bs.slot_build(COMMIT)
        run = run_json("handler", "sorted")
        run["vcpus"].update(pinned=[5], other_busy_ticks=400)  # 4 s of a 5 s run
        self.assertIn("not 8 MiB", bs.invalid_reason("handler-native", run, 0, check, expected, rules))
        run["memory"] = {"arena_touch_bytes": 8 << 20}
        self.assertIsNone(bs.invalid_reason("handler-native", run, 0, check, expected, rules))
        run["vcpus"]["pinned"] = [2]
        self.assertIn("not pinned to vCPU 5", bs.invalid_reason("handler-native", run, 0, check, expected, rules))
        run["vcpus"]["pinned"] = [5]
        busy = bs.rules_of({"slot": "v2", "cpu": 5, "busy_check": True}, check)
        self.assertIn("busy", bs.invalid_reason("handler-native", run, 0, check, expected, busy))
        self.assertIsNone(bs.invalid_reason("decode-native", run_json("decode") | {"vcpus": run["vcpus"]}, 0, check, expected, rules))


class V3(unittest.TestCase):
    """The slots of PROTOCOL.md version 3: the list of version 2 and the paged index, ten rounds of
    every configuration in a seeded order, throttled runs invalid, paired comparisons."""

    def test_every_configuration_runs_in_ten_rounds_ordered_by_the_seed(self):
        configs = bs.v3_configs(7)
        names = [c[0] for c in configs]
        self.assertEqual(len(names), 10)
        by_seed = {}
        for seed in (1, 2):
            lines = [line.split() for line in bs.schedule(V3_CHECK, configs, "v3", seed, 7)]
            self.assertEqual(len(lines), 10 + 10 * 10)
            by_round = {}
            for line in lines:
                by_round.setdefault(int(line[0]), []).append(line[1])
            self.assertEqual(by_round[0], names)
            for r in range(1, 11):
                self.assertEqual(sorted(by_round[r]), sorted(names))
                self.assertEqual(by_round[r], sorted(names, key=lambda n, r=r, seed=seed: bs.order_key(seed, r, n)))
            by_seed[seed] = by_round
        self.assertEqual(bs.order_key(1, 2, "handler-native")[:16], "25860d5767009862")
        self.assertNotEqual(by_seed[1], by_seed[2])
        self.assertGreater(len({tuple(by_seed[1][r]) for r in range(1, 11)}), 5)
        paged = next(line for line in lines if line[1] == "latency-native-paged")
        self.assertEqual(paged[2:], ["native", "--mode", "latency", "--levels", "sorted", "--peak", "300", "--arena-touch", "64", "--index", "paged", "--peak-pages", "7"])
        opened = next(line for line in lines if line[1] == "latency-native")
        self.assertNotIn("--index", opened)

    def test_without_a_peak_of_pages_the_paged_configurations_are_left_out(self):
        self.assertEqual(bs.v3_configs(None), bs.FINAL_CONFIGS)
        lines = bs.schedule(V3_CHECK, bs.v3_configs(None), "v3", 1, None)
        self.assertEqual(len(lines), 8 + 8 * 10)
        self.assertFalse(any("paged" in line for line in lines))

    def test_the_build_records_the_seed_and_the_peak_of_pages(self):
        with mock.patch.dict(os.environ, {"ITCHL3_SEED": "3", "ITCHL3_PEAK_PAGES": "41", "ITCHL3_CPU": "1"}):
            b = bs.build_json(COMMIT, "v3")
        self.assertEqual((b["slot"], b["seed"], b["peak_index_pages"], b["cpu"]), ("v3", 3, 41, 1))
        self.assertEqual(len(bs.configs_of(b)), 10)
        with mock.patch.dict(os.environ, {"ITCHL3_SEED": "3"}, clear=True):
            b = bs.build_json(COMMIT, "v3")
        self.assertIsNone(b["peak_index_pages"])
        self.assertEqual(bs.configs_of(b), bs.FINAL_CONFIGS)
        for env in ({}, {"ITCHL3_SEED": "x"}, {"ITCHL3_SEED": "1", "ITCHL3_PEAK_PAGES": "0"}):
            with mock.patch.dict(os.environ, env, clear=True), self.assertRaises(ValueError):
                bs.build_json(COMMIT, "v3")

    def test_a_run_is_checked_for_its_order_index_and_for_throttled_periods(self):
        rules = bs.rules_of({"slot": "v3", "cpu": 2, "busy_check": False}, V3_CHECK)
        expected = bs.slot_build(COMMIT)
        host = {"nr_throttled_before": 4, "nr_throttled_after": 4, "load_1m_hundredths": 783}
        run = run_json("handler", "sorted")
        run["memory"] = {"arena_touch_bytes": 64 << 20}
        run["index"] = "open"

        def reason(config, host=host):
            return bs.invalid_reason(config, run, 0, V3_CHECK, expected, rules, host)

        self.assertIsNone(reason("handler-native"))
        self.assertIn("ran the open order index, not the paged one", reason("handler-native-paged"))
        run["index"] = "paged"
        self.assertIsNone(reason("handler-native-paged"))
        self.assertIn("ran the paged order index, not the open one", reason("handler-native"))
        self.assertIn("went from 4 to 5", reason("handler-native-paged", dict(host, nr_throttled_after=5)))
        self.assertIn("no record", reason("handler-native-paged", None))
        self.assertIn("read once only", reason("handler-native-paged", dict(host, nr_throttled_after=None)))
        unseen = dict(host, nr_throttled_before=None, nr_throttled_after=None)
        self.assertIsNone(reason("handler-native-paged", unseen))
        # A decode run has no index; throttling voids it all the same.
        decode = run_json("decode")
        self.assertIsNone(bs.invalid_reason("decode-native", decode, 0, V3_CHECK, expected, rules, host))
        self.assertIn("went from", bs.invalid_reason("decode-native", decode, 0, V3_CHECK, expected, rules, dict(host, nr_throttled_after=9)))

    def test_the_host_record_beside_a_run(self):
        with tempfile.TemporaryDirectory() as d:
            run = os.path.join(d, "r.json")
            self.assertIsNone(bs.host_of(run))
            with open(run + ".host", "w") as f:
                f.write("nr_throttled_before 12\nloadavg_1m 7.83\nnr_throttled_after 13\n")
            self.assertEqual(bs.host_of(run), {"nr_throttled_before": 12, "nr_throttled_after": 13, "load_1m_hundredths": 783})
            with open(run + ".host", "w") as f:
                f.write("nr_throttled_before none\nloadavg_1m 0.05\nnr_throttled_after none\n")
            self.assertEqual(bs.host_of(run), {"nr_throttled_before": None, "nr_throttled_after": None, "load_1m_hundredths": 5})

    def test_the_signed_rank_test_is_exact_and_two_sided(self):
        # Ten differences of one sign: only the two extreme sign assignments of 1,024 reach it.
        t = bs.signed_rank(list(range(1, 11)))
        self.assertEqual((t["p_numerator"], t["p_denominator"], t["p_below_0_05"]), (2, 1024, True))
        self.assertEqual((t["twice_rank_sum_positive"], t["twice_rank_sum_negative"]), (110, 0))
        # Eight pairs, the second smallest negative: rank sums 34 and 2; sums of at most 2 arise
        # from {}, {1} and {2}, so p = 6/256.
        t = bs.signed_rank([1, -2, 3, 4, 5, 6, 7, 8])
        self.assertEqual((t["twice_rank_sum_negative"], t["p_numerator"], t["p_denominator"]), (4, 6, 256))
        self.assertTrue(t["p_below_0_05"])
        # Five pairs cannot reach 0.05: 2/32.
        t = bs.signed_rank([-1, -2, -3, -4, -5])
        self.assertEqual((t["p_numerator"], t["p_denominator"], t["p_below_0_05"]), (2, 32, False))
        # Zero differences are left out; equal sizes share their ranks: 3, -3, 5, 5 rank 1.5, 1.5,
        # 3.5, 3.5.
        t = bs.signed_rank([0, 0, 3, -3, 5, 5])
        self.assertEqual((t["pairs"], t["nonzero"]), (6, 4))
        self.assertEqual((t["twice_rank_sum_positive"], t["twice_rank_sum_negative"]), (17, 3))
        self.assertEqual((t["p_numerator"], t["p_denominator"]), (6, 16))
        # Mixed signs of equal weight.
        t = bs.signed_rank([1, -1, 2, -2])
        self.assertEqual((t["p_numerator"], t["p_denominator"], t["p_below_0_05"]), (16, 16, False))
        t = bs.signed_rank([])
        self.assertEqual((t["nonzero"], t["p_numerator"], t["p_denominator"], t["p_below_0_05"]), (0, 1, 1, False))

    def test_the_comparisons_pair_the_rounds_in_which_both_are_valid(self):
        def config(values, key="messages_per_second"):
            return {"figures": True, "by_round": {str(r): {key: v, "p50_ns": v, "p99_ns": v} for r, v in values.items()}}

        configs = {
            "handler-native": config({r: 100 for r in range(1, 11)}),
            "handler-native-paged": config({r: 100 + r for r in range(2, 11)}),
            "latency-native": config({r: 50 for r in range(1, 11)}),
            "latency-native-paged": config({r: 50 - r for r in range(1, 11)}),
        }
        handler, p50, p99 = bs.compare_paged(configs)
        self.assertEqual(handler["rounds"], list(range(2, 11)))
        self.assertEqual(handler["paged_minus_open"], list(range(2, 11)))
        self.assertEqual((handler["direction"], handler["median_difference"]), ("paged higher", 6))
        self.assertEqual((handler["test"]["p_numerator"], handler["test"]["p_denominator"]), (2, 512))
        self.assertEqual((p50["direction"], p99["direction"]), ("paged lower", "paged lower"))
        configs["latency-native-paged"]["figures"] = False
        self.assertEqual([("note" in c) for c in bs.compare_paged(configs)], [False, True, True])
        del configs["handler-native-paged"]
        self.assertIn("note", bs.compare_paged(configs)[0])

    def test_i1_is_met_only_if_the_reports_differ_in_the_index_alone(self):
        paged = dict(V3_CHECK, r_a=dict(V3_CHECK["r_a"], index="paged", peak_index_pages=9))
        self.assertEqual(bs.index_agreement(V3_CHECK, paged), (9, []))
        self.assertEqual(V3_CHECK["r_a"]["index"], "open")  # the reports are not changed
        other = copy.deepcopy(paged)
        other["r_a"]["digests"][2]["digest"] = "0" * 16
        other["messages"] += 1
        self.assertEqual(bs.index_agreement(V3_CHECK, other), (None, ["messages differs", "r_a.digests differs"]))
        self.assertEqual(bs.index_agreement(V3_CHECK, V3_CHECK)[0], None)
        self.assertIn("the second run used the open index", bs.index_agreement(V3_CHECK, V3_CHECK)[1])
        self.assertIn("the correctness run used the paged index", bs.index_agreement(paged, paged)[1])
        missing = copy.deepcopy(paged)
        del missing["r_a"]["peak_index_pages"]
        self.assertEqual(bs.index_agreement(V3_CHECK, missing), (None, ["peak_index_pages is None"]))

    def test_i1_is_not_run_without_completeness_or_at_the_paged_capacity(self):
        paged = dict(V3_CHECK, r_a=dict(V3_CHECK["r_a"], index="paged", peak_index_pages=9))
        self.assertEqual(bs.index_verdict(V3_CHECK, paged), {"i1": "met", "peak_index_pages": 9})
        for status in ("not met", "not run"):
            self.assertEqual(bs.index_verdict(dict(V3_CHECK, completeness=status), dict(paged, completeness=status)),
                             {"i1": "not run", "reason": f"completeness is {status} in the correctness run"})
        for reason in ("order index of 1048576 pages is full",
                       "order reference 4294967296 is at or above the order index's cap of 4294967296"):
            stopped = dict(paged, completed=False, stop_reason=reason, messages=3)
            self.assertEqual(bs.index_verdict(V3_CHECK, stopped),
                             {"i1": "not run", "reason": "the paged index's capacity: " + reason})
        stopped = dict(paged, completed=False, stop_reason="order pool of 8388608 orders is full", messages=3)
        self.assertEqual(bs.index_verdict(V3_CHECK, stopped)["i1"], "not met")

    def test_the_command_i1_prints_the_verdict(self):
        with tempfile.TemporaryDirectory() as d:
            paths = []
            paged = dict(V3_CHECK, r_a=dict(V3_CHECK["r_a"], index="paged", peak_index_pages=9))
            for name, report in (("check.json", V3_CHECK), ("paged.json", paged), ("bad.json", dict(paged, stream_bytes=1))):
                paths.append(os.path.join(d, name))
                with open(paths[-1], "w") as f:
                    json.dump(report, f)
            script = os.path.join(ROOT, "tools", "bench_summary.py")
            p = subprocess.run([sys.executable, script, "i1", paths[0], paths[1]], capture_output=True, text=True, check=False)
            self.assertEqual((p.returncode, json.loads(p.stdout)), (0, {"i1": "met", "peak_index_pages": 9}))
            p = subprocess.run([sys.executable, script, "i1", paths[0], paths[2]], capture_output=True, text=True, check=False)
            self.assertEqual((p.returncode, json.loads(p.stdout)), (1, {"i1": "not met", "differs": ["stream_bytes differs"]}))


class Validity(unittest.TestCase):
    def reason(self, config, run, status=0):
        return bs.invalid_reason(config, run, status, CHECK, bs.slot_build(COMMIT))

    def test_valid_runs(self):
        self.assertIsNone(self.reason("decode-packed", run_json("decode", build="packed")))
        self.assertIsNone(self.reason("inflate-zlib", run_json("inflate", build="zlib")))
        self.assertIsNone(self.reason("latency-map", run_json("latency", "map")))

    def test_a_crash_or_a_missing_report(self):
        self.assertIn("exit status 3", self.reason("handler-map", run_json("handler", "map"), 3))
        self.assertIn("crashed", self.reason("handler-map", None, 0))

    def test_the_wrong_build_or_mode(self):
        self.assertIn("build has", self.reason("decode-packed", run_json("decode")))
        self.assertIn("build has", self.reason("inflate-zlib", run_json("inflate")))
        self.assertIn("ran mode", self.reason("handler-map", run_json("handler", "array")))

    def test_a_build_other_than_the_slots(self):
        self.assertEqual(bs.slot_build(COMMIT)["flags"], "-O3 -march=native -DNDEBUG")
        for change in ({"commit": "b" * 40}, {"clean": False}, {"flags": "-O2 -DNDEBUG"}):
            r = run_json("handler", "map")
            r["build"].update(change)
            self.assertIn("not the slot's", self.reason("handler-map", r), change)

    def test_each_final_build_must_have_its_presets_flags(self):
        expected = bs.build_json(COMMIT, "final")
        self.assertEqual(expected["builds"]["portable"]["flags"], "-O2 -DNDEBUG")
        self.assertEqual(expected["builds"]["native"]["flags"], "-O3 -march=native -DNDEBUG")
        self.assertEqual(bs.build_json(COMMIT, None), bs.slot_build(COMMIT))

        def reason(config, run):
            return bs.invalid_reason(config, run, 0, CHECK, bs.expected_of(expected, config))

        self.assertIsNone(reason("handler-portable", run_json("handler", "sorted", build="portable")))
        self.assertIsNone(reason("latency-native", run_json("latency", "sorted")))
        self.assertIn("not the slot's", reason("handler-portable", run_json("handler", "sorted")))
        self.assertIn("not the slot's", reason("decode-native", run_json("decode", build="portable")))
        self.assertIn("ran mode", reason("handler-native", run_json("handler", "array")))

    def test_a_run_not_pinned_to_vcpu_2_alone(self):
        r = run_json("handler", "map")
        for pinned in ([0], [3], [2, 3], []):
            r["vcpus"]["pinned"] = pinned
            self.assertIn("not pinned to vCPU 2 alone", self.reason("handler-map", r), pinned)

    def test_other_vcpus_busy_for_more_than_5_percent(self):
        r = run_json("handler", "map")
        r["vcpus"]["other_busy_ticks"] = 25  # 250 ms of a 5 s run: exactly 5%
        self.assertIsNone(self.reason("handler-map", r))
        r["vcpus"]["other_busy_ticks"] = 26
        self.assertIn("busy", self.reason("handler-map", r))

    def test_calibrations_that_differ_by_more_than_a_thousandth(self):
        r = run_json("handler", "map")
        r["timer"]["hz_after"] = HZ + HZ // 1000
        self.assertIsNone(self.reason("handler-map", r))
        r["timer"]["hz_after"] += 1
        self.assertIn("calibrations", self.reason("handler-map", r))

    def test_output_that_differs_from_the_correctness_run(self):
        r = run_json("inflate")
        r["stream_bytes"] -= 1
        self.assertIn("decompressed", self.reason("inflate-zlib-ng", r))
        r = run_json("decode")
        r["messages_by_type"]["A"] -= 1
        self.assertIn("by type", self.reason("decode-memcpy", r))
        r = run_json("handler-memory", "sorted")
        r["messages"] -= 1
        self.assertIn("messages", self.reason("handler-memory-sorted", r))
        r = run_json("handler", "sorted")
        r["digests"][3]["digest"] = "ffffffffffffffff"
        self.assertIn("digests", self.reason("handler-sorted", r))


def configs(handler, latency_p99=None, latency_figures=True):
    """Summaries by configuration: handler throughput ranges and latency p99 medians."""
    out = {}
    for s, (lo, med, hi) in handler.items():
        out["handler-" + s] = {"figures": True, "messages_per_second": {"min": lo, "median": med, "max": hi}}
        p99 = (latency_p99 or {}).get(s, 100)
        out["latency-" + s] = {
            "figures": latency_figures,
            "latency_ns": {"all": {"p99_ns": {"median": p99, "min": p99, "max": p99}}},
        }
    for s in bs.STRUCTURES:
        out.setdefault("handler-" + s, {"figures": False})
        out.setdefault("latency-" + s, {"figures": False})
    return out


class Choices(unittest.TestCase):
    def test_an_alternative_replaces_the_default_only_when_faster_without_overlap(self):
        c = {"a": {"figures": True, "messages_per_second": {"min": 10, "median": 11, "max": 12}}}
        c["b"] = {"figures": True, "messages_per_second": {"min": 13, "median": 14, "max": 15}}
        self.assertEqual(bs.choose_alternative(c, "a", "b")["chosen"], "b")
        c["b"]["messages_per_second"]["min"] = 12
        self.assertEqual(bs.choose_alternative(c, "a", "b")["chosen"], "a")
        c["b"] = {"figures": False}
        self.assertEqual(bs.choose_alternative(c, "a", "b")["chosen"], "a")
        c["b"] = {"figures": True, "messages_per_second": {"min": 1, "median": 2, "max": 3}}
        self.assertEqual(bs.choose_alternative(c, "a", "b")["chosen"], "a")

    def test_the_fastest_structure_without_overlap(self):
        c = configs({"sorted": (10, 11, 12), "array": (13, 14, 15), "map": (1, 2, 3)}, {"array": 999})
        r = bs.choose_structure(c)
        self.assertEqual((r["candidates"], r["chosen"]), (["array"], "array"))

    def test_overlapping_ranges_are_decided_by_p99(self):
        c = configs({"sorted": (10, 11, 13), "array": (12, 14, 15), "map": (1, 2, 3)}, {"sorted": 50, "array": 60})
        r = bs.choose_structure(c)
        self.assertEqual((r["candidates"], r["chosen"]), (["sorted", "array"], "sorted"))

    def test_candidates_overlap_a_fastest_one_not_each_other(self):
        # map overlaps sorted, which overlaps array, the fastest; map does not overlap array.
        c = configs({"sorted": (10, 12, 14), "array": (13, 15, 16), "map": (8, 9, 11)}, {"map": 1})
        self.assertEqual(bs.choose_structure(c)["candidates"], ["sorted", "array"])

    def test_a_p99_tie_goes_to_throughput_then_to_the_listed_order(self):
        c = configs({"sorted": (10, 11, 15), "array": (12, 14, 15), "map": (1, 2, 3)}, {"sorted": 50, "array": 50})
        self.assertEqual(bs.choose_structure(c)["chosen"], "array")
        c = configs({"sorted": (10, 14, 15), "array": (12, 14, 15), "map": (13, 14, 15)}, {"sorted": 50, "array": 50, "map": 50})
        self.assertEqual(bs.choose_structure(c)["chosen"], "sorted")
        c = configs({"array": (12, 14, 15), "map": (13, 14, 15)}, {"array": 50, "map": 50})
        self.assertEqual(bs.choose_structure(c)["chosen"], "array")

    def test_a_structure_without_latency_figures_takes_no_part(self):
        c = configs({"sorted": (10, 11, 12), "array": (13, 14, 15)})
        c["latency-array"]["figures"] = False
        r = bs.choose_structure(c)
        self.assertEqual((r["taking_part"], r["chosen"]), (["sorted"], "sorted"))
        r = bs.choose_structure(configs({"array": (13, 14, 15)}, latency_figures=False))
        self.assertEqual((r["taking_part"], r["chosen"]), ([], "sorted"))


FAKE = r'''#!/usr/bin/env python3
# A stand-in for itchl3 bench: writes a fixed report, slower for map and faster for array;
# FAKE_FAIL_AT=NAME:N makes the Nth run of NAME invalid, FAKE_ALWAYS_FAIL=NAME every run crash,
# FAKE_THROTTLE_AT=NAME:N the Nth run of NAME add a throttled period to $CGROUP_DIR/cpu.stat.
import json, os, sys
args = sys.argv[1:]
opt = {args[i]: args[i + 1] for i in range(2, len(args) - 1, 2)}
mode, levels = opt["--mode"], opt.get("--levels")
cycles = {"map": 6_000_000, "array": 2_000_000}.get(levels, 3_000_000)
run = %(run)s
run["mode"] = mode
if levels:
    run["levels"] = levels
else:
    run.pop("levels", None)
run["cycles"] = cycles
run["vcpus"]["pinned"] = sorted(os.sched_getaffinity(0))
if mode == "inflate":
    run.pop("messages", None)
if "--arena-touch" in opt:
    run["memory"] = {"arena_touch_bytes": int(opt["--arena-touch"]) << 20}
if levels:
    run["index"] = opt.get("--index", "open")
    if run["index"] == "paged":
        run["cycles"] = cycles - 1000 * int(opt["--peak-pages"])
name = mode + "-" + (levels or "") + ("-paged" if opt.get("--index") == "paged" else "")
count = os.path.join(os.environ["FAKE_STATE"], name)
n = 1
if os.path.exists(count):
    with open(count) as f:
        n = int(f.read()) + 1
with open(count, "w") as f:
    f.write(str(n))
if os.environ.get("FAKE_FAIL_AT") == "%%s:%%d" %% (name, n):
    run["digests"] = []
if os.environ.get("FAKE_ALWAYS_FAIL") == name:
    sys.exit(3)
if os.environ.get("FAKE_THROTTLE_AT") == "%%s:%%d" %% (name, n):
    stat = os.path.join(os.environ["CGROUP_DIR"], "cpu.stat")
    with open(stat) as f:
        count = int(f.read().split()[1])
    with open(stat, "w") as f:
        f.write("nr_throttled %%d\n" %% (count + 1))
with open(opt["--out"], "w") as f:
    json.dump(run, f)
'''

MICRO = r'''#!/bin/sh
for a in "$@"; do case $a in --benchmark_out=*) echo '{}' > "${a#--benchmark_out=}";; esac; done
'''


def git(*args):
    who = ["-c", "user.name=test", "-c", "user.email=test@example.com", "-c", "commit.gpgsign=false"]
    return subprocess.run(["git", *who, *args], capture_output=True, text=True, check=True).stdout.strip()


@unittest.skipUnless(2 in getattr(os, "sched_getaffinity", lambda _: set())(0), "runs are pinned to vCPU 2")
class Slot(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.dir)
        # The builds are clones of one commit whose build/ is ignored, as the slot's are.
        src = os.path.join(self.dir, "src")
        git("init", "-q", src)
        with open(os.path.join(src, ".gitignore"), "w") as f:
            f.write("build/\n")
        git("-C", src, "add", ".gitignore")
        git("-C", src, "commit", "-q", "-m", "build/ ignored")
        commit = git("-C", src, "rev-parse", "HEAD")
        self.check = os.path.join(self.dir, "check.json")
        with open(self.check, "w") as f:
            json.dump(CHECK, f)
        self.input = os.path.join(self.dir, "input.gz")
        with open(self.input, "wb") as f:
            f.write(b"x")
        self.builds = []
        for build in ("native", "packed", "zlib"):
            git("clone", "-q", src, os.path.join(self.dir, build))
            d = os.path.join(self.dir, build, "build", "native")
            os.makedirs(d)
            run = run_json("latency", build=build, commit=commit)
            run["messages_by_type"] = dict(BY_TYPE)
            for name, text in (("itchl3", FAKE % {"run": repr(run)}), ("itchl3_micro", MICRO)):
                path = os.path.join(d, name)
                with open(path, "w") as f:
                    f.write(text)
                os.chmod(path, 0o755)
            self.builds.append(os.path.join(self.dir, build))
        os.makedirs(os.path.join(self.dir, "state"))
        # The load average of a test machine is not the slot's; a stand-in precheck passes or not.
        self.precheck = os.path.join(self.dir, "precheck.sh")
        with open(self.precheck, "w") as f:
            f.write('mkdir -p "$1"; echo "stand-in $PRECHECK_RESULT" >> "$1/precheck.txt"\n[ "$PRECHECK_RESULT" = PASS ]\n')

    def run_slot(self, result="PASS", final=False, kind="final", last=None, **env):
        slot = os.path.join(self.dir, "slot")
        e = dict(os.environ, FAKE_STATE=os.path.join(self.dir, "state"))
        e.update(PRECHECK=self.precheck, PRECHECK_RESULT=result, **env)
        windows = last or os.path.join(self.dir, "windows.txt")
        script = os.path.join(ROOT, "scripts", "bench_slot.sh")
        if final:
            args = ["bash", script, kind, slot, self.input, self.check, self.final_clone(), windows]
        else:
            args = ["bash", script, slot, self.input, self.check, *self.builds, windows]
        return subprocess.run(args, env=e, capture_output=True, text=True, check=False)

    def final_clone(self):
        """The native clone with a second build, build/portable, as the final file's slot takes."""
        clone = self.builds[0]
        d = os.path.join(clone, "build", "portable")
        if not os.path.exists(d):
            os.makedirs(d)
            run = run_json("latency", build="portable", commit=git("-C", clone, "rev-parse", "HEAD"))
            run["messages_by_type"] = dict(BY_TYPE)
            path = os.path.join(d, "itchl3")
            with open(path, "w") as f:
                f.write(FAKE % {"run": repr(run)})
            os.chmod(path, 0o755)
        return clone

    def test_a_failed_precheck_runs_nothing_and_each_attempt_is_kept(self):
        for _ in range(2):
            self.assertEqual(self.run_slot("FAIL").returncode, 3)
        slot = os.path.join(self.dir, "slot")
        self.assertEqual(os.listdir(slot), ["precheck.txt"])
        p = self.run_slot()
        self.assertEqual(p.returncode, 0, p.stderr)
        with open(os.path.join(slot, "precheck.txt")) as f:
            self.assertEqual(f.read().split("\n")[:3], ["stand-in FAIL", "stand-in FAIL", "stand-in PASS"])
        self.assertEqual(self.run_slot().returncode, 2)  # runs exist: a slot does not run twice

    def test_builds_at_different_commits_are_refused(self):
        git("-C", self.builds[2], "commit", "-q", "--allow-empty", "-m", "another commit")
        p = self.run_slot()
        self.assertEqual(p.returncode, 2)
        self.assertIn("zlib is at", p.stderr)
        self.assertFalse(os.path.exists(os.path.join(self.dir, "slot")))

    def slot(self, final=False, kind="final", last=None, **env):
        slot = os.path.join(self.dir, "slot")
        p = self.run_slot(final=final, kind=kind, last=last, **env)
        self.assertEqual(p.returncode, 0, p.stderr)
        with open(os.path.join(slot, "runs.jsonl")) as f:
            runs = [json.loads(line) for line in f]
        with open(os.path.join(slot, "summary.json")) as f:
            return runs, json.load(f)

    def test_an_invalid_warm_up_is_not_repeated(self):
        runs, summary = self.slot(FAKE_FAIL_AT="handler-sorted:1")
        n = len(bs.CONFIGS)
        self.assertEqual(len(runs), n + 5 * n + 5 * (n - 3))
        failed = [(r["round"], r["config"], r["reason"]) for r in runs if not r["valid"]]
        self.assertEqual(failed, [(0, "handler-sorted", "state digests differ from the correctness run")])
        self.assertEqual(summary["configs"]["handler-sorted"]["valid_rounds"], 10)
        choices = summary["choices"]
        self.assertEqual(choices["level_structure"]["chosen"], "array")
        self.assertEqual(choices["decoding"]["chosen"], "decode-memcpy")
        self.assertEqual(choices["decompression"]["chosen"], "inflate-zlib-ng")
        for build in ("native", "packed"):
            self.assertTrue(os.path.exists(os.path.join(self.dir, "slot", f"micro-{build}.json")))

    def test_an_invalid_run_is_repeated_at_the_end_of_its_round_and_counts_for_it(self):
        runs, summary = self.slot(FAKE_FAIL_AT="handler-sorted:3")  # round 2, first attempt
        mine = [(r["round"], r["attempt"], r["valid"]) for r in runs if r["config"] == "handler-sorted"]
        self.assertEqual(mine[:4], [(0, 1, True), (1, 1, True), (2, 1, False), (2, 2, True)])
        round2 = [r["config"] for r in runs if r["round"] == 2]
        self.assertEqual(round2[-1], "handler-sorted")
        self.assertEqual(len(round2), len(bs.CONFIGS) + 1)
        s = summary["configs"]["handler-sorted"]
        self.assertEqual((s["valid_rounds"], len(s["invalid"])), (10, 1))

    def test_a_configuration_that_always_fails_gets_two_repeats_and_no_figures(self):
        runs, summary = self.slot(FAKE_ALWAYS_FAIL="latency-array")
        mine = [r for r in runs if r["config"] == "latency-array"]
        self.assertEqual(len(mine), 1 + 5 + 2)
        self.assertEqual([r["attempt"] for r in mine if r["round"] == 1], [1, 2, 3])
        s = summary["configs"]["latency-array"]
        self.assertEqual((s["valid_rounds"], s["figures"]), (0, False))
        self.assertEqual(summary["choices"]["level_structure"]["taking_part"], ["sorted", "map"])

    def test_the_final_files_slot_runs_its_list_in_both_builds_and_chooses_nothing(self):
        runs, summary = self.slot(final=True, FAKE_FAIL_AT="handler-sorted:4")
        n = len(bs.FINAL_CONFIGS)
        self.assertEqual(len(runs), n + 5 * n + 5 * (n - 2) + 1)
        failed = [(r["round"], r["config"], r["reason"]) for r in runs if not r["valid"]]
        # The stand-ins share one count per mode and levels: the 4th handler run is round 1's native one.
        self.assertEqual(failed, [(1, "handler-native", "state digests differ from the correctness run")])
        self.assertEqual(set(summary["configs"]), {c[0] for c in bs.FINAL_CONFIGS})
        self.assertTrue(all(c["figures"] and c["valid_rounds"] == c["rounds"] for c in summary["configs"].values()))
        self.assertNotIn("choices", summary)
        slot = os.path.join(self.dir, "slot")
        with open(os.path.join(slot, "build.json")) as f:
            self.assertEqual(json.load(f)["builds"]["portable"]["flags"], "-O2 -DNDEBUG")
        self.assertFalse(any(name.startswith("micro-") for name in os.listdir(slot)))
        with open(os.path.join(slot, "machine.txt")) as f:
            self.assertIn("portable: " + self.builds[0], f.read())

    def test_a_v2_slot_runs_the_final_list_with_the_arena_touched(self):
        with open(self.check, "w") as f:
            json.dump(dict(CHECK, file="/data/01302020.NASDAQ_ITCH50.gz"), f)
        runs, summary = self.slot(final=True, kind="v2")
        n = len(bs.FINAL_CONFIGS)
        self.assertEqual(len(runs), n + 5 * n + 5 * (n - 2))
        self.assertTrue(all(r["valid"] for r in runs))
        self.assertTrue(all(c["figures"] for c in summary["configs"].values()))
        with open(os.path.join(self.dir, "slot", "schedule.txt")) as f:
            self.assertIn("--arena-touch 64", f.read())
        with open(os.path.join(self.dir, "slot", "build.json")) as f:
            self.assertEqual(json.load(f)["slot"], "v2")

    def v3_files(self, paged=True, throttled="nr_throttled 7\n"):
        """The check reports of a v3 slot and a stand-in control group; returns the environment."""
        check = dict(CHECK, file="/data/S112825-v50.txt.gz", r_a=dict(CHECK["r_a"], index="open"))
        with open(self.check, "w") as f:
            json.dump(check, f)
        self.paged = os.path.join(self.dir, "paged.json")
        if paged:
            with open(self.paged, "w") as f:
                json.dump(dict(check, r_a=dict(check["r_a"], index="paged", peak_index_pages=3)), f)
        cgroup = os.path.join(self.dir, "cgroup")
        os.makedirs(cgroup)
        if throttled:
            with open(os.path.join(cgroup, "cpu.stat"), "w") as f:
                f.write(throttled)
        return {"ITCHL3_SEED": "1", "CGROUP_DIR": cgroup}

    def test_a_v3_slot_runs_ten_rounds_of_ten_configurations_and_compares_the_paged_index(self):
        env = self.v3_files()
        runs, summary = self.slot(final=True, kind="v3", last=self.paged, **env)
        self.assertEqual(len(runs), 10 + 10 * 10)
        self.assertTrue(all(r["valid"] for r in runs))
        self.assertEqual(len(summary["configs"]), 10)
        self.assertTrue(all(c["figures"] and c["rounds"] == c["valid_rounds"] == 10 for c in summary["configs"].values()))
        self.assertTrue(all(c["throttled_periods_read"] for c in summary["configs"].values()))
        slot = os.path.join(self.dir, "slot")
        with open(os.path.join(slot, "i1.json")) as f:
            self.assertEqual(json.load(f), {"i1": "met", "peak_index_pages": 3})
        with open(os.path.join(slot, "build.json")) as f:
            build = json.load(f)
        self.assertEqual((build["slot"], build["seed"], build["peak_index_pages"]), ("v3", 1, 3))
        with open(os.path.join(slot, "schedule.txt")) as f:
            schedule = f.read()
        self.assertIn("handler-native-paged native --mode handler --levels sorted --peak 300 --arena-touch 64 --index paged --peak-pages 3", schedule)
        with open(os.path.join(slot, "runs", "r01-handler-native-1.json.host")) as f:
            self.assertRegex(f.read(), r"\Anr_throttled_before 7\nloadavg_1m \d+\.\d\d\nnr_throttled_after 7\n\Z")
        # The stand-in's paged run takes 3,000 cycles fewer in every round.
        handler, p50, p99 = summary["comparisons"]
        self.assertEqual((handler["paged"], handler["open"], handler["figure"]), ("handler-native-paged", "handler-native", "messages_per_second"))
        self.assertEqual(handler["rounds"], list(range(1, 11)))
        self.assertEqual(handler["direction"], "paged higher")
        self.assertEqual((handler["test"]["p_numerator"], handler["test"]["p_denominator"]), (2, 1024))
        self.assertTrue(handler["test"]["p_below_0_05"])
        self.assertEqual((p50["direction"], p99["direction"]), ("none", "none"))
        self.assertEqual(p99["test"]["nonzero"], 0)
        self.assertFalse(p99["test"]["p_below_0_05"])
        self.assertEqual((summary["seed"], summary["paged"]), (1, "run"))

    def test_a_v3_slot_without_the_paged_report_or_with_one_that_differs_runs_the_open_index_only(self):
        env = self.v3_files(paged=False)
        runs, summary = self.slot(final=True, kind="v3", last=self.paged, **env)
        self.assertEqual(len(runs), 8 + 8 * 10)
        self.assertEqual(summary["paged"], "not run")
        self.assertTrue(all("note" in c for c in summary["comparisons"]))
        with open(os.path.join(self.dir, "slot", "i1.json")) as f:
            self.assertEqual(json.load(f), {"i1": "not run"})
        shutil.rmtree(os.path.join(self.dir, "slot"))
        shutil.rmtree(os.path.join(self.dir, "cgroup"))
        env = self.v3_files()
        with open(self.paged) as f:
            paged = json.load(f)
        paged["r_a"]["digests"][0]["digest"] = "f" * 16
        with open(self.paged, "w") as f:
            json.dump(paged, f)
        runs, summary = self.slot(final=True, kind="v3", last=self.paged, **env)
        self.assertEqual(len(runs), 8 + 8 * 10)
        with open(os.path.join(self.dir, "slot", "i1.json")) as f:
            self.assertEqual(json.load(f), {"i1": "not met", "differs": ["r_a.digests differs"]})

    def test_a_throttled_run_of_a_v3_slot_is_invalid_and_repeated(self):
        env = self.v3_files()
        runs, summary = self.slot(final=True, kind="v3", last=self.paged, FAKE_THROTTLE_AT="latency-sorted-paged:3", **env)
        failed = [(r["config"], r["attempt"], r["reason"]) for r in runs if not r["valid"]]
        self.assertEqual(failed, [("latency-native-paged", 1, "the control group's throttled periods went from 7 to 8")])
        self.assertEqual(len(runs), 10 + 10 * 10 + 1)
        self.assertEqual(summary["configs"]["latency-native-paged"]["valid_rounds"], 10)

    def test_a_v3_slot_on_a_control_group_without_the_count_records_that(self):
        env = self.v3_files(throttled="")
        runs, summary = self.slot(final=True, kind="v3", last=self.paged, **env)
        self.assertTrue(all(r["valid"] for r in runs))
        self.assertFalse(any(c["throttled_periods_read"] for c in summary["configs"].values()))
        with open(os.path.join(self.dir, "slot", "runs", "r01-handler-native-1.json.host")) as f:
            self.assertIn("nr_throttled_before none\n", f.read())

    def test_a_v3_slot_needs_a_seed(self):
        env = self.v3_files()
        del env["ITCHL3_SEED"]
        p = self.run_slot(final=True, kind="v3", last=self.paged, **env)
        self.assertEqual(p.returncode, 2)
        self.assertIn("ITCHL3_SEED", p.stderr)
        self.assertFalse(os.path.exists(os.path.join(self.dir, "slot")))

    def test_a_portable_run_with_the_native_flags_is_invalid_in_the_final_files_slot(self):
        clone = self.final_clone()
        shutil.copy(os.path.join(clone, "build", "native", "itchl3"), os.path.join(clone, "build", "portable", "itchl3"))
        runs, summary = self.slot(final=True)
        portable = [r for r in runs if r["config"].endswith("-portable")]
        self.assertTrue(portable and not any(r["valid"] for r in portable))
        self.assertIn("not the slot's", portable[0]["reason"])
        self.assertFalse(summary["configs"]["handler-portable"]["figures"])
        self.assertTrue(summary["configs"]["handler-native"]["figures"])


class Precheck(unittest.TestCase):
    """scripts/precheck.sh, with stand-in /proc/uptime and /proc/loadavg."""

    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.dir)
        self.windows = os.path.join(self.dir, "windows.txt")
        self.proc = os.path.join(self.dir, "proc")
        os.makedirs(self.proc)

    def precheck(self, windows_lines, uptime="600.25", load="0.10"):
        with open(os.path.join(self.proc, "uptime"), "w") as f:
            f.write(f"{uptime} 4000.00\n")
        with open(os.path.join(self.proc, "loadavg"), "w") as f:
            f.write(f"{load} 0.20 0.30 1/228 374\n")
        if windows_lines is not None:
            with open(self.windows, "w", newline="\r\n") as f:  # precheck.ps1 writes CRLF
                f.write("\n".join(windows_lines) + "\n")
        script = os.path.join(ROOT, "scripts", "precheck.sh")
        env = dict(os.environ, PRECHECK_PROC=self.proc)
        p = subprocess.run(["bash", script, self.dir, self.windows], env=env, capture_output=True, text=True, check=False)
        with open(os.path.join(self.dir, "precheck.txt")) as f:
            return p.returncode, f.read().split("# precheck ")[-1]

    def utc(self, seconds_ago):
        out = subprocess.run(["date", "-u", "-d", f"{-seconds_ago:+d} seconds", "+%FT%TZ"], capture_output=True, text=True, check=True)
        return out.stdout.strip()

    def test_a_windows_result_written_after_the_check_fails(self):
        status, record = self.precheck([f"utc: {self.utc(-60)}", "result: PASS"])
        self.assertEqual(status, 1)
        self.assertRegex(record, r"windows: written (59|60) s after this check\n")
        self.assertIn("\nresult: FAIL\n", record)

    def test_a_windows_result_must_be_recent_and_pass(self):
        status, record = self.precheck(None)
        self.assertEqual(status, 1)
        self.assertIn("windows: missing\n", record)
        status, record = self.precheck([f"utc: {self.utc(200)}", "result: PASS"])
        self.assertEqual(status, 1)
        self.assertRegex(record, r"windows: written 20\d s ago, more than 180 s\n")
        status, record = self.precheck([f"utc: {self.utc(10)}", "result: FAIL"])
        self.assertEqual(status, 1)
        self.assertIn("windows: FAIL", record)
        self.assertIn("result: FAIL\n## processes\n", record)
        status, record = self.precheck([f"utc: {self.utc(10)}", "result: PASS"])
        self.assertIn("windows: PASS, written 1", record)
        self.assertIn("wsl uptime: 600 s (pass at 300 or more)\n", record)
        self.assertIn("wsl load average 1 min: 0.10 (10 hundredths; pass below 50)\n", record)
        self.assertEqual(status, 0)
        self.assertIn("\nresult: PASS\n", record)
        with open(os.path.join(self.dir, "precheck.txt")) as f:
            self.assertEqual(f.read().count("# precheck "), 4)

    def test_wsl_must_be_up_for_300_s_and_its_load_average_below_one_half(self):
        windows = [f"utc: {self.utc(10)}", "result: PASS"]
        status, record = self.precheck(windows, uptime="299.99", load="0.00")
        self.assertEqual(status, 1)
        self.assertIn("wsl uptime: 299 s (pass at 300 or more)\n", record)
        self.assertIn("\nresult: FAIL\n", record)
        self.assertEqual(self.precheck(windows, uptime="300.00")[0], 0)
        status, record = self.precheck(windows, load="0.50")
        self.assertEqual(status, 1)
        self.assertIn("(50 hundredths; pass below 50)", record)
        self.assertEqual(self.precheck(windows, load="0.49")[0], 0)


if __name__ == "__main__":
    unittest.main()
