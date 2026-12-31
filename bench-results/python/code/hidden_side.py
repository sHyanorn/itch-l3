#!/usr/bin/env python3
"""How often the price of a hidden trade against the midpoint tells the side of the hidden order, on
a day of LOBSTER's from before July 14, 2014, when the feed still gave that side.

Usage: python3 -I hidden_side.py SAMPLE.zip OUT.json

SAMPLE.zip is LOBSTER_SampleFile_AAPL_2012-06-21_1.zip of
https://php.lobsterdata.com/info/DataSamples.php, one level. For each event of type 5 the price is
compared with the midpoint of the best ask and bid in its row of the orderbook file: above it the
hidden order is taken for a sell order (direction -1), below it for a buy order (1), and at the
midpoint for neither. The output holds counts alone.
"""

import hashlib
import json
import sys
import zipfile
from pathlib import Path


def main():
    source, out = Path(sys.argv[1]), Path(sys.argv[2])
    counts = {"right": 0, "wrong": 0, "at_the_midpoint": 0}
    with zipfile.ZipFile(source) as z:
        messages, books = (z.read(next(n for n in z.namelist() if f"_{kind}_" in n)).decode().split()
                           for kind in ("message", "orderbook"))
    for message, book in zip(messages, books, strict=True):
        _, kind, _, _, price, direction = message.split(",")
        if kind != "5":
            continue
        ask, _, bid, _ = map(int, book.split(","))
        above = 2 * int(price) - ask - bid
        counts["at_the_midpoint" if above == 0 else "right" if (above > 0) == (direction == "-1") else "wrong"] += 1
    result = {"file": source.name, "sha256": hashlib.sha256(source.read_bytes()).hexdigest(),
              "hidden_trades": sum(counts.values()), **counts,
              "last_second": messages[-1].split(",")[0]}
    out.write_text(json.dumps(result, indent=1) + "\n")
    print(json.dumps(result, indent=1))


if __name__ == "__main__":
    main()
