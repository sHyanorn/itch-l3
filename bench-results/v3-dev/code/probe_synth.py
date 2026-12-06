#!/usr/bin/env python3
"""A synthetic day for itchl3_ref_probe, with its page counts computed by hand (PLAN.md, step 1).

Usage: probe_synth.py write OUT.gz
       probe_synth.py check PROBE.json   (exit status 1 if the probe's counts differ)

References and their pages (reference >> k) for k = 9 to 14, with the live pages after each step:

  step                       k=9          k=10         k=11        k=12       k=13      k=14
  add 1                      0            0            0           0          0         0
  add 600                    1            0            0           0          0         0
  add 5000                   9            4            2           1          0         0
  add 20000                  39           19           9           4          2         1
    live pages               4            3            3           3          2         2
  delete 600                 3 live       3            3           3          2         2
  execute 1 whole            2            2            2           2          2         2
  replace 5000 by 40000      78: 2        39: 2        19: 2       9: 2       4: 2      2: 2
  add 40001 (page of 40000)  2            2            2           2          2         2
  execute 20000 in part      2            2            2           2          2         2
  delete 999 (unknown)       2            2            2           2          2         2
  add 70000                  136: 3       68: 3        34: 3       17: 3      8: 3      4: 3
  add 21000                  41: 4        20: 4        10: 4       5: 4       2: 3      1: 3

Peak pages: 4, 4, 4, 4, 3, 3. Live orders peak at 5 (1, 2, 3, 4, 3, 2, 2, 3, 3, 3, 4, 5). Eight
orders added; one add (21000) is not above every earlier reference; the largest reference is 70000.
"""

import gzip
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
from synth_a1 import A1SYM, Day  # noqa: E402

EXPECTED = {
    "added": 8,
    "added_not_increasing": 1,
    "largest_ref": 70000,
    "peak_live_orders": 5,
    "peak_pages": [4, 4, 4, 4, 3, 3],
    "live_pages_at_end": [4, 4, 4, 4, 3, 3],
}


def write(path):
    d = Day().system(b"O").directory(A1SYM).system(b"S").system(b"Q")
    d.add(A1SYM, 1, b"B", 100, 1_000_000).add(A1SYM, 600, b"B", 100, 1_000_000)
    d.add(A1SYM, 5000, b"S", 100, 1_010_000).add(A1SYM, 20000, b"S", 100, 1_020_000)
    d.delete(A1SYM, 600).executed(A1SYM, 1, 100)
    d.replace(A1SYM, 5000, 40000, 100, 1_010_000).add(A1SYM, 40001, b"B", 10, 990_000)
    d.executed(A1SYM, 20000, 30).delete(A1SYM, 999)
    d.add(A1SYM, 70000, b"B", 10, 980_000).add(A1SYM, 21000, b"S", 10, 1_030_000)
    d.system(b"M").system(b"E").system(b"C")
    with gzip.open(path, "wb") as f:
        f.write(b"".join(d.out))


def check(path):
    got = json.loads(Path(path).read_text())
    seen = {k: got[k] for k in EXPECTED if not isinstance(EXPECTED[k], list)}
    seen["peak_pages"] = [p["peak_pages"] for p in got["pages"]]
    seen["live_pages_at_end"] = [p["live_pages_at_end"] for p in got["pages"]]
    bad = {k: (seen[k], EXPECTED[k]) for k in EXPECTED if seen[k] != EXPECTED[k]}
    for k, (actual, expected) in bad.items():
        print(f"{k}: probe {actual}, by hand {expected}")
    print("synthetic day: " + ("differs" if bad else "equal to the counts by hand"))
    return 1 if bad else 0


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in ("write", "check"):
        print(__doc__, file=sys.stderr)
        return 2
    if sys.argv[1] == "write":
        write(sys.argv[2])
        return 0
    return check(sys.argv[2])


if __name__ == "__main__":
    sys.exit(main())
