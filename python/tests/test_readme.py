"""T8: the Python examples of README.md run, from the repository root, on the sample day they read.

Run: python3 -m unittest discover -s python/tests
"""

import re
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class Readme(unittest.TestCase):
    def test_the_python_examples_run_on_the_sample_day(self):
        blocks = re.findall(r"^```python\n(.*?)^```$", (ROOT / "README.md").read_text(),
                            re.MULTILINE | re.DOTALL)
        self.assertTrue(blocks)
        run = subprocess.run([sys.executable, "-c", "\n".join(blocks)], cwd=ROOT,
                             capture_output=True, text=True, check=False)
        self.assertEqual(run.stderr, "")
        self.assertEqual(run.stdout, "met\nshares executed: 49710\n")


if __name__ == "__main__":
    unittest.main()
