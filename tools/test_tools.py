"""Tests of tools/compare.py and tools/meatpy_dump.py on synthetic rows; MeatPy is not needed.

Run: python3 -m unittest discover -s tools
"""

import io
import json
import os
import re
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import compare
import meatpy_dump

EMPTY = [""] * 20
# The decompressed streams' sizes, as kDecompressedDays in include/itchl3/guard.hpp gives them, and
# the refusal of each.
STREAMS = {"12302019.NASDAQ_ITCH50": (8_251_407_909, "is the final file"),
           "01302020.NASDAQ_ITCH50": (12_952_050_754, "is a held-out file of 2020-01-30"),
           "20200130.BX_ITCH_50": (1_580_822_891, "is a held-out file of 2020-01-30"),
           "S112825-v50.txt": (11_269_366_583, "is the held-out file of 2025-11-28")}


def levels(bid=None, ask=None):
    """Level 1 only: (price, shares) per side; prices with four implied decimals."""
    row = list(EMPTY)
    if bid:
        row[0:2] = [str(bid[0]), str(bid[1])]
    if ask:
        row[2:4] = [str(ask[0]), str(ask[1])]
    return row


def m_levels(row):
    """martinobdl/ITCH's text for the same levels."""
    return [compare.martinobdl_price(int(v)) if v and i % 2 == 0 else v for i, v in enumerate(row)]


class Files:
    """One symbol's rows from the three implementations, written as the tools write them."""

    def __init__(self, tmp, symbol="S1"):
        self.tmp, self.symbol = tmp, symbol
        self.ours, self.m, self.p = [], [], []

    def row(self, key, ours, m=None, p=None, flag="0", a1="0"):
        ts, mtype, ref = key
        self.ours.append([ts, mtype, ref, flag, a1] + ours)
        self.m.append(([ts, compare.MARTINOBDL_TYPE[mtype], ref], m_levels(ours if m is None else m)))
        self.p.append([ts, mtype, ref] + (ours if p is None else p))
        return self

    def write(self):
        d = {k: os.path.join(self.tmp, k) for k in ("ours", "martinobdl", "meatpy")}
        for path in d.values():
            os.makedirs(path, exist_ok=True)
        with open(os.path.join(d["ours"], self.symbol + ".csv"), "w") as f:
            f.write("header\n" + "".join(",".join(r) + "\n" for r in self.ours))
        with open(os.path.join(d["meatpy"], self.symbol + ".csv"), "w") as f:
            f.write("header\n" + "".join(",".join(r) + "\n" for r in self.p))
        book = os.path.join(d["martinobdl"], f"raw_{self.symbol}_book_5.csv")
        msg = os.path.join(d["martinobdl"], f"raw_{self.symbol}_message.csv")
        with open(book, "w") as fb, open(msg, "w") as fm:
            fb.write("header\n")
            fm.write("header\n")
            for key, lv in self.m:
                fb.write(",".join([key[0]] + lv) + "\n")
                fm.write(",".join(key + ["0", "", "", "", "", "", "", "", ""]) + "\n")
        with open(os.path.join(d["martinobdl"], "martinobdl-runs.jsonl"), "w") as f:
            f.write(json.dumps({"symbol": self.symbol, "exit_status": 0, "seconds": 1}) + "\n")
        with open(os.path.join(d["meatpy"], "meatpy-runs.jsonl"), "w") as f:
            f.write(json.dumps({"symbol": self.symbol, "completed": True, "rows": len(self.p),
                                "exceptions": {}, "seconds": 1}) + "\n")
        return argparse_like(**d)


class argparse_like:
    def __init__(self, **kw):
        self.__dict__.update(kw)


def check_json(crossed=0, k4=0, a1=0, symbol="S1"):
    return {"completed": True, "completeness": "met",
            "r_a": {"a1_failures_total": a1, "e_messages": {"k4_if_not_k3": k4},
                    "by_symbol": [{"symbol": symbol, "crossed_or_locked_pending_r_b": crossed}]}}


