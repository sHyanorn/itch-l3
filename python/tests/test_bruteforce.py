"""T8: top_levels gives, at depths 1, 5 and 16, the rows of a book written here as plainly as possible,
on the four synthetic days of T3, on README.md's sample day and on a day of large values; a2_crossed, which needs the trading
states, is left to T5 and test_top. examples/best_quote.txt, which CI compares with what
examples/best_quote.cpp prints for SYM1 on the sample day, holds that book's changes of the best quote.

Run: python3 -m unittest discover -s python/tests
"""

import gzip
import tempfile
import unittest
from pathlib import Path

from days import DAYS, ROOT, top_rows, write
from test_top import large_values


def u(p, at, size):
    return int.from_bytes(p[at:at + size], "big")


def bruteforce(path):
    """The rows, the trades and the orders of the announced symbols. Live orders are kept in a dict, each side's
    levels in a dict of price to [shares, orders].

    rows is {symbol: [(index, locate, timestamp, type, ref, a1, bids, asks)]} after each order
    message, index being its number in the file from 0, ref the new one for U, and bids and asks the
    levels sorted from the best price. A message that A1 refuses changes nothing; a1 is 1 for an
    unknown reference, 2 for another locate's order, 3 for more shares than the order has, 4 for an
    add or a replace whose new reference is live, and 0 otherwise.

    trades is [(index, locate, timestamp, type, match, side, price, shares, bid price, bid shares, ask
    price, ask shares, cross type)], the quote taken before the message, for each E, each C with
    Printable Y, each P and each Q of some shares; an E or C that A1 refuses gives none.

    orders is [(index, locate, timestamp, type, ref, old ref, side, price, shares, remaining)] for each
    order message that A1 does not refuse."""
    with gzip.open(path, "rb") as f:
        data = f.read()
    orders, levels, symbols = {}, {}, {}  # orders: ref -> [locate, side, price, shares]
    rows, trades, changes = {}, [], []

    def change(order, shares, count):
        """The order's level gains shares and count orders, and goes once it holds none."""
        side = levels.setdefault(tuple(order[:2]), {})
        level = side.setdefault(order[2], [0, 0])
        level[0] += shares
        level[1] += count
        if level[1] == 0:
            del side[order[2]]

    def sides(locate):
        """The locate's bids and asks as (price, shares), each from the best."""
        return [sorted(((price, level[0]) for price, level in levels.get((locate, s), {}).items()),
                       reverse=s == "B") for s in "BS"]

    def trade(match, side, price, shares, cross=" "):
        if locate in symbols:
            quote = [(side or [(0, 0)])[0] for side in sides(locate)]
            trades.append((index, locate, timestamp, mtype, match, side, price, shares, *quote[0], *quote[1],
                           cross))

    pos, index = 0, -1
    while (n := u(data, pos, 2)) > 0:
        p, pos, index = data[pos + 2:pos + 2 + n], pos + 2 + n, index + 1
        mtype, locate, timestamp, ref = chr(p[0]), u(p, 1, 2), u(p, 5, 6), u(p, 11, 8)
        if mtype == "R":
            symbols[locate] = p[11:19].decode().rstrip()
        elif mtype == "P":
            trade(u(p, 36, 8), chr(p[19]), u(p, 32, 4), u(p, 20, 4))
        elif mtype == "Q" and u(p, 11, 8) > 0:
            trade(u(p, 31, 8), " ", u(p, 27, 4), u(p, 11, 8), chr(p[39]))
        if mtype not in "AFECXDU":
            continue
        o, kind, taken = orders.get(ref), 0, 0
        if mtype in "AF":
            if o:
                kind = 4
            else:
                orders[ref] = o = [locate, chr(p[19]), u(p, 32, 4), u(p, 20, 4)]
                change(o, o[3], 1)
        elif o is None:
            kind = 1
        elif o[0] != locate:
            kind = 2
        elif mtype in "ECX" and u(p, 19, 4) > o[3]:
            kind = 3
        elif mtype in "ECX":
            if mtype == "E" or (mtype == "C" and p[31:32] == b"Y"):
                trade(u(p, 23, 8), o[1], o[2] if mtype == "E" else u(p, 32, 4), u(p, 19, 4))
            taken = u(p, 19, 4)
            o[3] -= taken
            change(o, -taken, 0 if o[3] else -1)
            if not o[3]:
                del orders[ref]
        elif mtype == "U" and u(p, 19, 8) in orders:
            kind = 4
        else:  # D, or U's removal of the original before its new order
            change(orders.pop(ref), -o[3], -1)
            taken, o[3] = o[3], 0
            if mtype == "U":
                orders[u(p, 19, 8)] = o = [locate, o[1], u(p, 31, 4), u(p, 27, 4)]
                change(o, o[3], 1)
        if locate in symbols:
            ref = u(p, 19, 8) if mtype == "U" else ref
            rows.setdefault(symbols[locate], []).append(
                (index, locate, timestamp, mtype, ref, kind, *sides(locate)))
            if not kind:
                changes.append((index, locate, timestamp, mtype, ref, u(p, 11, 8) if mtype == "U" else 0, o[1],
                                u(p, 32, 4) if mtype == "C" else o[2], o[3] if mtype in "AFU" else taken, o[3]))
    return rows, trades, changes


