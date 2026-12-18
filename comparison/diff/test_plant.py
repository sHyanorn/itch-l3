"""Planted errors that the all-symbol comparison must see (PROTOCOL.md version 4, section 2.4).

    test_plant.py FILE --check CHECK.json --bin BIN --work DIR [--market Q|B] [--locate L]
                  [--every N]

Runs the comparison on FILE unplanted, then three times with one planted build each:
- diff-itchl3-plant-e: the first E of locate L takes one share more than it carries;
- diff-groovg-plant-drop and diff-itchcpp-plant-drop: every N-th order message of locate L never
  reaches that reference, N being the smallest from --every up whose message changes the top five
  levels of L in this book (so that the first affected row is the dropped message's own).
Each planted run must be valid, its disagreeing rows must start at exactly the frame this script
finds by reading FILE itself, every one of them must be on L and in the planted implementation's
class, and the rows on other symbols must be those of the unplanted run. A planted error that gives
no disagreeing row fails. L is by default the symbol with the most E messages among those with no
disagreeing row unplanted. Before the tag protocol-v4 it also checks that each driver refuses a
file under the name of either evaluation day (section 1.2); from the tag on it skips that check,
which would otherwise write to the run log. Prints one PASS, FAIL or SKIP line per check; exit
status 1 if any failed.
"""

import argparse
import gzip
import json
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ORDER = set(b"AFECXDU")
DRIVERS = ("itchl3", "groovg", "itchcpp")
EVALUATION_DAYS = ("12302019.NASDAQ_ITCH50.gz", "S112825-v50.txt.gz")
EVALUATION_SIZES = (3_524_013_057, 4_735_308_661)


def order_frames(path, locate):
    """(frame, type) of every order message of locate, framed here from the gzip stream."""
    out = []
    frame = 0
    buf = b""
    with gzip.open(path, "rb") as f:
        while chunk := f.read(1 << 22):
            buf += chunk
            pos, n = 0, len(buf)
            while pos + 2 <= n:
                (length,) = struct.unpack_from(">H", buf, pos)
                if length == 0:
                    return out
                if pos + 2 + length > n:
                    break
                t = buf[pos + 2]
                if (t in ORDER and length >= 3
                        and struct.unpack_from(">H", buf, pos + 3)[0] == locate):
                    out.append((frame, chr(t)))
                pos += 2 + length
                frame += 1
            buf = buf[pos:]
    return out


def price_shares(level):
    """price:shares:orders of an export line, without the orders."""
    return tuple(level.split(":")[:2])


def top5(export_path):
    """frame -> the top five levels a side, from an export line of diff-itchl3."""
    out = {}
    with open(export_path) as f:
        for line in f:
            w = line.split()
            frame = int(w[0])
            i = w.index("B")
            nb = int(w[i + 1])
            bids = w[i + 2:i + 2 + nb]
            j = i + 2 + nb
            na = int(w[j + 1])
            asks = w[j + 2:j + 2 + na]
            out[frame] = (tuple(price_shares(lv) for lv in bids[:5]),
                          tuple(price_shares(lv) for lv in asks[:5]))
    return out


def run(args, out, extra):
    cmd = [sys.executable, "-I", str(HERE / "run.py"), "run", args.file, "--check", args.check,
           "--bin", args.bin, "--out", str(out), *extra]
    if args.market:
        cmd += ["--market", args.market]
    code = subprocess.run(cmd, stdout=subprocess.DEVNULL, check=False).returncode
    if code not in (0, 3):
        sys.exit(f"run.py exited with {code}: {' '.join(cmd)}")
    rows = []
    rows_path = out / "rows.txt"
    if rows_path.exists():
        with open(rows_path) as f:
            rows = [(int(w[0]), int(w[1]), w[2], w[3]) for w in map(str.split, f)]
    return json.loads((out / "cmp.json").read_text()), rows


class Report:
    def __init__(self):
        self.failed = 0

    def check(self, ok, what):
        print(("PASS " if ok else "FAIL ") + what, flush=True)
        self.failed += 0 if ok else 1


