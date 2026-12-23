"""T8: top_levels with every gives what sampling its full table gives (D057): at each multiple of every
since midnight up to the last message, each symbol's last row whose timestamp is not later, with that
time as its timestamp and in the order of the list, whatever n is.

Run: python3 -m unittest discover -s python/tests
"""

import gzip
import itertools
import os
import tempfile
import unittest

import itchl3
import numpy as np
from days import ROOT, write
from test_top import add, delete, directory, frame, large_values, session

SAMPLE = ROOT / "examples" / "sample.itch.gz"


def table(path, symbols, **options):
    batches = itchl3.top_levels(path, symbols, market="Q", **options)
    tables = list(batches)
    return {name: np.concatenate([t[name] for t in tables]) for name in tables[0]}, batches.symbols


def sampled(path, symbols, every, depth):
    """The rows by the definition, from the full table and searchsorted."""
    full, names = table(path, symbols, depth=depth)
    locates = {symbol: locate for locate, symbol in names.items()}
    last = max(int(c["timestamp"][-1]) for batch in itchl3.Reader(path) for c in batch.values())
    rows_of = {s: np.flatnonzero(full["locate"] == locates[s]) for s in symbols}
    times, rows = [], []
    for time in range(0, last + 1, every):
        for symbol in symbols:
            at = np.searchsorted(full["timestamp"][rows_of[symbol]], time, side="right")
            if at > 0:
                times.append(time)
                rows.append(rows_of[symbol][at - 1])
    result = {name: column[np.array(rows, dtype=int)] for name, column in full.items()}
    return result | {"timestamp": np.array(times, dtype=np.uint64)}


class Every(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def file(self, data):
        path = os.path.join(self.dir.name, f"{len(os.listdir(self.dir.name))}.gz")
        with open(path, "wb") as f:
            f.write(gzip.compress(data))
        return path

    def assert_sampled(self, path, symbols, every, n=1 << 20, depth=2):
        want = sampled(path, symbols, every, depth)
        got, _ = table(path, symbols, every=every, n=n, depth=depth)
        self.assertEqual(list(got), list(want))
        for name, column in want.items():
            self.assertEqual(got[name].dtype, column.dtype, name)
            self.assertEqual(got[name].tolist(), column.tolist(), name)
        return len(want["index"])

    def test_the_sample_day_by_the_definition(self):
        # A message each microsecond: every message is on a point of 1,000 ns, the last one included.
        # The day ends at 2,018,000 ns, so a step of a second gives no row.
        symbols = ["SYM2", "SYM3", "SYM1"]
        for every, n in itertools.product((700, 1_000, 7_001, 100_000, 1_009_000, 10**9), (50, 1 << 20)):
            with self.subTest(every=every, n=n):
                rows = self.assert_sampled(SAMPLE, symbols, every, n)
                self.assertEqual(rows > 0, every < 10**9)
        self.assert_sampled(write("a1", self.dir.name), ["OTHER", "A1SYM"], 3, 2)

    def test_a_table_ends_at_n_rows(self):
        # At every nanosecond, 1,000 rows between two messages.
        tables = itchl3.top_levels(SAMPLE, ["SYM1", "SYM2"], market="Q", every=1, n=100)
        self.assertEqual([len(t["index"]) for t in itertools.islice(tables, 50)][-1], 100)
        self.assertEqual({len(t["index"]) for t in itertools.islice(tables, 50)}, {100})
        # The nanoseconds from midnight to the first order, at 09:30, are passed over at once.
        tables = itchl3.top_levels(self.file(large_values()), ["S1"], market="Q", every=1)
        self.assertEqual(next(tables)["timestamp"].tolist(), [34_200_000_000_000 + k for k in range(5)])

    def test_two_messages_of_one_time_on_a_point(self):
        path = self.file(session(add(1, 1, b"B", 100, 1_000_000, 10) + add(1, 2, b"B", 30, 1_000_000, 10)
                                 + add(2, 3, b"S", 7, 1_010_000, 11) + delete(1, 1, 20) + delete(1, 9, 20)
                                 + directory(1, "S1", 31), locates=2))
        got, _ = table(path, ["S2", "S1"], every=10, depth=1)
        # Both adds count at 10, and the refused delete is the last row at 20. The last message is at
        # 0, as the events that end a session of these tests are, so 30 is given and 40 is not.
        self.assertEqual(got["timestamp"].tolist(), [10, 20, 20, 30, 30])
        self.assertEqual(got["locate"].tolist(), [1, 2, 1, 2, 1])
        self.assertEqual(got["index"].tolist(), [6, 7, 9, 7, 9])
        self.assertEqual(got["a1"].tolist(), [0, 0, 1, 0, 1])
        self.assertEqual(got["bid_shares_1"].tolist(), [130, 0, 30, 0, 30])
        self.assertEqual(got["ask_shares_1"].tolist(), [0, 7, 0, 7, 0])

    def test_a_symbol_whose_locate_goes_to_another_keeps_its_last_row(self):
        path = self.file(session(add(1, 1, b"B", 100, 1_000_000, 9) + add(1, 2, b"S", 100, 1_010_000, 10)
                                 + directory(1, "S9", 11) + add(1, 3, b"B", 5, 1_000_000, 12)
                                 + add(1, 4, b"S", 5, 1_010_000, 13) + directory(1, "S9", 25)))
        got, _ = table(path, ["S1"], every=10, depth=1)
        self.assertEqual(got["bid_shares_1"].tolist(), [100, 100])
        self.assertEqual(got["ask_shares_1"].tolist(), [100, 100])

    def test_an_error_comes_after_the_rows_before_it(self):
        body = add(1, 1, b"B", 100, 1_000_000, 10)
        # A frame of a wrong length, whose time is not to be believed, in place of M, E, C and the end.
        bad = frame(b"A" + bytes(4) + (1_000).to_bytes(6, "big") + bytes(3))
        for data, symbols, error, times in (
                (session(body)[:-44] + bad, ["S1"], itchl3.FrameError, []),
                (session(body + add(1, 2, b"Z", 1, 1, 45)), ["S1"], itchl3.DataError, [10, 20, 30, 40]),
                (session(body + directory(1, "S1", 35)), ["S1", "NONE"], ValueError, [10, 20, 30]),
                # The last message is on a multiple, and its two rows do not fit one table of n=1.
                (session(body + add(2, 2, b"B", 1, 1, 10), locates=2)[:-44], ["S1", "S2", "NONE"], ValueError,
                 [10, 10])):
            with self.subTest(error=error.__name__, times=times):
                got = []
                with self.assertRaises(error):
                    tables = itchl3.top_levels(self.file(data), symbols, market="Q", every=10, n=1)
                    for batch in itertools.islice(tables, 50):  # more than there are
                        got += batch["timestamp"].tolist()
                self.assertEqual(got, times)

    def test_a_step_below_1(self):
        for every in (0, -1):
            with (self.subTest(every=every),
                  self.assertRaisesRegex(ValueError, f"every must be at least 1 nanosecond, not {every}$")):
                itchl3.top_levels(SAMPLE, ["SYM1"], market="Q", every=every)
        with self.assertRaises(TypeError):
            itchl3.top_levels(SAMPLE, ["SYM1"], market="Q", every=1e9)


if __name__ == "__main__":
    unittest.main()
