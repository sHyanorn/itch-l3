"""python -m itchl3 convert DAY OUT: a day's trades, levels or orders as a Parquet file with symbols,
times in UTC and prices in dollars, or a symbol's message and orderbook files in LOBSTER's format
(D060). polars writes the files."""

import argparse
import contextlib
import re
import sys
import warnings
from collections.abc import Iterator
from datetime import date, datetime
from pathlib import Path

import numpy as np

from . import (
    CapacityError,
    DataError,
    FrameError,
    GzipError,
    InvariantError,
    MissingMessagesWarning,
    Reader,
    TruncatedStream,
    orders,
    top_levels,
    trades,
)

LOBSTER_DEPTH = 10
OPEN, CLOSE = 34_200, 57_600  # 9:30 and 16:00 in seconds, the hours that LOBSTER's files cover


def day_of(path: str) -> date | None:
    """The date in a name of Nasdaq's: 20191230.BX_ITCH_50.gz, 12302019.NASDAQ_ITCH50.gz or
    S112825-v50.txt.gz."""
    digits = re.match(r"\d{8}|S\d{6}(?=-)", Path(path).name)
    for form in ("%Y%m%d", "%m%d%Y", "S%m%d%y") if digits else ():
        try:
            return datetime.strptime(digits.group(), form).date()
        except ValueError:
            continue
    return None


def strict(batches: Iterator[dict]) -> Iterator[dict]:
    """The batches, but a file that lacks messages is an error, since a file on disk outlives a warning.
    The filter is set around each read, as polars reads in a thread that may not see an outer one."""
    while True:
        with warnings.catch_warnings():
            warnings.simplefilter("error", MissingMessagesWarning)
            batch = next(batches, None)
        if batch is None:
            return
        yield batch


@contextlib.contextmanager
def finished(*files: Path) -> Iterator[list[Path]]:
    """Gives a path to write each file to, and the files their names once all are written; after an error
    nothing stays."""
    parts = [file.with_name(f"{file.name}.part") for file in files]
    try:
        yield parts
        for part, file in zip(parts, files):
            part.replace(file)
    finally:
        for part in parts:
            part.unlink(missing_ok=True)


def parquet(path: str, out: str, table: str, symbols: list[str] | None, day: date) -> None:
    import polars as pl
    from polars.io.plugins import register_io_source

    midnight = pl.lit(day).cast(pl.Datetime("ns")).dt.replace_time_zone("America/New_York")
    broken = None
    if table == "trades":  # a trade can be broken hours later, so the file is read once for these
        first = trades(path, [])
        for _ in strict(first):
            pass
        broken = first.broken
    # The market only decides a2_crossed, which is left out.
    batches = (top_levels(path, symbols, market="Q") if table == "levels" else
               {"trades": trades, "orders": orders}[table](path, symbols))

    def frame(batch: dict[str, np.ndarray]) -> pl.DataFrame:
        columns = [pl.col("index"),
                   pl.col("locate").replace_strict(batches.symbols, default=None, return_dtype=pl.String)
                   .alias("symbol"),
                   (midnight + pl.col("timestamp").cast(pl.Duration("ns"))).dt.convert_time_zone("UTC").alias("time")]
        for name in list(batch)[3:]:
            if name in ("type", "side", "cross_type"):
                columns.append(pl.col(name).cast(pl.String))
            elif "price" in name:  # a quote or a level without shares is not there
                there = pl.lit(True) if name == "price" else pl.col(name.replace("price", "shares")) > 0
                columns.append(pl.when(there).then((pl.col(name) / 10_000).round(4)).alias(name))
            elif name not in ("a1", "a2_crossed"):
                columns.append(pl.col(name))
        if broken is not None:
            columns.append(pl.col("match").is_in(broken).alias("broken"))
        return pl.DataFrame(batch).select(columns)

    frames = map(frame, strict(batches))
    first = next(frames)
    stopped = []

    def source(*_) -> Iterator[pl.DataFrame]:
        yield first
        try:
            yield from frames
        except (Exception, KeyboardInterrupt) as error:  # noqa: BLE001  raised below
            stopped.append(error)

    with finished(Path(out)) as (part,):
        register_io_source(source, schema=first.schema).sink_parquet(part)
        if stopped:  # only now, since polars might still write to the file after an error in source
            raise stopped.pop()  # taken out, or the two would hold each other and the input open


