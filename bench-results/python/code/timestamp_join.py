#!/usr/bin/env python3
"""The trades that get a wrong quote when the rows of top_levels are joined to them by timestamp, as
pandas.merge_asof does by default, and by index (D049).

Usage: timestamp_join.py FILE OUT.json

FILE is a BX day or its start, such as `head -c 41943040` gives; of a start, the messages before the
cut are read. The symbols are the ten with the most order messages in FILE, and the trades are the
rows of itchl3.trades but Cross Trades. A quote is wrong if its best bid or best ask price differs
from that of the trade's own row. Needs pandas.
"""

import json
import sys
from pathlib import Path

import itchl3
import numpy as np
import pandas as pd


def batches(source):
    try:
        yield from source
    except itchl3.GzipError:  # the cut
        return


def table(source):
    return pd.concat([pd.DataFrame(batch) for batch in batches(source)])


def wrong(trades, levels, **join):
    j = pd.merge_asof(trades, levels, by="locate", **join).fillna(0)
    return int(((j["bid_price"] != j["bid_price_1"]) | (j["ask_price"] != j["ask_price_1"])).sum())


def main():
    path, out = sys.argv[1:]
    orders, names = np.zeros(1 << 16, int), {}
    for batch in batches(itchl3.Reader(path)):
        for mtype, columns in batch.items():
            if mtype in "AFECXDU":
                orders += np.bincount(columns["locate"], minlength=1 << 16)
            elif mtype == "R":
                names |= zip(columns["locate"].tolist(), columns["stock"].tolist())
    symbols = [names[locate].decode().rstrip() for locate in np.argsort(-orders)[:10]]
    trades = table(itchl3.trades(path, symbols))
    trades = trades[trades["type"] != b"Q"]
    levels = table(itchl3.top_levels(path, symbols, depth=1, market="B"))
    levels = levels[["index", "locate", "timestamp", "bid_price_1", "ask_price_1"]]
    result = {
        "file": Path(path).name,
        "file_bytes": Path(path).stat().st_size,
        "symbols": symbols,
        "trades": len(trades),
        "wrong_by_timestamp": wrong(trades, levels.drop(columns="index"), on="timestamp"),
        "wrong_by_index": wrong(trades, levels.drop(columns="timestamp"), on="index", allow_exact_matches=False),
        "itchl3": itchl3.__version__,
        "pandas": pd.__version__,
    }
    Path(out).write_text(json.dumps(result, indent=1) + "\n")


if __name__ == "__main__":
    main()
