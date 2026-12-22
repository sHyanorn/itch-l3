"""T5: on the synthetic days of T3, check() gives the report of `itchl3 check`, the rows of a
stepped Reader are those of `itchl3 dump --depth 5` for every symbol, top_levels gives every column
of `itchl3 dump` at depths 1, 5 and 16, each row under the index and locate that the Reader gives its
message, and the constants of T3 are the program's.

Run: ITCHL3_CLI=build/portable/itchl3 python3 -m unittest discover -s python/tests
"""

import csv
import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

import itchl3
from days import (
    BOOK_TYPES,
    DAYS,
    DEPTH,
    report_sha,
    rows_sha,
    sha256,
    stepped_rows,
    top_rows,
    write,
)
from expected import EXPECTED

CLI = os.environ.get("ITCHL3_CLI")


@unittest.skipUnless(CLI, "ITCHL3_CLI names no itchl3 program")
class AgainstTheProgram(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        cls.work = Path(cls.dir.name)
        cls.paths = {name: write(name, cls.dir.name) for name in DAYS}
        cls.reports = {name: cls.report(path) for name, path in cls.paths.items()}

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    @classmethod
    def run_cli(cls, *args):
        # check exits with 4 when completeness is not met; the report is written all the same.
        done = subprocess.run([CLI, *map(str, args)], check=False, capture_output=True,
                              text=True)
        if done.returncode not in (0, 4):
            raise AssertionError(f"itchl3 {' '.join(map(str, args))}: {done.stderr}")

    @classmethod
    def report(cls, path):
        out = cls.work / f"{path.stem}.json"
        cls.run_cli("check", path, "--market", "Q", "--out", out)
        return json.loads(out.read_text())

    def symbols(self, name):
        return [s["symbol"] for s in self.reports[name]["symbols"] if "symbol" in s]

    def program_rows(self, name, depth=DEPTH, flags=False):
        """The program's dump of every announced symbol with rows; without the columns a2_crossed
        and a1 unless flags."""
        out = self.work / f"{name}-{depth}.dump"
        symbols = self.symbols(name)
        self.run_cli("dump", self.paths[name], "--symbols", ",".join(symbols), "--out", out,
                     "--depth", depth, "--market", "Q")
        rows = {}
        for symbol in symbols:
            with open(out / f"{symbol}.csv", newline="") as f:
                lines = list(csv.reader(f))[1:]
            if lines:
                rows[symbol] = [",".join(line if flags else line[:3] + line[5:]) for line in lines]
        return rows

    def positions(self, name):
        """{symbol: ["index,locate", ...]}, those of each announced symbol's book messages as a Reader
        numbers them, one for each row of its dump."""
        symbol_of = {s["locate"]: s["symbol"] for s in self.reports[name]["symbols"] if "symbol" in s}
        found = sorted(position for batch in itchl3.Reader(self.paths[name])
                       for mtype, columns in batch.items() if mtype in BOOK_TYPES
                       for position in zip(columns["index"].tolist(), columns["locate"].tolist()))
        rows = {}
        for index, locate in found:
            if locate in symbol_of:
                rows.setdefault(symbol_of[locate], []).append(f"{index},{locate}")
        return rows

    def test_the_report_on_standard_output_is_the_file_report(self):
        path = next(iter(self.paths.values()))
        done = subprocess.run([CLI, "check", str(path), "--market", "Q"], check=False,
                              capture_output=True)
        self.assertEqual(done.stdout, (self.work / f"{path.stem}.json").read_bytes())

    def test_a_path_outside_the_ansi_code_page(self):
        # 日本 is in no Windows ANSI code page of Europe or the Americas, such as cp1252.
        directory = self.work / "日本"
        directory.mkdir()
        path = write("synth", directory)
        out = directory / "check.json"
        self.run_cli("check", path, "--market", "Q", "--out", out)
        self.assertEqual(json.loads(out.read_bytes()), itchl3.check(path, market="Q"))

    def test_check_gives_the_program_report(self):
        for name, path in self.paths.items():
            with self.subTest(day=name):
                self.assertEqual(itchl3.check(path, market="Q"), self.reports[name])

    def test_stepped_rows_are_the_program_rows(self):
        for name, path in self.paths.items():
            with self.subTest(day=name):
                self.assertEqual(stepped_rows(path), self.program_rows(name))

    def test_top_levels_are_the_program_rows(self):
        crossed = failed = 0  # rows with a2_crossed, and with an A1 failure
        for name, path in self.paths.items():
            for depth in (1, DEPTH, 16):
                with self.subTest(day=name, depth=depth):
                    rows = top_rows(path, self.symbols(name), depth)
                    positions, dump = self.positions(name), self.program_rows(name, depth, flags=True)
                    self.assertEqual(rows, {
                        symbol: [f"{p},{row}" for p, row in zip(positions[symbol], lines, strict=True)]
                        for symbol, lines in dump.items()})
                    flags = [row.split(",")[5:7] for each in rows.values() for row in each]
                    crossed += sum(a2 == "1" for a2, _ in flags)
                    failed += sum(a1 != "0" for _, a1 in flags)
        self.assertGreater(crossed, 0)
        self.assertGreater(failed, 0)

    def test_the_constants_of_t3_are_the_program_hashes(self):
        for name, path in self.paths.items():
            with self.subTest(day=name):
                stream = self.work / f"{name}.itch"
                self.run_cli("inflate", path, "--out", stream)
                self.assertEqual(sha256(stream.read_bytes()), EXPECTED[name]["stream"])
                self.assertEqual(report_sha(self.reports[name]), EXPECTED[name]["report"])
                self.assertEqual(rows_sha(self.program_rows(name)), EXPECTED[name]["rows"])


if __name__ == "__main__":
    unittest.main()
