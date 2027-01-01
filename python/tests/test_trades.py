"""T8: trades gives, on the four synthetic days of T3, on README.md's sample day and on a day of large
values, the executions that count in the day's volume and the quote before each, as the plain book of
test_bruteforce and as the Reader's own columns have them. The generators write no Trade, no Cross
Trade and no C marked non-printable, so each day is read again with these added.

Run: python3 -m unittest discover -s python/tests
"""

import gzip
import hashlib
import os
import struct
import tempfile
import unittest
from pathlib import Path

import itchl3
import numpy as np
from days import DAYS, ROOT, write
from test_bruteforce import bruteforce
from test_top import (
    add,
    cancel,
    directory,
    event,
    executed,
    frame,
    large_values,
    message,
    replace,
    session,
    trading,
)

DTYPES = {"index": "u8", "locate": "u2", "timestamp": "u8", "type": "S1", "match": "u8", "side": "S1",
          "price": "i8", "shares": "i8", "bid_price": "i8", "bid_shares": "i8", "ask_price": "i8",
          "ask_shares": "i8", "cross_type": "S1"}
# The tables that itchl3 3.0.0 gives for a list of symbols, as test_a_list_gives_the_bytes_of_3_0_0
# hashes them.
OF_3_0_0 = "be9068076d37b69c877fc8de6f129a15b96e00549839a4570ba1107c44c0ca33"


def executed_at(locate, ref, shares, price, printable, ts, match=0):
    return message(b"C", locate, ts, struct.pack(">QIQ", ref, shares, match) + printable
                   + struct.pack(">I", price))


def trade(locate, side, shares, price, ts, match=0):
    return message(b"P", locate, ts, bytes(8) + side + struct.pack(">I", shares) + b"SYM     "
                   + struct.pack(">IQ", price, match))


def cross(locate, shares, price, ts, match=0, kind=b"O"):
    return message(b"Q", locate, ts, struct.pack(">Q", shares) + b"SYM     "
                   + struct.pack(">IQ", price, match) + kind)