def as_dump(rows, depth):
    """The rows in the form of days.top_rows without its a2_crossed field."""
    def fields(bids, asks):
        for k in range(depth):
            for side in (bids, asks):
                yield from map(str, side[k]) if k < len(side) else ("", "")
    return {symbol: [",".join([*map(str, row), *fields(bids, asks)]) for *row, bids, asks in r]
            for symbol, r in rows.items()}


def quote_lines(rows):
    """The lines of examples/best_quote.cpp from a symbol's rows of bruteforce."""
    last = ((0, 0), (0, 0))
    for _, _, timestamp, _, _, _, bids, asks in rows:
        quote = tuple((side or [(0, 0)])[0] for side in (bids, asks))
        if quote != last:
            (bid, bid_shares), (ask, ask_shares) = last = quote
            yield f"{timestamp} {bid} x {bid_shares}, {ask} x {ask_shares}\n"


class Bruteforce(unittest.TestCase):
    def test_the_expected_output_of_the_cpp_example(self):
        rows, _, _ = bruteforce(ROOT / "examples" / "sample.itch.gz")
        expected = (ROOT / "examples" / "best_quote.txt").read_text()
        self.assertEqual("".join(quote_lines(rows["SYM1"])), expected)

    def test_top_levels_agrees_with_a_bruteforce_book(self):
        with tempfile.TemporaryDirectory() as tmp:
            days = {name: write(name, tmp) for name in DAYS}
            days["sample"] = ROOT / "examples" / "sample.itch.gz"
            days["large values"] = Path(tmp) / "large.gz"
            days["large values"].write_bytes(gzip.compress(large_values()))
            for name, path in days.items():
                expected, _, _ = bruteforce(path)
                self.assertTrue(expected)
                for depth in (1, 5, 16):
                    with self.subTest(day=name, depth=depth):
                        want = as_dump(expected, depth)
                        got = {s: [",".join(r.split(",")[:5] + r.split(",")[6:]) for r in rows]
                               for s, rows in top_rows(path, sorted(expected), depth=depth).items()}
                        self.assertEqual(sorted(got), sorted(want))
                        for symbol, rows in want.items():
                            # The first row that differs, as a whole diff of the day would take minutes.
                            i = next((i for i, (a, b) in enumerate(zip(got[symbol], rows)) if a != b),
                                     min(len(rows), len(got[symbol])))
                            self.assertEqual(got[symbol][i:i + 1], rows[i:i + 1], f"{symbol}, row {i}")


if __name__ == "__main__":
    unittest.main()