class Compare(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()

    def tearDown(self):
        self.dir.cleanup()

    def run_symbol(self, files):
        args = files.write()
        runs_m = compare.read_runs(os.path.join(args.martinobdl, "martinobdl-runs.jsonl"))
        runs_p = compare.read_runs(os.path.join(args.meatpy, "meatpy-runs.jsonl"))
        details = []
        return compare.compare_symbol("S1", args, runs_m["S1"], runs_p["S1"], details)

    def test_rows_that_agree_with_both_references_are_met(self):
        f = Files(self.dir.name)
        f.row(("1", "A", "7"), levels(bid=(1_000_000, 100)))
        f.row(("2", "F", "8"), levels(bid=(1_000_000, 100), ask=(1_010_000, 5)))
        f.row(("3", "X", "8"), levels(bid=(1_000_000, 100), ask=(1_010_000, 4)))
        f.row(("4", "U", "9"), levels(bid=(1_000_000, 100), ask=(1_020_000, 4)))
        s = self.run_symbol(f)
        self.assertEqual((s["rows"], s["agree"], s["r1"], s["status"]), (4, 4, 0, "met"))

    def test_martinobdl_compares_six_significant_digits(self):
        f = Files(self.dir.name)
        # 12,345.6789 prints as 12345.7: a high-priced row agrees within six digits.
        ours = levels(bid=(123_456_789, 1))
        f.row(("1", "A", "7"), ours, m=levels(bid=(123_457_000, 1)))
        s = self.run_symbol(f)
        self.assertEqual((s["agree"], s["high_priced"]["agree"]), (1, 1))

    def test_a_row_that_agrees_with_one_reference_is_an_unexplained_r2(self):
        f = Files(self.dir.name)
        f.row(("1", "A", "7"), levels(bid=(1_000_000, 100)), p=levels(bid=(1_000_000, 99)))
        s = self.run_symbol(f)
        self.assertEqual(s["r2_unexplained"], {"martinobdl": 0, "meatpy": 1})
        self.assertEqual(s["status"], "not met")

    def test_a_row_that_agrees_with_neither_is_r1(self):
        f = Files(self.dir.name)
        other = levels(bid=(1_000_000, 99))
        f.row(("1", "A", "7"), levels(bid=(1_000_000, 100)), m=other, p=other)
        s = self.run_symbol(f)
        self.assertEqual((s["r1"], s["status"]), (1, "not met"))

    def test_a_missing_level_is_not_a_zero(self):
        f = Files(self.dir.name)
        f.row(("1", "A", "7"), levels(bid=(1_000_000, 100)),
              m=levels(bid=(1_000_000, 100), ask=(0, 0)))
        s = self.run_symbol(f)
        self.assertEqual(s["r2_unexplained"]["martinobdl"], 1)

    def test_alignment_stops_at_the_first_different_key(self):
        f = Files(self.dir.name)
        f.row(("1", "A", "7"), levels(bid=(1_000_000, 100)))
        f.row(("2", "D", "7"), EMPTY)
        f.p[1][2] = "8"
        s = self.run_symbol(f)
        self.assertEqual(s["alignment_mismatch"], {"row": 2, "references": ["meatpy"]})
        self.assertEqual((s["rows"], s["status"]), (1, "not met"))

    def test_a_row_of_a_failed_a1_message_is_unpaired_for_a_reference_without_it(self):
        f = Files(self.dir.name)
        book = levels(bid=(1_000_000, 100))
        f.row(("1", "A", "7"), book)
        f.row(("2", "E", "9"), book, a1="1")  # unknown reference: neither reference has a row
        f.m.pop()
        f.p.pop()
        f.row(("3", "X", "7"), book, a1="1")  # MeatPy still has the reference: it has a row
        f.m.pop()
        f.row(("4", "E", "8"), book, a1="2")  # another symbol's order
        f.m.pop()
        f.row(("5", "A", "10"), levels(bid=(1_000_000, 100), ask=(1_010_000, 5)))
        s = self.run_symbol(f)
        self.assertEqual((s["rows"], s["agree"], s["r1"], s["status"]), (5, 2, 0, "met"))
        self.assertEqual(s["unpaired"], {"martinobdl": 3, "meatpy": 1})
        self.assertIsNone(s["alignment_mismatch"])

    def test_a_flagged_row_that_a_reference_has_is_compared(self):
        f = Files(self.dir.name)
        f.row(("1", "A", "7"), levels(bid=(1_000_000, 100)))
        f.row(("2", "X", "7"), levels(bid=(1_000_000, 100)), a1="1",
              p=levels(bid=(1_000_000, 90)))
        s = self.run_symbol(f)
        self.assertEqual(s["unpaired"], {"martinobdl": 0, "meatpy": 0})
        self.assertEqual((s["r2_unexplained"]["meatpy"], s["status"]), (1, "not met"))

    def test_an_unpaired_row_that_disagrees_with_the_other_reference_is_r1(self):
        f = Files(self.dir.name)
        f.row(("1", "A", "7"), levels(bid=(1_000_000, 100)))
        f.row(("2", "X", "7"), levels(bid=(1_000_000, 100)), a1="1",
              p=levels(bid=(1_000_000, 90)))
        f.m.pop()
        s = self.run_symbol(f)
        self.assertEqual((s["r1"], s["unpaired"]["martinobdl"], s["status"]), (1, 0, "not met"))

    def test_a_row_missing_from_a_reference_stops_unless_flagged_kind_1_or_2(self):
        for a1 in ("0", "3", "4"):
            f = Files(os.path.join(self.dir.name, a1))
            f.row(("1", "A", "7"), levels(bid=(1_000_000, 100)))
            f.row(("2", "X", "7"), levels(bid=(1_000_000, 100)), a1=a1)
            f.m.pop()
            f.row(("3", "D", "7"), EMPTY)
            s = self.run_symbol(f)
            self.assertEqual(s["alignment_mismatch"], {"row": 2, "references": ["martinobdl"]})
            self.assertEqual((s["rows"], s["status"]), (1, "not met"))

    def test_a_reference_row_this_book_lacks_stops_the_symbol(self):
        # The symbol whose order a message of another symbol named: martinobdl/ITCH has a row.
        f = Files(self.dir.name)
        f.row(("1", "A", "7"), levels(bid=(1_000_000, 100)))
        f.row(("2", "E", "7"), levels(bid=(1_000_000, 90)))
        f.row(("3", "A", "8"), levels(bid=(1_000_000, 90), ask=(1_010_000, 5)))
        del f.ours[1]
        del f.p[1]
        s = self.run_symbol(f)
        self.assertEqual(s["alignment_mismatch"], {"row": 2, "references": ["martinobdl"]})

    def test_rows_a_reference_has_after_this_books_last_stop_the_symbol(self):
        f = Files(self.dir.name)
        f.row(("1", "A", "7"), levels(bid=(1_000_000, 100)))
        f.row(("2", "D", "7"), EMPTY)
        del f.ours[1]
        del f.m[1]
        s = self.run_symbol(f)
        self.assertEqual(s["alignment_mismatch"], {"row": 2, "references": ["meatpy"]})
        self.assertEqual((s["rows"], s["status"]), (1, "not met"))

    def test_k3_reads_each_references_last_paired_row(self):
        f = Files(self.dir.name)
        crossed = levels(bid=(1_000_000, 100), ask=(990_000, 100))
        f.row(("1", "A", "1"), levels(bid=(1_000_000, 100)))
        f.row(("2", "A", "2"), crossed)
        f.row(("3", "D", "9"), crossed, a1="1")  # unpaired for both
        f.m.pop()
        f.p.pop()
        f.row(("4", "E", "1"), crossed, flag="1")
        s = self.run_symbol(f)
        self.assertEqual((s["k3_candidates"], s["k3"]), (1, 1))

    def test_martinobdl_p_rows_are_dropped(self):
        f = Files(self.dir.name)
        f.row(("1", "A", "7"), levels(bid=(1_000_000, 100)))
        f.m.insert(1, (["2", "P", "0"], levels(bid=(1_000_000, 100))))
        f.row(("3", "E", "7"), levels(bid=(1_000_000, 60)))
        s = self.run_symbol(f)
        self.assertEqual((s["rows"], s["agree"]), (2, 2))

    def test_k3_needs_both_references_crossed_on_the_previous_row(self):
        f = Files(self.dir.name)
        crossed = levels(bid=(1_000_000, 100), ask=(990_000, 100))
        f.row(("1", "A", "1"), levels(bid=(1_000_000, 100)))
        f.row(("2", "A", "2"), crossed)
        f.row(("3", "E", "1"), crossed, flag="1")
        s = self.run_symbol(f)
        self.assertEqual((s["k3_candidates"], s["k3"]), (1, 1))
        self.assertEqual(compare.classify_r_a(check_json(crossed=1), [s])["k4"], 0)

    def test_k3_fails_when_one_reference_is_not_crossed(self):
        f = Files(self.dir.name)
        crossed = levels(bid=(1_000_000, 100), ask=(990_000, 100))
        f.row(("1", "A", "1"), levels(bid=(1_000_000, 100)))
        f.row(("2", "A", "2"), crossed, p=levels(bid=(1_000_000, 100)))
        f.row(("3", "E", "1"), crossed, flag="1")
        s = self.run_symbol(f)
        self.assertEqual(s["k3"], 0)
        ra = compare.classify_r_a(check_json(crossed=1), [s])
        self.assertEqual((ra["k3"], ra["k4"], ra["status"]), (0, 1, "not met"))

    def test_k3_confirmed_before_an_alignment_mismatch_is_k4(self):
        f = Files(self.dir.name)
        crossed = levels(bid=(1_000_000, 100), ask=(990_000, 100))
        f.row(("1", "A", "1"), levels(bid=(1_000_000, 100)))
        f.row(("2", "A", "2"), crossed)
        f.row(("3", "E", "1"), crossed, flag="1")
        f.row(("4", "D", "2"), levels(bid=(1_000_000, 100)))
        f.p[3][2] = "9"
        s = self.run_symbol(f)
        self.assertEqual((s["k3"], s["alignment_mismatch"]["row"]), (1, 4))
        ra = compare.classify_r_a(check_json(crossed=1), [s])
        self.assertEqual((ra["k3"], ra["k4"]), (0, 1))

    def test_k3_needs_a_reference_row_before_the_message(self):
        f = Files(self.dir.name)
        crossed = levels(bid=(1_000_000, 100), ask=(990_000, 100))
        f.row(("1", "E", "1"), crossed, flag="1")
        s = self.run_symbol(f)
        self.assertEqual((s["k3_candidates"], s["k3"]), (1, 0))
        ra = compare.classify_r_a(check_json(crossed=1), [s])
        self.assertEqual((ra["k3"], ra["k4"]), (0, 1))

    def test_crossed_failures_outside_r_b_are_k4(self):
        ra = compare.classify_r_a(check_json(crossed=2, symbol="OTHER"), [])
        self.assertEqual((ra["k4"], ra["status"]), (2, "not met"))

    def test_a_reference_without_rows_is_not_run(self):
        f = Files(self.dir.name)
        f.row(("1", "A", "7"), levels(bid=(1_000_000, 100)))
        f.p = []
        s = self.run_symbol(f)
        self.assertEqual(s["status"], "not run")

    def test_book_and_message_rows_of_martinobdl_must_share_a_time(self):
        f = Files(self.dir.name)
        f.row(("1", "A", "7"), levels(bid=(1_000_000, 100)))
        args = f.write()
        book = compare.one(os.path.join(args.martinobdl, "*_book_5.csv"))
        with open(book, "w") as out:
            out.write("header\n2," + ",".join(m_levels(levels(bid=(1_000_000, 100)))) + "\n")
        with self.assertRaises(ValueError):
            list(compare.martinobdl_rows(book, compare.one(os.path.join(args.martinobdl,
                                                                         "*_message.csv"))))

    def test_without_completeness_every_symbol_is_not_run(self):
        f = Files(self.dir.name)
        f.row(("1", "A", "7"), levels(bid=(1_000_000, 100)))
        args = f.write()
        check = check_json()
        check["completeness"] = "not met"
        paths = {}
        for name, data in (("check", check), ("dump", {"completed": True})):
            paths[name] = os.path.join(self.dir.name, name + ".json")
            with open(paths[name], "w") as out:
                json.dump(data, out)
        with open(os.path.join(args.meatpy, "meatpy-runs.jsonl")) as src:
            runs = src.read()
        with open(os.path.join(args.meatpy, "meatpy-runs.jsonl"), "w") as out:
            out.write(json.dumps({"pass": 1, "message_bytes": 9, "stream_bytes": 9}) + "\n" + runs)
        summary = os.path.join(self.dir.name, "summary.json")
        argv = ["compare.py", "--check", paths["check"], "--dump", paths["dump"], "--ours",
                args.ours, "--martinobdl", args.martinobdl, "--meatpy", args.meatpy, "--out",
                summary, "S1"]
        saved = sys.argv
        try:
            sys.argv = argv
            compare.main()
        finally:
            sys.argv = saved
        with open(summary) as src:
            result = json.load(src)
        self.assertEqual((result["r_b"], result["r_a"]["status"]), ("not run", "not run"))
        self.assertIn("completeness", result["symbols"][0]["reason"])

    def test_r_b_status_combines_symbols(self):
        self.assertEqual(compare.r_b_status([{"status": "met"}, {"status": "not run"}]), "not run")
        self.assertEqual(compare.r_b_status([{"status": "not run"}, {"status": "not met"}]),
                         "not met")


class CopyWithoutO(unittest.TestCase):
    """The message counts of the references on the copy `itchl3 inflate --drop O` wrote."""

    def counts(self, meatpy=24, processed=25, check=None, report=None):
        """27 messages and an end frame, 3 of them frames of type O, unless given otherwise."""
        runs = {"S1": {"symbol": "S1", "exit_status": 0, "processed": processed}}
        return compare.copy_without_o(
            check or {"messages": 27, "checks": {"C4": {"end_frames": 1}}},
            report or {"frames": 28, "dropped_o": 3}, {"messages": meatpy}, runs, ["S1"])

    def test_each_reference_read_the_messages_less_the_frames_left_out(self):
        counts, reasons, by_symbol = self.counts()
        self.assertEqual((reasons, by_symbol), ([], {}))
        self.assertEqual(counts, {"dropped_o": 3, "expected_messages": 24, "meatpy_messages": 24,
                                  "martinobdl_messages": {"S1": 24}})

    def test_martinobdl_prints_one_more_than_it_read(self):
        # It exits with status 0 where a type it does not know stopped it; only the count shows it.
        _, reasons, by_symbol = self.counts(processed=12)
        self.assertEqual(reasons, [])
        self.assertEqual(by_symbol, {"S1": ["martinobdl/ITCH read 11 messages, not 24"]})
        _, _, by_symbol = self.counts(processed=24)
        self.assertEqual(by_symbol, {"S1": ["martinobdl/ITCH read 23 messages, not 24"]})
        _, _, by_symbol = self.counts(processed=None)
        self.assertEqual(by_symbol, {"S1": ["martinobdl/ITCH read None messages, not 24"]})

    def test_a_meatpy_count_that_differs_compares_no_symbol(self):
        _, reasons, _ = self.counts(meatpy=27)
        self.assertEqual(reasons, ["MeatPy read 27 messages, not 24"])

    def test_the_copy_must_come_from_the_file_check_read(self):
        _, reasons, _ = self.counts(report={"frames": 27, "dropped_o": 3})
        self.assertEqual(reasons, ["the copy without O was not written from the file check read"])
        _, reasons, _ = self.counts(check={"messages": 27, "checks": {"C4": {"status": "not run"}}})
        self.assertEqual(reasons, ["the copy without O was not written from the file check read"])

    def test_the_frames_left_out_are_those_check_counts_of_type_o(self):
        check = {"messages": 27, "checks": {"C4": {"end_frames": 1}}, "messages_by_type": {"O": 3}}
        self.assertEqual(self.counts(check=check)[1], [])
        check["messages_by_type"]["O"] = 2
        self.assertEqual(self.counts(check=check)[1],
                         ["the copy leaves out 3 frames, check counts 2 of type O"])

    def test_without_the_line_of_inflate_no_symbol_is_compared(self):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "inflate-drop.json")
            self.assertIsNone(compare.load_drop_report(path))
            for text in ("", "[1]", '{"frames": 28}'):  # what a failed `inflate` can leave
                with open(path, "w") as f:
                    f.write(text)
                self.assertIsNone(compare.load_drop_report(path), text)
            with open(path, "w") as f:
                f.write('{"frames": 28, "dropped_o": 3}\n')
            self.assertEqual(compare.load_drop_report(path), {"frames": 28, "dropped_o": 3})
        counts, reasons, by_symbol = compare.copy_without_o({"messages": 27}, None, None, {}, ["S1"])
        self.assertEqual((counts, reasons, by_symbol),
                         (None, ["itchl3 inflate did not write the copy without O"], {}))


