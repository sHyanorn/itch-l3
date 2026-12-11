"""The references on a day with frames of type O (tools/synth_o.py), with and without the copy
`itchl3 inflate --drop O` writes. Needs the built references, so it is skipped unless ITCHL3 names
the `itchl3` binary and ITCHL3_REFERENCES the directory scripts/references.sh filled:
  ITCHL3=build/portable/itchl3 ITCHL3_REFERENCES=DIR python3 -m unittest discover -s tools"""

import json
import os
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import synth_o

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ITCHL3 = os.environ.get("ITCHL3")
REFERENCES = os.environ.get("ITCHL3_REFERENCES")
SYMBOLS = ["OSYM", "PLAIN"]


@unittest.skipUnless(ITCHL3 and REFERENCES, "set ITCHL3 and ITCHL3_REFERENCES")
class DropO(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.gz = self.path("day.gz")
        subprocess.run([sys.executable, os.path.join(REPO, "tools", "synth_o.py"), self.gz], check=True)
        self.run_ok([ITCHL3, "check", self.gz, "--market", "Q", "--out", self.path("check.json")])
        self.dump(self.gz, "ours")

    def tearDown(self):
        self.dir.cleanup()

    def path(self, *parts):
        return os.path.join(self.dir.name, *parts)

    def run_ok(self, command):
        return subprocess.run(command, check=True, capture_output=True, text=True).stdout

    def dump(self, gz, out):
        report = self.run_ok([ITCHL3, "dump", gz, "--symbols", ",".join(SYMBOLS), "--market", "Q",
                              "--out", self.path(out)])
        with open(self.path(out + ".json"), "w") as f:
            f.write(report)

    def references(self, drop):
        """Runs both references and compare.py; returns their exit statuses and the summary."""
        m = subprocess.run(
            ["bash", os.path.join(REPO, "scripts", "martinobdl.sh"), *(["--drop-o"] if drop else []),
             ITCHL3, os.path.join(REFERENCES, "martinobdl", "bin", "BookConstructor"), self.gz,
             self.path("m"), *SYMBOLS], capture_output=True, check=False)
        p = subprocess.run(
            [os.path.join(REFERENCES, "venv", "bin", "python"),
             os.path.join(REPO, "tools", "meatpy_dump.py"), self.gz, "--symbols", ",".join(SYMBOLS),
             "--out", self.path("p"), *(["--copy", self.path("m", "raw.itch")] if drop else [])],
            capture_output=True, check=False)
        self.run_ok([sys.executable, os.path.join(REPO, "tools", "compare.py"),
                     "--check", self.path("check.json"), "--dump", self.path("ours.json"),
                     "--ours", self.path("ours"), "--martinobdl", self.path("m"),
                     "--meatpy", self.path("p"), "--out", self.path("summary.json"),
                     *(["--drop-report", self.path("m", "inflate-drop.json")] if drop else []),
                     *SYMBOLS])
        with open(self.path("summary.json")) as f:
            return m.returncode, p.returncode, json.load(f)

    def test_both_references_stop_at_the_first_frame_of_type_o(self):
        m_status, p_status, summary = self.references(drop=False)
        with open(self.path("m", "martinobdl-runs.jsonl")) as f:
            runs = [json.loads(line) for line in f]
        # 11 messages stand before the first frame of type O; martinobdl/ITCH says so by its count
        # alone, MeatPy by its exit status.
        self.assertEqual((m_status, [r["processed"] for r in runs]), (0, [12, 12]))
        self.assertNotEqual(p_status, 0)
        self.assertEqual(summary["r_b"], "not run")
        self.assertNotIn("copy_without_o", summary)
        self.assertFalse(os.path.exists(self.path("m", "inflate-drop.json")))

    def test_on_the_copy_without_o_r_b_is_met(self):
        m_status, p_status, summary = self.references(drop=True)
        self.assertEqual((m_status, p_status), (0, 0))
        self.assertEqual(summary["r_b"], "met")
        self.assertEqual(summary["copy_without_o"],
                         {"dropped_o": synth_o.FRAMES_OF_TYPE_O, "expected_messages": 24,
                          "meatpy_messages": 24, "martinobdl_messages": {"OSYM": 24, "PLAIN": 24}})
        self.assertEqual([(s["symbol"], s["status"], s["rows"], s["agree"]) for s in summary["symbols"]],
                         [("OSYM", "met", 8, 8), ("PLAIN", "met", 6, 6)])

    def test_this_books_rows_are_those_of_the_day_without_o(self):
        without = self.path("without.gz")
        subprocess.run([sys.executable, os.path.join(REPO, "tools", "synth_o.py"), without,
                        "--without-o"], check=True)
        self.dump(without, "ours-without")
        for symbol in SYMBOLS:
            with open(self.path("ours", symbol + ".csv")) as a, \
                    open(self.path("ours-without", symbol + ".csv")) as b:
                self.assertEqual(a.read(), b.read())


if __name__ == "__main__":
    unittest.main()
