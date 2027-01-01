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


def taken(out: Path) -> bool:
    """Whether OUT is there and is no Parquet file to write over: another day, a device, a directory. An empty
    file is free, but not behind a link, as /dev/stdout may be: the link itself would be replaced (D081)."""
    if not out.is_file():  # a pipe is not opened, which would wait for its other end
        return out.exists()
    with open(out, "rb") as file:
        return file.read(4) not in ((b"PAR1",) if out.is_symlink() else (b"PAR1", b""))


def tell_unknown(types: dict[str, int]) -> None:
    if types:
        counts = ", ".join(f"{kind} {n}" for kind, n in types.items())
        print(f"skipped messages of types that itchl3 does not know: {counts}", file=sys.stderr)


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
        if table == "trades":
            columns.append(pl.lit(False).alias("broken"))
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

    with finished(Path(out).resolve()) as (part,):  # the file behind a link, which stays (D081)
        register_io_source(source, schema=first.schema).sink_parquet(part)
        if stopped:  # only now, since polars might still write to the file after an error in source
            raise stopped.pop()  # taken out, or the two would hold each other and the input open
        if table == "trades" and len(batches.broken):  # a trade can be broken hours later
            with finished(part) as (marked,):
                rows = pl.scan_parquet(part, glob=False)  # OUT's own name, whatever characters it has
                rows.with_columns(pl.col("match").is_in(batches.broken).alias("broken")).sink_parquet(marked)
    tell_unknown(batches.unknown_types)


def lobster(path: str, symbols: list[str]) -> Iterator[tuple[str, dict, dict]]:
    """The columns of the message and the orderbook file of each symbol, some rows at a time, each row an
    event, as https://php.lobsterdata.com/info/DataStructure.php describes them. A U is a deletion and a new
    order, both with the levels after the two."""
    import polars as pl

    def part(rows: dict[str, np.ndarray], chosen: np.ndarray, *values: object) -> list[np.ndarray]:
        """The columns locate, index, timestamp, type, order, size, price and direction of the chosen rows."""
        n = np.count_nonzero(chosen)
        return [*(rows[name][chosen] for name in ("locate", "index", "timestamp")),
                *(np.broadcast_to(v, n) for v in values)]

    price, left = {}, {}  # of each live order, left as its last row so far has it
    held = {}  # the last row of levels of each symbol, behind a row without levels for those that have none
    changed = orders(path, symbols)
    # Each table gives the rows of the same messages at a time (D064).
    for changes, prints, levels, others in zip(*map(strict, (
            changed, trades(path, symbols), top_levels(path, symbols, depth=LOBSTER_DEPTH, market="Q"),
            Reader(path)))):
        kind, way = changes["type"], np.where(changes["side"] == b"B", 1, -1)
        new, u = np.isin(kind, [b"A", b"F", b"U"]), kind == b"U"
        price.update(zip(changes["ref"][new].tolist(), changes["price"][new].tolist()))
        left.update(zip(changes["ref"].tolist(), changes["remaining"].tolist()))
        old = changes["old_ref"][u].tolist()
        parts = [part(changes, u, 3, old, [left[ref] for ref in old], [price[ref] for ref in old], way[u])]
        for ref in old + changes["ref"][~new & (changes["remaining"] == 0)].tolist():
            price.pop(ref, None)
            left.pop(ref)
        code = np.select([new, kind == b"X", kind == b"D"], [1, 2, 3], 4)
        parts.append(part(changes, code > 0, code, changes["ref"], changes["shares"], changes["price"], way))
        for letter, number, direction in ((b"P", 5, 1), (b"Q", 6, -1)):
            those = prints["type"] == letter
            parts.append(part(prints, those, number, 0, prints["shares"][those], prints["price"][those], direction))
        if "H" in others:
            halts = others["H"]
            state = halts["trading_state"]
            code = np.select([state == b"Q", state == b"T"], [0, 1], -1)
            parts.append(part(halts, state != b"", 7, 0, 0, code, -1))

        locate, index, time, *event = (np.concatenate(column).astype(np.int64) for column in zip(*parts))
        order = np.argsort(index, kind="stable")  # the deletion of a U before its new order
        order = order[(time[order] >= OPEN * 10**9) & (time[order] < CLOSE * 10**9)]
        held = held or {name: np.zeros(1, column.dtype) for name, column in levels.items()}
        levels = {name: np.concatenate([held[name], column]) for name, column in levels.items()}
        last = [0]
        for code, symbol in changed.symbols.items():
            rows = np.append(0, np.flatnonzero(levels["locate"] == code))
            last.append(rows[-1])
            kept = order[locate[order] == code]
            at = rows[np.searchsorted(levels["index"][rows], index[kept], side="right") - 1]
            times = [f"{t // 10**9}.{t % 10**9:09}" for t in time[kept].tolist()]
            message = {"time": pl.Series(times, dtype=pl.String)}
            message |= {str(i): column[kept] for i, column in enumerate(event)}
            book = {}
            for k in range(1, LOBSTER_DEPTH + 1):
                for side, nothing in (("ask", 9_999_999_999), ("bid", -9_999_999_999)):
                    there = levels[f"{side}_levels"][at] >= k
                    book[f"{side}{k}"] = np.where(there, levels[f"{side}_price_{k}"][at], nothing)
                    book[f"{side}{k} shares"] = np.where(there, levels[f"{side}_shares_{k}"][at], 0)
            yield symbol, message, book
        held = {name: column[last] for name, column in levels.items()}
    tell_unknown(changed.unknown_types)


