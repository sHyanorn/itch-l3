"""T8: top_levels gives the rows of `itchl3 dump` for the cases of tests/test_dump.cpp, as one table
of numpy columns for each n messages, joins to the Reader's messages by index, tells what the book
refused, and refuses a depth outside 1 to 16 and a symbol it cannot give.

Run: python3 -m unittest discover -s python/tests
"""

import functools
import gzip
import importlib
import importlib.util
import itertools
import os
import struct
import tempfile
import unittest

import itchl3
import numpy as np
from days import DAYS, top_rows, write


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


def executed(locate, ref, shares, ts, match=0):
    return message(b"E", locate, ts, struct.pack(">QIQ", ref, shares, match))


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


def large_values():
    """A day whose prices are just below 2^32 and whose level shares, times, references and match
    numbers are above it."""
    ts, big, bid, ask = 34_200_000_000_000, 1 << 40, 4_294_967_000, 4_294_967_100
    return session(b"".join(
        add(1, big + k, side, 4_000_000_000, price, ts + k)
        for k, (side, price) in enumerate([(b"B", bid), (b"B", bid), (b"S", ask), (b"S", ask)]))
        + executed(1, big, 7, ts + 4, match=big + 1) + executed(1, big + 2, 7, ts + 5, match=big + 2))


