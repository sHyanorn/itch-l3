"""T8: prices and shares are int64, so arithmetic on them does not wrap (D056): the value of a trade
passes 2^32, one side of the book has fewer shares than the other, and the best bid falls. With numpy,
and with pandas and polars where they are installed.

Run: python3 -m unittest discover -s python/tests
"""

import gzip
import importlib
import importlib.util
import os
import tempfile
import unittest

import itchl3
import numpy as np
from test_top import add, delete, session
from test_trades import trade


class Arithmetic(unittest.TestCase):
    def setUp(self):
        fd, self.path = tempfile.mkstemp(suffix=".gz")
        os.close(fd)
        self.addCleanup(os.remove, self.path)
        with gzip.open(self.path, "wb") as f:
            f.write(session(add(1, 1, b"B", 100, 3_214_000, 10) + add(1, 2, b"B", 100, 3_213_000, 11)
                            + add(1, 3, b"S", 300, 3_216_000, 12)
                            + trade(1, b"B", 2_000, 3_215_000, 13) + trade(1, b"B", 500, 3_214_000, 14)
                            + delete(1, 1, 15)))

    def test_with_each_library(self):
        for name, table, diff in (("numpy", dict, np.diff),
                                  ("pandas", "DataFrame", lambda c: c.diff()[1:]),
                                  ("polars", "DataFrame", lambda c: c.diff()[1:])):
            with self.subTest(library=name):
                if importlib.util.find_spec(name) is None:
                    self.skipTest(f"{name} is not installed")
                if table == "DataFrame":
                    table = importlib.import_module(name).DataFrame
                (trades,) = itchl3.trades(self.path, ["S1"])
                for t in (table(trades), table(itchl3.Reader(self.path).read()["P"])):
                    self.assertEqual((t["price"] * t["shares"]).sum() / t["shares"].sum(), 3_214_800)
                (levels,) = itchl3.top_levels(self.path, ["S1"], market="Q")
                t = table(levels)
                imbalance = np.asarray(t["bid_shares_1"] - t["ask_shares_1"]).tolist()
                self.assertEqual(imbalance, [100, 100, -200, -200])
                self.assertEqual(np.asarray(diff(t["bid_price_1"])).tolist(), [0, 0, -1_000])


if __name__ == "__main__":
    unittest.main()