def lobster_files(path: str, out: str, symbols: list[str], day: date) -> None:
    import polars as pl

    symbols = list(dict.fromkeys(symbols))
    files = [Path(out) / f"{symbol}_{day}_{OPEN}000_{CLOSE}000_{name}_{LOBSTER_DEPTH}.csv"
             for symbol in symbols for name in ("message", "orderbook")]
    with finished(*files) as parts:
        for part in parts:
            part.write_bytes(b"")
        for symbol, *tables in lobster(path, symbols):
            for part, columns in zip(parts[2 * symbols.index(symbol):], tables):
                with open(part, "ab") as file:
                    pl.DataFrame(columns).write_csv(file, include_header=False)
        empty = [symbol for symbol, part in zip(symbols, parts[::2]) if part.stat().st_size == 0]
    if empty:
        print(f"no event from 9:30 to 16:00, so the files are empty: {', '.join(empty)}", file=sys.stderr)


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
    named = day_of(args.day)
    day = args.date or named
    if day is None:
        convert.error(f"the name of {args.day} does not tell its date: add --date YYYY-MM-DD")
    if args.symbols is None and args.table in ("levels", "lobster"):
        convert.error(f"{args.table} needs --symbols")
    try:
        if args.table != "lobster" and taken(Path(args.out)):
            sys.exit(f"error: {args.out} exists and is not a Parquet file, so it is not written over: name another OUT")
        if named not in (None, day):
            print(f"the name of {args.day} tells {named}, and the times are of --date {day}", file=sys.stderr)
        if args.table == "lobster":
            lobster_files(args.day, args.out, args.symbols, day)
        else:
            parquet(args.day, args.out, args.table, args.symbols, day)
    except MissingMessagesWarning as error:
        sys.exit(f"error: {error}; download the file again, or read what it holds with itchl3's functions")
    except (FrameError, TruncatedStream) as error:
        try:  # a text file read as frames fails before its first message
            read = Reader(args.day).advance(1)
        except (FrameError, TruncatedStream):
            read = 0
        sys.exit(f"error: {error}" + ("" if read else f"; {args.day} holds no ITCH message, is it another file?"))
    except (CapacityError, DataError, GzipError, InvariantError, OSError) as error:
        sys.exit(f"error: {error}")
    except ValueError as error:
        if "was never announced" not in str(error):
            raise
        sys.exit(f"error: {args.day}: {error}")


if __name__ == "__main__":
    main()
