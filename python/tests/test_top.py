"""T8: top_levels gives the rows of `itchl3 dump` for the cases of tests/test_dump.cpp, as numpy
columns in batches of n messages, and refuses a depth outside 1 to 16 and a symbol it cannot give.

Run: python3 -m unittest discover -s python/tests
"""

import gzip
import os
import struct
import tempfile
import unittest

import itchl3
import numpy as np
from days import top_rows


def frame(payload):
    return struct.pack(">H", len(payload)) + payload


def message(mtype, locate, ts, body):
    return frame(mtype + struct.pack(">HH", locate, 0) + ts.to_bytes(6, "big") + body)


def event(code):
    return message(b"S", 0, 0, code)


def directory(locate, symbol, ts=0):
    return message(b"R", locate, ts, symbol.ljust(8).encode() + bytes(20))


def trading(locate, state):
    return message(b"H", locate, 0, b"S1      " + state + bytes(5))


def add(locate, ref, side, shares, price, ts, mpid=False):
    body = struct.pack(">Q", ref) + side + struct.pack(">I", shares) + b"SYM     "
    body += struct.pack(">I", price)
    return message(b"F", locate, ts, body + b"MPID") if mpid else message(b"A", locate, ts, body)


def executed(locate, ref, shares, ts):
    return message(b"E", locate, ts, struct.pack(">QIQ", ref, shares, 0))


def cancel(locate, ref, shares, ts):
    return message(b"X", locate, ts, struct.pack(">QI", ref, shares))


def delete(locate, ref, ts):
    return message(b"D", locate, ts, struct.pack(">Q", ref))


def replace(locate, old, new, shares, price, ts):
    return message(b"U", locate, ts, struct.pack(">QQII", old, new, shares, price))


def trade(locate, ts):
    return message(b"P", locate, ts, bytes(33))


def session(body, locates=1):
    """As Stream::session of tests/synth.hpp: O, S1 to S<locates>, S and Q, the body, then M, E, C
    and the end frame."""
    head = event(b"O") + b"".join(directory(n, f"S{n}") for n in range(1, locates + 1))
    return head + event(b"S") + event(b"Q") + body + event(b"M") + event(b"E") + event(b"C") + frame(b"")


