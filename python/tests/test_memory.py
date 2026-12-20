"""T8: check holds the memory the file needs and no more: under 150 MiB at its peak on README.md's
sample day, in a process of its own, from Python and, where ITCHL3_CLI names it, from the itchl3
program.

Run: python3 -m unittest discover -s python/tests
"""

import os
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SAMPLE = str(ROOT / "examples" / "sample.itch.gz")
CLI = os.environ.get("ITCHL3_CLI")
LIMIT_MIB = 150


# Starts the command and prints its exit status and peak resident memory, from a process that holds
# little: on Linux a child's peak counts the memory of the process that started it.
LAUNCH = """import os, subprocess, sys
child = subprocess.Popen(sys.argv[1:], stdout=subprocess.DEVNULL)
_, status, usage = os.wait4(child.pid, 0)
print(os.waitstatus_to_exitcode(status), usage.ru_maxrss)"""


def peak(command):
    """The peak resident memory of the command's process, in MiB."""
    run = subprocess.run([sys.executable, "-c", LAUNCH, *command], capture_output=True, text=True,
                         check=True)
    status, maxrss = map(int, run.stdout.split())
    assert status == 0, command
    return maxrss >> (20 if sys.platform == "darwin" else 10)  # bytes on macOS, KiB on Linux


@unittest.skipUnless(hasattr(os, "wait4"), "on Windows the order pool and index are written whole")
class Memory(unittest.TestCase):
    def test_check_from_python(self):
        code = f"import itchl3; itchl3.check({SAMPLE!r}, market='Q')"
        self.assertLess(peak([sys.executable, "-c", code]), LIMIT_MIB)

    @unittest.skipUnless(CLI, "ITCHL3_CLI names no itchl3 program")
    def test_check_from_the_program(self):
        self.assertLess(peak([CLI, "check", SAMPLE, "--market", "Q"]), LIMIT_MIB)


if __name__ == "__main__":
    unittest.main()
