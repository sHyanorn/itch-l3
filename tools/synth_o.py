#!/usr/bin/env python3
"""Writes a synthetic day with frames of type O among the compared symbols' messages, to show that
the references read the copy without them (PROTOCOL.md version 3, section 5.1).

Usage: synth_o.py OUT.gz [--without-o] [--end-frame]

Two symbols, OSYM (locate 1) and PLAIN (locate 2), in a whole session (O, S, Q, M, E, C); compare
both. Three frames of type O (Direct Listing with Capital Raise Price Discovery, 48 bytes) stand
among their book messages, two under OSYM's locate and one under PLAIN's. Both references stop at
the first of them: martinobdl/ITCH at an unknown type, MeatPy 0.5.0 at a type it does not decode.
With `scripts/martinobdl.sh --drop-o` and `tools/meatpy_dump.py --copy`, `tools/compare.py
--drop-report` should find both symbols met, with every row of this book in agreement.
--without-o writes the same day without the three frames; this book's rows for it are those for
the day with them. --end-frame adds BinaryFILE's end frame, of length zero, after the last
message: the copy keeps it, and the count rule of section 5.1 holds with it.
"""

import gzip
import struct
import sys

from synth_a1 import Day

OSYM, PLAIN = 1, 2
NAMES = {OSYM: b"OSYM    ", PLAIN: b"PLAIN   "}
FRAMES_OF_TYPE_O = 3


class DayWithO(Day):
    def __init__(self, with_o):
        super().__init__()
        self.with_o = with_o

    def directory(self, locate):
        return self.put(b"R", locate, NAMES[locate] + b"QN" + struct.pack(">I", 100)
                        + b"NC  PN 1N" + struct.pack(">I", 0) + b"N")

    def trading(self, locate):
        return self.put(b"H", locate, NAMES[locate] + b"T" + b"\0" + b"    ")

    def add(self, locate, ref, side, shares, price):
        return self.put(b"A", locate, struct.pack(">Q", ref) + side + struct.pack(">I", shares)
                        + NAMES[locate] + struct.pack(">I", price))

    def price_discovery(self, locate):
        """A frame of type O; its timestamp is taken whether or not the frame is written."""
        if not self.with_o:
            self.ts += 1
            return self
        return self.put(b"O", locate, NAMES[locate] + b"Y" + struct.pack(">III", 900_000, 1_100_000, 1_000_000)
                        + struct.pack(">Q", self.ts + 1) + struct.pack(">II", 950_000, 1_050_000))


def day(with_o=True, end_frame=False):
    d = DayWithO(with_o).system(b"O").directory(OSYM).directory(PLAIN).system(b"S").system(b"Q")
    d.trading(OSYM).trading(PLAIN)
    d.add(OSYM, 1, b"B", 100, 1_000_000).add(OSYM, 2, b"S", 50, 1_010_000)
    d.add(PLAIN, 101, b"B", 30, 500_000).add(PLAIN, 102, b"S", 30, 510_000)
    d.price_discovery(OSYM)
    d.add(OSYM, 3, b"B", 10, 1_005_000).executed(OSYM, 3, 4).cancel(OSYM, 3, 1)
    d.price_discovery(PLAIN)
    d.add(PLAIN, 103, b"B", 10, 490_000).replace(PLAIN, 103, 104, 20, 495_000)
    d.price_discovery(OSYM)
    d.delete(OSYM, 2).add(OSYM, 4, b"S", 20, 1_020_000).executed_with_price(OSYM, 4, 5, 1_020_000)
    d.delete(PLAIN, 101).add(PLAIN, 105, b"S", 5, 505_000)
    d.system(b"M").system(b"E").system(b"C")
    return b"".join(d.out) + (struct.pack(">H", 0) if end_frame else b"")


def main():
    flags = set(sys.argv[2:])
    if len(sys.argv) < 2 or len(flags) != len(sys.argv) - 2 or not flags <= {"--without-o", "--end-frame"}:
        print(__doc__, file=sys.stderr)
        return 2
    with gzip.open(sys.argv[1], "wb") as f:
        f.write(day(with_o="--without-o" not in flags, end_frame="--end-frame" in flags))
    return 0


if __name__ == "__main__":
    sys.exit(main())
