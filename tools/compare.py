#!/usr/bin/env python3
"""Compares this book's rows with the two reference implementations (PROTOCOL.md section 5).

Usage:
  compare.py --check CHECK_JSON --dump DUMP_JSON --ours DIR --martinobdl DIR --meatpy DIR
             --out SUMMARY_JSON [--details PATH] [--drop-report DROP_JSON] SYMBOL...

Inputs, per symbol: DIR/SYMBOL.csv from `itchl3 dump` (depth 5), whose report is DUMP_JSON;
martinobdl/ITCH's `*_SYMBOL_book_5.csv` and `*_SYMBOL_message.csv` with `martinobdl-runs.jsonl`
from scripts/martinobdl.sh; MeatPy's SYMBOL.csv with `meatpy-runs.jsonl` from
tools/meatpy_dump.py. CHECK_JSON is `itchl3 check`'s report on the same file: completeness,
the ranking, and the R-a classification after R-b (PROTOCOL.md 4.3).

--drop-report names the line `itchl3 inflate FILE --drop O` printed (scripts/martinobdl.sh writes
it to DIR/inflate-drop.json) when the references read the copy without the frames of type O
(PROTOCOL.md version 3, section 5.1). Each reference must then have read as many messages as
CHECK_JSON counts less the frames left out; one that did not is a run that did not complete.
MeatPy's count is that of its reader. martinobdl/ITCH's is the count it prints at its end less
one: its reader counts each read, and the last one meets the end of the copy (or, with exit status
0 all the same, a type it does not know).

The summary holds counts only. --details writes the first disagreeing rows of each symbol, which
are row-level data and stay on this computer (DATA.md).
"""

import argparse
import glob
import json
import os
import sys

DEPTH = 5
LEVEL_FIELDS = 4 * DEPTH  # bid price, bid shares, ask price, ask shares per level
HIGH_PRICE = 100_000_000  # 10,000.0000 with four implied decimals (PROTOCOL.md 5.5)
DETAILS_PER_CLASS = 20

# martinobdl/ITCH writes A for A and F, D for D and X, R for U (PROTOCOL.md 5.4).
MARTINOBDL_TYPE = {"A": "A", "F": "A", "E": "E", "C": "C", "X": "D", "D": "D", "U": "R"}

# R2 mechanisms of PROTOCOL.md 5.6: (identifier, reference, rule). A rule takes the row's context
# and says whether the row belongs to the mechanism. None is listed until the development file
# shows one.
MECHANISMS = []

# A1 kinds (the dump's a1 column, PROTOCOL.md 4.2) whose row a reference may lack: unknown
# reference and other locate, where the reference does not hold the order for the symbol.
UNPAIRED_A1_KINDS = ("1", "2")


def martinobdl_price(raw):
    """This book's price as martinobdl/ITCH prints it: the double raw / 10000 through an output
    stream's default six significant digits, which is printf's %g (PROTOCOL.md 5.5)."""
    return "%.6g" % (raw / 10000)


def high_priced(levels):
    return any(levels[i] and int(levels[i]) >= HIGH_PRICE for i in range(0, LEVEL_FIELDS, 2))


def agrees_martinobdl(levels, theirs):
    for i in range(LEVEL_FIELDS):
        a, b = levels[i], theirs[i]
        if a == "" or b == "":
            if a != b:
                return False
        elif i % 2 == 0:
            if martinobdl_price(int(a)) != b:
                return False
        elif int(a) != int(b):
            return False
    return True


def crossed(levels, price):
    """Whether a row's best bid is at or above its best ask; price turns a field into a number."""
    bid, ask = levels[0], levels[2]
    return bid != "" and ask != "" and price(bid) >= price(ask)


def read_rows(path):
    with open(path, newline="") as f:
        next(f)  # header
        for line in f:
            yield line.rstrip("\n").split(",")


def martinobdl_rows(book_path, message_path):
    """Joins martinobdl/ITCH's book and message files row by row and drops its P rows."""
    with open(book_path, newline="") as books, open(message_path, newline="") as messages:
        next(books)
        next(messages)
        for book, message in zip(books, messages, strict=True):
            b = book.rstrip("\n").split(",")
            m = message.rstrip("\n").split(",")
            if b[0] != m[0]:
                raise ValueError(f"{book_path}: book and message rows differ in time")
            if m[1] == "P":
                continue
            yield (m[0], m[1], m[2]), b[1:]