class MeatpyDump(unittest.TestCase):
    def test_the_final_file_fingerprint_matches_the_guard(self):
        root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        with open(os.path.join(root, "include", "itchl3", "guard.hpp")) as f:
            m = re.search(r"kFinalFile\{([0-9']+), (std::nullopt|\"([0-9a-f]{64})\")\}", f.read())
        self.assertIsNotNone(m)
        self.assertEqual(int(m.group(1).replace("'", "")), meatpy_dump.FINAL_SIZE)
        self.assertEqual(m.group(3), meatpy_dump.FINAL_FIRST_MIB_SHA256)

    def guard_list(self, name):
        """The entries of one list of held-out files in include/itchl3/guard.hpp."""
        root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        with open(os.path.join(root, "include", "itchl3", "guard.hpp")) as f:
            m = re.search(name + r"\{(.*?)\};", f.read(), re.DOTALL)
        self.assertIsNotNone(m)
        return re.findall(r'\{"([^"]+)", \{([0-9\x27]+), (?:std::nullopt|"([0-9a-f]{64})")\}\}', m.group(1))

    def test_the_held_out_files_match_the_guard(self):
        found = self.guard_list("kHeldOutFiles")
        self.assertEqual({name: int(size.replace("'", "")) for name, size, _ in found},
                         meatpy_dump.HELD_OUT)
        self.assertEqual({name: h or None for name, _, h in found}, meatpy_dump.HELD_OUT_FIRST_MIB_SHA256)

    def test_the_held_out_file_of_v3_matches_the_guard(self):
        found = self.guard_list("kHeldOutV3Files")
        self.assertEqual({name: int(size.replace("'", "")) for name, size, _ in found},
                         meatpy_dump.HELD_OUT_V3)
        self.assertEqual([h for _, _, h in found], [""])  # known by name and size only

    def test_the_guard_refuses_the_held_out_file_of_v3_before_the_tag_protocol_v3(self):
        with tempfile.TemporaryDirectory() as d:
            named = os.path.join(d, "S112825-v50.txt.gz")
            other = os.path.join(d, "x.gz")
            for path in (named, other):
                with open(path, "wb") as f:
                    f.write(b"\x1f\x8b" + bytes(100))
            saved = (meatpy_dump.build_state, meatpy_dump.v2_tagged, meatpy_dump.v3_tagged,
                     dict(meatpy_dump.HELD_OUT_V3))
            try:
                meatpy_dump.build_state = lambda *apart: ("abc", True, True)
                meatpy_dump.v2_tagged = lambda: True  # the tag protocol-v2 does not open it
                meatpy_dump.v3_tagged = lambda: False
                with self.assertRaises(meatpy_dump.GuardRefusal):
                    meatpy_dump.enforce_guard(named)
                self.assertFalse(meatpy_dump.enforce_guard(other))
                meatpy_dump.HELD_OUT_V3["y.gz"] = 102  # the size of other
                with self.assertRaises(meatpy_dump.GuardRefusal):
                    meatpy_dump.enforce_guard(other)
                meatpy_dump.v3_tagged = lambda: True
                meatpy_dump.build_state = lambda *apart: ("abc", True, False)
                with self.assertRaises(meatpy_dump.GuardRefusal):
                    meatpy_dump.enforce_guard(named)
                asked = []
                meatpy_dump.build_state = lambda *apart: asked.append(apart) or ("abc", True, True)
                self.assertFalse(meatpy_dump.enforce_guard(named))
                self.assertEqual(asked, [(os.path.join("bench-results", "held-out-v3", "runs.jsonl"),)])
                self.assertTrue(meatpy_dump.is_held_out_v3(named))
            finally:
                meatpy_dump.build_state, meatpy_dump.v2_tagged, meatpy_dump.v3_tagged = saved[:3]
                meatpy_dump.HELD_OUT_V3.clear()
                meatpy_dump.HELD_OUT_V3.update(saved[3])

    def test_one_path_may_differ_from_the_commit_in_a_clean_tree(self):
        log = os.path.join("bench-results", "held-out-v3", "runs.jsonl")
        with tempfile.TemporaryDirectory() as d:
            def git(*args):
                subprocess.run(["git", "-C", d, *args], check=True, capture_output=True)
            git("init", "--quiet")
            with open(os.path.join(d, "a.txt"), "w") as f:
                f.write("a\n")
            git("add", ".")
            git("-c", "user.name=test", "-c", "user.email=test@example.invalid",
                "-c", "commit.gpgsign=false", "commit", "--quiet", "-m", "a")
            with mock.patch.object(meatpy_dump, "REPO", d):
                self.assertTrue(meatpy_dump.build_state()[2])
                os.makedirs(os.path.join(d, os.path.dirname(log)))
                with open(os.path.join(d, log), "w") as f:
                    f.write("{}\n")
                self.assertFalse(meatpy_dump.build_state()[2])
                self.assertTrue(meatpy_dump.build_state(log)[2])
                with open(os.path.join(d, os.path.dirname(log), "other.jsonl"), "w") as f:
                    f.write("{}\n")
                self.assertFalse(meatpy_dump.build_state(log)[2])
                os.remove(os.path.join(d, os.path.dirname(log), "other.jsonl"))
                with open(os.path.join(d, "a.txt"), "w") as f:
                    f.write("b\n")
                self.assertFalse(meatpy_dump.build_state(log)[2])

    def test_a_held_out_file_is_known_by_its_first_mib_and_logged_apart(self):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "x.gz")
            with open(path, "wb") as f:
                f.write(b"\x1f\x8b" + bytes(100))
            self.assertFalse(meatpy_dump.is_held_out(path))
            with mock.patch.dict(meatpy_dump.HELD_OUT_FIRST_MIB_SHA256, {"y.gz": meatpy_dump.sha256_file(path)}):
                self.assertTrue(meatpy_dump.is_held_out(path))
            log = os.path.join(d, "held-out", "runs.jsonl")
            meatpy_dump.RunLog(["tools/meatpy_dump.py", path], log).finish(0, [path])
            with open(log) as f:
                lines = [json.loads(line) for line in f]
            self.assertEqual([r["event"] for r in lines], ["start", "end"])
            self.assertEqual(lines[1]["outputs"], [{"path": path, "sha256": meatpy_dump.sha256_file(path)}])

    def test_the_guard_refuses_a_held_out_file_before_the_tag_protocol_v2(self):
        with tempfile.TemporaryDirectory() as d:
            named = os.path.join(d, "20200130.BX_ITCH_50.gz")
            other = os.path.join(d, "x.gz")
            for path in (named, other):
                with open(path, "wb") as f:
                    f.write(b"\x1f\x8b" + bytes(100))
            saved = meatpy_dump.build_state, meatpy_dump.v2_tagged, dict(meatpy_dump.HELD_OUT)
            try:
                meatpy_dump.build_state = lambda: ("abc", True, True)
                meatpy_dump.v2_tagged = lambda: False
                with self.assertRaises(meatpy_dump.GuardRefusal):
                    meatpy_dump.enforce_guard(named)
                self.assertFalse(meatpy_dump.enforce_guard(other))
                meatpy_dump.HELD_OUT["y.gz"] = 102  # the size of other
                with self.assertRaises(meatpy_dump.GuardRefusal):
                    meatpy_dump.enforce_guard(other)
                meatpy_dump.v2_tagged = lambda: True
                meatpy_dump.build_state = lambda: ("abc", True, False)
                with self.assertRaises(meatpy_dump.GuardRefusal):
                    meatpy_dump.enforce_guard(named)
                meatpy_dump.build_state = lambda: ("abc", True, True)
                self.assertFalse(meatpy_dump.enforce_guard(named))
            finally:
                meatpy_dump.build_state, meatpy_dump.v2_tagged = saved[0], saved[1]
                meatpy_dump.HELD_OUT.clear()
                meatpy_dump.HELD_OUT.update(saved[2])

    def test_the_guard_recognises_the_final_file_by_size_or_first_mib(self):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "x.gz")
            with open(path, "wb") as f:
                f.write(b"\x1f\x8b" + bytes(100))
            self.assertFalse(meatpy_dump.is_final_file(path))
            saved = meatpy_dump.FINAL_SIZE, meatpy_dump.FINAL_FIRST_MIB_SHA256
            try:
                meatpy_dump.FINAL_SIZE = 102
                self.assertTrue(meatpy_dump.is_final_file(path))
                meatpy_dump.FINAL_SIZE = 1
                meatpy_dump.FINAL_FIRST_MIB_SHA256 = meatpy_dump.sha256_file(path)
                self.assertTrue(meatpy_dump.is_final_file(path))
                old_state = meatpy_dump.build_state
                meatpy_dump.build_state = lambda: ("abc", False, True)
                with self.assertRaises(meatpy_dump.GuardRefusal):
                    meatpy_dump.enforce_guard(path)
                meatpy_dump.build_state = lambda: ("abc", True, False)
                with self.assertRaises(meatpy_dump.GuardRefusal):
                    meatpy_dump.enforce_guard(path)
                meatpy_dump.build_state = lambda: ("abc", True, True)
                self.assertTrue(meatpy_dump.enforce_guard(path))
                meatpy_dump.build_state = old_state
            finally:
                meatpy_dump.FINAL_SIZE, meatpy_dump.FINAL_FIRST_MIB_SHA256 = saved

    def run_main(self, d, copy, tagged):
        """main() on a development file with --copy, from a tree that contains every tag and is
        clean, or from one that lacks them; returns the exit status, stderr and the runs."""
        dev = os.path.join(d, "20191230.BX_ITCH_50.gz")
        with open(dev, "wb") as f:
            f.write(b"\x1f\x8b" + bytes(100))
        runs = []
        logs = {name: os.path.join(d, name, "runs.jsonl") for name in ("final", "held-out", "v3")}
        argv = ["meatpy_dump.py", dev, "--symbols", "S1", "--out", os.path.join(d, "out"),
                "--copy", copy]
        with mock.patch.object(sys, "argv", argv), \
                mock.patch.object(meatpy_dump, "run", lambda *a: runs.append(a)), \
                mock.patch.object(meatpy_dump, "build_state", lambda *apart: ("abc", tagged, tagged)), \
                mock.patch.object(meatpy_dump, "v2_tagged", lambda: tagged), \
                mock.patch.object(meatpy_dump, "v3_tagged", lambda: tagged), \
                mock.patch.object(meatpy_dump, "RUN_LOG", logs["final"]), \
                mock.patch.object(meatpy_dump, "HELD_OUT_RUN_LOG", logs["held-out"]), \
                mock.patch.object(meatpy_dump, "HELD_OUT_V3_RUN_LOG", logs["v3"]), \
                mock.patch("sys.stderr", new_callable=io.StringIO) as err:
            status = meatpy_dump.main()
        return status, err.getvalue(), runs, [k for k, v in logs.items() if os.path.exists(v)]

    def test_the_copy_is_guarded_as_the_file_is_by_the_size_of_each_decompressed_day(self):
        for name, (size, refusal) in STREAMS.items():
            with self.subTest(name), tempfile.TemporaryDirectory() as d:
                copy = os.path.join(d, "copy.itch")
                with open(copy, "wb") as f:
                    f.truncate(size)  # sparse: only the size is the stream's
                status, err, runs, _ = self.run_main(d, copy, tagged=False)
                self.assertEqual(status, 3)
                self.assertIn(copy + " " + refusal, err)
                self.assertIn("run from a clean tree of a full git clone, which has the protocol "
                              "tags; a clone made with --depth 1 or a source archive has none", err)
                self.assertEqual(runs, [])

    def test_the_copy_is_guarded_by_the_gzip_files_name_without_gz(self):
        for name in ("01302020.NASDAQ_ITCH50", "20200130.BX_ITCH_50", "S112825-v50.txt"):
            with self.subTest(name), tempfile.TemporaryDirectory() as d:
                copy = os.path.join(d, name)
                with open(copy, "wb") as f:
                    f.write(bytes(100))
                status, err, runs, _ = self.run_main(d, copy, tagged=False)
                self.assertEqual((status, runs), (3, []))
                self.assertIn(copy + " " + STREAMS[name][1], err)

    def test_a_guarded_copy_from_a_tagged_clean_tree_is_read_and_logged_as_its_day(self):
        expected = {"12302019.NASDAQ_ITCH50": ["final"], "01302020.NASDAQ_ITCH50": ["held-out"],
                    "S112825-v50.txt": ["v3"]}
        for name, logs in expected.items():
            with self.subTest(name), tempfile.TemporaryDirectory() as d:
                copy = os.path.join(d, "copy.itch")
                with open(copy, "wb") as f:
                    f.truncate(STREAMS[name][0])
                status, _, runs, written = self.run_main(d, copy, tagged=True)
                self.assertEqual((status, len(runs), written), (0, 1, logs))

    def test_the_decompressed_days_are_read_from_the_guard(self):
        self.assertEqual(
            {name: size for name, (size, _) in meatpy_dump.DECOMPRESSED.items()},
            {name + ".gz": size for name, (size, _) in STREAMS.items()})
        with tempfile.TemporaryDirectory() as d:
            copy = os.path.join(d, "x.itch")
            with open(copy, "wb") as f:
                f.write(bytes(100))
            self.assertFalse(meatpy_dump.is_held_out(copy))
            digest = meatpy_dump.sha256_file(copy)
            with mock.patch.dict(meatpy_dump.DECOMPRESSED, {"20200130.BX_ITCH_50.gz": (1, digest)}):
                self.assertTrue(meatpy_dump.is_held_out(copy))  # by the first MiB alone


if __name__ == "__main__":
    unittest.main()