class TopLevels(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def file(self, data):
        path = os.path.join(self.dir.name, f"{len(os.listdir(self.dir.name))}.gz")
        with open(path, "wb") as f:
            f.write(gzip.compress(data))
        return path

    def test_one_row_after_each_book_message_of_the_symbol(self):
        path = self.file(session(
            add(1, 1, b"B", 100, 1_000_000, 10)
            + add(2, 2, b"S", 50, 2_000_000, 11)  # another symbol: no row
            + add(1, 3, b"S", 30, 1_010_000, 12, mpid=True)
            + executed(1, 1, 40, 13)
            + replace(1, 3, 4, 20, 1_020_000, 14)
            + add(1, 5, b"B", 7, 990_000, 15)
            + delete(1, 9, 16)  # fails A1: a row with the book unchanged
            + trade(1, 17),  # not a book message: no row
            locates=2))
        self.assertEqual(top_rows(path, ["S1"], depth=2), {"S1": [
            "10,A,1,0,0,1000000,100,,,,,,",
            "12,F,3,0,0,1000000,100,1010000,30,,,,",
            "13,E,1,0,0,1000000,60,1010000,30,,,,",
            "14,U,4,0,0,1000000,60,1020000,20,,,,",
            "15,A,5,0,0,1000000,60,1020000,20,990000,7,,",
            "16,D,9,0,1,1000000,60,1020000,20,990000,7,,",
        ]})

    def test_an_execution_that_failed_a2_on_a_crossed_book(self):
        path = self.file(session(
            trading(1, b"T")
            + add(1, 1, b"B", 100, 1_000_000, 10)
            + add(1, 2, b"B", 100, 990_000, 11)
            + add(1, 3, b"S", 100, 980_000, 12)  # the book is now crossed
            + executed(1, 2, 10, 13)  # not at the best bid: K3 if the references agree
            + executed(1, 1, 10, 14)))  # at the best bid: passes A2
        rows = top_rows(path, ["S1"], depth=2)["S1"]
        self.assertEqual(rows[3:], ["13,E,2,1,0,1000000,100,980000,100,990000,90,,",
                                    "14,E,1,0,0,1000000,90,980000,100,990000,90,,"])

    def test_the_a1_kind_of_each_row(self):
        path = self.file(session(
            add(1, 1, b"B", 100, 1_000_000, 10)
            + add(2, 2, b"S", 50, 2_000_000, 11)  # S2's order: no row
            + executed(1, 9, 10, 12)  # kind 1: unknown reference
            + executed(1, 2, 10, 13)  # kind 2: S2's order under S1's locate
            + cancel(1, 1, 101, 14)  # kind 3: too many shares
            + replace(1, 1, 2, 5, 1_000_000, 15)  # kind 4: the new reference is live (S2's order)
            + delete(2, 9, 16)  # S2's failure: no row, and S1's next D is not marked
            + add(1, 3, b"B", 5, 990_000, 17)
            + delete(1, 3, 18),
            locates=2))
        (columns,) = itchl3.top_levels(path, ["S1"], market="Q")
        self.assertEqual(columns["S1"]["timestamp"].tolist(), [10, 12, 13, 14, 15, 17, 18])
        self.assertEqual(columns["S1"]["a1"].tolist(), [0, 1, 2, 3, 4, 0, 0])

    def test_a_locate_announced_again_for_another_symbol_stops_the_rows(self):
        path = self.file(session(
            add(1, 1, b"B", 100, 1_000_000, 10) + directory(1, "S9", 11)
            + add(1, 2, b"B", 5, 990_000, 12)))
        self.assertEqual(top_rows(path, ["S1"], depth=1), {"S1": ["10,A,1,0,0,1000000,100,,"]})

    def test_the_columns(self):
        path = self.file(session(add(1, 1, b"B", 100, 1_000_000, 10) + delete(1, 1, 11)))
        (batch,) = itchl3.top_levels(path, ["S1"], depth=3, market="Q")
        columns = batch["S1"]
        dtypes = {"timestamp": "u8", "type": "S1", "ref": "u8", "a2_crossed": "?", "a1": "u1",
                  "bid_levels": "u1", "bid_price": "u4", "bid_shares": "u8", "ask_levels": "u1",
                  "ask_price": "u4", "ask_shares": "u8"}
        self.assertEqual({k: v.dtype for k, v in columns.items()},
                         {k: np.dtype(v) for k, v in dtypes.items()})
        self.assertEqual(list(columns), list(dtypes))
        self.assertEqual(columns["type"].tolist(), [b"A", b"D"])
        self.assertEqual(columns["bid_levels"].tolist(), [1, 0])
        self.assertEqual(columns["bid_price"].tolist(), [[1_000_000, 0, 0], [0, 0, 0]])
        self.assertEqual(columns["bid_shares"].tolist(), [[100, 0, 0], [0, 0, 0]])
        self.assertEqual(columns["ask_price"].shape, (2, 3))

    def test_batches_of_n_messages(self):
        # 8 messages before the body, then 6 adds and 6 deletes, then 3 events and the end frame.
        body = b"".join(add(1, ref, b"S", ref, 1_000_000 + ref, ref) for ref in range(1, 7))
        body += b"".join(delete(1, ref, 10 + ref) for ref in range(1, 7))
        path = self.file(session(body, locates=5))
        whole = top_rows(path, ["S1"])
        self.assertEqual(len(whole["S1"]), 12)
        batches = list(itchl3.top_levels(path, ["S1"], market="Q", n=4))
        self.assertEqual([len(b["S1"]["timestamp"]) if b else 0 for b in batches],
                         [0, 0, 4, 4, 4, 0])
        self.assertEqual(top_rows(path, ["S1"], n=4), whole)

    def test_a_depth_outside_1_to_16(self):
        path = self.file(session(b""))
        for depth in (0, 17, -1):
            with (self.subTest(depth=depth),
                  self.assertRaisesRegex(ValueError, f"depth must be 1 to 16, not {depth}$")):
                itchl3.top_levels(path, ["S1"], depth=depth, market="Q")

    def test_a_batch_of_fewer_than_one_message(self):
        path = self.file(session(add(1, 1, b"B", 100, 1_000_000, 10)))
        for n in (0, -1):
            with (self.subTest(n=n),
                  self.assertRaisesRegex(ValueError, f"n must be at least 1, not {n}$")):
                itchl3.top_levels(path, ["S1"], market="Q", n=n)

    def test_a_symbol_it_cannot_give(self):
        path = self.file(session(add(1, 1, b"B", 100, 1_000_000, 10)))
        with self.assertRaisesRegex(ValueError, "symbol 'TOOLONGSYM' must have 1 to 8 characters"):
            itchl3.top_levels(path, ["TOOLONGSYM"], market="Q")
        with self.assertRaises(TypeError):
            itchl3.top_levels(path, "S1", market="Q")  # a string, not a list of symbols
        with self.assertRaisesRegex(ValueError, "symbol S1 given twice"):
            itchl3.top_levels(path, ["S1", "S1"], market="Q")
        with self.assertRaisesRegex(ValueError, "market"):
            itchl3.top_levels(path, ["S1"], market="X")
        batches = itchl3.top_levels(path, ["S1", "NONE"], market="Q")
        self.assertEqual(next(batches)["S1"]["ref"].tolist(), [1])
        with self.assertRaisesRegex(ValueError, "symbol NONE was never announced"):
            next(batches)

    def test_an_error_after_rows_comes_after_them(self):
        data = session(add(1, 1, b"B", 100, 1_000_000, 10))
        path = self.file(data[:-35])  # cut inside the System Event M
        batches = itchl3.top_levels(path, ["S1"], market="Q")
        self.assertEqual(next(batches)["S1"]["ref"].tolist(), [1])
        with self.assertRaises(itchl3.TruncatedStream):
            next(batches)

    def test_an_error_is_raised_again_by_every_later_batch(self):
        bad = add(1, 2, b"Z", 100, 1_000_000, 11)  # side Z: DataError
        path = self.file(session(add(1, 1, b"B", 100, 1_000_000, 10) + bad))
        batches = itchl3.top_levels(path, ["S1"], market="Q")
        self.assertEqual(next(batches)["S1"]["ref"].tolist(), [1])
        for _ in range(3):
            with self.assertRaisesRegex(itchl3.DataError, "Buy/Sell Indicator byte 90"):
                next(batches)


if __name__ == "__main__":
    unittest.main()
