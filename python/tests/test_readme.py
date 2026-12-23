"""T8: README.md's download line, run in an empty directory with the repository's sample day in place
of its URL and with `python` naming this interpreter, as README.md says the line needs, fetches the
day in each shell of the system, and each Python example then prints the text block that follows it.
They need polars. Every link of README.md also works on PyPI, which shows it.

Run: python3 -m unittest discover -s python/tests
"""

import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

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


if __name__ == "__main__":
    unittest.main()
