"""T3: four synthetic days give the same stream, report and book rows on every platform, as
constants in expected.py that T5 checks against the itchl3 program; a Reader's refused counts are
check's A1 failures; read(n) stops exactly after n messages, partway through a block.

Run: python3 -m unittest discover -s python/tests
"""

import tempfile
import unittest
from functools import partial
from pathlib import Path

import itchl3
import numpy as np
from days import DAYS, report_sha, rows_sha, stepped_rows, stream_sha, write
from expected import EXPECTED


class SameResultsOnEveryPlatform(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        cls.paths = {name: write(name, cls.dir.name) for name in DAYS}

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    def test_stream_report_and_rows(self):
        for name, path in self.paths.items():
            with self.subTest(day=name):
                self.assertEqual(stream_sha(path), EXPECTED[name]["stream"])
                self.assertEqual(report_sha(itchl3.check(path, market="Q")), EXPECTED[name]["report"])
                self.assertEqual(rows_sha(stepped_rows(path)), EXPECTED[name]["rows"])

    def test_a_path_outside_the_ansi_code_page(self):
        # 日本 is in no Windows ANSI code page of Europe or the Americas, such as cp1252.
        directory = Path(self.dir.name) / "日本"
        directory.mkdir()
        path = write("synth", directory)
        report = itchl3.check(path, market="Q")
        self.assertEqual(report["file"], str(path))
        self.assertEqual(report_sha(report), EXPECTED["synth"]["report"])
        self.assertEqual(rows_sha(stepped_rows(path)), EXPECTED["synth"]["rows"])

    def test_refused_counts_are_the_a1_failures_of_check(self):
        for name, path in self.paths.items():
            with self.subTest(day=name):
                failures = itchl3.check(path, market="Q")["r_a"]["a1_failures"]
                expected = dict.fromkeys(("unknown_reference", "other_locate", "too_many_shares",
                                          "reference_already_live"), 0)
                for kinds in failures.values():
                    for kind, count in kinds.items():
                        expected[kind] += count
                reader = itchl3.Reader(path, book=True)
                while reader.read():
                    pass
                self.assertEqual(reader.refused, expected)

    def test_read_stops_exactly_after_n_messages(self):
        path = self.paths["synth"]
        whole = itchl3.Reader(path).read(1 << 30)
        total = sum(len(columns["index"]) for columns in whole.values())
        self.assertEqual(total, itchl3.check(path, market="Q")["messages"])
        for n in (1, 7, 1000):
            with self.subTest(n=n):
                reader = itchl3.Reader(path)
                batches = list(iter(partial(reader.read, n), {}))
                sizes = [sum(len(c["index"]) for c in b.values()) for b in batches]
                self.assertEqual(sizes, [n] * (total // n) + ([total % n] if total % n else []))
                self.assertEqual(reader.messages, total)
                for mtype, columns in whole.items():
                    for name, column in columns.items():
                        parts = [b[mtype][name] for b in batches if mtype in b]
                        np.testing.assert_array_equal(np.concatenate(parts), column, f"{mtype} {name}")


if __name__ == "__main__":
    unittest.main()
