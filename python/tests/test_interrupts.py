"""T4: Ctrl-C stops check and read within a second, and a Reader refuses a second thread while it
reads.

Run: python3 -m unittest discover -s python/tests
"""

import contextlib
import gc
import gzip
import os
import signal
import struct
import tempfile
import threading
import time
import unittest
import weakref

import itchl3

DELAY = 0.2  # seconds from the start of a call to the interrupt
LATENCY = 1.0  # seconds from the interrupt to KeyboardInterrupt, at most


def repeated(path, block, members):
    """A gzip file of the same member again and again: a long stream from a small file."""
    member = gzip.compress(block, compresslevel=9)
    with open(path, "wb") as f:
        f.writelines(member for _ in range(members))


class InterruptsAndThreads(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        # 16 GiB of end frames, which a Reader skips: one read(1) runs for seconds.
        cls.end_frames = os.path.join(cls.dir.name, "end_frames.gz")
        repeated(cls.end_frames, bytes(1 << 20), 16384)
        # 8 GiB of Retail Interest messages, about 390 million: check runs for seconds.
        cls.messages = os.path.join(cls.dir.name, "messages.gz")
        payload = b"N" + struct.pack(">HH", 1, 0) + (1000).to_bytes(6, "big") + b"AAPL    A"
        frame = struct.pack(">H", len(payload)) + payload
        repeated(cls.messages, frame * ((1 << 20) // len(frame)), 8192)
        cls.one_message = os.path.join(cls.dir.name, "one_message.gz")
        repeated(cls.one_message, frame, 1)

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    def setUp(self):
        self.addCleanup(signal.signal, signal.SIGINT, signal.signal(signal.SIGINT,
                                                                    signal.default_int_handler))

    def interrupted(self, call, during=None, delay=DELAY):
        """Runs call and, after delay and during() in another thread, interrupts it; returns
        the seconds from the interrupt to KeyboardInterrupt.
        """
        sent, finished = [], threading.Event()

        def interrupt():
            time.sleep(delay)
            if during:
                during()
            if not finished.is_set():
                sent.append(time.monotonic())
                signal.raise_signal(signal.SIGINT)  # os.kill would end the process on Windows

        thread = threading.Thread(target=interrupt)
        thread.start()
        caught = None
        try:
            call()
        except KeyboardInterrupt:
            caught = time.monotonic()
        finally:
            finished.set()
            thread.join()
        self.assertIsNotNone(caught, "the call ended before the interrupt")
        return caught - sent[0]

    def test_check(self):
        # check sets up its book before the first message, so the interrupt comes after the setup.
        start = time.monotonic()
        itchl3.check(self.one_message, market="Q")
        setup = time.monotonic() - start
        call = lambda: itchl3.check(self.messages, market="Q")
        self.assertLess(self.interrupted(call, delay=setup + DELAY), LATENCY)

    def test_read(self):
        reader = itchl3.Reader(self.end_frames)
        self.assertLess(self.interrupted(lambda: reader.read(1)), LATENCY)
        with self.assertRaises(KeyboardInterrupt):
            reader.read(1)

    @unittest.skipUnless(hasattr(signal, "setitimer"), "the system has no interval timer")
    def test_an_interrupt_after_the_last_block_was_read(self):
        """The messages of a call may all be from a block that an earlier one read, and read checks for
        signals once a block. An interrupt during such a call stops the Reader all the same: the batch is
        lost, and the next call must not go on behind it. A few come while Python has the batch already,
        and those the Reader cannot know of, so most of twenty have to stop it."""
        self.addCleanup(signal.signal, signal.SIGALRM, signal.signal(signal.SIGALRM, signal.default_int_handler))
        reader = itchl3.Reader(self.messages)
        reader.read(1)
        start = time.perf_counter()
        reader.read(40_000)
        half = (time.perf_counter() - start) / 2
        during, stopped = 0, 0
        for _ in range(200):
            reader, ended = itchl3.Reader(self.messages), False
            reader.read(1)
            with contextlib.suppress(KeyboardInterrupt):
                signal.setitimer(signal.ITIMER_REAL, half)
                reader.read(40_000)
                ended = True
                time.sleep(0.1)  # for a signal that comes after the call
            if ended or reader.messages == 1:  # or before it
                continue
            during += 1
            try:
                reader.read(1)
            except KeyboardInterrupt:
                stopped += 1
            if during == 20:
                break
        self.assertGreater(stopped, 10, f"of {during}")

    def test_an_interrupted_reader_is_freed(self):
        # What it keeps to raise again refers neither to it nor to its book.
        def interrupted_reader():
            reader = itchl3.Reader(self.end_frames, book=True)
            self.interrupted(lambda: reader.read(1))
            return weakref.ref(reader)

        gone = interrupted_reader()
        gc.collect()
        self.assertIsNone(gone())

    def test_a_second_thread_gets_runtime_error(self):
        reader = itchl3.Reader(self.end_frames, book=True)
        refused = []

        def during():
            for call in (reader.read, lambda: reader.advance(1), lambda: reader.messages,
                         lambda: reader.best(1, "B")):
                try:
                    call()
                except RuntimeError as e:
                    refused.append(str(e))

        self.interrupted(lambda: reader.read(1), during)
        self.assertEqual(refused, ["this Reader is in use by another thread"] * 4)


if __name__ == "__main__":
    unittest.main()
