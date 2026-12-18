"""The synthetic days of T3 and T5, written by the repository's generators, and what both tests
compare on them: the decompressed stream, the report of check and the rows of the book.
"""

import gzip
import hashlib
import json
import subprocess
import sys
from pathlib import Path

import itchl3

ROOT = Path(__file__).resolve().parents[2]

# Each day's generator and its arguments after the output file.
DAYS = {
    "synth": ("comparison/diff/synth_day.py", []),
    "synth_crossed": ("comparison/diff/synth_day.py", ["--crossed"]),
    "a1": ("tools/synth_a1.py", []),
    "o": ("tools/synth_o.py", []),
}
BOOK_TYPES = "AFECXDU"
DEPTH = 5


def write(name, directory):
    script, args = DAYS[name]
    path = Path(directory) / f"{name}.gz"
    subprocess.run([sys.executable, str(ROOT / script), str(path), *args], check=True)
    return path


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def stream_sha(path):
    with gzip.open(path, "rb") as f:
        return sha256(f.read())


def report_sha(report):
    """The report without the two keys that depend on where and how the file was written."""
    kept = {k: v for k, v in report.items() if k not in ("file", "input_bytes")}
    return sha256(json.dumps(kept, sort_keys=True, separators=(",", ":")).encode())


def rows_sha(rows):
    """rows: {symbol: [row, ...]}; symbols in order of name, each followed by its rows."""
    text = "".join(f"{s}\n" + "".join(f"{r}\n" for r in rows[s]) for s in sorted(rows))
    return sha256(text.encode())


def stepped_rows(path):
    """The rows of `itchl3 dump --depth 5` without a2_crossed and a1, from stepping a Reader:
    after each book message of an announced symbol, its timestamp, type, reference (the new one
    for U) and five levels a side, each bid price, bid shares, ask price, ask shares.
    """
    reader = itchl3.Reader(path, book=True)
    rows = {}
    while batch := reader.read(1):
        ((mtype, columns),) = batch.items()
        if mtype not in BOOK_TYPES:
            continue
        locate = int(columns["locate"][0])
        symbol = reader.symbol(locate)
        if symbol is None:
            continue
        ref = columns["new_ref" if mtype == "U" else "ref"][0]
        fields = [str(columns["timestamp"][0]), mtype, str(ref)]
        bids, asks = reader.depth(locate, "B", DEPTH), reader.depth(locate, "S", DEPTH)
        for k in range(DEPTH):
            for side in (bids, asks):
                fields += [str(side[k][0]), str(side[k][1])] if k < len(side) else ["", ""]
        rows.setdefault(symbol, []).append(",".join(fields))
    return rows
