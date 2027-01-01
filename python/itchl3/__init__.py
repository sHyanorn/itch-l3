"""Nasdaq TotalView-ITCH 5.0 files read into numpy columns, with the order book of every symbol.

Prices are integers with four implied decimals, shares are integers and timestamps are
nanoseconds since midnight. Decoding, the book and the checks are the C++ library's.
"""

import json
import sys
import warnings
from collections.abc import Sequence
from importlib.metadata import version
from os import PathLike
from pathlib import Path

from numpy import ndarray

from ._core import (
    CapacityError,
    DataError,
    FrameError,
    GzipError,
    InvariantError,
    TruncatedStream,
)
from ._core import Orders as _Orders
from ._core import Reader as _Reader
from ._core import TopLevels as _TopLevels
from ._core import Trades as _Trades
from ._core import check as _check
from ._core import text_columns as _text_columns

__version__ = version("itchl3")
__all__ = [
    "CapacityError",
    "DataError",
    "FrameError",
    "GzipError",
    "InvariantError",
    "MissingMessagesWarning",
    "Reader",
    "TruncatedStream",
    "check",
    "orders",
    "top_levels",
    "trades",
]

# The columns of a table that the module gives as bytes.
_TABLE_DTYPES = {"type": "S1", "side": "S1", "cross_type": "S1", "a2_crossed": bool}


class MissingMessagesWarning(UserWarning):
    """The file read to its end is not one whole day: the book refused messages, the day does not end, or
    a System Event came twice."""


class Reader(_Reader):
    """Reads a file of BinaryFILE frames, gzip or plain, one batch of messages at a time.

    Reader(path, book=True) also applies every message to the books of all symbols, which
    best, depth, locate and symbol read, and counts in refused the messages the book leaves
    unapplied. A frame of a type outside SPEC.md section 4 is skipped and counted in
    unknown_types. Iterating gives read()'s batches until the end of the file. A read that meets
    an error returns the messages before it and the next call raises it; advance and an interrupt
    raise it at once. After an error every call but messages and unknown_types raises it again,
    since the book may be halfway through a message. A file that cannot be opened raises the
    OSError of open(), such as FileNotFoundError. The read or advance that reaches the end of the
    file gives a MissingMessagesWarning if the book refused messages, the last message is not the
    System Event C that ends a day, or a System Event came twice. After a Ctrl-C open a new Reader.
    """

    def __init__(self, path: str | PathLike[str], *, book: bool = False) -> None:
        _open(path)
        super().__init__(path, book=book)

    def read(self, n: int = 1_048_576) -> dict[str, dict[str, ndarray]]:
        """Decodes the next n messages, fewer only at the end of the file or before an error.

        Returns {type: {column: array}} for each type present: index (the message's number in
        the file, from 0), locate, tracking, timestamp, then the fields of the type: prices and
        shares as int64, characters as S1, symbols as S8 padded with spaces and MPIDs as S4. An
        empty dict marks the end.
        """
        batch = super().read(n)
        for mtype, columns in batch.items():
            for name, dtype in _text_columns[mtype].items():
                columns[name] = columns[name].view(dtype)
        return batch

    def __iter__(self) -> "Reader":
        return self

    def __next__(self) -> dict[str, dict[str, ndarray]]:
        batch = self.read()
        if not batch:
            raise StopIteration
        return batch


def check(path: str | PathLike[str], *, market: str) -> dict:
    """Reads the file once and returns the report of `itchl3 check` as a dict.

    market is the file's own code in Operational Halt messages: 'Q' for Nasdaq, 'B' for BX. A file
    that cannot be opened raises the OSError of open(), such as FileNotFoundError.
    """
    _open(path)
    return json.loads(_check(path, market=market))


