"""Tests of comparison/slot.py on synthetic runs: rotation, repeats, validity, medians and ranges.

Run: python3 -m unittest discover -s comparison -p 'test_*.py'
"""

import importlib.util
import json
import os
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("slot", os.path.join(HERE, "slot.py"))
slot = importlib.util.module_from_spec(spec)
spec.loader.exec_module(slot)

CHECK = {"messages": 100, "stream_bytes": 1000, "file": "x/20191230.BX_ITCH_50.gz",
         "r_a": {"digests": [{"event": "O", "digest": "cbf29ce484222325"}]}}
SLOT = {"cpu": 2, "busy_check": True, "commit": "abc", "arena_touch_mib": 8, "memory_bytes": 32_000_000_000}
DIGESTS = [{"event": "O", "digest": "cbf29ce484222325"}]


def harness_run(messages=100, rate=1000, pinned=(2,), busy=0, run_ns=10**9):
    return {
        "messages": messages,
        "ns": run_ns,
        "messages_per_second": rate,
        "vcpus": {"pinned": list(pinned), "other_busy_ticks": busy, "ticks_per_second": 100, "run_ns": run_ns},
    }


def book_run(hz_after=1_000_000_000, commit="abc", clean=True, digests=None, touch=8 << 20):
    run = harness_run()
    run.update(
        digests=DIGESTS if digests is None else digests,
        memory={"arena_touch_bytes": touch},
        mode="book",
        levels="sorted",
        cycles=5,
        build={"commit": commit, "clean": clean},
        timer={"hz_before": 1_000_000_000, "hz_after": hz_after},
    )
    return run


class Schedule(unittest.TestCase):
    def test_rotation(self):
        lines = slot.schedule(["a", "b", "c"])
        by_round = {}
        for r, e in lines:
            by_round.setdefault(r, []).append(e)
        self.assertEqual(by_round[0], ["a", "b", "c"])
        self.assertEqual(by_round[1], ["a", "b", "c"])
        self.assertEqual(by_round[2], ["b", "c", "a"])
        self.assertEqual(by_round[3], ["c", "a", "b"])
        self.assertEqual(by_round[10], ["a", "b", "c"])
        self.assertEqual(len(lines), 33)

    def test_every_entry_starts_a_round_of_eight(self):
        lines = slot.schedule(slot.ENTRIES)
        firsts = [lines[r * 8][1] for r in range(1, 9)]
        self.assertEqual(firsts, slot.ENTRIES)


class Rounds(unittest.TestCase):
    def run_with(self, fail):
        calls = []

        def attempt_once(rnd, entry, attempt):
            calls.append((rnd, entry, attempt))
            return fail(rnd, entry, attempt)

        skipped = slot.run_rounds(["a", "b", "c"], attempt_once)
        return calls, skipped

    def test_repeat_at_end_of_round_at_most_twice_per_slot(self):
        calls, _ = self.run_with(lambda r, e, a: "bad" if e == "b" and r in (1, 2) else None)
        round1 = [c for c in calls if c[0] == 1]
        self.assertEqual(round1, [(1, "a", 1), (1, "b", 1), (1, "c", 1), (1, "b", 2), (1, "b", 3)])
        round2 = [c for c in calls if c[0] == 2]
        self.assertEqual(round2, [(2, "b", 1), (2, "c", 1), (2, "a", 1)])

    def test_valid_repeat_stops_repeating(self):
        calls, _ = self.run_with(lambda r, e, a: "bad" if e == "c" and r == 3 and a == 1 else None)
        self.assertEqual([c for c in calls if c[0] == 3], [(3, "c", 1), (3, "a", 1), (3, "b", 1), (3, "c", 2)])

    def test_warm_up_not_repeated(self):
        calls, _ = self.run_with(lambda r, e, a: "bad" if r == 0 else None)
        self.assertEqual([c for c in calls if c[0] == 0], [(0, "a", 1), (0, "b", 1), (0, "c", 1)])

    def test_capacity_in_warm_up_skips_rounds(self):
        calls, skipped = self.run_with(lambda r, e, a: "capacity: x" if e == "b" else None)
        self.assertEqual(skipped, {"b"})
        self.assertEqual([c for c in calls if c[1] == "b"], [(0, "b", 1)])
        self.assertEqual(len(calls), 3 + 10 * 2)


