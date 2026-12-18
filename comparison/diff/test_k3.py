"""The K3 reading of PROTOCOL.md version 4, section 3, on a synthetic day with three crossed books.

    test_k3.py --bin BIN --itchl3 ITCHL3 --work DIR

The day of `synth_day.py --crossed` has three E messages that R-a leaves waiting on K3, each with
every implementation's book crossed: k3.py must read all three as K3. With the planted build of
groovg that never applies the third crossing add (the only order message of locate 1 it drops), its
book is not crossed before the third E, which must be K4 and the first two K3. Prints one PASS or
FAIL line per check; exit status 1 if any failed.
"""

import argparse
import importlib.util
import json
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("test_plant", HERE / "test_plant.py")
test_plant = importlib.util.module_from_spec(spec)
spec.loader.exec_module(test_plant)
spec = importlib.util.spec_from_file_location("k3", HERE / "k3.py")
k3 = importlib.util.module_from_spec(spec)
spec.loader.exec_module(k3)


def py(*argv):
    return subprocess.run([sys.executable, "-I", *map(str, argv)], check=False).returncode


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--bin", required=True)
    p.add_argument("--itchl3", required=True)
    p.add_argument("--work", required=True)
    args = p.parse_args()
    work = Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    rep = test_plant.Report()
    day = work / "crossed.gz"
    py(HERE / "synth_day.py", day, "--crossed")
    episodes = json.loads((work / "crossed.crossed.json").read_text())
    check = work / "check.json"
    subprocess.run([args.itchl3, "check", str(day), "--market", "Q", "--out", str(check)],
                   check=True)
    waiting = sum(s["crossed_or_locked_pending_r_b"]
                  for s in json.loads(check.read_text())["r_a"]["by_symbol"])
    rep.check(waiting == 3, f"check: {waiting} E messages wait on K3, expected 3")

    def read(label, extra, k3, k4, groovg_k4):
        out = work / label
        code = py(HERE / "run.py", "run", day, "--check", check, "--bin", args.bin, "--out", out,
                  "--market", "Q", *extra)
        rep.check(code in (0, 3), f"{label}: run.py exit {code}")
        code = py(HERE / "k3.py", day, "--run", out, "--check", check)
        r = json.loads((out / "k3.json").read_text())
        g = sum(s.get("k4_groovg_not_crossed", 0) for s in r.get("by_symbol", []))
        ok = (code == 0 and r["status"] == "read" and r["k3"] == k3 and r["k4"] == k4
              and g == groovg_k4)
        rep.check(ok, f"{label}: {r['status']}, K3 {r.get('k3')}, K4 {r.get('k4')} "
                  f"({g} with groovg not crossed); expected {k3}, {k4} ({groovg_k4})")

    for cls, groovg, itchcpp in ((None, True, True), ("alone_itchl3", False, False),
                                 ("alone_groovg", False, True), ("alone_itchcpp", True, False),
                                 ("all_differ", False, False)):
        got = (k3.matched(cls, "groovg"), k3.matched(cls, "itchcpp"))
        rep.check(got == (groovg, itchcpp), f"a row of class {cls}: matched {got}, expected "
                  f"{(groovg, itchcpp)}")

    read("crossed", [], 3, 0, 0)
    invalid = work / "crossed-invalid"
    shutil.copytree(work / "crossed", invalid)
    run = json.loads((invalid / "run.json").read_text())
    run["cmp"]["valid"], run["cmp"]["invalid"] = False, "made invalid for the test"
    (invalid / "run.json").write_text(json.dumps(run))
    code = py(HERE / "k3.py", day, "--run", invalid, "--check", check)
    status = json.loads((invalid / "k3.json").read_text())["status"]
    rep.check(code == 4 and status == "not run", f"an invalid run: {status}, exit {code}")
    frames = [fr for fr, _ in test_plant.order_frames(day, 1)]
    nth = frames.index(episodes[2]["add_frame"]) + 1
    rep.check(2 * nth > len(frames), f"dropping every {nth}th order message of locate 1 drops "
              f"one of {len(frames)}")
    read("crossed-drop", ["--plant-drop", f"groovg:1:{nth}"], 2, 1, 1)
    print(f"{rep.failed} failed")
    return 1 if rep.failed else 0


if __name__ == "__main__":
    sys.exit(main())
