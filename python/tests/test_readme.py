"""T8: README.md's download line, run in an empty directory with the repository's sample day in place
of its URL and with `python` naming this interpreter, as README.md says the line needs, fetches the
day in each shell of the system, and each Python example then prints the text block that follows it.
The daily bars are also made of a day with crosses and with trades outside market hours.
They need polars. Every link of README.md also works on PyPI, which shows it.

Run: python3 -m unittest discover -s python/tests
"""

import gzip
import itertools
import os
import re
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from test_top import directory, event, message
from test_trades import cross, trade

ROOT = Path(__file__).resolve().parents[2]
URL = "https://raw.githubusercontent.com/sHyanorn/itch-l3/main/examples/sample.itch.gz"
FILES = "https://github.com/sHyanorn/itch-l3/blob/main/"


class Readme(unittest.TestCase):
    def test_its_links_work_on_pypi(self):
        """PyPI shows README.md without the repository's files, so a link to one of them is absolute."""
        links = re.findall(r"\[[^]&]+\]\(([^)]+)\)", (ROOT / "README.md").read_text(encoding="utf-8"))
        self.assertEqual([link for link in links if not link.startswith(("https://", "#"))], [])
        files = [link[len(FILES):].split("#")[0] for link in links if link.startswith(FILES)]
        self.assertEqual([f for f in files if not (ROOT / f).is_file()], [])

    def test_the_daily_bars_of_a_day_with_crosses(self):
        """S1 has an opening cross after its first trade in market hours and a closing cross after
        System Event M; S2 has no cross. Trades before and after market hours count in no bar,
        and neither does one broken later."""
        def prints(price):  # of S1 and S2, 10 shares each
            return trade(1, b"B", 10, price, 0) + trade(2, b"B", 10, price, 0)
        day = (event(b"O") + directory(1, "S1") + directory(2, "S2") + event(b"S") + prints(9_000_000)
               + event(b"Q") + prints(1_010_000) + cross(1, 100, 1_020_000, 0) + prints(1_050_000)
               + prints(1_000_000) + trade(1, b"B", 10, 10_000, 0, match=5) + prints(1_030_000) + event(b"M") + prints(5_000)
               + cross(1, 200, 1_040_000, 0, kind=b"C") + cross(1, 7, 8_000_000, 0, kind=b"H")
               + prints(9_500_000) + message(b"B", 1, 0, struct.pack(">Q", 5)) + event(b"E") + event(b"C") + bytes(2))
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        (example,) = [e for e in re.findall(r"^```python\n(.*?)^```", readme, re.MULTILINE | re.DOTALL)
                      if "bars = " in e]
        with tempfile.TemporaryDirectory() as work:
            (Path(work) / "sample.itch.gz").write_bytes(gzip.compress(day))
            run = subprocess.run([sys.executable, "-c", example], cwd=work, capture_output=True, text=True,
                                 check=False)
        self.assertEqual((run.stderr, run.stdout), ("", ("symbol,open,high,low,close,volume\n"
                                                    "S1,102.0,105.0,100.0,104.0,340\n"
                                                    "S2,101.0,105.0,100.0,103.0,40\n")))

    def test_the_download_line_and_the_python_examples(self):
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        (download,) = [line for line in readme.splitlines() if URL in line]
        self.assertTrue(download.startswith("python -c "), download)  # no program but Python
        # The test gives the line its own `python`, so the sentence before the lines must say that
        # they need `python` and `pip` on the path.
        intro = re.search(r"^(.+)\n\n```shell\n", readme, re.MULTILINE).group(1)
        self.assertTrue("`python`" in intro and "`pip`" in intro, intro)
        examples = re.findall(r"^```python\n(.*?)^```\n\n```text\n(.*?)^```$", readme,
                              re.MULTILINE | re.DOTALL)
        self.assertEqual(len(examples), readme.count("```python\n"))
        local = download.replace(URL, (ROOT / "examples" / "sample.itch.gz").as_uri())
        with tempfile.TemporaryDirectory() as tools:
            # `python` is this interpreter: sh on Linux and macOS, cmd and Windows PowerShell on Windows.
            if os.name == "nt":
                tools = os.path.dirname(sys.executable)  # holds python.exe
                shells = {"cmd": local,
                          "powershell": ["powershell", "-NoProfile", "-NonInteractive", "-Command", local]}
            else:
                os.symlink(sys.executable, os.path.join(tools, "python"))
                shells = {"sh": ["sh", "-c", local]}
            env = dict(os.environ, PATH=tools + os.pathsep + os.environ.get("PATH", ""))
            for shell, command in shells.items():
                with self.subTest(shell=shell), tempfile.TemporaryDirectory() as work:
                    run = subprocess.run(command, shell=shell == "cmd", cwd=work, env=env,
                                         capture_output=True, text=True, check=False)
                    self.assertEqual((run.returncode, run.stderr), (0, ""))
                    for example, output in examples:
                        run = subprocess.run([sys.executable, "-c", example], cwd=work,
                                             capture_output=True, text=True, check=False)
                        self.assertEqual(run.stderr, "")
                        self.assertEqual(run.stdout, output)

    def test_the_examples_of_the_api(self):
        """Each Python example of docs/API.md that shows its output prints it on the sample day."""
        api = (ROOT / "docs" / "API.md").read_text(encoding="utf-8")
        blocks = re.findall(r"^```(\w+)\n(.*?)^```$", api, re.MULTILINE | re.DOTALL)
        examples = [(example, output) for (kind, example), (after, output) in itertools.pairwise(blocks)
                    if (kind, after) == ("python", "text")]
        self.assertTrue(any("join_asof" in example for example, _ in examples))
        for example, output in examples:
            run = subprocess.run([sys.executable, "-c", example], cwd=ROOT / "examples", capture_output=True, text=True,
                                 check=False)
            self.assertEqual((run.stderr, run.stdout), ("", output))


if __name__ == "__main__":
    unittest.main()
