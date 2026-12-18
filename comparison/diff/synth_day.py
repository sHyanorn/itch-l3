"""Writes a synthetic day for the tests of the all-symbol comparison (PROTOCOL.md version 4,
section 2.4): a whole session (O, S, Q, M, E, C) with SYMBOLS symbols, each with a book of about 15
levels a side, and order messages of all seven types on live orders only, so that this book and
both references build the same books. An E always executes an order of its side's best level.

With --crossed, three times on locate 1 a bid is added above the best ask, an E executes an ask
order that is not at the best ask while the book is crossed, and the bid is deleted: three E
messages that R-a leaves waiting on K3, with every implementation's book crossed before them.
OUT.crossed.json then lists, for each, the frame of the crossing add and of the E.

Usage: synth_day.py OUT.gz [--seed S] [--messages N] [--crossed]
"""

import argparse
import gzip
import json
import random
import struct

SYMBOLS = 6


def frame(payload):
    return struct.pack(">H", len(payload)) + payload


class Day:
    def __init__(self, seed):
        self.rng = random.Random(seed)
        self.ts = 0
        self.out = []
        self.next_ref = 1
        self.match = 1
        self.orders = {}  # ref -> [locate, side, shares, price]

    def name(self, locate):
        return f"SYM{locate}".ljust(8).encode()

    def put(self, mtype, locate, body):
        self.ts += 1000
        self.out.append(frame(mtype + struct.pack(">HH", locate, 0) + self.ts.to_bytes(6, "big")
                              + body))

    def system(self, code):
        self.put(b"S", 0, code)

    def directory(self, locate):
        self.put(b"R", locate, self.name(locate) + b"QN" + struct.pack(">I", 100)
                 + b"NC  PN 1N" + struct.pack(">I", 0) + b"N")

    def trading(self, locate):
        self.put(b"H", locate, self.name(locate) + b"T" + b"\0" + b"    ")

    def price(self, locate, side):
        mid = 100000 * locate
        step = self.rng.randint(1, 15) * 100
        return mid - step if side == b"B" else mid + step

    def add(self, locate, mpid=False):
        side = self.rng.choice((b"B", b"S"))
        ref, self.next_ref = self.next_ref, self.next_ref + self.rng.randint(1, 3)
        shares = self.rng.randint(1, 20) * 100
        price = self.price(locate, side)
        body = (struct.pack(">Q", ref) + side + struct.pack(">I", shares) + self.name(locate)
                + struct.pack(">I", price))
        if mpid:
            self.put(b"F", locate, body + b"MPID")
        else:
            self.put(b"A", locate, body)
        self.orders[ref] = [locate, side, shares, price]

    def cross(self, locate):
        """A crossing bid, an E on an ask order behind the best ask, the bid deleted."""
        asks = [r for r in self.live(locate) if self.orders[r][1] == b"S"]
        best = min(self.orders[r][3] for r in asks)
        behind = [r for r in asks if self.orders[r][3] > best]
        ref, self.next_ref = self.next_ref, self.next_ref + 1
        price = best + 100
        add_frame = len(self.out)
        self.put(b"A", locate, struct.pack(">Q", ref) + b"B" + struct.pack(">I", 100)
                 + self.name(locate) + struct.pack(">I", price))
        victim = self.rng.choice(behind)
        shares = self.rng.randint(1, self.orders[victim][2])
        e_frame = len(self.out)
        self.put(b"E", locate, struct.pack(">QIQ", victim, shares, self.match))
        self.match += 1
        self.take(victim, shares)
        self.put(b"D", locate, struct.pack(">Q", ref))
        return {"locate": locate, "add_frame": add_frame, "e_frame": e_frame}

    def live(self, locate):
        return [r for r, o in self.orders.items() if o[0] == locate]

    def best_order(self, locate):
        refs = self.live(locate)
        side = self.rng.choice((b"B", b"S"))
        refs = [r for r in refs if self.orders[r][1] == side] or refs
        pick = max if side == b"B" else min
        best = pick(self.orders[r][3] for r in refs)
        return self.rng.choice([r for r in refs if self.orders[r][3] == best])

    def take(self, ref, shares):
        self.orders[ref][2] -= shares
        if self.orders[ref][2] == 0:
            del self.orders[ref]

    def step(self, locate):
        refs = self.live(locate)
        roll = self.rng.random()
        if len(refs) < 40 or roll < 0.40:
            self.add(locate, mpid=roll < 0.04)
            return
        if roll < 0.55:
            ref = self.best_order(locate)
            shares = self.rng.randint(1, self.orders[ref][2])
            self.put(b"E", locate, struct.pack(">QIQ", ref, shares, self.match))
            self.match += 1
            self.take(ref, shares)
        elif roll < 0.58:
            ref = self.best_order(locate)
            shares = self.rng.randint(1, self.orders[ref][2])
            self.put(b"C", locate, struct.pack(">QIQ", ref, shares, self.match) + b"Y"
                     + struct.pack(">I", self.orders[ref][3]))
            self.match += 1
            self.take(ref, shares)
        elif roll < 0.70:
            ref = self.rng.choice(refs)
            shares = self.rng.randint(1, self.orders[ref][2])
            self.put(b"X", locate, struct.pack(">QI", ref, shares))
            self.take(ref, shares)
        elif roll < 0.88:
            ref = self.rng.choice(refs)
            self.put(b"D", locate, struct.pack(">Q", ref))
            del self.orders[ref]
        else:
            old = self.rng.choice(refs)
            new, self.next_ref = self.next_ref, self.next_ref + 1
            side = self.orders[old][1]
            shares = self.rng.randint(1, 20) * 100
            price = self.price(locate, side)
            self.put(b"U", locate, struct.pack(">QQII", old, new, shares, price))
            del self.orders[old]
            self.orders[new] = [locate, side, shares, price]


def day(seed=1, messages=30000, crossed=None):
    d = Day(seed)
    d.system(b"O")
    for locate in range(1, SYMBOLS + 1):
        d.directory(locate)
    d.system(b"S")
    for locate in range(1, SYMBOLS + 1):
        d.trading(locate)
    d.system(b"Q")
    for i in range(messages):
        if crossed is not None and i in (messages // 4, messages // 2, 3 * messages // 4):
            crossed.append(d.cross(1))
        d.step(d.rng.randint(1, SYMBOLS))
    d.system(b"M")
    d.system(b"E")
    d.system(b"C")
    return b"".join(d.out)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("out")
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--messages", type=int, default=30000)
    p.add_argument("--crossed", action="store_true")
    a = p.parse_args()
    crossed = [] if a.crossed else None
    with gzip.open(a.out, "wb") as f:
        f.write(day(a.seed, a.messages, crossed))
    if crossed is not None:
        with open(a.out[:-3] + ".crossed.json", "w") as f:
            json.dump(crossed, f)


if __name__ == "__main__":
    main()
