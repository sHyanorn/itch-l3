"""T8: `python -m itchl3 convert` writes, of a small day with every event that LOBSTER knows, Parquet
tables with symbols, times in UTC and dollars, and LOBSTER's two files. It needs polars.

Run: python3 -m unittest discover -s python/tests
"""

import contextlib
import functools
import gzip
import io
import os
import re
import struct
import subprocess
import sys
import tempfile
import unittest
from datetime import date
from pathlib import Path
from unittest import mock

import itchl3
import polars as pl
from itchl3.__main__ import day_of, main
from test_top import add, cancel, delete, executed, frame, message, replace, session
from test_trades import cross, executed_at, trade

T = 34_200 * 10**9  # 9:30


def action(locate, state, ts):
    return message(b"H", locate, ts, f"S{locate}".ljust(8).encode() + state + b" " + b"T1  ")


DAY = session(
    action(1, b"T", 5)
    + add(1, 1, b"B", 100, 1_000_000, T - 2)
    + add(2, 9, b"S", 5, 1_000_000, T - 1)  # another symbol
    + trade(1, b"B", 7, 1_005_000, T, match=1)
    + add(1, 2, b"S", 50, 1_010_000, T + 1)
    + executed(1, 1, 40, T + 2, match=2)
    + executed_at(1, 2, 10, 1_009_000, b"Y", T + 3, match=3)
    + cancel(1, 2, 15, T + 4)
    + replace(1, 2, 3, 30, 1_020_000, T + 5)
    + action(1, b"H", T + 6) + action(2, b"H", T + 6) + action(3, b"H", T + 6) + action(1, b"Q", T + 7)
    + cross(1, 500, 1_011_000, T + 8, match=4)
    + action(1, b"T", T + 9)
    + message(b"B", 1, T + 10, struct.pack(">Q", 2))
    + delete(1, 3, T + 11)
    + action(1, b"P", T + 12)
    + add(1, 4, b"B", 1, 1, 57_600 * 10**9),  # 16:00
    locates=4)  # S3 has no order and S4 no event
CUT = DAY[:-2 - len(message(b"S", 0, 0, b"C"))]  # a plain file that ends between two messages
MESSAGES = """34200.000000000,5,0,7,1005000,1
34200.000000001,1,2,50,1010000,-1
34200.000000002,4,1,40,1000000,1
34200.000000003,4,2,10,1009000,-1
34200.000000004,2,2,15,1010000,-1
34200.000000005,3,2,25,1010000,-1
34200.000000005,1,3,30,1020000,-1
34200.000000006,7,0,0,-1,-1
34200.000000007,7,0,0,0,-1
34200.000000008,6,0,500,1011000,-1
34200.000000009,7,0,0,1,-1
34200.000000011,3,3,30,1020000,-1
34200.000000012,7,0,0,-1,-1
"""
NO_ASK, NO_BID = (9_999_999_999, 0), (-9_999_999_999, 0)
# The best ask and bid after each message; no level is behind them.
BOOK = [(NO_ASK, (1_000_000, 100)), ((1_010_000, 50), (1_000_000, 100)), ((1_010_000, 50), (1_000_000, 60)),
        ((1_010_000, 40), (1_000_000, 60)), ((1_010_000, 25), (1_000_000, 60)),
        *[((1_020_000, 30), (1_000_000, 60))] * 6, *[(NO_ASK, (1_000_000, 60))] * 2]