class Validity(unittest.TestCase):
    def reason(self, run, entry="groovg", exit_code=0, peak=1, slot_rules=SLOT):
        return slot.invalid_reason(entry, run, exit_code, peak, CHECK, slot_rules)

    def test_valid(self):
        self.assertIsNone(self.reason(harness_run()))
        self.assertIsNone(self.reason(book_run(), entry="itchl3-book"))

    def test_exit_and_capacity(self):
        self.assertIn("exit status 1", self.reason(harness_run(), exit_code=1))
        self.assertEqual(self.reason(None, exit_code=-9),
                         "killed by signal 9, as the kernel kills a run over the machine's 32 GB")
        self.assertEqual(self.reason(None, exit_code=-15), "killed by signal 15")
        self.assertEqual(self.reason({"capacity": "order reference"}, exit_code=4), "capacity: order reference")

    def test_count(self):
        self.assertIn("99 messages", self.reason(harness_run(messages=99)))

    def test_pinned(self):
        self.assertIn("not pinned", self.reason(harness_run(pinned=(1, 2))))

    def test_busy_over_five_percent(self):
        # 6 ticks of 1/100 s is 60 ms of a 1 s run: 6%.
        self.assertIn("busy", self.reason(harness_run(busy=6)))
        self.assertIsNone(self.reason(harness_run(busy=5)))
        self.assertIsNone(self.reason(harness_run(busy=6), slot_rules=dict(SLOT, busy_check=False)))

    def test_peak_memory_recorded(self):
        self.assertIn("peak memory", self.reason(harness_run(), peak=0))

    def test_book_mode_timer_and_build(self):
        self.assertIn("calibrations", self.reason(book_run(hz_after=1_001_100_000), entry="itchl3-book"))
        self.assertIsNone(self.reason(book_run(hz_after=1_001_000_000), entry="itchl3-book"))
        self.assertIn("build", self.reason(book_run(clean=False), entry="itchl3-book"))
        self.assertIn("build", self.reason(book_run(commit="def"), entry="itchl3-book"))
        self.assertIn("digests", self.reason(book_run(digests=[]), entry="itchl3-book"))
        self.assertIn("arena", self.reason(book_run(touch=64 << 20), entry="itchl3-book"))

    def test_no_time(self):
        self.assertEqual(self.reason(harness_run(run_ns=0)), "no time measured")


class Summary(unittest.TestCase):
    def test_figures_and_not_run(self):
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "runs"))
            info = dict(SLOT, file="/data/20191230.BX_ITCH_50.gz", entries=["a", "b", "c"], missing={"x": "no program"})
            with open(os.path.join(d, "slot.json"), "w") as f:
                json.dump(info, f)
            lines = []

            def add(rnd, entry, run, exit_code=0, attempt=1):
                name = f"runs/r{rnd:02d}-{entry}-{attempt}.json"
                with open(os.path.join(d, name), "w") as f:
                    json.dump(run, f)
                lines.append({"round": rnd, "entry": entry, "attempt": attempt, "file": name, "exit": exit_code,
                              "peak_resident": 1000 + rnd})

            for r in range(11):
                add(r, "a", harness_run(rate=100 * r))
                # b: rounds 1 to 3 invalid, a repeat of round 2 valid: 8 valid rounds.
                add(r, "b", harness_run(rate=5000 + r, messages=99 if r in (1, 2, 3) else 100))
                # c: three invalid rounds, no figures.
                add(r, "c", harness_run(rate=7, messages=99 if r in (1, 2, 3) else 100))
            add(2, "b", harness_run(rate=6000), attempt=2)
            add(0, "d", {"capacity": "too big"}, exit_code=4)
            info["entries"].append("d")
            with open(os.path.join(d, "slot.json"), "w") as f:
                json.dump(info, f)
            with open(os.path.join(d, "runs.jsonl"), "w") as f:
                f.writelines(json.dumps(line) + "\n" for line in lines)

            out = slot.summarise(d, CHECK)
            a, b, c = (out["entries"][k] for k in "abc")
            # a: rates 100 to 1000 over rounds 1 to 10, median of an even count rounded down.
            self.assertEqual(a["messages_per_second"], {"median": 550, "min": 100, "max": 1000})
            self.assertEqual(a["peak_resident"], {"median": 1005, "min": 1001, "max": 1010})
            self.assertEqual(b["valid_rounds"], 8)
            self.assertTrue(b["figures"])
            self.assertEqual(b["messages_per_second"]["max"], 6000)
            self.assertFalse(c["figures"])
            self.assertEqual(c["not_run"], "7 valid rounds of 10: 99 messages, correctness run 100")
            self.assertEqual(out["entries"]["d"]["not_run"], "capacity: too big")
            self.assertEqual(out["entries"]["x"]["not_run"], "no program")
            self.assertEqual(out["differences"], [])  # a and b are not ENTRIES names

    def test_slot_without_runs(self):
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "runs"))
            with open(os.path.join(d, "slot.json"), "w") as f:
                json.dump(dict(SLOT, file="/data/x.gz", entries=["groovg"], missing={}), f)
            out = slot.summarise(d, CHECK)
            self.assertEqual(out["runs"], 0)
            self.assertEqual(out["entries"]["groovg"]["not_run"], "0 valid rounds of 10")

    def test_differences_need_disjoint_ranges(self):
        f = slot.BS.figure
        self.assertFalse(slot.BS.overlap(f([1, 2, 3]), f([4, 5])))
        self.assertTrue(slot.BS.overlap(f([1, 2, 4]), f([4, 5])))


if __name__ == "__main__":
    unittest.main()
