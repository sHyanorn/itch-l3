#!/usr/bin/env python3
"""Wall time, CPU time and peak memory of the jobs that users do, with the itchl3 package and with
itch-book, each as the shortest program by the package's own README, on a day of Nasdaq BX.

Usage: jobs.py FILE OUT.json --itchl3 PYTHON --itch-book PYTHON --commit COMMIT [--before PYTHON]
               [--previous NAME=PYTHON] [--rounds N] [--only JOB] [--market B]
       jobs.py FILE OUT.json --itchl3 PYTHON --check

Each PYTHON is that of a virtual environment with one of the packages, installed from its wheel, and
polars, and for itch-book pyarrow. Every run is a process of its own, from its start to its exit, so
the time holds the interpreter's start and the imports, which `start` gives alone. The CPU time and the
most resident memory are those that the system counts for the process. A round runs every job with both
packages, the first of them changing from round to round, and a ratio is that of two runs of one round.
--before is the environment of itchl3 3.1.0, which then runs in the same rounds. Its best_trades and bars
read the file twice, as its README.md and its functions ask for. jobs-3.1.0.json is from this script at
commit 97612fd, which had those programs for itchl3. --previous is the environment of another build of itchl3
that runs the programs of today; NAME stands in the results. OUT.json is written after every run, and a second
call with the same arguments goes on where the first one stopped. It holds the system's setting for transparent
huge pages. itch-book's command takes the MD5 of the whole input first. With --only of the two file jobs and nothing
else, it also runs in the same rounds with --no-md5, which leaves that out.

  start          the interpreter and the import of the package
  messages       every message as columns: Reader; itch-book's tables of rows but bbo and depth
  messages_book  the same with the book of every symbol kept: Reader(book=True); itch-book's run of
                 messages, since it always keeps its books
  book           the books alone: advance; itch-book's table of symbols
  best_trades    the best level of every symbol after each change, and all trades: top_levels with
                 trades=True; itch-book's bbo and trades
  best_ten       the best level of the ten symbols of R-b: top_levels; itch-book's bbo
  trades         every trade: trades; itch-book's trades
  trades_quotes  every trade with the quote before it as one polars table: trades; itch-book's trades
                 and bbo, joined
  orders_one     the order messages of AAPL: orders; itch-book's messages
  bars           README.md's daily bar of every symbol; the same from itch-book's trades and events
  file_trades    the trades as a Parquet file, by each package's command
  file_orders    the order messages of every symbol as a Parquet file, by each package's command

No rule is set for these figures. Two lines were set for the changes that follow from them, before any
was measured: a change that takes less than 5% off a job is not made, unless it removes code; and if all
of them together take less than 10% off messages_book and best_trades, none is made for the time.

--check compares the numbers, in one process whose Python has both packages: any difference fails and
gives exit status 1. against_itch_book.py compares the orders, the bars and LOBSTER's files.

  best_ten, best_trades  the rows of top_levels that change the price or the shares of a best level are
                         itch-book's rows of bbo, with the same message, symbol, time, prices and shares
  trades_quotes          the same trades with the same type, price, shares and match number, and the same
                         price and shares of the quote before each
  messages               the same number of messages of each type that itch-book gives as rows
"""

import argparse
import json
import os
import platform
import re
import statistics
import subprocess
import sys
import tempfile
import time
from importlib.metadata import version
from pathlib import Path

TEN = ["SPY", "QQQ", "TQQQ", "GDX", "UVXY", "IWF", "USB", "KR", "RPAI", "ZYME"]
ROWS = ("messages", "trades", "noii", "halts", "reg_sho", "luld", "symbols", "system_events")
README = Path(__file__).resolve().parents[3] / "README.md"