def with_every_trade(stream):
    """The day with every third C marked non-printable and, after every tenth order message, a P, a Q
    and a Q of no shares under its locate."""
    out, pos, orders, cs = [], 0, 0, 0
    while pos < len(stream) and (n := struct.unpack_from(">H", stream, pos)[0]) > 0:
        p, pos = bytearray(stream[pos + 2:pos + 2 + n]), pos + 2 + n
        if p[:1] == b"C":
            cs += 1
            if cs % 3 == 0:
                p[31:32] = b"N"
        out.append(frame(bytes(p)))
        if p[0] in b"AFECXDU":
            orders += 1
            if orders % 10 == 0:
                locate, ts = struct.unpack_from(">H", p, 1)[0], int.from_bytes(p[5:11], "big")
                out += [trade(locate, b"BS"[orders // 10 % 2:][:1], orders, 100_000 + orders, ts, orders),
                        cross(locate, orders << 32, 200_000 + orders, ts, orders + 1),
                        cross(locate, 0, 0, ts)]
    return b"".join(out) + stream[pos:]


def table(path, symbols, n=1000):
    """The day's trades as one table."""
    batches = list(itchl3.trades(path, symbols, n=n))
    return {k: np.concatenate([b[k] for b in batches]) for k in DTYPES}


def rows(columns):
    """The rows as tuples, text as str."""
    return [tuple(v.decode() if isinstance(v, bytes) else v for v in row)
            for row in zip(*(c.astype("O") if c.dtype.kind != "S" else c.tolist()
                             for c in columns.values()))]


def symbols_of(path):
    return sorted({s.decode().rstrip() for b in itchl3.Reader(path) if "R" in b for s in b["R"]["stock"]})


class Trades(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.dir.cleanup)
        cls.days = {name: write(name, cls.dir.name) for name in DAYS}
        cls.days["sample"] = ROOT / "examples" / "sample.itch.gz"
        cls.days["large values"] = Path(cls.dir.name) / "large.gz"
        cls.days["large values"].write_bytes(gzip.compress(large_values()))
        for name, path in list(cls.days.items()):
            more = Path(cls.dir.name) / f"{name}-more.gz"
            more.write_bytes(gzip.compress(with_every_trade(gzip.decompress(path.read_bytes()))))
            cls.days[f"{name} with every trade"] = more

    def file(self, data):
        path = os.path.join(self.dir.name, f"{self.id()}.gz")
        with open(path, "wb") as f:
            f.write(gzip.compress(data))
        return path

    def test_trades_agree_with_a_bruteforce_book(self):
        for name, path in self.days.items():
            with self.subTest(day=name):
                _, want, _ = bruteforce(path)
                self.assertTrue(want)
                got = rows(table(path, symbols_of(path)))
                # The first row that differs, as a whole diff of the day would take minutes.
                i = next((i for i, (a, b) in enumerate(zip(got, want)) if a != b), min(len(got), len(want)))
                self.assertEqual(got[i:i + 1], want[i:i + 1], f"row {i}")

    def test_the_rows_are_the_messages_of_the_reader(self):
        """By index, each row has the shares and the match number of the Reader's message, and each
        symbol's volume is that of its E, its C marked printable, its P and its Q. Every day here is
        free of refused E and C but a1."""
        for name, path in self.days.items():
            if name.startswith("a1"):
                continue
            with self.subTest(day=name):
                trades = table(path, symbols_of(path))
                found, volume = {}, {}
                for batch in itchl3.Reader(path):
                    for mtype in "ECPQ":
                        c = batch.get(mtype, {"index": np.array([])})
                        for i in range(len(c["index"])):
                            if mtype == "C" and c["printable"][i] != b"Y" or c["shares"][i] == 0:
                                continue
                            locate, shares = int(c["locate"][i]), int(c["shares"][i])
                            found[int(c["index"][i])] = (mtype.encode(), locate, shares, int(c["match"][i]))
                            volume[locate] = volume.get(locate, 0) + shares
                got = zip(*(trades[k].tolist() for k in ("index", "type", "locate", "shares", "match")))
                self.assertEqual({i: tuple(row) for i, *row in got}, found)
                self.assertEqual({locate: int(trades["shares"][trades["locate"] == locate].sum())
                                  for locate in volume}, volume)

    def test_each_kind_of_trade(self):
        path = self.file(session(
            trading(1, b"T")
            + trade(1, b"B", 7, 1_005_000, 10, match=1)  # before any order: both sides empty
            + add(1, 1, b"B", 100, 1_000_000, 11)
            + add(1, 2, b"B", 50, 990_000, 12)
            + add(1, 3, b"S", 30, 1_010_000, 13)
            + add(2, 4, b"S", 30, 1_010_000, 14)
            + executed(2, 4, 10, 15)  # another symbol: no row
            # One sell order sweeps two bids: each row has the quote that the row before left.
            + executed(1, 1, 100, 16)
            + executed(1, 2, 20, 16)
            + executed_at(1, 3, 5, 1_009_000, b"Y", 17, match=2)
            + executed_at(1, 3, 5, 1_009_000, b"N", 18)  # in the cross below: no row
            + cancel(1, 2, 5, 19)
            + cross(1, 5_000_000_000, 1_008_000, 20, match=3)
            + cross(1, 0, 0, 21)  # no cross took place: no row
            + replace(1, 3, 5, 40, 1_020_000, 22)
            + executed(1, 3, 1, 23)  # the reference replaced: refused, no row
            + executed(1, 5, 41, 24)  # more than the order has: refused, no row
            + message(b"B", 1, 25, struct.pack(">Q", 2)),  # breaks the C: its row stays
            locates=2))
        trades = itchl3.trades(path, ["S1"])
        (batch,) = trades
        self.assertEqual({k: v.dtype for k, v in batch.items()}, {k: np.dtype(v) for k, v in DTYPES.items()})
        self.assertEqual(list(batch), list(DTYPES))
        self.assertEqual(rows(batch), [
            (6, 1, 10, "P", 1, "B", 1_005_000, 7, 0, 0, 0, 0, " "),
            (12, 1, 16, "E", 0, "B", 1_000_000, 100, 1_000_000, 100, 1_010_000, 30, " "),
            (13, 1, 16, "E", 0, "B", 990_000, 20, 990_000, 50, 1_010_000, 30, " "),
            (14, 1, 17, "C", 2, "S", 1_009_000, 5, 990_000, 30, 1_010_000, 30, " "),
            (17, 1, 20, "Q", 3, " ", 1_008_000, 5_000_000_000, 990_000, 25, 1_010_000, 20, "O"),
        ])
        self.assertEqual(trades.symbols, {1: "S1"})
        self.assertEqual(trades.unknown_types, {})
        self.assertEqual(trades.refused, {"unknown_reference": 1, "other_locate": 0, "too_many_shares": 1,
                                          "reference_already_live": 0})

    def test_a_list_gives_the_bytes_of_3_0_0(self):
        """Every column of 3.0.0, in its order, type and bytes, comes first in each table."""
        sha = hashlib.sha256()
        for batch in itchl3.trades(self.days["sample with every trade"], ["SYM3", "SYM1"], n=500):
            for name, column in list(batch.items())[:12]:
                sha.update(f"{name} {column.dtype} {len(column)}\n".encode() + column.tobytes())
        self.assertEqual(sha.hexdigest(), OF_3_0_0)

    def test_the_whole_market(self):
        """Without symbols: those of every locate, one that the file never announces included. A code
        announced again has its last symbol."""
        path = self.file(session(trade(1, b"B", 7, 1_005_000, 10) + trade(3, b"B", 8, 1_005_000, 11)
                                 + directory(2, "NEW") + trade(2, b"B", 9, 1_005_000, 12), locates=2))
        trades = itchl3.trades(path)
        (batch,) = trades
        self.assertEqual(batch["locate"].tolist(), [1, 3, 2])
        self.assertEqual(trades.symbols, {1: "S1", 2: "NEW"})

    def test_broken_trades(self):
        """broken grows with the batches and names the trades of every symbol, whose rows stay."""
        def broken(locate, match, ts):
            return message(b"B", locate, ts, struct.pack(">Q", match))
        path = self.file(session(trade(1, b"B", 7, 1_005_000, 10, match=5) + broken(1, 5, 11)
                                 + trade(1, b"B", 8, 1_005_000, 12, match=6) + broken(2, (1 << 64) - 1, 13),
                                 locates=2))
        trades = itchl3.trades(path, ["S1"], n=6)
        seen = [(batch["match"].tolist(), trades.broken.tolist()) for batch in trades]
        self.assertEqual(seen, [([5], []), ([6], [5, (1 << 64) - 1])])
        self.assertEqual(trades.broken.dtype, np.dtype("u8"))

    def test_events(self):
        """events grows with the batches and has the index of the last message of each code."""
        path = self.file(session(trade(1, b"B", 7, 1_005_000, 10) + event(b"Q") + trade(1, b"B", 8, 1_005_000, 12)))
        trades = itchl3.trades(path, ["S1"], n=4)
        seen = [(batch["index"].tolist(), trades.events) for batch in trades]
        self.assertEqual(seen, [([], {"O": 0, "S": 2, "Q": 3}), ([4, 6], {"O": 0, "S": 2, "Q": 5, "M": 7}),
                                ([], {"O": 0, "S": 2, "Q": 5, "M": 7, "E": 8, "C": 9})])
        trades = itchl3.trades(self.file(session(event(b"\xff"))))
        next(trades)
        self.assertEqual(trades.events["\xff"], 4)  # a damaged byte is a code like the others

    def test_beside_the_levels(self):
        """top_levels with trades=True gives in each step the table that it gives without, and that of
        trades for the same messages, whose broken and events it has. Where every ends a step before n
        messages the steps differ and the rows do not."""
        def text(tables):
            return [{name: (column.dtype, column.tolist()) for name, column in t.items()} for t in tables]

        def joined(tables):
            return text([{name: np.concatenate([t[name] for t in tables]) for name in tables[0]}])
        for name, path in self.days.items():
            for symbols in (symbols_of(path), symbols_of(path)[:1], None):
                every = 1_000 if name.startswith("sample") else None
                with self.subTest(day=name, symbols=symbols, every=every):
                    options = {"depth": 2, "market": "Q", "every": every, "n": 700}
                    both, alone = itchl3.top_levels(path, symbols, trades=True, **options), itchl3.trades(path, symbols, n=700)
                    levels, trades = zip(*both)
                    self.assertEqual(text(levels), text(itchl3.top_levels(path, symbols, **options)))
                    self.assertEqual(*((joined(trades), joined(list(alone))) if every else (text(trades), text(alone))))
                    self.assertEqual((both.broken.tolist(), both.events), (alone.broken.tolist(), alone.events))
                    self.assertEqual((both.symbols, both.refused), (alone.symbols, alone.refused))

    def test_a_batch_without_trades_has_every_column(self):
        path = self.file(session(add(1, 1, b"B", 100, 1_000_000, 10) + executed(1, 1, 5, 11)))
        batches = list(itchl3.trades(path, ["S1"], n=4))
        self.assertEqual([len(b["index"]) for b in batches], [0, 1, 0])
        for batch in batches:
            self.assertEqual({k: v.dtype for k, v in batch.items()},
                             {k: np.dtype(v) for k, v in DTYPES.items()})

    def test_a_file_with_a_gap(self):
        """An E or C of an order whose add is missing has no row, and refused counts it."""
        path = self.file(session(add(1, 1, b"B", 100, 1_000_000, 10) + executed(1, 2, 5, 11)
                                 + executed_at(1, 3, 5, 1_000_000, b"Y", 12) + executed(1, 1, 5, 13)))
        trades = itchl3.trades(path, ["S1"])
        self.assertEqual([batch["index"].tolist() for batch in trades], [[7]])
        self.assertEqual(trades.refused["unknown_reference"], 2)

    def test_arguments_it_refuses(self):
        path = self.file(session(b""))
        for arguments, error in (({"symbols": ["S1"], "n": 0}, "n must be at least 1"),
                                 ({"symbols": ["S1", "S1"]}, "symbol S1 given twice")):
            with self.subTest(error=error), self.assertRaisesRegex(ValueError, error):
                itchl3.trades(path, **arguments)
        trades = itchl3.trades(path, ["NONE"])
        next(trades)
        with self.assertRaisesRegex(ValueError, "symbol NONE was never announced"):
            next(trades)


if __name__ == "__main__":
    unittest.main()
