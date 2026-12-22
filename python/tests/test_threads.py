"""T9: a gzip file is unpacked on a thread of its own (D053), and that thread ends with the reading:
at the end of the file, with a dropped iterator, an exception in the loop or the interpreter's exit.
Two Readers are read at once. A process forked before, during or after a read reads on from where its
Reader stood, or drops it, or exits, and the parent reads on too. A pipe whose writer never ends is
left without waiting for it.

Run: python3 -m unittest discover -s python/tests
"""

import gzip
import json
import multiprocessing
import os
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import warnings

import itchl3

MESSAGES = 2_000_000
BATCH = 200_000  # messages, 4.2 MiB, after which the thread has started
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


def rest(reader):
    """The first and last timestamp of the messages not read yet, and their number."""
    batches = [b["N"]["timestamp"] for b in iter(lambda: reader.read(100_000), {})]
    return [int(batches[0][0]), int(batches[-1][-1]), sum(map(len, batches))]


def whole(path):
    return rest(itchl3.Reader(path))


class Day(unittest.TestCase):
    """A day of its own for each class of tests."""

    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        cls.path = os.path.join(cls.dir.name, "day.gz")
        # 42 MiB of messages. After a Reader's first batch, of 22, more is left than the thread
        # unpacks ahead.
        with gzip.open(cls.path, "wb", compresslevel=1) as f:
            f.writelines(retail(t) for t in range(MESSAGES))

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    def kinds(self):
        """Each kind of iterator, as a call that opens it."""
        return (lambda: itchl3.Reader(self.path), lambda: itchl3.Reader(self.path, book=True),
                lambda: itchl3.top_levels(self.path, ["AAPL"], market="Q", n=BATCH),
                lambda: itchl3.trades(self.path, ["AAPL"], n=BATCH))

    def run_python(self, code):
        """Runs the code in a Python of its own, which must end by itself without a word."""
        done = subprocess.run([sys.executable, "-W", "ignore", "-c", code, self.path],
                              capture_output=True, text=True, timeout=60, check=False)
        self.assertEqual(done.stderr, "")
        return done.returncode


class UnpackingThread(Day):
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
            for _ in itchl3.trades(self.path, ["AAPL"], n=BATCH):
                raise ZeroDivisionError
        self.assertEqual(threads(), before)

    def test_the_end_of_the_file_ends_the_thread(self):
        before = threads()
        reader = itchl3.Reader(self.path)
        self.assertEqual(reader.advance(1 << 30), MESSAGES)
        self.assertEqual(threads(), before)

    def test_the_interpreter_exits_with_a_thread_waiting(self):
        start = "import itchl3, sys; r = itchl3.Reader(sys.argv[1]); r.read(200_000); "
        self.assertEqual(self.run_python(start), 0)
        self.assertEqual(self.run_python(start + "sys.exit(3)"), 3)
        self.assertEqual(self.run_python(start + "sys.kept = [r]; sys.kept.append(sys.kept)"), 0)

    @unittest.skipIf(os.name == "nt", "a pipe has no path on Windows")
    def test_a_pipe_whose_writer_never_ends(self):
        # The batch takes 6 MiB of the file, in reads of 1 MiB. The writer gives 6.3 and then nothing
        # more, so a thread that read ahead would wait for it, and the reader for the thread.
        self.assertEqual(self.run_python("""if True:
            import gzip, itchl3, os, threading
            end, start = os.pipe()
            member = gzip.compress((b"\\x00\\x14N" + bytes(19)) * 300_000, 0)
            threading.Thread(target=os.write, args=(start, member), daemon=True).start()
            reader = itchl3.Reader(f"/dev/fd/{end}")
            assert len(reader.read(200_000)["N"]["index"]) == 200_000
            del reader
            """), 0)

    def test_two_readers_at_once(self):
        two = [itchl3.Reader(self.path) for _ in range(2)]
        for k in range(1, 4):
            for reader in two:
                reader.advance(BATCH)
                self.assertEqual(reader.messages, k * BATCH)
        found = [None, None]

        def read(i):
            found[i] = rest(two[i])

        readers = [threading.Thread(target=read, args=(i,)) for i in range(2)]
        for thread in readers:
            thread.start()
        for thread in readers:
            thread.join()
        self.assertEqual(found, [[3 * BATCH, MESSAGES - 1, MESSAGES - 3 * BATCH]] * 2)


@unittest.skipUnless(hasattr(os, "fork"), "no fork")
class Fork(Day):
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

    def test_a_process_forked_before_the_first_read(self):
        reader = itchl3.Reader(self.path)
        self.assertEqual(self.in_a_child(lambda: rest(reader)), [0, MESSAGES - 1, MESSAGES])

    def test_a_process_forked_during_the_reading(self):
        reader = itchl3.Reader(self.path)
        reader.advance(300_000)
        left = [300_000, MESSAGES - 1, MESSAGES - 300_000]

        def fork_again():
            reader.advance(100_000)
            return self.in_a_child(lambda: rest(reader)), rest(reader)

        self.assertEqual(self.in_a_child(fork_again), [[400_000, MESSAGES - 1, MESSAGES - 400_000]] * 2)
        self.assertEqual(self.in_a_child(lambda: rest(reader)), left)
        self.assertEqual(rest(reader), left)

    def test_a_forked_process_drops_the_reader_of_its_parent(self):
        for opened in self.kinds():
            held = [opened()]
            next(held[0])
            self.assertIsNone(self.in_a_child(held.clear))

    def test_a_forked_process_exits_with_the_reader_of_its_parent(self):
        # The child ends as a program does, which drops the reader.
        self.assertEqual(self.run_python("""if True:
            import itchl3, os, signal, sys
            reader = itchl3.Reader(sys.argv[1])
            reader.read(200_000)
            child = os.fork()
            if child == 0:
                signal.alarm(30)
            else:
                assert os.waitpid(child, 0) == (child, 0)
                assert reader.advance(1 << 30) == 1_800_000
            """), 0)

    def test_multiprocessing_forks_with_a_reader_half_read(self):
        reader = itchl3.Reader(self.path)
        reader.advance(300_000)
        with warnings.catch_warnings():
            warnings.simplefilter("ignore", DeprecationWarning)
            with multiprocessing.get_context("fork").Pool(2) as pool:
                found = pool.map_async(whole, [self.path] * 3).get(60)
        self.assertEqual(found, [[0, MESSAGES - 1, MESSAGES]] * 3)
        self.assertEqual(rest(reader), [300_000, MESSAGES - 1, MESSAGES - 300_000])

    def test_a_process_forked_after_the_last_read(self):
        # No thread is left then, so the child needs no second opening of the file, which is gone.
        path = shutil.copy(self.path, os.path.join(self.dir.name, "read.gz"))
        reader = itchl3.Reader(path)
        reader.advance(1 << 30)
        os.remove(path)
        self.assertEqual(self.in_a_child(lambda: [reader.read(), reader.advance(5)]), [{}, 0])


if __name__ == "__main__":
    unittest.main()