OURS = {
    "start": "import itchl3",
    "messages": """
import itchl3
for batch in itchl3.Reader(day):
    pass""",
    "messages_book": """
import itchl3
for batch in itchl3.Reader(day, book=True):
    pass""",
    "book": """
import itchl3
itchl3.Reader(day, book=True).advance(1 << 62)""",
    "best_trades": """
import itchl3
for levels, trades in itchl3.top_levels(day, depth=1, market=market, trades=True):
    pass""",
    "best_ten": f"""
import itchl3
for batch in itchl3.top_levels(day, {TEN}, depth=1, market=market):
    pass""",
    "trades": """
import itchl3
for batch in itchl3.trades(day):
    pass""",
    "trades_quotes": """
import itchl3, polars as pl
table = pl.concat(pl.DataFrame(batch) for batch in itchl3.trades(day))""",
    "orders_one": """
import itchl3
for batch in itchl3.orders(day, ["AAPL"]):
    pass""",
}
BEFORE = {
    "best_trades": """
import itchl3
trades = itchl3.trades(day)
for batch in trades:
    pass
for batch in itchl3.top_levels(day, list(trades.symbols.values()), depth=1, market=market):
    pass""",
    "bars": """
import itchl3, polars as pl
events = pl.concat(pl.DataFrame(b["S"]) for b in itchl3.Reader(day) if "S" in b)
start, end = events.filter(pl.col("event_code").is_in([b"Q", b"M"]))["index"]  # 9:30 and 16:00
trades = itchl3.trades(day)  # every symbol; broken is complete after the last batch
table = pl.concat(pl.DataFrame(batch) for batch in trades).filter(~pl.col("match").is_in(trades.broken))
price, cross = (pl.col("price") / 10_000).round(4), pl.col("cross_type")
table = table.filter(pl.col("index").is_between(start, end) | cross.is_in([b"O", b"C"]))
first = pl.coalesce(price.filter(cross == b"O").first(), price.first())
ohlc = {"open": first, "high": price.max(), "low": price.min(), "close": price.last()}
symbol = pl.col("locate").replace_strict(trades.symbols)
bars = table.group_by(symbol=symbol).agg(**ohlc, volume=pl.col("shares").sum())
print(bars.sort("symbol").head(3).write_csv(), end="")""",
}
THEIRS = {
    "start": "import itch_book",
    "messages": f"""
import itch_book as ib
for batch in ib.open(day).batches(tables={ROWS}):
    pass""",
    "messages_book": "",
    "book": """
import itch_book as ib
for batch in ib.open(day).batches(tables=("symbols",)):
    pass""",
    "best_trades": """
import itch_book as ib
for batch in ib.open(day).batches(tables=("bbo", "trades")):
    pass""",
    "best_ten": f"""
import itch_book as ib
for batch in ib.open(day).batches(tables=("bbo",), symbols={tuple(TEN)}):
    pass""",
    "trades": """
import itch_book as ib
for batch in ib.open(day).batches(tables=("trades",)):
    pass""",
    "trades_quotes": """
import itch_book as ib, polars as pl
batches = list(ib.open(day).batches(tables=("bbo", "trades")))
quotes = pl.concat(ib.to_polars(b.bbo) for b in batches).drop("ts_event").set_sorted("seq")
trades = pl.concat(ib.to_polars(b.trades) for b in batches).set_sorted("seq")
table = trades.join_asof(quotes, on="seq", by="locate", allow_exact_matches=False, check_sortedness=False)""",
    "orders_one": """
import itch_book as ib
for batch in ib.open(day).batches(tables=("messages",), symbols="AAPL"):
    pass""",
    "bars": """
import itch_book as ib, polars as pl
parts, events, symbols = [], {}, {}
for b in ib.open(day).batches(tables=("trades", "symbols", "system_events")):
    parts.append(ib.to_polars(b.trades))
    events.update(zip(b.system_events["event"].tolist(), b.system_events["seq"].tolist()))
    symbols.update(zip(b.symbols["locate"], b.symbols["symbol"]))
table = pl.concat(parts)
broken = table.filter(pl.col("kind") == "B")["match_number"]
table = table.filter(pl.col("kind") != "B", pl.col("size") > 0, ~pl.col("match_number").is_in(broken.implode()))
price, cross = pl.col("price"), pl.col("cross_type")
table = table.filter(pl.col("seq").is_between(events[b"Q"], events[b"M"]) | cross.is_in(["O", "C"]))
first = pl.coalesce(price.filter(cross == "O").first(), price.first())
ohlc = {"open": first, "high": price.max(), "low": price.min(), "close": price.last()}
symbol = pl.col("locate").replace_strict(symbols)
bars = table.group_by(symbol=symbol).agg(**ohlc, volume=pl.col("size").sum()).sort("symbol")""",
}
THEIRS["messages_book"] = THEIRS["messages"]
# The arguments after the package's Python; OUT is a path in a directory that is removed.
OUR_COMMANDS = {"file_trades": ["-m", "itchl3", "convert", "DAY", "OUT"],
                "file_orders": ["-m", "itchl3", "convert", "DAY", "OUT", "--table", "orders"]}
