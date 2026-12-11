#!/usr/bin/env python3
"""Writes a synthetic day for the smoke test of the probe (smoke.sh): two symbols in a whole
session, about 300,000 book messages with rising order references. Orders leave soon after they
arrive or after a long rest, so the references named span ages from 0 to above 2^18 and pages of a
paged index empty and are reused. The same seed gives the same file.

Usage: synth_day.py OUT.gz
"""

import gzip
import random
import struct
import sys

NAMES = {1: b"SYNTHA  ", 2: b"SYNTHB  "}
MESSAGES = 300_000


def frame(payload):
    return struct.pack(">H", len(payload)) + payload


class Day:
    def __init__(self):
        self.ts = 0
        self.out = []

    def put(self, mtype, locate, body):
        self.ts += 1
        head = mtype + struct.pack(">HH", locate, 0) + self.ts.to_bytes(6, "big")
        self.out.append(frame(head + body))

    def system(self, code):
        self.put(b"S", 0, code)

    def directory(self, locate):
        self.put(b"R", locate, NAMES[locate] + b"QN" + struct.pack(">I", 100) + b"NC  PN 1N"
                 + struct.pack(">I", 0) + b"N")

    def add(self, locate, ref, side, shares, price):
        self.put(b"A", locate, struct.pack(">Q", ref) + side + struct.pack(">I", shares)
                 + NAMES[locate] + struct.pack(">I", price))


def main():
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    rng = random.Random(20251128)
    d = Day()
    d.system(b"O")
    for locate in NAMES:
        d.directory(locate)
    d.system(b"S")
    d.system(b"Q")
    ref = 0
    recent = []  # (ref, locate, side, shares): leave within a few hundred messages
    resting = []  # the same, left to rest; from time to time the oldest half leaves in one sweep

    def new_order():
        nonlocal ref
        ref += rng.choice((1, 1, 1, 2, 37))
        locate = rng.choice((1, 2))
        side = rng.choice((b"B", b"S"))
        shares = 100 * rng.randint(1, 9)
        tick = rng.randint(0, 39)
        price = 1_000_000 - 100 * (tick + 1) if side == b"B" else 1_000_000 + 100 * (tick + 1)
        return (ref, locate, side, shares), price

    for n in range(MESSAGES):
        roll = rng.random()
        if n % 60_000 == 59_999:
            for order in resting[: len(resting) // 2]:
                d.put(b"D", order[1], struct.pack(">Q", order[0]))
            del resting[: len(resting) // 2]
        elif roll < 0.45 or not recent:
            order, price = new_order()
            d.add(order[1], order[0], order[2], order[3], price)
            (resting if rng.random() < 0.2 else recent).append(order)
        else:
            i = rng.randrange(min(len(recent), 300)) if roll < 0.9 else rng.randrange(len(recent))
            old, locate, side, shares = recent[i]
            kind = rng.random()
            if kind < 0.6:
                d.put(b"D", locate, struct.pack(">Q", old))
                recent.pop(i)
            elif kind < 0.75 and shares > 100:
                d.put(b"X", locate, struct.pack(">QI", old, 100))
                recent[i] = (old, locate, side, shares - 100)
            elif kind < 0.9:
                d.put(b"E", locate, struct.pack(">QIQ", old, shares, d.ts + 1))
                recent.pop(i)
            else:
                order, price = new_order()
                d.put(b"U", locate, struct.pack(">QQII", old, order[0], shares, price))
                recent[i] = (order[0], locate, side, shares)
    d.system(b"M")
    d.system(b"E")
    d.system(b"C")
    with gzip.open(sys.argv[1], "wb", compresslevel=6) as f:
        f.write(b"".join(d.out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
