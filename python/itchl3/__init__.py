"""Nasdaq TotalView-ITCH 5.0 files read into numpy columns, with the order book of every symbol.

Prices are integers with four implied decimals, shares are integers and timestamps are
nanoseconds since midnight. Decoding, the book and the checks are the C++ library's.
"""

import json
from collections.abc import Sequence
from importlib.metadata import version
from os import PathLike

from numpy import ndarray

from ._core import (
    CapacityError,
    DataError,
    FrameError,
    GzipError,
    InvariantError,
    TruncatedStream,
)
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
    "Reader",
    "TruncatedStream",
    "check",
    "top_levels",
    "trades",
]

# The columns of a table that the module gives as bytes.
_TABLE_DTYPES = {"type": "S1", "side": "S1", "a2_crossed": bool}


class Reader(_Reader):
    """Reads a file of BinaryFILE frames, gzip or plain, one batch of messages at a time.

    Reader(path, book=True) also applies every message to the books of all symbols, which
    best, depth, locate and symbol read, and counts in refused the messages the book leaves
    unapplied. A frame of a type outside SPEC.md section 4 is skipped and counted in
    unknown_types. Iterating gives read()'s batches until the end of the file. A read that meets
    an error returns the messages before it and the next call raises it; advance and an interrupt
    raise it at once. After an error every call but messages and unknown_types raises it again,
    since the book may be halfway through a message. A file that cannot be opened raises the
    OSError of open(), such as FileNotFoundError.
    """

    def __init__(self, path: str | PathLike[str], *, book: bool = False) -> None:
        _open(path)
        super().__init__(path, book=book)

    def read(self, n: int = 1_048_576) -> dict[str, dict[str, ndarray]]:
        """Decodes the next n messages, fewer only at the end of the file or before an error.

        Returns {type: {column: array}} for each type present: index (the message's number in
        the file, from 0), locate, tracking, timestamp, then the fields of the type, characters
        as S1, symbols as S8 padded with spaces and MPIDs as S4. An empty dict marks the end.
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
    symbols: Sequence[str],
    *,
    depth: int = 5,
    market: str,
    n: int = 1_048_576,
) -> "_Tables":
    """The symbols' top levels after each of their order messages: the rows of `itchl3 dump`.

    An iterator of {column: array}, one table for each n messages of the file, which
    pandas.DataFrame and polars.DataFrame take as it is. A row follows each Add, Execute, Cancel,
    Delete or Replace message of a chosen symbol, once the book has applied it or, for a message
    the book refuses (a1 1 to 4), left it unchanged; the rows of all symbols are in file order. A
    table without rows has every column, at length 0.

    Columns: index (the message's number in the file, as Reader's), locate, timestamp, type (S1),
    ref (for U the new reference), a2_crossed (bool), a1 (0, or the kind of A1 failure 1 to 4),
    bid_levels and ask_levels (the levels present, at most depth), then for each level from 1, the
    best, to depth bid_price_1, bid_shares_1, ask_price_1 and ask_shares_1. A level past the count
    is price 0 and shares 0.

    The iterator's refused is that of Reader and its symbols is {locate: symbol} for the chosen
    symbols announced so far, both as of the last table. Its unknown_types is that of Reader, which
    may already count frames after the last table in the same block of 1 MiB. All three are still
    readable after an error.

    market is as for check. ValueError is raised at once for n below 1, a depth outside 1 to 16, a
    symbol of no 1 to 8 characters, a symbol given twice or a market other than 'Q' or 'B', and at
    the end of the file for a symbol the file never announces. Errors come as Reader.read gives
    them: after the rows before them, and again at every later table.
    """
    _open(path)
    return _Tables(_TopLevels(path, symbols, depth=depth, market=market), n)


def trades(
    path: str | PathLike[str],
    symbols: Sequence[str],
    *,
    n: int = 1_048_576,
) -> "_Tables":
    """The symbols' trades, each with the best quote of the book just before it.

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
    and ask_shares. Shares of 0 mean that the side was empty.

    The arguments and errors are those of top_levels.
    """
    _open(path)
    return _Tables(_Trades(path, symbols), n)


class _Tables:
    """The iterator of top_levels and trades; an error that stopped it is raised again by every later
    next()."""

    def __init__(self, rows: _TopLevels | _Trades, n: int) -> None:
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

    def __next__(self) -> dict[str, ndarray]:
        batch = self._rows.read(self._n)
        if batch is None:
            raise StopIteration
        for name in _TABLE_DTYPES.keys() & batch.keys():
            batch[name] = batch[name].view(_TABLE_DTYPES[name])
        return batch


def _open(path: str | PathLike[str]) -> None:
    """Raises open()'s OSError, with the path and the system's message, for a file that cannot be
    opened, where the library raises RuntimeError."""
    open(path, "rb").close()