THEIR_COMMANDS = {"file_trades": ["-m", "itch_book", "convert", "DAY", "OUT", "--tables", "trades"],
                  "file_orders": ["-m", "itch_book", "convert", "DAY", "OUT", "--tables", "messages"]}
NO_MD5 = "itch-book --no-md5"
JOBS = ("start", "messages", "messages_book", "book", "best_trades", "best_ten", "trades", "trades_quotes",
        "orders_one", "bars", "file_trades", "file_orders")


def programs():
    examples = re.findall(r"^```python\n(.*?)^```$", README.read_text(encoding="utf-8"), re.MULTILINE | re.DOTALL)
    (bars,) = [example for example in examples if "bars = " in example]
    ours = {**OURS, "bars": bars.replace('"sample.itch.gz"', "day")}
    return {"itchl3": ours, "itchl3 3.1.0": {**ours, **BEFORE}, "itch-book": THEIRS}


def program(package, job):
    return programs().get(package, programs()["itchl3"])[job]


def run(python, job, package, day, market, scratch):
    """Runs one job in a process of its own; returns its times and its peak memory."""
    commands = THEIR_COMMANDS if package in ("itch-book", NO_MD5) else OUR_COMMANDS
    if job in commands:
        words = {"DAY": day, "OUT": f"{scratch}/out.{job}"}
        arguments = [words.get(word, word) for word in commands[job]] + ["--no-md5"] * (package == NO_MD5)
    else:
        arguments = ["-c", f"day, market = {day!r}, {market!r}\n{program(package, job)}"]
    start = time.perf_counter()
    process = subprocess.Popen([python, "-I", *arguments], stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                               cwd=scratch, env=dict(os.environ, OPENBLAS_NUM_THREADS="1"))
    said = process.stderr.read()
    _, status, used = os.wait4(process.pid, 0)
    wall = time.perf_counter() - start
    process.returncode = os.waitstatus_to_exitcode(status)
    if process.returncode != 0:
        sys.exit(f"{package} {job}: {said.decode()}")
    return {"wall_s": round(wall, 3), "cpu_s": round(used.ru_utime + used.ru_stime, 3),
            "peak_rss_kib": used.ru_maxrss}


def versions(python):
    code = ("import json, platform, zlib; from importlib.metadata import distributions as d; "
            "print(json.dumps({'python': platform.python_version(), 'zlib': zlib.ZLIB_RUNTIME_VERSION, "
            "**{x.name: x.version for x in d() if x.name in ('itchl3', 'itch-book', 'numpy', 'polars', "
            "'pyarrow')}}))")
    return json.loads(subprocess.run([python, "-I", "-c", code], capture_output=True, text=True, check=True).stdout)


def spread(values):
    return {"median": round(statistics.median(values), 3), "min": round(min(values), 3),
            "max": round(max(values), 3)}


