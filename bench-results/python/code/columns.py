#!/usr/bin/env python3
"""The SHA-256 of every column that the itchl3 package gives of a day, to compare two builds.

Usage: columns.py FILE OUT.json --commit COMMIT [--package DIR] [--table NAME]
       columns.py --compare A.json B.json

itchl3 is that of the Python that runs this script, or DIR/itchl3. A column's hash covers its bytes over all
batches and its type. Beside them stand the rows of each table. The tables, or the one of --table:

  messages, messages_book  Reader without and with its book, every column of every type
  levels                   top_levels of every symbol at depth 5
  levels_every             the same of the ten symbols of R-b at each second
  trades, orders           of every symbol
  trades_one               the trades that a rough build gives beside top_levels (parts.py, best_one)

--compare fails, with exit status 1, if a table of both files differs in a column or a hash, or in its rows where
both give them.
"""

import argparse
import hashlib
import json
import os
import sys
from pathlib import Path

TEN = ["SPY", "QQQ", "TQQQ", "GDX", "UVXY", "IWF", "USB", "KR", "RPAI", "ZYME"]
TABLES = ("messages", "messages_book", "levels", "levels_every", "trades", "orders")


def hashes(name, day):
    import itchl3

    def all_symbols():
        return list(dict.fromkeys(s.decode().strip() for s in next(itchl3.Reader(day))["R"]["stock"].tolist()))

    def levels(symbols, **how):
        return itchl3.top_levels(day, symbols, market="B", **how)

    if name == "trades_one":
        os.environ["FUSE"] = "1"
    batches = {"messages": lambda: itchl3.Reader(day), "messages_book": lambda: itchl3.Reader(day, book=True),
               "levels": lambda: levels(all_symbols()), "levels_every": lambda: levels(TEN, every=10**9),
               "trades": lambda: itchl3.trades(day), "orders": lambda: itchl3.orders(day),
               "trades_one": lambda: (b["trades"] for b in levels(all_symbols(), depth=1) if "trades" in b)}[name]()
    found, rows = {}, 0
    for batch in batches:
        for kind, columns in batch.items() if name.startswith("messages") else [("", batch)]:
            rows += len(next(iter(columns.values())))
            for column, values in columns.items():
                found.setdefault(f"{kind} {column} {values.dtype}".strip(), hashlib.sha256()).update(values)
    return {column: found[column].hexdigest() for column in sorted(found)}, rows


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("file", nargs="?")
    parser.add_argument("out", nargs="?")
    parser.add_argument("--commit")
    parser.add_argument("--package")
    parser.add_argument("--table", action="append", choices=(*TABLES, "trades_one"))
    parser.add_argument("--compare", nargs=2)
    args = parser.parse_args()
    if args.compare:
        reports = [json.loads(Path(path).read_text()) for path in args.compare]
        a, b = (report["tables"] for report in reports)
        for name in sorted(a.keys() & b.keys()):
            rows = {report["rows"][name] for report in reports if "rows" in report}
            differing = [column for column in a[name].keys() | b[name].keys() if a[name].get(column) != b[name].get(column)]
            print(f"{name}: {' and '.join(f'{n:,} rows, ' for n in rows)}{len(a[name])} columns, "
                  f"differing: {sorted(differing) or 'none'}")
            if differing or len(rows) > 1:
                args.failed = True
        sys.exit(hasattr(args, "failed") or not a.keys() & b.keys())
    if args.package:
        sys.path.insert(0, args.package)
    found = {name: hashes(name, args.file) for name in args.table or TABLES}
    Path(args.out).write_text(json.dumps({"file": Path(args.file).name, "commit": args.commit,
                                          "rows": {name: rows for name, (_, rows) in found.items()},
                                          "tables": {name: of for name, (of, _) in found.items()}}, indent=1) + "\n")


if __name__ == "__main__":
    main()
