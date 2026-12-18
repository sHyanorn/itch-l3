"""Reads the E messages that R-a left waiting on K3 under version 1's K3 rule, with the all-symbol
comparison's two references (PROTOCOL.md version 4, section 3).

    k3.py FILE --run OUT --check CHECK.json

OUT is the directory of `run.py run` on FILE: its k3.txt lists each waiting E as "frame locate
previous", previous being the frame of the locate's last order message before it, and its rows.txt
the disagreeing rows. K3 holds for an E when each reference's book in its row of that previous
message, its last row before the E's own, has both sides and a best bid at or above the best ask;
otherwise the E is K4, also when the locate has no order message before it. Each reference's levels
at those rows come from an export pass of the three drivers, each the build that OUT/run.json
says made the run, planted or not; this book's must be crossed or locked
there too, and an implementation whose hash agreed with this book's at the row must show the same
best levels, or the reading is "not run". The counts of waiting messages, in all and by symbol,
must be those of `itchl3 check` (r_a, crossed_or_locked_pending_r_b), or the reading is "not run".
Writes OUT/k3.json and prints its totals.
"""

import argparse
import json
import subprocess
import sys
from collections import Counter
from pathlib import Path

DRIVERS = ("itchl3", "groovg", "itchcpp")


def parse_export(path):
    """frame -> (best bid price or None, best ask price or None), from a driver's export lines."""
    out = {}
    with open(path) as f:
        for line in f:
            w = line.split()
            i = w.index("B")
            nb = int(w[i + 1])
            j = i + 2 + nb
            na = int(w[j + 1])
            bid = int(w[i + 2].split(":")[0]) if nb else None
            ask = int(w[j + 2].split(":")[0]) if na else None
            out[int(w[0])] = (bid, ask)
    return out


def matched(cls, name):
    """Whether a reference's hash equalled this book's in a row of class cls (None: agree)."""
    other = {"groovg": "itchcpp", "itchcpp": "groovg"}[name]
    return cls in (None, "agree", f"alone_{other}")


def crossed(best):
    bid, ask = best
    return bid is not None and ask is not None and bid >= ask


def main():
    p = argparse.ArgumentParser()
    p.add_argument("file")
    p.add_argument("--run", required=True)
    p.add_argument("--check", required=True)
    args = p.parse_args()
    out = Path(args.run)
    check = json.loads(Path(args.check).read_text())
    names = {s["locate"]: s.get("symbol", "") for s in check["symbols"]}
    expected = {s["locate"]: s["crossed_or_locked_pending_r_b"]
                for s in check["r_a"]["by_symbol"] if s["crossed_or_locked_pending_r_b"]}

    waiting = []
    with open(out / "k3.txt") as f:
        for line in f:
            frame, locate, prev = line.split()
            waiting.append((int(frame), int(locate), None if prev == "none" else int(prev)))
    disagreeing = {}
    with open(out / "rows.txt") as f:
        for line in f:
            w = line.split()
            disagreeing[int(w[0])] = w[3]

    result = {"waiting": len(waiting), "check_waiting": sum(expected.values())}
    run = json.loads((out / "run.json").read_text())
    if not run["cmp"]["valid"]:
        result["status"] = "not run"
        result["reason"] = "the R-c run is not valid: " + run["cmp"]["invalid"]
        return finish(out, result)
    found = Counter(locate for _, locate, _ in waiting)
    if dict(found) != expected:
        result["status"] = "not run"
        result["reason"] = "the waiting E messages by symbol differ from check's"
        return finish(out, result)

    rows = sorted({(locate, prev) for _, locate, prev in waiting if prev is not None})
    (out / "k3-windows.txt").write_text("".join(f"{a} {b} {b}\n" for a, b in rows))
    best = {}
    for name in DRIVERS:
        export = out / f"{name}.k3-export.txt"
        made = run["argv"][name]
        plant = made[made.index("--plant-locate"):] if "--plant-locate" in made else []
        if "--market" in made:
            plant = made[made.index("--market"):made.index("--market") + 2] + plant
        subprocess.run([made[0], args.file, "--no-depth", "--report",
                        str(out / f"{name}.k3-export.json"), "--export",
                        str(out / "k3-windows.txt"), "--export-out", str(export), *plant],
                       check=True)
        best[name] = parse_export(export)

    by_symbol = {}
    problems = []
    for frame, locate, prev in waiting:
        s = by_symbol.setdefault(locate, Counter())
        s["waiting"] += 1
        if prev is None:
            s["k4_no_previous_row"] += 1
            continue
        mine = best["itchl3"].get(prev)
        if mine is None or not crossed(mine):
            problems.append(f"frame {frame}: this book's row {prev} is not crossed or locked")
            continue
        refs = {}
        for name in ("groovg", "itchcpp"):
            theirs = best[name].get(prev)
            if theirs is None:
                problems.append(f"frame {frame}: no export row {prev} from {name}")
                continue
            if matched(disagreeing.get(prev), name) and theirs != mine:
                problems.append(f"frame {frame}: {name}'s hash agreed at {prev} but its best "
                                "levels differ")
            refs[name] = crossed(theirs)
        if len(refs) < 2:
            continue
        if all(refs.values()):
            s["k3"] += 1
        else:
            for name, c in refs.items():
                if not c:
                    s[f"k4_{name}_not_crossed"] += 1
            s["k4"] += 1
    if problems:
        result["status"] = "not run"
        result["reason"] = "; ".join(problems[:10])
        return finish(out, result)
    result["status"] = "read"
    result["k3"] = sum(s["k3"] for s in by_symbol.values())
    result["k4"] = sum(s["k4"] + s["k4_no_previous_row"] for s in by_symbol.values())
    result["by_symbol"] = [{"locate": loc, "symbol": names.get(loc, ""), **dict(c)}
                           for loc, c in sorted(by_symbol.items())]
    return finish(out, result)


def finish(out, result):
    (out / "k3.json").write_text(json.dumps(result, indent=1) + "\n")
    print(json.dumps({k: v for k, v in result.items() if k != "by_symbol"}))
    return 0 if result["status"] == "read" else 4


if __name__ == "__main__":
    sys.exit(main())