def top_levels(
    path: str | PathLike[str],
    symbols: Sequence[str] | None = None,
    *,
    depth: int = 5,
    market: str,
    every: int | None = None,
    trades: bool = False,
    n: int = 1_048_576,
) -> "_Tables":
    """The top levels of the symbols, or of all, after each of their order messages: the rows of
    `itchl3 dump`.

    An iterator of {column: array}, one table for each n messages of the file, which
    pandas.DataFrame and polars.DataFrame take as it is. A row follows each Add, Execute, Cancel,
    Delete or Replace message of a chosen symbol, once the book has applied it or, for a message
    the book refuses (a1 1 to 4), left it unchanged; the rows of all symbols are in file order. A
    table without rows has every column, at length 0.

    Columns: index (the message's number in the file, as Reader's), locate, timestamp, type (S1),
    ref (for U the new reference), a2_crossed (bool), a1 (0, or the kind of A1 failure 1 to 4),
    bid_levels and ask_levels (the levels present, at most depth), then for each level from 1, the
    best, to depth bid_price_1, bid_shares_1, ask_price_1 and ask_shares_1. A level past the count
    is price 0 and shares 0. Characters are bytes: compare with b"B". In pandas and numpy == "B" is
    false in every row, without an error.

    With every, a number of nanoseconds, the tables hold instead each symbol's last such row at each
    multiple of every since midnight, with that time as its timestamp: the levels as they stand after
    the last message that is not later. A symbol's rows start at the first multiple at or after its
    first order message, the last multiple is the last one that the file's messages reach, and the
    symbols of one multiple come in the order of the list, or without a list in that of their
    locates. A table ends after n messages or n rows.

    With trades=True each step gives a pair, that table and the one that trades gives for the same
    symbols and messages, so that one reading of the file serves both:

        for levels, trades in itchl3.top_levels(path, depth=1, market="Q", trades=True):

    The two number the messages alike in index: an E has a row in each, the quote before it in trades
    and the levels after it in levels. every thins the levels alone. The iterator then also has
    broken and events, as that of trades.

    The iterator's refused is that of Reader and its symbols is {locate: symbol} for the chosen
    symbols announced so far, both as of the last table. Its unknown_types is that of Reader, which
    may already count frames after the last table in the same block of 1 MiB. All three are still
    readable after an error.

    market is as for check. ValueError is raised at once for n or every below 1, a depth outside 1 to 16, a
    symbol of no 1 to 8 characters, a symbol given twice or a market other than 'Q' or 'B', and at
    the end of the file for a symbol the file never announces. Errors come as Reader.read gives
    them: after the rows before them, and again at every later table. The table that reaches the end
    of the file gives Reader's MissingMessagesWarning.
    """
    _check_list(symbols)
    _open(path)
    rows = _TopLevels(path, symbols, depth=depth, market=market, every=every, trades=trades)
    return (_TradeTables if trades else _Tables)(rows, n)


def trades(
    path: str | PathLike[str],
    symbols: Sequence[str] | None = None,
    *,
    n: int = 1_048_576,
) -> "_TradeTables":
    """The trades of the symbols, or of all, each with the best quote of the book just before it.

    An iterator of {column: array}, one table for each n messages of the file, with the refused,
    unknown_types and symbols of top_levels; pandas.DataFrame and polars.DataFrame take each table
    as it is. The rows are the executions that count in the day's volume, in file order: Order
    Executed (E), Order Executed with Price (C) unless marked non-printable, Trade (P) and Cross
    Trade (Q) of more than 0 shares. An E or C that the book refuses has no row and is counted in
    refused. A table without rows has every column, at length 0.

    Columns: index (the message's number in the file, as Reader's), locate, timestamp, type (S1),
    match (the match number, which a later Broken Trade message names), side (S1: the resting
    order's for E and C, the message's own for P, which since 2014 is B whatever the resting side,
    and a space for Q), price (for E its order's), shares, then bid_price, bid_shares, ask_price
    and ask_shares, where shares of 0 mean that the side was empty, and cross_type (S1, for Q its
    Cross Type, a space for the others). Characters are bytes: compare with b"B". In pandas and numpy
    == "B" is false in every row, without an error.

    The iterator's broken holds the match numbers of the trades broken so far, of every symbol. A
    trade can be broken long after its row was given, so read it after the last table. Its events is
    {event code: index} of the System Event messages so far: the rows between events["Q"] and
    events["M"] are those of market hours. Without
    symbols the rows are those of the whole market, and symbols of the iterator holds every symbol
    announced so far. The other arguments, the errors and the warning
    are those of top_levels.
    """
    _check_list(symbols)
    _open(path)
    return _TradeTables(_Trades(path, symbols), n)


