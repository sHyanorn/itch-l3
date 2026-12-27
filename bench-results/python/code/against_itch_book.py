#!/usr/bin/env python3
"""The orders, the trades and LOBSTER's files of the itchl3 package beside those of itch-book, on a day.

Usage: python -I against_itch_book.py FILE OUT.json --commit COMMIT [--only NAME]

FILE is a day whose name gives its date to itch-book. itchl3 and itch-book are those of the Python
that runs this script, itchl3 installed from COMMIT. The comparisons, each with its rule, or the one of
--only, since orders_all holds every order row of both packages, too much for a day of Nasdaq:

  orders_one  orders(FILE, ["AAPL"]) and itch-book's messages table for AAPL
  orders_all  orders(FILE) and itch-book's messages table: every row of one is the row of the other,
              in order, with the same message number, time, locate, type, reference, reference
              replaced, side, price, shares and remaining shares. Any difference fails.
  bars        README.md's example of the daily bars, run as it stands on FILE, and the same bars
              from itch-book's tables: of the trades between System Events Q and M and the opening
              and closing crosses, without broken trades, the open being the opening cross where
              there is one. The same symbols, open, high, low, close and volume. And in each bar of
              a symbol with an opening or closing cross, the open or close is that cross's price.
              Any difference fails. The times of Q and M, and how many bars would differ if the
              halt crosses outside market hours were kept too, are recorded without a rule.
  lobster     `python -m itchl3 convert --table lobster` and itch-book's export at ten levels, for
              AAPL and for PYX, which was halted that day: the message and the orderbook files have
              the same rows, every value equal. Any difference fails. Recorded without a rule:
              itch-book's crosses of 0 shares, which say that no cross took place and which
              itchl3 leaves out, and whether all other rows are equal.

itch-book numbers the messages from 1 where the Reader numbers them from 0. The exit status is 1 if
a comparison fails. The output holds counts alone.
"""

import argparse
import contextlib
import io
import json
import re
import subprocess
import sys
import tempfile
from importlib.metadata import version
from pathlib import Path

import itch_book
import itch_book.lobster
import itchl3
import numpy as np
import polars as pl

README = Path(__file__).resolve().parents[3] / "README.md"
SAMPLE = '"sample.itch.gz"'
# This package's column: itch-book's.
ORDERS = {"index": "seq", "timestamp": "ts_event", "locate": "locate", "type": "type",
          "ref": "order_id", "old_ref": "old_order_id", "side": "side", "price": "price",
          "shares": "size", "remaining": "remaining"}
MESSAGE = ("time", "type", "order", "size", "price", "direction")
BAR = ("open", "high", "low", "close", "volume")


def columns(batches, names):
    kept = [{name: batch[name] for name in names} for batch in batches]
    return {name: np.concatenate([batch[name] for batch in kept]) for name in names}


def orders(path, symbols):
    ours = columns(itchl3.orders(path, symbols), ORDERS)
    feed = itch_book.open(path, price_type="fixed")
    theirs = columns((batch.messages for batch in feed.batches(tables=("messages",), symbols=symbols or ())),
                     ORDERS.values())
    theirs["seq"] = theirs["seq"] - 1
    theirs["ts_event"] = theirs["ts_event"] - itch_book.midnight_ns(feed.date)
    result = {"rows": len(ours["index"]), "itch_book_rows": len(theirs["seq"])}
    result["differences"] = (
        {a: int(np.count_nonzero(ours[a] != theirs[b])) for a, b in ORDERS.items()}
        if result["rows"] == result["itch_book_rows"] else None)
    result["types"] = {t.decode(): int(n) for t, n in zip(*np.unique(ours["type"], return_counts=True))}
    result["equal"] = result["differences"] is not None and not any(result["differences"].values())
    return result


def bars_of(table, symbols):
    price = pl.col("price")
    grouped = table.sort("seq").group_by("locate").agg(
        open=pl.coalesce(price.filter(pl.col("cross_type") == "O").first(), price.first()), high=price.max(),
        low=price.min(), close=price.last(), volume=pl.col("size").sum())
    return {symbols[row["locate"]]: tuple(row[k] for k in BAR) for row in grouped.to_dicts()}