def quote_before(table, rows, index, side):
    """The best price and shares of a side in the last of a symbol's rows below index, as the first
    two values of Reader.best."""
    at = np.searchsorted(table["index"][rows], index)
    if at == 0 or table[f"{side}_levels"][rows[at - 1]] == 0:
        return None
    return tuple(int(table[f"{side}_{k}_1"][rows[at - 1]]) for k in ("price", "shares"))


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
            "5,1,10,A,1,0,0,1000000,100,,,,,,",  # O, S1, S2, S and Q are messages 0 to 4
            "7,1,12,F,3,0,0,1000000,100,1010000,30,,,,",
            "8,1,13,E,1,0,0,1000000,60,1010000,30,,,,",
            "9,1,14,U,4,0,0,1000000,60,1020000,20,,,,",
            "10,1,15,A,5,0,0,1000000,60,1020000,20,990000,7,,",
            "11,1,16,D,9,0,1,1000000,60,1020000,20,990000,7,,",
        ]})

    def test_an_execution_that_failed_a2_on_a_crossed_book(self):
        path = self.file(session(
            trading(1, b"T")
            + add(1, 1, b"B", 100, 1_000_000, 10)
            + add(1, 2, b"B", 100, 990_000, 11)
            + add(1, 3, b"S", 100, 980_000, 12)  # the book is now crossed
            + executed(1, 2, 10, 13)  # not at the best bid: K3 if the references agree
            + executed(1, 1, 10, 14)))  # at the best bid: passes A2
        for symbols in (["S1"], None):
            with self.subTest(symbols=symbols):
                rows = top_rows(path, symbols, depth=2)["S1"]
                self.assertEqual(rows[3:], ["8,1,13,E,2,1,0,1000000,100,980000,100,990000,90,,",
                                            "9,1,14,E,1,0,0,1000000,90,980000,100,990000,90,,"])

    def test_a2_of_a_symbol_announced_late(self):
        """An E that failed A2 before the symbol's directory message is not told by its first row."""
        path = self.file(session(
            trading(1, b"T")
            + add(1, 1, b"B", 100, 1_000_000, 10)
            + add(1, 2, b"B", 100, 990_000, 11)
            + add(1, 3, b"S", 100, 980_000, 12)  # the book is now crossed
            + executed(1, 2, 10, 13)  # not at the best bid, and no row yet
            + directory(1, "S1", 14)
            + executed(1, 1, 10, 15)  # at the best bid: passes A2
            + executed(1, 2, 10, 16), locates=0))
        self.assertEqual(top_rows(path, ["S1"], depth=1), {"S1": [
            "9,1,15,E,1,0,0,1000000,90,980000,100", "10,1,16,E,2,1,0,1000000,90,980000,100"]})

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
        batches = itchl3.top_levels(path, ["S1"], market="Q")
        (batch,) = batches
        self.assertEqual(batch["timestamp"].tolist(), [10, 12, 13, 14, 15, 17, 18])
        self.assertEqual(batch["a1"].tolist(), [0, 1, 2, 3, 4, 0, 0])
        # Of every symbol, S2's delete included.
        self.assertEqual(batches.refused, {"unknown_reference": 2, "other_locate": 1,
                                           "too_many_shares": 1, "reference_already_live": 1})

    def test_a_locate_announced_again_for_another_symbol_stops_the_rows(self):
        path = self.file(session(
            add(1, 1, b"B", 100, 1_000_000, 10) + directory(1, "S9", 11)
            + add(1, 2, b"B", 5, 990_000, 12)))
        self.assertEqual(top_rows(path, ["S1"], depth=1), {"S1": ["4,1,10,A,1,0,0,1000000,100,,"]})

    def test_the_columns(self):
        path = self.file(session(
            add(1, 1, b"B", 100, 1_000_000, 10) + add(2, 2, b"S", 5, 1_010_000, 11)
            + delete(1, 1, 12), locates=2))
        (batch,) = itchl3.top_levels(path, ["S2", "S1"], depth=2, market="Q")
        dtypes = {"index": "u8", "locate": "u2", "timestamp": "u8", "type": "S1", "ref": "u8",
                  "a2_crossed": "?", "a1": "u1", "bid_levels": "u1", "ask_levels": "u1",
                  "bid_price_1": "i8", "bid_shares_1": "i8", "ask_price_1": "i8", "ask_shares_1": "i8",
                  "bid_price_2": "i8", "bid_shares_2": "i8", "ask_price_2": "i8", "ask_shares_2": "i8"}
        self.assertEqual(list(batch), list(dtypes))
        self.assertEqual({k: v.dtype for k, v in batch.items()},
                         {k: np.dtype(v) for k, v in dtypes.items()})
        self.assertEqual({v.shape for v in batch.values()}, {(3,)})
        # The rows of both symbols in file order, whatever the order of the list.
        self.assertEqual(batch["index"].tolist(), [5, 6, 7])
        self.assertEqual(batch["locate"].tolist(), [1, 2, 1])
        self.assertEqual(batch["type"].tolist(), [b"A", b"A", b"D"])
        self.assertEqual(batch["bid_levels"].tolist(), [1, 0, 0])
        self.assertEqual(batch["bid_price_1"].tolist(), [1_000_000, 0, 0])
        self.assertEqual(batch["ask_shares_1"].tolist(), [0, 5, 0])
        self.assertEqual(batch["ask_price_2"].tolist(), [0, 0, 0])

    def test_batches_of_n_messages(self):
        # 8 messages before the body, then 6 adds and 6 deletes, then 3 events and the end frame.
        body = b"".join(add(1, ref, b"S", ref, 1_000_000 + ref, ref) for ref in range(1, 7))
        body += b"".join(delete(1, ref, 10 + ref) for ref in range(1, 7))
        path = self.file(session(body, locates=5))
        whole = top_rows(path, ["S1"])
        self.assertEqual(len(whole["S1"]), 12)
        batches = list(itchl3.top_levels(path, ["S1"], market="Q", n=4))
        self.assertEqual([len(b["index"]) for b in batches], [0, 0, 4, 4, 4, 0])
        # A batch without rows has every column, at its type.
        for batch in batches:
            self.assertEqual({k: v.dtype for k, v in batch.items()},
                             {k: v.dtype for k, v in batches[2].items()})
        self.assertEqual(top_rows(path, ["S1"], n=4), whole)
        self.assertEqual(top_rows(path, ["S1"], n=1), whole)

    def test_nine_symbols(self):
        names = [f"S{n}" for n in range(1, 10)]
        path = self.file(session(b"".join(add(n, n, b"B", n, 1_000_000, n) for n in range(1, 10)), locates=9))
        batches = itchl3.top_levels(path, names, depth=1, market="Q")
        (batch,) = batches
        self.assertEqual(batch["bid_shares_1"].tolist(), list(range(1, 10)))
        self.assertEqual(batches.symbols, dict(enumerate(names, 1)))

    def test_every_symbol(self):
        """Without symbols: the rows of every locate, one that the file never announces included, and at
        regular times in the order of the locates."""
        path = self.file(session(directory(3, "S3") + directory(2, "S2") + add(2, 1, b"B", 5, 100, 10)
                                 + add(4, 2, b"S", 6, 200, 11) + add(3, 3, b"B", 7, 300, 12) + delete(2, 1, 13)))
        batches = itchl3.top_levels(path, market="Q", depth=1)
        (batch,) = batches
        self.assertEqual([batch[c].tolist() for c in ("locate", "bid_shares_1", "ask_shares_1")],
                         [[2, 4, 3, 2], [5, 0, 7, 0], [0, 6, 0, 0]])
        self.assertEqual(batches.symbols, {1: "S1", 3: "S3", 2: "S2"})
        (batch,) = itchl3.top_levels(path, None, market="Q", depth=1, every=6)
        self.assertEqual([batch[c].tolist() for c in ("timestamp", "locate", "bid_shares_1")],
                         [[12, 12, 12], [2, 3, 4], [5, 7, 0]])

    def test_no_symbol(self):
        """An empty list, as a filter that found nothing gives it, is no symbol and not every one: tables
        with every column and no row, in trades and orders too."""
        path = self.file(session(add(1, 1, b"B", 5, 100, 10) + executed(1, 1, 5, 11)))
        for name, options in (("top_levels", {"market": "Q"}), ("trades", {}), ("orders", {})):
            with self.subTest(function=name):
                (none,) = getattr(itchl3, name)(path, [], **options)
                (one,) = getattr(itchl3, name)(path, ["S1"], **options)
                self.assertEqual([(c, len(v), v.dtype) for c, v in none.items()],
                                 [(c, 0, v.dtype) for c, v in one.items()])

    def test_a_batch_makes_a_dataframe(self):
        path = self.file(session(add(1, 1, b"B", 100, 1_000_000, 10) + delete(1, 1, 11)))
        for name in ("pandas", "polars"):
            with self.subTest(library=name):
                if importlib.util.find_spec(name) is None:
                    self.skipTest(f"{name} is not installed")
                library = importlib.import_module(name)
                frames = [library.DataFrame(b) for b in itchl3.top_levels(path, ["S1"], market="Q", n=4)]
                self.assertEqual([f.shape for f in frames], [(0, 29), (2, 29), (0, 29)])
                self.assertEqual(library.concat(frames)["bid_price_1"].to_list(), [1_000_000, 0])

    def test_the_rows_join_to_the_messages_by_index(self):
        """On T3's days, the row before each execution and trade of a symbol, found by index, is the
        best quote of a Reader stepped to that message; the row of an execution is the one after."""
        days = {name: write(name, self.dir.name) for name in DAYS}
        for name, path in days.items():
            symbols = sorted({s.decode().rstrip() for b in itchl3.Reader(path) if "R" in b
                              for s in b["R"]["stock"]})
            table = {}
            for batch in itchl3.top_levels(path, symbols, depth=1, market="Q", n=1000):
                for k, column in batch.items():
                    table.setdefault(k, []).append(column)
            table = {k: np.concatenate(v) for k, v in table.items()}
            trades = sorted((i, locate, mtype) for b in itchl3.Reader(path) for mtype in "ECP" if mtype in b
                            for i, locate in zip(b[mtype]["index"].tolist(), b[mtype]["locate"].tolist()))
            self.assertTrue(trades)
            rows_of = {locate: np.flatnonzero(table["locate"] == locate) for _, locate, _ in trades}
            reader = itchl3.Reader(path, book=True)
            for index, locate, mtype in trades:
                for upto in (index, index + 1):  # before the message, then after it
                    reader.advance(upto - reader.messages)
                    for side, letter in (("bid", "B"), ("ask", "S")):
                        best = reader.best(locate, letter)
                        self.assertEqual(quote_before(table, rows_of[locate], upto, side), best and best[:2],
                                         (name, index, mtype, upto, side))

    def test_what_the_iterator_tells_as_of_the_last_batch(self):
        # Messages 0 to 4 are O, S1, S2, S and Q; one frame of an unknown type is no message.
        path = self.file(session(add(1, 1, b"B", 100, 1_000_000, 10) + delete(1, 9, 11)
                                 + frame(b"Z" + bytes(9)), locates=2))
        none = dict.fromkeys(("unknown_reference", "other_locate", "too_many_shares",
                              "reference_already_live"), 0)
        batches = itchl3.top_levels(path, ["S2"], market="Q", n=2)
        self.assertEqual((batches.symbols, batches.refused, batches.unknown_types), ({}, none, {}))
        next(batches)  # O and S1
        self.assertEqual((batches.symbols, batches.refused), ({}, none))
        next(batches)  # S2 and S
        self.assertEqual((batches.symbols, batches.refused), ({2: "S2"}, none))
        for _ in batches:
            pass
        self.assertEqual((batches.symbols, batches.refused, batches.unknown_types),
                         ({2: "S2"}, none | {"unknown_reference": 1}, {"0x5a": 1}))

    def test_a_file_with_a_gap(self):
        """Without 1,000 of its messages, a day's refused is that of a Reader and is not zero."""
        with gzip.open(write("synth", self.dir.name), "rb") as f:
            stream = f.read()
        offsets, pos = [], 0
        while pos < len(stream):
            offsets.append(pos)
            pos += 2 + struct.unpack_from(">H", stream, pos)[0]
        path = self.file(stream[:offsets[10_000]] + stream[offsets[11_000]:])
        reader = itchl3.Reader(path, book=True)
        reader.advance(1 << 30)
        batches = itchl3.top_levels(path, ["SYM1"], market="Q")
        for _ in batches:
            pass
        self.assertEqual(batches.refused, reader.refused)
        self.assertGreater(batches.refused["unknown_reference"], 0)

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
        with self.assertRaisesRegex(ValueError, "symbol S1 given twice"):
            itchl3.top_levels(path, ["S1", "S1"], market="Q")
        with self.assertRaisesRegex(ValueError, "market"):
            itchl3.top_levels(path, ["S1"], market="X")
        batches = itchl3.top_levels(path, ["S1", "NONE"], market="Q")
        self.assertEqual(next(batches)["ref"].tolist(), [1])
        with self.assertRaisesRegex(ValueError, "symbol NONE was never announced"):
            next(batches)
        self.assertEqual(batches.symbols, {1: "S1"})  # still readable after an error

    def test_one_text_is_no_list_of_symbols(self):
        """numpy's text above all, which is a sequence of its letters: here S, 1 and 2, three other symbols."""
        path = self.file(event(b"O") + b"".join(directory(n, s) for n, s in enumerate(("S12", "S", "1", "2"), 1))
                         + add(1, 1, b"B", 100, 1_000_000, 10) + event(b"C") + frame(b""))
        calls = {"top_levels": functools.partial(itchl3.top_levels, market="Q"), "trades": itchl3.trades,
                 "orders": itchl3.orders}
        for (name, call), text in itertools.product(calls.items(), ("S12", np.array(["S12"])[0], b"S12")):
            with (self.subTest(call=name, text=text),
                  self.assertRaisesRegex(TypeError, r'^symbols must be a list, such as \["MSFT"\], not .*S12')):
                call(path, text)
        lists = [["S12"], ("S12",), np.array(["S12"])]
        lists += [importlib.import_module(name).Series(["S12"]) for name in ("pandas", "polars")
                  if importlib.util.find_spec(name)]
        for (name, call), symbols in itertools.product(calls.items(), lists):
            with self.subTest(call=name, symbols=type(symbols)):
                batches = call(path, symbols)
                next(batches)
                self.assertEqual(batches.symbols, {1: "S12"})

    def test_an_error_after_rows_comes_after_them(self):
        data = session(add(1, 1, b"B", 100, 1_000_000, 10))
        path = self.file(data[:-35])  # cut inside the System Event M
        batches = itchl3.top_levels(path, ["S1"], market="Q")
        self.assertEqual(next(batches)["ref"].tolist(), [1])
        with self.assertRaises(itchl3.TruncatedStream):
            next(batches)

    def test_an_error_is_raised_again_by_every_later_batch(self):
        bad = add(1, 2, b"Z", 100, 1_000_000, 11)  # side Z: DataError
        path = self.file(session(add(1, 1, b"B", 100, 1_000_000, 10) + bad))
        batches = itchl3.top_levels(path, ["S1"], market="Q")
        self.assertEqual(next(batches)["ref"].tolist(), [1])
        for _ in range(3):
            with self.assertRaisesRegex(itchl3.DataError, "Buy/Sell Indicator byte 90"):
                next(batches)
        self.assertEqual((batches.symbols, batches.unknown_types), ({1: "S1"}, {}))
        self.assertEqual(sum(batches.refused.values()), 0)


if __name__ == "__main__":
    unittest.main()
