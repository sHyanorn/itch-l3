"""Nasdaq TotalView-ITCH 5.0 files read into numpy columns, with the order book of every symbol.

Prices are integers with four implied decimals, shares are integers and timestamps are
nanoseconds since midnight. Decoding, the book and the checks are the C++ library's.
"""

import json
from collections.abc import Iterator, Sequence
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
]


class Reader(_Reader):
    """Reads a file of BinaryFILE frames, gzip or plain, one batch of messages at a time.

    Reader(path, book=True) also applies every message to the books of all symbols, which
    best, depth, locate and symbol read, and counts in refused the messages the book leaves
    unapplied. Iterating gives read()'s batches until the end of the file. A read that meets an
    error returns the messages before it and the next call raises it; advance and an interrupt
    raise it at once. After an error every call but messages raises it again, since the book may
    be halfway through a message. A file that cannot be opened raises the OSError of open(), such
    as FileNotFoundError.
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
) -> Iterator[dict[str, dict[str, ndarray]]]:
    """The rows of `itchl3 dump` for the symbols, as numpy columns, n messages of the file at a time.

    Yields {symbol: {column: array}} for the symbols with rows among each n messages: one row after
    each Add, Execute, Cancel, Delete or Replace message of the symbol, once the book has applied
    it. Columns: timestamp, type (S1), ref (for U the new reference), a2_crossed (bool), a1 (0, or
    the kind of A1 failure 1 to 4), then per side bid_levels or ask_levels, the number of levels
    present, and the price and shares of levels 1 to depth as arrays of shape (rows, depth); a
    level past the count is price 0 and shares 0. market is as for check. A depth outside 1 to 16
    or a symbol of no 1 to 8 characters raises ValueError at once, and a symbol the file never
    announces raises it at the end of the file. Errors come as Reader.read gives them.
    """
    _open(path)
    rows = _TopLevels(path, symbols, depth=depth, market=market)
    return _top_batches(rows, n)


def _top_batches(rows: _TopLevels, n: int) -> Iterator[dict[str, dict[str, ndarray]]]:
    while (batch := rows.read(n)) is not None:
        for columns in batch.values():
            columns["type"] = columns["type"].view("S1")
            columns["a2_crossed"] = columns["a2_crossed"].view(bool)
        yield batch


def _open(path: str | PathLike[str]) -> None:
    """Raises open()'s OSError, with the path and the system's message, for a file that cannot be
    opened, where the library raises RuntimeError."""
    open(path, "rb").close()