def bars(path):
    examples = re.findall(r"^```python\n(.*?)^```$", README.read_text(encoding="utf-8"), re.MULTILINE | re.DOTALL)
    (example,) = [e for e in examples if "bars = " in e]
    names = {}
    with contextlib.redirect_stdout(io.StringIO()):
        exec(example.replace(SAMPLE, repr(path)), names)  # noqa: S102  README.md of this repository
    ours = {row["symbol"]: tuple(row[k] for k in BAR) for row in names["bars"].to_dicts()}

    parts, events, symbols = [], {}, {}
    for batch in itch_book.open(path).batches(tables=("trades", "symbols", "system_events")):
        parts.append(itch_book.to_polars(batch.trades))
        e = batch.system_events
        events.update(zip(e["event"].tolist(), zip(e["seq"].tolist(), e["ts_event"].tolist())))
        symbols.update(zip(batch.symbols["locate"], batch.symbols["symbol"]))
    table = pl.concat(parts)
    broken = table.filter(pl.col("kind") == "B")
    kept = table.filter(pl.col("kind") != "B", pl.col("size") > 0).join(broken, on="match_number", how="anti")
    hours, cross = pl.col("seq").is_between(events[b"Q"][0], events[b"M"][0]), pl.col("cross_type")
    every_cross = bars_of(kept.filter(hours | (pl.col("kind") == "Q")), symbols)
    kept = kept.filter(hours | cross.is_in(["O", "C"]))
    theirs = bars_of(kept, symbols)
    differing = [s for s in ours.keys() & theirs.keys() if ours[s] != theirs[s]]
    crosses = {}
    for kind, column in (("O", 0), ("C", 3)):
        prices = {symbols[row["locate"]]: row["price"] for row in kept.filter(cross == kind).to_dicts()}
        crosses[kind] = {"symbols": len(prices),
                         "bars_that_differ": sum(ours[s][column] != price for s, price in prices.items())}
    return {"symbols": len(ours), "itch_book_symbols": len(theirs), "broken_trades": len(broken),
            "symbols_of_one_alone": len(ours.keys() ^ theirs.keys()), "bars_that_differ": len(differing),
            "bars_that_differ_with_every_cross": sum(theirs.get(s) != bar for s, bar in every_cross.items()),
            "market_hours_ns": [events[e][1] - itch_book.midnight_ns(itch_book.open(path).date) for e in (b"Q", b"M")],
            "shares": sum(bar[-1] for bar in ours.values()), "crosses": crosses,
            "equal": ours == theirs and not any(c["bars_that_differ"] for c in crosses.values())}


def lobster(path):
    result = {}
    with tempfile.TemporaryDirectory() as ours, tempfile.TemporaryDirectory() as theirs:
        subprocess.run([sys.executable, "-I", "-m", "itchl3", "convert", path, ours, "--table", "lobster",
                        "--symbols", "AAPL,PYX"], check=True)
        itch_book.lobster.export(path, theirs, ["AAPL", "PYX"])
        for file in sorted(Path(ours).iterdir()):  # each symbol's message file before its orderbook file
            # As text but for the time, which itch-book writes as a float.
            a, b = (pl.read_csv(Path(d) / file.name, has_header=False, infer_schema=False) for d in (ours, theirs))
            if "_message_" in file.name:
                a, b = (t.rename(dict(zip(t.columns, MESSAGE))).cast({"time": pl.Float64}) for t in (a, b))
            result[file.name] = {"rows": len(a), "itch_book_rows": len(b), "equal": a.equals(b)}
            if "_message_" in file.name:
                empty = (b["type"] == "6") & (b["size"] == "0")
                result[file.name]["types"] = dict(a["type"].value_counts().sort("type").iter_rows())
            result[file.name] |= {"empty_crosses_of_itch_book": int(empty.sum()),
                                  "equal_without_them": a.equals(b.filter(~empty))}
    return result | {"equal": len(result) == 4 and all(file["equal"] for file in result.values())}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("file")
    parser.add_argument("out")
    parser.add_argument("--commit", required=True)
    comparisons = {"orders_one": lambda path: orders(path, ["AAPL"]), "orders_all": lambda path: orders(path, None),
                   "bars": bars, "lobster": lobster}
    parser.add_argument("--only", choices=comparisons)
    args = parser.parse_args()
    results = {name: compare(args.file) for name, compare in comparisons.items() if args.only in (None, name)}
    result = {"file": Path(args.file).name, "commit": args.commit,
              **{p: version(p) for p in ("itch-book", "numpy", "polars")}, **results}
    Path(args.out).write_text(json.dumps(result, indent=1) + "\n")
    sys.exit(not all(result["equal"] for result in results.values()))


if __name__ == "__main__":
    main()
