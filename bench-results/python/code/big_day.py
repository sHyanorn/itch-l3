#!/usr/bin/env python3
"""A large synthetic ITCH 5.0 day for memory.py: MESSAGES order messages over SYMBOLS symbols, books
that never cross, executions at the head of the best level's queue (strict price-time priority).
With 6000000 and 1000 it holds 6,002,006 messages and at most 396,796 live orders.

Usage: big_day.py OUT.gz MESSAGES SYMBOLS
"""
import collections
import gzip
import random
import struct
import sys

out_path, total, symbols = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
rng = random.Random(11)
pack = struct.pack
ts = 0
buf = []


def put(mtype, locate, body):
    global ts
    ts += 2000
    p = mtype + pack(">HH", locate, 0) + ts.to_bytes(6, "big") + body
    buf.append(pack(">H", len(p)) + p)
    if len(buf) >= 200_000:
        f.write(b"".join(buf))
        buf.clear()


def name(locate):
    return f"Z{locate:04d}".ljust(8).encode()


class Book:
    __slots__ = ("levels", "mid", "orders", "pos", "refs")

    def __init__(self, locate):
        self.orders = {}  # ref -> [side, shares, price]
        self.refs = []
        self.pos = {}
        self.levels = {b"B": {}, b"S": {}}
        self.mid = 100_000 + 1_000 * locate

    def add(self, ref, side, shares, price):
        self.orders[ref] = [side, shares, price]
        self.pos[ref] = len(self.refs)
        self.refs.append(ref)
        self.levels[side].setdefault(price, collections.deque()).append(ref)

    def remove(self, ref):
        side, _, price = self.orders.pop(ref)
        i = self.pos.pop(ref)
        last = self.refs.pop()
        if last != ref:
            self.refs[i] = last
            self.pos[last] = i
        q = self.levels[side][price]
        q.remove(ref)
        if not q:
            del self.levels[side][price]

    def head(self):
        side = rng.choice((b"B", b"S"))
        lv = self.levels[side] or self.levels[b"S" if side == b"B" else b"B"]
        best = (max if lv is self.levels[b"B"] else min)(lv)
        return lv[best][0]


books = [None] + [Book(loc) for loc in range(1, symbols + 1)]
next_ref = 1
match = 1


def new_price(book, side):
    k = rng.randint(1, 15) * 100
    return book.mid - k if side == b"B" else book.mid + k


with gzip.open(out_path, "wb", compresslevel=6) as f:
    put(b"S", 0, b"O")
    for loc in range(1, symbols + 1):
        put(b"R", loc, name(loc) + b"QN" + pack(">I", 100) + b"NC  PN 1N" + pack(">I", 0) + b"N")
    put(b"S", 0, b"S")
    for loc in range(1, symbols + 1):
        put(b"H", loc, name(loc) + b"T" + b"\0" + b"    ")
    put(b"S", 0, b"Q")
    written = 0
    peak = live = 0
    while written < total:
        loc = rng.randint(1, symbols)
        b = books[loc]
        n = len(b.refs)
        roll = rng.random()
        if n < 10 or (roll < 0.43 and n < 400):
            side = rng.choice((b"B", b"S"))
            shares = rng.randint(1, 20) * 100
            price = new_price(b, side)
            ref = next_ref
            next_ref += rng.randint(1, 3)
            body = pack(">Q", ref) + side + pack(">I", shares) + name(loc) + pack(">I", price)
            if roll < 0.03:
                put(b"F", loc, body + b"MPID")
            else:
                put(b"A", loc, body)
            b.add(ref, side, shares, price)
            live += 1
        elif roll < 0.51:
            ref = b.head()
            o = b.orders[ref]
            shares = rng.randint(1, o[1])
            if roll < 0.50:
                put(b"E", loc, pack(">QIQ", ref, shares, match))
            else:
                put(b"C", loc, pack(">QIQ", ref, shares, match) + b"Y" + pack(">I", o[2]))
            match += 1
            o[1] -= shares
            if o[1] == 0:
                b.remove(ref)
                live -= 1
        elif roll < 0.58:
            ref = b.refs[rng.randrange(n)]
            o = b.orders[ref]
            shares = rng.randint(1, o[1])
            put(b"X", loc, pack(">QI", ref, shares))
            o[1] -= shares
            if o[1] == 0:
                b.remove(ref)
                live -= 1
        elif roll < 0.90:
            ref = b.refs[rng.randrange(n)]
            put(b"D", loc, pack(">Q", ref))
            b.remove(ref)
            live -= 1
        else:
            old = b.refs[rng.randrange(n)]
            side = b.orders[old][0]
            new = next_ref
            next_ref += 1
            shares = rng.randint(1, 20) * 100
            price = new_price(b, side)
            put(b"U", loc, pack(">QQII", old, new, shares, price))
            b.remove(old)
            b.add(new, side, shares, price)
        written += 1
        peak = max(peak, live)
    for code in (b"M", b"E", b"C"):
        put(b"S", 0, code)
    # no end frame: MeatPy 0.5.0 stops on a payload of length zero
    f.write(b"".join(buf))
print("messages", written + 3 + 2 * symbols + 3, "peak_live", peak)