def planted(rep, label, cmp, rows, base_rows, locate, expected, cls):
    rep.check(cmp["valid"], f"{label}: run valid ({cmp['invalid'] or 'counts equal check'})")
    base_off = sorted(r for r in base_rows if r[1] != locate)
    on = [r for r in rows if r[1] == locate]
    off = sorted(r for r in rows if r[1] != locate)
    rep.check(len(on) > 0, f"{label}: {len(on)} disagreeing rows on locate {locate}")
    first = on[0][0] if on else None
    rep.check(first == expected,
              f"{label}: first disagreeing row at frame {first}, expected {expected}")
    rep.check(off == base_off,
              f"{label}: rows on other locates as unplanted ({len(off)} and {len(base_off)})")
    classes = sorted({r[3] for r in on})
    rep.check(classes == [cls], f"{label}: classes {classes}, expected [{cls}]")


def guard(rep, bin_dir, work):
    tagged = subprocess.run(["git", "-C", str(HERE), "merge-base", "--is-ancestor", "protocol-v4",
                             "HEAD"], capture_output=True, check=False).returncode == 0
    if tagged:
        print("SKIP guard: this tree contains the tag protocol-v4", flush=True)
        return
    d = work / "guard"
    d.mkdir(exist_ok=True)
    for day in EVALUATION_DAYS:
        f = d / day
        f.write_bytes(b"")
        for name in DRIVERS:
            rec = d / f"{name}.rec"
            r = subprocess.run([str(bin_dir / f"diff-{name}"), str(f), "--records", str(rec),
                                "--report", str(d / f"{name}.json")], capture_output=True,
                               text=True, check=False)
            rep.check(r.returncode == 3 and not rec.exists() and "protocol-v4" in r.stderr,
                      f"guard: diff-{name} refuses {day} before the tag (exit {r.returncode})")


def main():
    p = argparse.ArgumentParser()
    p.add_argument("file")
    p.add_argument("--check", required=True)
    p.add_argument("--bin", required=True)
    p.add_argument("--work", required=True)
    p.add_argument("--market", choices=("Q", "B"))
    p.add_argument("--locate", type=int)
    p.add_argument("--every", type=int, default=10)
    args = p.parse_args()
    if (Path(args.file).name in EVALUATION_DAYS
            or Path(args.file).stat().st_size in EVALUATION_SIZES):
        sys.exit(f"{args.file} is an evaluation day; the planted tests read development files only")
    work = Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    rep = Report()
    guard(rep, Path(args.bin), work)

    base, base_rows = run(args, work / "base", [])
    rep.check(base["valid"], f"unplanted: run valid, {base['rows']} rows, "
              f"{base['symbols']} symbols, {len(base_rows)} disagreeing rows")
    check = json.loads(Path(args.check).read_text())
    bad = {r[1] for r in base_rows}
    locate = args.locate
    if locate is None:
        cands = [s for s in check["symbols"] if s["locate"] not in bad]
        locate = max(cands, key=lambda s: (s.get("by_type", {}).get("E", 0), -s["locate"]))["locate"]
    rep.check(locate not in bad, f"locate {locate} has no disagreeing row unplanted")

    frames = order_frames(args.file, locate)
    first_e = next(fr for fr, t in frames if t == "E")
    windows = work / "windows.txt"
    windows.write_text(f"{locate} 0 {2**63 - 1}\n")
    export = work / "itchl3.export.txt"
    subprocess.run([str(Path(args.bin) / "diff-itchl3"), args.file, "--no-depth", "--report",
                    str(work / "export.json"), "--export", str(windows), "--export-out",
                    str(export)], check=True)
    book = top5(export)
    rep.check(sorted(book) == [fr for fr, _ in frames],
              f"export of locate {locate}: {len(book)} rows, {len(frames)} order messages read here")
    previous = {}
    last = None
    for fr, _ in frames:
        previous[fr] = book.get(last) if last is not None else ((), ())
        last = fr
    every = next(n for n in range(args.every, len(frames) + 1)
                 if book[frames[n - 1][0]] != previous[frames[n - 1][0]])
    dropped = frames[every - 1][0]
    print(f"locate {locate}: {len(frames)} order messages, first E at frame {first_e}, "
          f"every {every}: first dropped frame {dropped}", flush=True)

    cmp, rows = run(args, work / "plant-e", ["--plant-e", str(locate)])
    planted(rep, "plant-e", cmp, rows, base_rows, locate, first_e, "alone_itchl3")
    for name in ("groovg", "itchcpp"):
        cmp, rows = run(args, work / f"drop-{name}", ["--plant-drop", f"{name}:{locate}:{every}"])
        planted(rep, f"drop-{name}", cmp, rows, base_rows, locate, dropped, f"alone_{name}")
    print(f"{rep.failed} failed")
    return 1 if rep.failed else 0


if __name__ == "__main__":
    sys.exit(main())