def measure(args):
    pythons = {"itchl3": args.itchl3, "itch-book": args.itch_book}
    if args.before:
        pythons["itchl3 3.1.0"] = args.before
    if args.previous:
        name, _, python = args.previous.partition("=")
        pythons[name] = python
    jobs = [job for job in JOBS if not args.only or job in args.only]
    if all(job in THEIR_COMMANDS for job in jobs):
        pythons[NO_MD5] = args.itch_book
    out = Path(args.out)
    runs = json.loads(out.read_text())["runs"] if out.exists() else []
    done_before = {(one["round"], one["job"], one["package"]) for one in runs}
    for r in range(args.rounds):
        for job in jobs:
            order = list(pythons)
            for package in order[r % len(order):] + order[:r % len(order)]:
                if (package == "itch-book" and job == "messages_book" and "messages" in jobs) or (
                        r, job, package) in done_before:
                    continue
                with tempfile.TemporaryDirectory(dir=args.scratch) as scratch:
                    load = round(os.getloadavg()[0], 2)
                    done = run(pythons[package], job, package, args.file, args.market, scratch)
                runs.append({"round": r, "job": job, "package": package, "load_1min": load, **done})
                out.write_text(json.dumps({"runs": runs}, indent=1) + "\n")
    of = {(one["round"], one["job"], one["package"]): one for one in runs}
    keys, result = ("wall_s", "cpu_s", "peak_rss_kib"), {}
    for job in jobs:
        def one(r, package, job=job):
            return of.get((r, job, package)) or of[r, "messages", package]
        result[job] = {package: {key: spread([one(r, package)[key] for r in range(args.rounds)]) for key in keys}
                       for package in pythons}
        for other in list(pythons)[1:]:
            result[job][f"itchl3 over {other}"] = {
                key: spread([one(r, "itchl3")[key] / one(r, other)[key] for r in range(args.rounds)]) for key in keys}
    cpu = next(line.split(":", 1)[1].strip() for line in Path("/proc/cpuinfo").read_text().splitlines()
               if line.startswith("model name"))
    report = {"file": Path(args.file).name, "commit": args.commit, "rounds": args.rounds,
              "machine": {"cpus": os.cpu_count(), "cpu_model": cpu, "system": platform.platform(),
                          "transparent_hugepage": Path("/sys/kernel/mm/transparent_hugepage/enabled").read_text().strip()},
              "versions": {package: versions(python) for package, python in pythons.items()},
              "jobs": result, "runs": runs}
    out.write_text(json.dumps(report, indent=1) + "\n")
    for job, of_job in result.items():
        print(f"{job:14}", "  ".join(
            f"{name} {part['wall_s']['median']:.2f} ({part['wall_s']['min']:.2f} to {part['wall_s']['max']:.2f})"
            if " over " in name else f"{name} {part['wall_s']['median']:.2f} s {part['cpu_s']['median']:.1f} s "
            f"{part['peak_rss_kib']['median'] / 1024:.0f} MiB" for name, part in of_job.items()))


