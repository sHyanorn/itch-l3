"""T8: check, a Reader with a book, top_levels, trades and orders hold the memory the file needs and no
more: under 150 MiB at the peak on README.md's sample day, each in a process of its own, and so does
check from the itchl3 program where ITCHL3_CLI names it. The peak is the most resident memory on Linux
and macOS, and the peak working set on Windows.

Run: python3 -m unittest discover -s python/tests
"""

import os
import site
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SAMPLE = str(ROOT / "examples" / "sample.itch.gz")
CLI = os.environ.get("ITCHL3_CLI")
LIMIT_MIB = 150
# On Windows a virtual environment's python.exe starts the base interpreter in a process of its own,
# whose peak the launcher below cannot see; there the test runs the base interpreter itself, with
# the environment's packages on its path.
PYTHON, ENV = [sys.executable], None
if os.name == "nt" and sys.prefix != sys.base_prefix:
    PYTHON = [os.path.join(sys.base_exec_prefix, "python.exe")]
    ENV = dict(os.environ, PYTHONPATH=os.pathsep.join(site.getsitepackages()))


# Starts the command and prints its exit status and peak memory, from a process that holds little:
# on Linux a child's peak counts the memory of the process that started it. Windows has no wait4;
# there the exited child's handle, which Popen keeps open, still gives its counters.
LAUNCH = """import os, subprocess, sys
child = subprocess.Popen(sys.argv[1:], stdout=subprocess.DEVNULL)
if hasattr(os, "wait4"):
    _, status, usage = os.wait4(child.pid, 0)
    print(os.waitstatus_to_exitcode(status), usage.ru_maxrss)
else:
    import ctypes
    from ctypes import wintypes
    class Counters(ctypes.Structure):  # PROCESS_MEMORY_COUNTERS
        _fields_ = [("cb", wintypes.DWORD), ("PageFaultCount", wintypes.DWORD)] + [
            (name, ctypes.c_size_t) for name in ("PeakWorkingSetSize", "WorkingSetSize",
            "QuotaPeakPagedPoolUsage", "QuotaPagedPoolUsage", "QuotaPeakNonPagedPoolUsage",
            "QuotaNonPagedPoolUsage", "PagefileUsage", "PeakPagefileUsage")]
    info = ctypes.WinDLL("psapi").GetProcessMemoryInfo
    info.argtypes = [wintypes.HANDLE, ctypes.POINTER(Counters), wintypes.DWORD]
    status = child.wait()
    counters = Counters(cb=ctypes.sizeof(Counters))
    if not info(int(child._handle), ctypes.byref(counters), counters.cb):
        raise ctypes.WinError()
    print(status, counters.PeakWorkingSetSize)"""


def peak(command, env=None):
    """The peak resident memory of the command's process, in MiB."""
    run = subprocess.run([sys.executable, "-c", LAUNCH, *command], capture_output=True, text=True,
                         check=True, env=env)
    status, maxrss = map(int, run.stdout.split())
    assert status == 0, command
    return maxrss >> (10 if sys.platform == "linux" else 20)  # KiB on Linux, bytes elsewhere


class Memory(unittest.TestCase):
    def test_from_python(self):
        for call in (f"check({SAMPLE!r}, market='Q')",
                     f"Reader({SAMPLE!r}, book=True).advance(1 << 30)",
                     f"top_levels({SAMPLE!r}, ['SYM1'], market='Q').__next__()",
                     f"trades({SAMPLE!r}, ['SYM1']).__next__()", f"orders({SAMPLE!r}).__next__()"):
            with self.subTest(call=call):
                self.assertLess(peak([*PYTHON, "-c", f"import itchl3; itchl3.{call}"], ENV), LIMIT_MIB)

    @unittest.skipUnless(sys.platform == "linux", "reads the mapped memory from /proc")
    def test_a_small_batch_after_a_large_one(self):
        """A batch has room from its start for the rows of the one before, but for no more than its own."""
        for call in ("Reader(f.name).read", "orders(f.name)._rows.read"):
            program = f"""
import sys, tempfile, itchl3
sys.path.insert(0, {str(Path(__file__).parent)!r})
from test_top import add, delete, session
def mapped():
    with open("/proc/self/statm") as f:
        return int(f.read().split()[0]) * {os.sysconf("SC_PAGE_SIZE")} >> 20
with tempfile.NamedTemporaryFile() as f:
    f.write(session(b"".join(add(1, k, b"B", 5, 100, k) + delete(1, k, k) for k in range(1, 300_001))))
    f.flush()
    read = itchl3.{call}
    large = read(590_000)
    before = mapped()
    small = read(2_000)
    print(mapped() - before)"""
            with self.subTest(call=call):
                run = subprocess.run([sys.executable, "-W", "ignore", "-c", program], capture_output=True, text=True,
                                     check=True)
                self.assertLess(int(run.stdout), 10)

    @unittest.skipUnless(CLI, "ITCHL3_CLI names no itchl3 program")
    def test_check_from_the_program(self):
        self.assertLess(peak([CLI, "check", SAMPLE, "--market", "Q"]), LIMIT_MIB)


if __name__ == "__main__":
    unittest.main()
