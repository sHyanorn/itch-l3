"""T8: orders gives, on the four synthetic days of T3, on README.md's sample day and on a day of large
values, each order message that the book applies with its order's side, price and shares, as the plain
book of test_bruteforce has them.

Run: python3 -m unittest discover -s python/tests
"""

import gzip
import tempfile
import unittest
from pathlib import Path

import itchl3
import numpy as np
from days import DAYS, ROOT, write
from test_bruteforce import bruteforce
from test_top import add, cancel, delete, executed, large_values, replace, session
from test_trades import executed_at, rows, trade

DTYPES = {"index": "u8", "locate": "u2", "timestamp": "u8", "type": "S1", "ref": "u8", "old_ref": "u8",
          "side": "S1", "price": "i8", "shares": "i8", "remaining": "i8"}


class Orders(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def file(self, name, data):
        path = Path(self.dir.name) / f"{name}.gz"
        path.write_bytes(gzip.compress(data))
        return path

    def test_orders_agree_with_a_bruteforce_book(self):
        days = {name: write(name, self.dir.name) for name in DAYS}
        days["sample"] = ROOT / "examples" / "sample.itch.gz"
        days["large values"] = self.file("large", large_values())
        for name, path in days.items():
            with self.subTest(day=name):
                _, _, want = bruteforce(path)
                batches = list(itchl3.orders(path, n=1000))
                got = rows({k: np.concatenate([b[k] for b in batches]) for k in DTYPES})
                # The first row that differs, as a whole diff of the day would take minutes.
                i = next((i for i, (a, b) in enumerate(zip(got, want)) if a != b), min(len(got), len(want)))
                self.assertEqual(got[i:i + 1], want[i:i + 1], f"row {i}")

    def test_each_kind_of_message(self):
        path = self.file("kinds", session(
            add(1, 1, b"B", 100, 1_000_000, 10)
            + add(2, 2, b"S", 50, 2_000_000, 11)  # another symbol: no row
            + add(1, 3, b"S", 30, 1_010_000, 12, mpid=True)
            + executed(1, 1, 40, 13)
            + executed_at(1, 1, 10, 1_005_000, b"N", 14)  # not printable, yet it takes shares
            + cancel(1, 1, 20, 15)
            + trade(1, b"B", 7, 1_005_000, 16)  # no order of the book: no row
            # The book refuses these four, so they have no row.
            + add(1, 1, b"B", 5, 1_000_000, 16)
            + cancel(1, 1, 31, 16)
            + replace(1, 3, 1, 5, 1_000_000, 16)
            + delete(2, 1, 16)
            + delete(1, 1, 17)
            + replace(1, 3, 4, 25, 1_020_000, 18)
            + executed(1, 4, 25, 19),
            locates=2))
        orders = itchl3.orders(path, ["S1"])
        (batch,) = orders
        self.assertEqual([(k, v.dtype) for k, v in batch.items()], [(k, np.dtype(v)) for k, v in DTYPES.items()])
        self.assertEqual(rows(batch), [
            (5, 1, 10, "A", 1, 0, "B", 1_000_000, 100, 100),  # O, S1, S2, S and Q are messages 0 to 4
            (7, 1, 12, "F", 3, 0, "S", 1_010_000, 30, 30),
            (8, 1, 13, "E", 1, 0, "B", 1_000_000, 40, 60),
            (9, 1, 14, "C", 1, 0, "B", 1_005_000, 10, 50),
            (10, 1, 15, "X", 1, 0, "B", 1_000_000, 20, 30),
            (16, 1, 17, "D", 1, 0, "B", 1_000_000, 30, 0),
            (17, 1, 18, "U", 4, 3, "S", 1_020_000, 25, 25),
            (18, 1, 19, "E", 4, 0, "S", 1_020_000, 25, 0),
        ])
        self.assertEqual(orders.refused, {"unknown_reference": 0, "other_locate": 1, "too_many_shares": 1,
                                          "reference_already_live": 2})

    def test_a_message_that_stops_the_book_has_no_row(self):
        path = self.file("side", session(add(1, 1, b"B", 100, 1_000_000, 10) + add(1, 2, b"X", 1, 1_000_000, 11)))
        orders = itchl3.orders(path)
        self.assertEqual(next(orders)["ref"].tolist(), [1])
        with self.assertRaisesRegex(itchl3.DataError, "order 2 at offset"):
            next(orders)


if __name__ == "__main__":
    unittest.main()