def read_runs(path):
    runs = {}
    if os.path.exists(path):
        with open(path) as f:
            for line in f:
                r = json.loads(line)
                if "symbol" in r:  # meatpy_dump.py's first line describes its first pass
                    runs[r["symbol"]] = r
    return runs


def martinobdl_messages(run):
    """The messages martinobdl/ITCH read: its printed count less the read that met the end."""
    processed = (run or {}).get("processed")
    return None if processed is None else processed - 1


def load_drop_report(path):
    """The line `itchl3 inflate --drop O` printed, or None if the run that should have written it
    left no such line (scripts/martinobdl.sh leaves an empty file when `inflate` fails)."""
    try:
        with open(path) as f:
            report = json.load(f)
    except (OSError, ValueError):
        return None
    return report if isinstance(report, dict) and {"frames", "dropped_o"} <= set(report) else None


def copy_without_o(check, report, pass1, m_runs, symbols):
    """The copy without O (PROTOCOL.md version 3, section 5.1): each reference's message count is
    the correctness run's less the frames left out. Returns the counts for the summary, why no
    symbol can be compared, and why one symbol cannot, by symbol."""
    if report is None:
        return None, ["itchl3 inflate did not write the copy without O"], {}
    expected = check["messages"] - report["dropped_o"]
    counts = {"dropped_o": report["dropped_o"], "expected_messages": expected,
              "meatpy_messages": (pass1 or {}).get("messages"),
              "martinobdl_messages": {sym: martinobdl_messages(m_runs.get(sym)) for sym in symbols}}
    reasons = []
    end_frames = check["checks"]["C4"].get("end_frames")  # absent if check did not complete
    if end_frames is None or report["frames"] != check["messages"] + end_frames:
        reasons.append("the copy without O was not written from the file check read")
    # A report of a build that knows the type counts it; the frames left out must be those.
    counted = check.get("messages_by_type", {}).get("O")
    if counted is not None and counted != report["dropped_o"]:
        reasons.append(f"the copy leaves out {report['dropped_o']} frames, check counts {counted} of type O")
    if counts["meatpy_messages"] != expected:
        reasons.append(f"MeatPy read {counts['meatpy_messages']} messages, not {expected}")
    by_symbol = {sym: [f"martinobdl/ITCH read {n} messages, not {expected}"]
                 for sym, n in counts["martinobdl_messages"].items() if n != expected}
    return counts, reasons, by_symbol


def one(pattern):
    found = glob.glob(pattern)
    return found[0] if len(found) == 1 else None


def has_rows(path):
    with open(path, newline="") as f:
        next(f, None)
        return next(f, None) is not None


