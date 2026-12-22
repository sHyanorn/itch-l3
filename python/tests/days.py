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


def top_rows(path, symbols, depth=DEPTH, n=1 << 20):
    """The rows of `itchl3 dump --depth DEPTH` as top_levels gives them, each after its index and its
    locate, a2_crossed and a1 included: {symbol: [row, ...]} for the symbols with rows. A level past
    bid_levels or ask_levels must hold price 0 and shares 0, and is written as two empty fields.
    """
    rows, last = {}, -1
    batches = itchl3.top_levels(path, symbols, depth=depth, market="Q", n=n)
    for batch in batches:
        c = {name: column.tolist() for name, column in batch.items()}
        for i, index in enumerate(c["index"]):
            assert index > last, (index, last)  # file order over all the symbols
            last = index
            fields = [str(index), str(c["locate"][i]), str(c["timestamp"][i]), c["type"][i].decode(),
                      str(c["ref"][i]), str(int(c["a2_crossed"][i])), str(c["a1"][i])]
            for k in range(1, depth + 1):
                for side in ("bid", "ask"):
                    level = [c[f"{side}_price_{k}"][i], c[f"{side}_shares_{k}"][i]]
                    if k <= c[f"{side}_levels"][i]:
                        fields += map(str, level)
                    else:
                        assert level == [0, 0], (index, side, k, level)
                        fields += ["", ""]
            rows.setdefault(batches.symbols[c["locate"][i]], []).append(",".join(fields))
    return rows