def check(args):
    """The comparisons of --check, in this process."""
    import itch_book as ib
    import itchl3
    import numpy as np
    import polars as pl

    levels = ("bid_price", "bid_shares", "ask_price", "ask_shares")

    def changes(symbols):
        """The rows of top_levels that change a best level: message, locate, time, prices and shares."""
        last = np.zeros((1 << 16, 4), np.int64)
        for batch in itchl3.top_levels(args.file, symbols, depth=1, market=args.market):
            locate = batch["locate"]
            now = np.column_stack([batch[f"{name}_1"] for name in levels])
            order = np.argsort(locate, kind="stable")
            code, rows = locate[order], now[order]
            before = np.empty_like(rows)
            before[1:] = rows[:-1]
            first = np.append(True, code[1:] != code[:-1])[:len(code)]
            before[first] = last[code[first]]
            last[code[np.append(first[1:], True)[:len(code)]]] = rows[np.append(first[1:], True)[:len(code)]]
            changed = np.empty(len(locate), bool)
            changed[order] = (rows != before).any(axis=1)
            yield np.column_stack([batch["index"][changed].astype(np.int64), locate[changed],
                                   batch["timestamp"][changed].astype(np.int64), now[changed]])

    def quotes(symbols):
        feed = ib.open(args.file, price_type="fixed")
        for batch in feed.batches(tables=("bbo",), symbols=symbols):
            b = batch.bbo
            yield np.column_stack([b["seq"].astype(np.int64) - 1, b["locate"],
                                   b["ts_event"] - ib.midnight_ns(feed.date),
                                   *(b[name].astype(np.int64) for name in ("bid_px", "bid_sz", "ask_px", "ask_sz"))])

    def best(ours, theirs):
        a, b = np.concatenate(list(ours)), np.concatenate(list(theirs))
        return {"rows": len(a), "itch_book_rows": len(b), "equal": np.array_equal(a, b)}

    result = {"best_ten": best(changes(TEN), quotes(tuple(TEN)))}
    trades = itchl3.trades(args.file)
    ours = pl.concat(pl.DataFrame(batch) for batch in trades)
    symbols = list(trades.symbols.values())
    result["best_trades"] = best(changes(symbols), quotes(()))

    names = {"itch_book": ib, "pl": pl}
    exec(f"day = {args.file!r}\n" + THEIRS["trades_quotes"].replace("open(day)", 'open(day, price_type="fixed")'),  # noqa: S102
         names)
    theirs = names["table"].filter(pl.col("kind") != "B", pl.col("size") > 0)
    pairs = {"index": pl.col("seq") - 1, "locate": pl.col("locate"), "type": pl.col("kind"),
             "match": pl.col("match_number"), "price": pl.col("price"), "shares": pl.col("size"),
             "bid_price": pl.col("bid_px").fill_null(0), "bid_shares": pl.col("bid_sz").fill_null(0),
             "ask_price": pl.col("ask_px").fill_null(0), "ask_shares": pl.col("ask_sz").fill_null(0)}
    a = ours.select(pl.col("type").cast(pl.String) if name == "type" else pl.col(name).cast(pl.Int64)
                    for name in pairs)
    b = theirs.select((value if name == "type" else value.cast(pl.Int64)).alias(name) for name, value in pairs.items())
    result["trades_quotes"] = {"rows": len(a), "itch_book_rows": len(b), "equal": a.equals(b)}

    count = dict.fromkeys("AFECXDUPQBIHhYJS", 0)
    for batch in itchl3.Reader(args.file):
        for letter in count.keys() & batch.keys():
            count[letter] += len(batch[letter]["index"])
    their_count = dict.fromkeys(count, 0)
    for batch in ib.open(args.file).batches(tables=ROWS):
        kinds = [batch.messages["type"], batch.trades["kind"][np.isin(batch.trades["kind"], [b"P", b"Q", b"B"])],
                 batch.halts["kind"]]
        for letter, n in zip(*np.unique(np.concatenate(kinds), return_counts=True)):
            their_count[letter.decode()] += int(n)
        for letter, table in (("I", batch.noii), ("Y", batch.reg_sho), ("J", batch.luld), ("S", batch.system_events)):
            their_count[letter] += len(table["seq"])
    result["messages"] = {"rows": sum(count.values()), "itch_book_rows": sum(their_count.values()),
                          "equal": count == their_count}
    result = {"file": Path(args.file).name, "commit": args.commit, "itchl3": version("itchl3"),
              "itch-book": version("itch-book"), **result}
    Path(args.out).write_text(json.dumps(result, indent=1) + "\n")
    print(json.dumps(result, indent=1))
    sys.exit(not all(part["equal"] for part in result.values() if isinstance(part, dict)))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("file")
    parser.add_argument("out")
    parser.add_argument("--itchl3", metavar="PYTHON")
    parser.add_argument("--itch-book", metavar="PYTHON")
    parser.add_argument("--before", metavar="PYTHON")
    parser.add_argument("--previous", metavar="NAME=PYTHON")
    parser.add_argument("--commit")
    parser.add_argument("--market", default="B")
    parser.add_argument("--rounds", type=int, default=7)
    parser.add_argument("--only", action="append", choices=JOBS)
    parser.add_argument("--scratch", help="where the Parquet files go until they are removed")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    args.file = os.path.abspath(args.file)
    if args.check:
        check(args)
    else:
        measure(args)


if __name__ == "__main__":
    main()