def compare_symbol(symbol, args, martinobdl_run, meatpy_run, details, run_reasons=()):
    """run_reasons: why no symbol can be compared (completeness, a run that did not complete)."""
    s = {
        "symbol": symbol,
        "rows": 0,
        "agree": 0,
        "r2": {},
        "r2_unexplained": {"martinobdl": 0, "meatpy": 0},
        "r1": 0,
        "unpaired": {"martinobdl": 0, "meatpy": 0},
        "high_priced": {"agree": 0, "unpaired": 0, "r2": 0, "r1": 0},
        "alignment_mismatch": None,
        "k3_candidates": 0,
        "k3": 0,
        "meatpy_exceptions": (meatpy_run or {}).get("exceptions", {}),
        "seconds": {
            "martinobdl": (martinobdl_run or {}).get("seconds"),
            "meatpy": (meatpy_run or {}).get("seconds"),
        },
    }
    ours_path = os.path.join(args.ours, symbol + ".csv")
    m_book = one(os.path.join(glob.escape(args.martinobdl), f"*_{glob.escape(symbol)}_book_5.csv"))
    m_msg = one(os.path.join(glob.escape(args.martinobdl), f"*_{glob.escape(symbol)}_message.csv"))
    p_path = os.path.join(args.meatpy, symbol + ".csv")
    reasons = list(run_reasons)
    if (not martinobdl_run or martinobdl_run.get("exit_status") != 0 or not m_book or not m_msg
            or not has_rows(m_book)):
        reasons.append("martinobdl/ITCH did not run to the end or wrote no rows")
    if (not meatpy_run or not meatpy_run.get("completed") or not os.path.exists(p_path)
            or not has_rows(p_path)):
        reasons.append("MeatPy did not run to the end or wrote no rows")
    if reasons:
        s["status"] = "not run"
        s["reason"] = "; ".join(reasons)
        return s

    ours_it = read_rows(ours_path)
    m_it = martinobdl_rows(m_book, m_msg)
    p_it = read_rows(p_path)
    m_next, p_next = next(m_it, None), next(p_it, None)
    prev_m = prev_p = None  # each reference's last paired row, for K3
    shown = {"r2": 0, "r1": 0}
    for o in ours_it:
        # A row this book wrote for a message whose order it did not hold for the symbol is
        # unpaired for a reference whose next row has another key (PROTOCOL.md 5.5).
        may_be_unpaired = o[4] in UNPAIRED_A1_KINDS
        m_key, p_key = (o[0], MARTINOBDL_TYPE[o[1]], o[2]), (o[0], o[1], o[2])
        m = m_next if m_next is not None and m_next[0] == m_key else None
        p = p_next if p_next is not None and tuple(p_next[:3]) == p_key else None
        mismatch = [ref for ref, row in (("martinobdl", m), ("meatpy", p))
                    if row is None and not may_be_unpaired]
        if mismatch:
            s["alignment_mismatch"] = {"row": s["rows"] + 1, "references": mismatch}
            details.append({"symbol": symbol, "class": "alignment", "row": s["rows"] + 1,
                            "ours": o,
                            "martinobdl": None if m_next is None else list(m_next[0]) + m_next[1],
                            "meatpy": p_next})
            break
        if (len(o) != 5 + LEVEL_FIELDS or (m is not None and len(m[1]) != LEVEL_FIELDS)
                or (p is not None and len(p) != 3 + LEVEL_FIELDS)):
            raise ValueError(f"{symbol}: rows must hold {DEPTH} levels per side")
        if m is not None:
            m_next = next(m_it, None)
        if p is not None:
            p_next = next(p_it, None)
        s["rows"] += 1
        levels = o[5:]
        m_levels = None if m is None else m[1]
        p_levels = None if p is None else p[3:]
        if o[3] == "1":  # an E that failed A2 on this book's crossed or locked book
            s["k3_candidates"] += 1
            if (prev_m is not None and crossed(prev_m, float)
                    and prev_p is not None and crossed(prev_p, int)):
                s["k3"] += 1
        prev_m = prev_m if m is None else m_levels
        prev_p = prev_p if p is None else p_levels
        with_m = m is not None and agrees_martinobdl(levels, m_levels)
        with_p = p is not None and levels == p_levels
        high = high_priced(levels)
        if m is None or p is None:
            # Unpaired with one or both references: allowed if it agrees with any that has a row.
            if (m is None or with_m) and (p is None or with_p):
                s["unpaired"]["martinobdl"] += m is None
                s["unpaired"]["meatpy"] += p is None
                s["high_priced"]["unpaired"] += high
                continue
            s["r1"] += 1
            s["high_priced"]["r1"] += high
            cls = "r1"
        elif with_m and with_p:
            s["agree"] += 1
            s["high_priced"]["agree"] += high
            continue
        elif with_m or with_p:
            ref = "meatpy" if with_m else "martinobdl"  # the reference this book disagrees with
            context = {"ours": o, "martinobdl": m_levels, "meatpy": p_levels, "disagrees": ref}
            mech = next((mid for mid, mref, rule in MECHANISMS if mref == ref and rule(context)),
                        None)
            if mech:
                s["r2"][mech] = s["r2"].get(mech, 0) + 1
            else:
                s["r2_unexplained"][ref] += 1
            s["high_priced"]["r2"] += high
            cls = "r2"
        else:
            s["r1"] += 1
            s["high_priced"]["r1"] += high
            cls = "r1"
        if shown[cls] < DETAILS_PER_CLASS:
            shown[cls] += 1
            details.append({"symbol": symbol, "class": cls, "row": s["rows"], "ours": o,
                            "martinobdl": None if m is None else list(m[0]) + m_levels,
                            "meatpy": p})
    else:
        left = [ref for ref, row in (("martinobdl", m_next), ("meatpy", p_next)) if row is not None]
        if left:  # a reference has rows after this book's last
            s["alignment_mismatch"] = {"row": s["rows"] + 1, "references": left}
            details.append({"symbol": symbol, "class": "alignment", "row": s["rows"] + 1,
                            "ours": None,
                            "martinobdl": None if m_next is None else list(m_next[0]) + m_next[1],
                            "meatpy": p_next})
    unexplained = sum(s["r2_unexplained"].values())
    s["status"] = ("not met" if s["alignment_mismatch"] or s["r1"] or unexplained else "met")
    return s