def orders(
    path: str | PathLike[str],
    symbols: Sequence[str] | None = None,
    *,
    n: int = 1_048_576,
) -> "_Tables":
    """The order messages of the symbols, or of all, each with its order's side, price and shares.

    An iterator of {column: array} as trades gives it, without broken. A row follows each message
    that the book applied, in file order; one that the book refuses has no row and is counted in
    refused.

    Columns: index (the message's number in the file, as Reader's), locate, timestamp, type (S1: A
    and F add an order, E and C execute it, X cancels a part of it, D deletes it, U replaces it),
    ref (for U the new reference), old_ref (for U the reference replaced, 0 for the others), side
    (S1), price (the order's, for C that of the execution), shares (added, executed or canceled;
    for D what was left of the order) and remaining (the order's shares after the message). Characters
    are bytes: compare with b"B". In pandas and numpy == "B" is false in every row, without an error.

    Take volumes from trades: a C marked non-printable has a row here, and a later cross reports its
    shares again. The arguments, errors and warning are those of trades.
    """
    _check_list(symbols)
    _open(path)
    return _Tables(_Orders(path, symbols), n)


class _Tables:
    """The iterator of top_levels, trades and orders; an error that stopped it is raised again by every later
    next()."""

    def __init__(self, rows: _TopLevels | _Trades | _Orders, n: int) -> None:
        if n < 1:
            raise ValueError(f"n must be at least 1, not {n}")
        self._rows = rows
        self._n = n

    @property
    def refused(self) -> dict[str, int]:
        """The messages the book left unapplied so far, of every symbol, counted by reason."""
        return self._rows.refused

    @property
    def unknown_types(self) -> dict[str, int]:
        """The frames of a type outside SPEC.md section 4 skipped so far, by type byte."""
        return self._rows.unknown_types

    @property
    def symbols(self) -> dict[int, str]:
        """{locate: symbol} for the chosen symbols announced so far."""
        return self._rows.symbols

    def __iter__(self) -> "_Tables":
        return self

    def __next__(self) -> dict[str, ndarray] | tuple[dict[str, ndarray], dict[str, ndarray]]:
        batch = self._rows.read(self._n)
        if batch is None:
            raise StopIteration
        for table in batch if isinstance(batch, tuple) else (batch,):
            for name in _TABLE_DTYPES.keys() & table.keys():
                table[name] = table[name].view(_TABLE_DTYPES[name])
        return batch


class _TradeTables(_Tables):
    """The iterator of trades, and of top_levels with its trades."""

    @property
    def broken(self) -> ndarray:
        """The match numbers of the Broken Trade messages so far, of every symbol, as uint64."""
        return self._rows.broken

    @property
    def events(self) -> dict[str, int]:
        """{event code: index} of the System Event messages so far, the last one of each code."""
        return self._rows.events


def _warn_if_missing(path: Path, messages: int, refused: dict[str, int], day_ended: bool,
                     repeated: str | None) -> None:
    """What a Reader and the iterators call once, at the end of the file (D054, D073)."""
    found = []
    if total := sum(refused.values()):
        reasons = ", ".join(f"{reason} {n}" for reason, n in refused.items() if n)
        found.append(f"the book refused {total} of the {messages} messages ({reasons}): {path} "
                     "lacks messages or repeats some, and the book, quotes and trades after them may "
                     "be wrong")
    if not day_ended:
        found.append(f"{path} does not end with System Event C, a day's last message: it holds only "
                     "part of a day, and so do the results")
    if repeated is not None:
        found.append(f"System Event {repeated} comes more than once in {path}, and a day has it once: the file "
                     "holds more than one day or repeats messages, and the results mix them")
    if not found:
        return
    level, frame = 2, sys._getframe(1)  # the first frame outside this module, the user's line
    while frame is not None and frame.f_globals is globals():
        level, frame = level + 1, frame.f_back
    warnings.warn("; ".join(found), MissingMessagesWarning, stacklevel=level)


def _check_list(symbols: Sequence[str] | None) -> None:
    """Raises TypeError for one str or bytes, as numpy.str_ would be read as the list of its letters (D082)."""
    if isinstance(symbols, (str, bytes)):
        raise TypeError(f'symbols must be a list, such as ["MSFT"], not {symbols!r}')


def _open(path: str | PathLike[str]) -> None:
    """Raises open()'s OSError, with the path and the system's message, for a file that cannot be
    opened, where the library raises RuntimeError."""
    open(path, "rb").close()