class Convert(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.out = Path(self.dir.name) / "out"
        self.day = Path(self.dir.name) / "S070120-v50.txt.gz"
        self.day.write_bytes(gzip.compress(DAY))

    def convert(self, *arguments):
        with mock.patch.object(sys, "argv", ["itchl3", "convert", *map(str, arguments)]):
            main()

    def test_trades(self):
        # Batches of three messages, so that the E and the B that breaks it are in different ones.
        with mock.patch("itchl3.__main__.trades", functools.partial(itchl3.trades, n=3)):
            self.convert(self.day, self.out)
        table = pl.read_parquet(self.out.read_bytes())
        self.assertEqual(table.columns, ["index", "symbol", "time", "type", "match", "side", "price", "shares",
                                         "bid_price", "bid_shares", "ask_price", "ask_shares", "cross_type",
                                         "broken"])
        self.assertEqual(table["time"].dtype, pl.Datetime("ns", "UTC"))
        # 9:30 in New York's summer, as text, since Python has no time zones on Windows. The E is broken
        # later in the file.
        self.assertEqual(table["time"].dt.to_string("%F %T")[0], "2020-07-01 13:30:00")
        rows = table.select("symbol", "type", "price", "bid_price", "ask_price", "ask_shares", "broken").rows()
        self.assertEqual(rows, [("S1", "P", 100.5, 100.0, None, 0, False), ("S1", "E", 100.0, 100.0, 101.0, 50, True),
                                ("S1", "C", 100.9, 100.0, 101.0, 50, False),
                                ("S1", "Q", 101.1, 100.0, 102.0, 30, False)])

    def test_a_full_disk_while_the_broken_trades_are_marked(self):
        """The trades are written before the file is known to break one, and marked after that. Where the
        disk is full then, the file of an earlier run stays as it was, and nothing beside it."""
        sink, written = pl.LazyFrame.sink_parquet, []

        def full(frame, file, **options):
            sink(frame, file, **options)
            written.append(file)
            if len(written) == 2:
                raise OSError("No space left on device")
        self.out.write_text("PAR1 of an earlier run")
        with mock.patch.object(pl.LazyFrame, "sink_parquet", full), self.assertRaisesRegex(SystemExit, "^error: No space left"):
            self.convert(self.day, self.out)
        self.assertEqual((len(written), self.out.read_text()), (2, "PAR1 of an earlier run"))
        self.assertEqual(set(self.out.parent.iterdir()), {self.day, self.out})

    def test_a_name_that_is_also_a_pattern(self):
        """The file that is read again for its marks is OUT's own, and not one that its name would match as
        a pattern, such as one that another run has not finished."""
        folder = self.out.with_name("day=1")
        folder.mkdir()
        other = folder / "out1.parquet.part"
        pl.DataFrame({"match": [9]}).write_parquet(other)
        before = other.read_bytes()
        self.convert(self.day, self.out)
        self.convert(self.day, folder / "out[1].parquet")
        self.assertTrue(any(pl.read_parquet(self.out.read_bytes())["broken"]))
        self.assertEqual((folder / "out[1].parquet").read_bytes(), self.out.read_bytes())
        self.assertEqual((set(folder.iterdir()), other.read_bytes()), ({other, folder / "out[1].parquet"}, before))

    def test_orders_and_levels(self):
        with contextlib.redirect_stderr(io.StringIO()) as stderr:  # one line, as the name tells another date
            self.convert(self.day, self.out, "--table", "orders", "--date", "2020-01-02")
        self.assertEqual(stderr.getvalue(),
                         f"the name of {self.day} tells 2020-07-01, and the times are of --date 2020-01-02\n")
        table = pl.read_parquet(self.out.read_bytes())
        self.assertEqual(table["symbol"].to_list(), ["S1", "S2"] + ["S1"] * 7)
        self.assertEqual(table["time"].dt.to_string("%F %T")[2], "2020-01-02 14:30:00")  # --date, in winter
        with contextlib.redirect_stderr(io.StringIO()) as stderr:  # none for the date that the name tells
            self.convert(self.day, self.out, "--table", "levels", "--symbols", "S2,S1", "--date", "2020-07-01")
        self.assertEqual(stderr.getvalue(), "")
        table = pl.read_parquet(self.out.read_bytes())
        self.assertEqual(table.select("symbol", "bid_price_1", "ask_price_1", "bid_price_2").rows()[:3],
                         [("S1", 100.0, None, None), ("S2", None, 100.0, None), ("S1", 100.0, 101.0, None)])

    def test_lobster(self):
        """The files of several symbols, whether an order's events, a symbol's levels and a halt are in one
        batch or, with three messages a batch, in several. The levels after S2's halt come from before 9:30."""
        halt = "34200.000000006,7,0,0,-1,-1\n"
        expected = {"S1": (MESSAGES, BOOK), "S2": (halt, [((1_000_000, 5), NO_BID)]),
                    "S3": (halt, [(NO_ASK, NO_BID)]), "S4": ("", [])}
        self.out.mkdir()
        (self.out / "S1_2020-07-01_34200000_57600000_message_10.csv.part").write_text("of a run that was killed")
        for n in (1_048_576, 3):
            tables = {name: functools.partial(getattr(itchl3, name), n=n) for name in ("orders", "trades", "top_levels")}
            read, stderr = functools.partialmethod(itchl3.Reader.read, n), io.StringIO()
            with (mock.patch.multiple("itchl3.__main__", **tables), mock.patch.object(itchl3.Reader, "read", read),
                  contextlib.redirect_stderr(stderr)):
                self.convert(self.day, self.out, "--table", "lobster", "--symbols", "S2,S4,S1,S3")
            self.assertEqual(stderr.getvalue(), "no event from 9:30 to 16:00, so the files are empty: S4\n")
            for symbol, (messages, book) in expected.items():
                with self.subTest(n=n, symbol=symbol):
                    stem = f"{symbol}_2020-07-01_34200000_57600000_{{}}_10.csv"
                    self.assertEqual((self.out / stem.format("message")).read_text(), messages)
                    rest = [*NO_ASK, *NO_BID] * 9
                    self.assertEqual((self.out / stem.format("orderbook")).read_text(),
                                     "".join(",".join(map(str, [*ask, *bid, *rest])) + "\n" for ask, bid in book))

    def test_it_writes_over_parquet_files_alone(self):
        """A second day, as `convert *.gz` gives it in a directory of two, DAY itself and whatever else holds
        no Parquet stay, and the day is not read for it. An empty file is free, but not through a link."""
        other, folder, short = (self.day.with_name(name) for name in ("S070220-v50.txt.gz", "folder", "short"))
        other.write_bytes(gzip.compress(DAY))
        folder.mkdir()
        short.write_bytes(b"PA")
        self.out.touch()
        outs = [other, self.day, folder, short]
        if os.name != "nt":  # links, so that an error here would not replace the system's device
            outs += [self.day.with_name("device"), self.day.with_name("stdout")]
            outs[-2].symlink_to(os.devnull)
            outs[-1].symlink_to(self.out)
        def files():
            return {file: (file.lstat().st_ino, file.lstat().st_mtime_ns) for file in self.out.parent.iterdir()}
        before = files()
        for out in outs:
            error = f"error: {out} exists and is not a Parquet file, so it is not written over: name another OUT"
            with (self.subTest(out=out.name), mock.patch("itchl3.__main__.trades", side_effect=AssertionError("read")),
                  self.assertRaisesRegex(SystemExit, f"^{re.escape(error)}$")):
                self.convert(self.day, out)
        self.assertEqual(files(), before)
        self.convert(self.day, self.out)
        self.assertEqual(pl.read_parquet(self.out.read_bytes()).height, 4)

    def test_a_link_to_a_parquet_file(self):
        """The file behind it is written over and the link stays, or whoever reads that file gets the old day."""
        link = self.out.with_name("link")
        try:
            link.symlink_to(self.out)
        except OSError:
            self.skipTest("the system does not let this user make links")
        pl.DataFrame({"old": [1]}).write_parquet(self.out)
        self.convert(self.day, link)
        self.assertTrue(link.is_symlink())
        self.assertEqual(pl.read_parquet(self.out.read_bytes()).height, 4)

    def test_types_that_it_does_not_know(self):
        """One line with each type byte and its count, whatever the table."""
        self.day.write_bytes(gzip.compress(frame(b"Z" + bytes(10)) * 2 + frame(b"z") + DAY))
        self.out.mkdir()
        for table in ("trades", "orders", "levels", "lobster"):
            with self.subTest(table=table), contextlib.redirect_stderr(io.StringIO()) as stderr:
                self.convert(self.day, self.out if table == "lobster" else self.out / "out", "--table", table,
                             "--symbols", "S1")
                self.assertEqual(stderr.getvalue(),
                                 "skipped messages of types that itchl3 does not know: 0x5a 2, 0x7a 1\n")

    def test_the_date_in_a_name(self):
        for name, day in (("20191230.BX_ITCH_50.gz", date(2019, 12, 30)), ("12302019.NASDAQ_ITCH50.gz", date(2019, 12, 30)),
                          ("S112825-v50.txt.gz", date(2025, 11, 28)), ("sample.itch.gz", None), ("99999999.gz", None)):
            with self.subTest(name=name):
                self.assertEqual(day_of(f"/data/{name}"), day)

    def test_an_unfinished_file_does_not_stay(self):
        """Neither where the input ends early, a plain file between two messages included, which the
        functions only warn of, nor where the disk is full."""
        plain = self.day.with_name("S070220-v50.txt")
        for data, error in ((CUT, "does not end with System Event C"),
                            (DAY + DAY, "System Event C comes more than once"), (DAY[:-9], "stream ends inside the frame"),
                            (gzip.compress(DAY)[:-9], "input ends inside a gzip member")):
            plain.write_bytes(data)
            for table in ("trades", "orders", "levels", "lobster"):
                with self.subTest(error=error, table=table), tempfile.TemporaryDirectory() as out:
                    with self.assertRaisesRegex(SystemExit, f"^error: .*{error}"):
                        self.convert(plain, out if table == "lobster" else Path(out) / "out", "--table", table,
                                     "--symbols", "S1")
                    self.assertEqual(list(Path(out).iterdir()), [])
        write_csv, written = pl.DataFrame.write_csv, []

        def full(frame, file, **options):  # the second file finds the disk full halfway
            write_csv(frame, file, **options)
            written.append(file)
            if len(written) == 2:
                raise OSError("No space left on device")
        self.out.mkdir()
        with mock.patch.object(pl.DataFrame, "write_csv", full), self.assertRaisesRegex(SystemExit, "^error: No space left"):
            self.convert(self.day, self.out, "--table", "lobster", "--symbols", "S1")
        self.assertEqual((len(written), list(self.out.iterdir())), (2, []))

    def test_missing_messages_stop_the_command_with_one_line(self):
        """Also where a thread does not see the warning filters of the one that made it, as polars' does
        not from Python 3.14 on with this option, the default of its free-threaded build."""
        plain = self.day.with_name("S070220-v50.txt")
        plain.write_bytes(CUT)
        # Batches of three messages, so that polars' thread is the one that reads the end of the file.
        command = """import functools, itchl3.__main__ as command
for name in ("trades", "orders", "top_levels"):
    setattr(command, name, functools.partial(getattr(command, name), n=3))
command.main()"""
        ways = [[]] + [["-X", "context_aware_warnings=1"]] * (sys.version_info >= (3, 14))
        for way in ways:
            for table in ("trades", "orders", "levels"):
                with self.subTest(way=way, table=table):
                    run = subprocess.run([sys.executable, *way, "-c", command, "convert", str(plain), str(self.out),
                                          "--table", table, "--symbols", "S1"], capture_output=True, text=True,
                                         check=False)
                    self.assertEqual((run.returncode, run.stdout, self.out.exists()), (1, "", False), run.stderr)
                    self.assertRegex(run.stderr, r"\Aerror: .*; download the file again, or .*\n\Z")

    def test_a_symbol_that_the_file_never_announces(self):
        """The one wrong symbol of several is named, with how Nasdaq writes symbols, and no file stays,
        LOBSTER's of the symbol before it included."""
        error = f"error: {self.day}: symbol s2 was never announced; Nasdaq writes symbols in capitals"
        for table in ("trades", "orders", "levels", "lobster"):
            with self.subTest(table=table), tempfile.TemporaryDirectory() as out:
                with self.assertRaisesRegex(SystemExit, f"^{re.escape(error)}"):
                    self.convert(self.day, out if table == "lobster" else Path(out) / "out", "--table", table,
                                 "--symbols", "S1,s2")
                self.assertEqual(list(Path(out).iterdir()), [])

    def test_a_file_that_is_not_one_of_itch(self):
        """It is told so, and a day that is cut is not."""
        told = "holds no ITCH message"
        for data, error in ((b"time,price\n" * 9_000, f"^error: .*{told}"), (DAY[:-9], f"^error: (?!.*{told})")):
            self.day.write_bytes(data)
            with self.subTest(error=error), self.assertRaisesRegex(SystemExit, error):
                self.convert(self.day, self.out)

    def test_what_it_refuses(self):
        sample = self.day.rename(self.day.with_name("sample.gz"))
        for arguments, modules, error in (
                ([sample, self.out], {}, "does not tell its date: add --date"),
                ([sample, self.out, "--date", "2020-01-02", "--table", "levels"], {}, "levels needs --symbols"),
                ([sample, self.out], {"polars": None}, "pip install polars")):
            stderr = io.StringIO()
            with (self.subTest(error=error), mock.patch.dict(sys.modules, modules),
                  contextlib.redirect_stderr(stderr), self.assertRaises(SystemExit)):
                self.convert(*arguments)
            self.assertIn(error, stderr.getvalue())
        self.assertEqual(list(self.out.parent.iterdir()), [sample])


if __name__ == "__main__":
    unittest.main()