def r_b_status(symbols):
    statuses = {s["status"] for s in symbols}
    if "not met" in statuses:
        return "not met"
    if "not run" in statuses:
        return "not run"
    return "met"


def classify_r_a(check, symbols):
    """R-a after R-b (PROTOCOL.md 4.3 and 4.5): a failure on a crossed or locked book is K3 only
    for a symbol compared in R-b whose references both show a crossed or locked book."""
    ra = check["r_a"]
    pending = {sym.get("symbol"): sym["crossed_or_locked_pending_r_b"] for sym in ra["by_symbol"]}
    confirmed = {}
    for s in symbols:
        if s["status"] == "not run" or s["alignment_mismatch"] is not None:
            continue
        if s["k3_candidates"] != pending.get(s["symbol"], 0):
            raise ValueError(f"{s['symbol']}: the dump flags {s['k3_candidates']} executions on a "
                             f"crossed book, check counts {pending.get(s['symbol'], 0)}")
        confirmed[s["symbol"]] = s["k3"]
    k3 = sum(confirmed.values())
    k4 = ra["e_messages"]["k4_if_not_k3"] + sum(pending.values()) - k3
    if not check["completed"] or check["completeness"] != "met":
        status = "not run"
    elif ra["a1_failures_total"] > 0 or k4 > 0:
        status = "not met"
    else:
        status = "met"
    return {"status": status, "a1_failures": ra["a1_failures_total"], "k3": k3, "k4": k4}


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--check", required=True)
    ap.add_argument("--dump", required=True)
    ap.add_argument("--ours", required=True)
    ap.add_argument("--martinobdl", required=True)
    ap.add_argument("--meatpy", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--details")
    ap.add_argument("--drop-report")
    ap.add_argument("symbols", nargs="+")
    args = ap.parse_args()
    with open(args.check) as f:
        check = json.load(f)
    with open(args.dump) as f:
        dump = json.load(f)
    m_runs = read_runs(os.path.join(args.martinobdl, "martinobdl-runs.jsonl"))
    p_path = os.path.join(args.meatpy, "meatpy-runs.jsonl")
    p_runs = read_runs(p_path)
    pass1 = None
    if os.path.exists(p_path):
        with open(p_path) as f:
            pass1 = json.loads(next(f, "{}"))
    # PROTOCOL.md section 2: R-b is not run without completeness; a tool that stopped early or
    # read only part of the input is a run that did not complete.
    reasons = []
    if not check["completed"] or check["completeness"] != "met":
        reasons.append("completeness not met, or check did not complete")
    if not dump["completed"]:
        reasons.append("itchl3 dump did not complete")
    if not pass1 or pass1.get("message_bytes") != pass1.get("stream_bytes"):
        reasons.append("MeatPy's reader did not read the whole input")
    drop = None
    m_reasons = {}
    if args.drop_report:
        drop, all_reasons, m_reasons = copy_without_o(check, load_drop_report(args.drop_report),
                                                      pass1, m_runs, args.symbols)
        reasons += all_reasons
    details = []
    symbols = [compare_symbol(sym, args, m_runs.get(sym), p_runs.get(sym), details,
                              reasons + m_reasons.get(sym, []))
               for sym in args.symbols]
    ranking = [c.get("symbol") for c in check.get("ranking", {}).get("compared", [])]
    summary = {"r_b": r_b_status(symbols), "r_a": classify_r_a(check, symbols),
               "symbols_are_the_ranking": ranking == args.symbols,
               "mechanisms": [mid for mid, _, _ in MECHANISMS], "symbols": symbols}
    if drop:
        summary["copy_without_o"] = drop
    with open(args.out, "w") as f:
        json.dump(summary, f, indent=1)
        f.write("\n")
    if args.details:
        with open(args.details, "w") as f:
            f.writelines(json.dumps(d) + "\n" for d in details)
    print(json.dumps({"r_b": summary["r_b"], "r_a": summary["r_a"]}))
    return 0


if __name__ == "__main__":
    sys.exit(main())
