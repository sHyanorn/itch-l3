"""T9: a gzip file is unpacked on a thread of its own (D052), and that thread ends with the reading:
at the end of the file, with a dropped iterator, an exception in the loop or the interpreter's exit.
A process forked before, during or after a read reads on from where its Reader stood, as the parent
does, and a pipe whose writer never ends is left without waiting for it.

Run: python3 -m unittest discover -s python/tests
"""

import gzip
import json
import os
import signal
import struct
import subprocess
import sys
import tempfile
import time
import unittest
import warnings

import itchl3

MESSAGES = 2_000_000
TASKS = "/proc/self/task"  # the process's threads, on Linux
STARTS_THREADS = os.path.isdir(TASKS) and len(os.sched_getaffinity(0)) > 1


def threads():
    """The number of the process's threads, once it has stood for 50 ms: one that has ended may be
    listed a moment longer. 0 where no thread is started or counted."""
    last = None
    while STARTS_THREADS and (now := len(os.listdir(TASKS))) != last:
        last = now
        time.sleep(0.05)
    return last or 0


def retail(timestamp):
    payload = b"N" + struct.pack(">HH", 1, 0) + timestamp.to_bytes(6, "big") + b"AAPL    A"
    return struct.pack(">H", len(payload)) + payload


class UnpackingThread(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        cls.path = os.path.join(cls.dir.name, "day.gz")
        # 42 MiB of messages: after a Reader's first batch, of 22 MiB, more than the thread unpacks
        # ahead.
        with gzip.open(cls.path, "wb", compresslevel=1) as f:
            f.writelines(retail(t) for t in range(MESSAGES))

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    def kinds(self):
        """Each kind of iterator, as a call that opens it."""
        return (lambda: itchl3.Reader(self.path), lambda: itchl3.Reader(self.path, book=True),
                lambda: itchl3.top_levels(self.path, ["AAPL"], market="Q", n=1000),
                lambda: itchl3.trades(self.path, ["AAPL"], n=1000))

    def test_a_dropped_iterator_ends_its_thread(self):
        for opened in self.kinds():
            before = threads()
            rows = opened()
            self.assertEqual(threads(), before)  # none before the first read
            next(rows)
            self.assertEqual(threads(), before + STARTS_THREADS)
            del rows
            self.assertEqual(threads(), before)

    def test_an_exception_in_the_loop_ends_the_thread(self):
        before = threads()
        with self.assertRaises(ZeroDivisionError):
            for _ in itchl3.trades(self.path, ["AAPL"], n=1000):
                raise ZeroDivisionError
        self.assertEqual(threads(), before)

    def test_the_end_of_the_file_ends_the_thread(self):
        before = threads()
        reader = itchl3.Reader(self.path)
        self.assertEqual(reader.advance(1 << 30), MESSAGES)
        self.assertEqual(threads(), before)

    def run_python(self, code):
        """Runs the code in a Python of its own, which must end by itself without a word."""
        done = subprocess.run([sys.executable, "-c", code, self.path], capture_output=True, text=True,
                              timeout=60, check=False)
        self.assertEqual(done.stderr, "")
        return done.returncode

    def test_the_interpreter_exits_with_a_thread_waiting(self):
        start = "import itchl3, sys; r = itchl3.Reader(sys.argv[1]); r.read(1000); "
        self.assertEqual(self.run_python(start), 0)
        self.assertEqual(self.run_python(start + "sys.exit(3)"), 3)
        self.assertEqual(self.run_python(start + "sys.kept = [r]; sys.kept.append(sys.kept)"), 0)

    @unittest.skipIf(os.name == "nt", "a pipe has no path on Windows")
    def test_a_pipe_whose_writer_never_ends(self):
        # The first read takes 2 MiB of the file, in reads of 1 MiB. The writer gives 2.4 and then
        # nothing more, so a thread that read ahead would wait for it, and the reader for the thread.
        self.assertEqual(self.run_python("""if True:
            import gzip, itchl3, os, threading
            end, start = os.pipe()
            member = gzip.compress((b"\\x00\\x14N" + bytes(19)) * 110_000, 0)
            threading.Thread(target=os.write, args=(start, member), daemon=True).start()
            reader = itchl3.Reader(f"/dev/fd/{end}")
            assert reader.read(1)["N"]["index"].tolist() == [0]
            del reader
            """), 0)

    @unittest.skipUnless(hasattr(os, "fork"), "no fork")
    def in_a_child(self, call):
        """What call returns in a forked process, which a hang ends after 30 s."""
        end, start = os.pipe()
        with warnings.catch_warnings():
            warnings.simplefilter("ignore", DeprecationWarning)  # of a fork beside other threads
            pid = os.fork()
        if pid == 0:
            try:
                signal.alarm(30)
                os.write(start, json.dumps(call()).encode())
            finally:
                os._exit(0)
        os.close(start)
        with os.fdopen(end) as f:
            out = f.read()
        os.waitpid(pid, 0)
        return json.loads(out)

    @staticmethod
    def rest(reader):
        """The first and last timestamp of the messages not read yet, and their number."""
        batches = [b["N"]["timestamp"] for b in iter(lambda: reader.read(100_000), {})]
        return [int(batches[0][0]), int(batches[-1][-1]), sum(map(len, batches))]

    def test_a_process_forked_before_the_first_read(self):
        reader = itchl3.Reader(self.path)
        self.assertEqual(self.in_a_child(lambda: self.rest(reader)), [0, MESSAGES - 1, MESSAGES])

    def test_a_process_forked_during_the_reading(self):
        reader = itchl3.Reader(self.path)
        reader.advance(300_000)
        rest = [300_000, MESSAGES - 1, MESSAGES - 300_000]

        def fork_again():
            reader.advance(100_000)
            return self.in_a_child(lambda: self.rest(reader)), self.rest(reader)

        self.assertEqual(self.in_a_child(fork_again), [[400_000, MESSAGES - 1, MESSAGES - 400_000]] * 2)
        self.assertEqual(self.in_a_child(lambda: self.rest(reader)), rest)
        self.assertEqual(self.rest(reader), rest)

    def test_a_forked_process_drops_the_reader_of_its_parent(self):
        for opened in self.kinds():
            held = [opened()]
            next(held[0])
            self.assertIsNone(self.in_a_child(held.clear))

    def test_a_process_forked_after_the_last_read(self):
        reader = itchl3.Reader(self.path)
        reader.advance(1 << 30)
        self.assertEqual(self.in_a_child(lambda: [reader.read(), reader.advance(5)]), [{}, 0])


if __name__ == "__main__":
    unittest.main()