def lobster(path: str, symbol: str) -> tuple[dict, dict]:
    """The columns of the message and the orderbook file, each with a row for an event, as
    https://php.lobsterdata.com/info/DataStructure.php describes them. A U is a deletion and a new order,
    both with the levels after the two."""
    import polars as pl

    def whole(batches: Iterator[dict[str, np.ndarray]]) -> dict[str, np.ndarray]:
        kept = list(strict(batches))
        return {name: np.concatenate([batch[name] for batch in kept]) for name in kept[0]}

    changes, prints = whole(orders(path, [symbol])), whole(trades(path, [symbol]))
    levels = whole(top_levels(path, [symbol], depth=LOBSTER_DEPTH, market="Q"))
    halts = whole(batch["H"] for batch in strict(Reader(path)) if "H" in batch)
    halts = {name: column[halts["stock"] == symbol.ljust(8).encode()] for name, column in halts.items()}

    parts = []  # columns of index, timestamp, type, order, size, price and direction

    def add(rows: dict[str, np.ndarray], chosen: np.ndarray, *values: object) -> None:
        n = np.count_nonzero(chosen)
        parts.append([rows["index"][chosen], rows["timestamp"][chosen], *(np.broadcast_to(v, n) for v in values)])

    kind, way = changes["type"], np.where(changes["side"] == b"B", 1, -1)
    new, u = np.isin(kind, [b"A", b"F", b"U"]), kind == b"U"
    price = dict(zip(changes["ref"][new].tolist(), changes["price"][new].tolist()))
    left = dict(zip(changes["ref"].tolist(), changes["remaining"].tolist()))  # as each order's last row has it
    old = changes["old_ref"][u].tolist()
    add(changes, u, 3, old, [left[ref] for ref in old], [price[ref] for ref in old], way[u])
    code = np.select([new, kind == b"X", kind == b"D"], [1, 2, 3], 4)
    add(changes, code > 0, code, changes["ref"], changes["shares"], changes["price"], way)
    for letter, number, direction in ((b"P", 5, 1), (b"Q", 6, -1)):
        those = prints["type"] == letter
        add(prints, those, number, 0, prints["shares"][those], prints["price"][those], direction)
    state = halts["trading_state"]
    add(halts, state != b"", 7, 0, 0, np.select([state == b"Q", state == b"T"], [0, 1], -1), -1)

    index, time, *event = (np.concatenate(column).astype(np.int64) for column in zip(*parts))
    kept = np.flatnonzero((time >= OPEN * 10**9) & (time < CLOSE * 10**9))
    kept = kept[np.argsort(index[kept], kind="stable")]  # the deletion of a U before its new order
    time = pl.Series([f"{t // 10**9}.{t % 10**9:09}" for t in time[kept].tolist()], dtype=pl.String)
    message = {"time": time} | {str(i): column[kept] for i, column in enumerate(event)}
    at = np.searchsorted(levels["index"], index[kept], side="right") - 1  # -1 before the first order
    book = {}
    for k in range(1, LOBSTER_DEPTH + 1):
        for side, nothing in (("ask", 9_999_999_999), ("bid", -9_999_999_999)):
            there = (at >= 0) & (levels[f"{side}_levels"][at] >= k)
            book[f"{side}{k}"] = np.where(there, levels[f"{side}_price_{k}"][at], nothing)
            book[f"{side}{k} shares"] = np.where(there, levels[f"{side}_shares_{k}"][at], 0)
    return message, book


def lobster_files(path: str, out: str, symbols: list[str], day: date) -> None:
    import polars as pl

    symbols = list(dict.fromkeys(symbols))
    files = [Path(out) / f"{symbol}_{day}_{OPEN}000_{CLOSE}000_{name}_{LOBSTER_DEPTH}.csv"
             for symbol in symbols for name in ("message", "orderbook")]
    with finished(*files) as parts:
        for i, symbol in enumerate(symbols):
            for part, columns in zip(parts[2 * i:], lobster(path, symbol)):
                pl.DataFrame(columns).write_csv(part, include_header=False)


def main() -> None:
    parser = argparse.ArgumentParser(prog="python -m itchl3")
    convert = parser.add_subparsers(required=True, metavar="convert").add_parser(
        "convert", description="Writes a day's trades, levels or orders as Parquet, or LOBSTER's two files.")
    convert.add_argument("day", metavar="DAY", help="a file of Nasdaq's")
    convert.add_argument("out", metavar="OUT", help="the Parquet file, or for lobster a directory that exists")
    convert.add_argument("--table", choices=("trades", "levels", "orders", "lobster"), default="trades")
    convert.add_argument("--symbols", type=lambda text: text.split(","), help="such as AAPL,MSFT; without, all")
    convert.add_argument("--date", type=date.fromisoformat, help="YYYY-MM-DD, where DAY's name does not tell")
    args = parser.parse_args()
    try:
        import polars  # noqa: F401
    except ImportError:
        convert.error("this needs polars, which itchl3 does not install: pip install polars")
    day = args.date or day_of(args.day)
    if day is None:
        convert.error(f"the name of {args.day} does not tell its date: add --date YYYY-MM-DD")
    if args.symbols is None and args.table in ("levels", "lobster"):
        convert.error(f"{args.table} needs --symbols")
    try:
        if args.table == "lobster":
            lobster_files(args.day, args.out, args.symbols, day)
        else:
            parquet(args.day, args.out, args.table, args.symbols, day)
    except MissingMessagesWarning as error:
        sys.exit(f"error: {error}; download the file again, or read what it holds with itchl3's functions")
    except (CapacityError, DataError, FrameError, GzipError, InvariantError, OSError, TruncatedStream) as error:
        sys.exit(f"error: {error}")
    except ValueError as error:
        if not (found := re.fullmatch("symbol (.+) was never announced", str(error))):
            raise
        name = found[1]
        hint = "" if name == name.upper() else f", such as {name.upper()}"
        sys.exit(f"error: {args.day} never announces the symbol {name}: check its spelling{hint}")


if __name__ == "__main__":
    main()
