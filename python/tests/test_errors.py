"""T2: what stops a read is raised as the C++ exception of the same name, and raised again by every
later read; the API refuses what it cannot answer.

Run: python3 -m unittest discover -s python/tests
"""

import gzip
import os
import struct
import tempfile
import unittest

import itchl3


def frame(payload):
    return struct.pack(">H", len(payload)) + payload


def message(mtype, body):
    return mtype + struct.pack(">HH", 1, 0) + (1000).to_bytes(6, "big") + body


EVENT = frame(message(b"S", b"O"))  # 14 bytes with its length field


class Errors(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def file(self, data, compress=True):
        path = os.path.join(self.dir.name, f"{len(os.listdir(self.dir.name))}.gz")
        with open(path, "wb") as f:
            f.write(gzip.compress(data) if compress else data)
        return path

    def assert_stops(self, path, error, text):
        """Two valid messages, then the error at every later read and advance."""
        reader = itchl3.Reader(path)
        self.assertEqual(reader.read(2)["S"]["index"].tolist(), [0, 1])
        for call in (reader.read, lambda: reader.advance(1), reader.read, lambda: next(reader)):
            with self.assertRaises(error) as caught:
                call()
            self.assertIn(text, str(caught.exception))
        self.assertEqual(reader.messages, 2)

    def test_frame_error_for_an_unknown_type(self):
        path = self.file(EVENT * 2 + frame(b"Z" + bytes(47)) + EVENT)
        self.assert_stops(path, itchl3.FrameError, "frame at offset 28: type 0x5a 'Z' is not in")

    def test_frame_error_for_a_wrong_length(self):
        path = self.file(EVENT * 2 + frame(message(b"A", bytes(24))) + EVENT)
        self.assert_stops(path, itchl3.FrameError, "offset 28: type 0x41 'A' has length 35, expected 36")

    def test_truncated_stream(self):
        path = self.file(EVENT * 3 + EVENT[:10])
        reader = itchl3.Reader(path)
        self.assertEqual(reader.read(2)["S"]["index"].tolist(), [0, 1])
        for _ in range(2):
            with self.assertRaises(itchl3.TruncatedStream) as caught:
                reader.read()
            self.assertIn("frame at offset 42 with 10 bytes", str(caught.exception))

    def test_gzip_error_for_a_damaged_member(self):
        member = bytearray(gzip.compress(EVENT * 3))
        member[-8] ^= 0xFF  # the CRC-32 of the trailer
        path = self.file(bytes(member), compress=False)
        reader = itchl3.Reader(path)
        self.assertEqual(reader.read(2)["S"]["index"].tolist(), [0, 1])
        for _ in range(2):
            with self.assertRaises(itchl3.GzipError) as caught:
                reader.read()
            self.assertIn("gzip member 1: incorrect data check", str(caught.exception))

    def test_gzip_error_for_an_empty_file(self):
        reader = itchl3.Reader(self.file(b"", compress=False))
        for _ in range(2):
            with self.assertRaises(itchl3.GzipError) as caught:
                reader.read()
            self.assertEqual(str(caught.exception), "no gzip member in the input")

    def test_the_end_of_the_file_is_an_empty_batch(self):
        reader = itchl3.Reader(self.file(EVENT * 3 + frame(b"")))
        self.assertEqual(reader.read(5)["S"]["index"].tolist(), [0, 1, 2])
        self.assertEqual(reader.read(), {})
        self.assertEqual(reader.advance(5), 0)
        self.assertEqual(list(reader), [])

    def test_a_missing_file_raises_file_not_found_error(self):
        path = os.path.join(self.dir.name, "missing.gz")
        for call in (lambda: itchl3.Reader(path), lambda: itchl3.check(path, market="Q")):
            with self.assertRaises(FileNotFoundError) as caught:
                call()
            self.assertEqual(caught.exception.filename, path)

    def test_an_unreadable_file_raises_permission_error(self):
        path = self.file(EVENT)
        os.chmod(path, 0)
        if os.access(path, os.R_OK):
            self.skipTest("this user reads every file")
        for call in (lambda: itchl3.Reader(path), lambda: itchl3.check(path, market="Q")):
            with self.assertRaises(PermissionError) as caught:
                call()
            self.assertEqual(caught.exception.filename, path)

    def test_the_six_errors_are_runtime_errors(self):
        for name in ("FrameError", "TruncatedStream", "GzipError", "DataError", "CapacityError",
                     "InvariantError"):
            self.assertTrue(issubclass(getattr(itchl3, name), RuntimeError), name)

    def test_what_the_api_refuses(self):
        path = self.file(EVENT)
        with self.assertRaisesRegex(RuntimeError, "book=True"):
            itchl3.Reader(path).best(1, "B")
        reader = itchl3.Reader(path, book=True)
        with self.assertRaisesRegex(ValueError, "side"):
            reader.depth(1, "X", 5)
        with self.assertRaisesRegex(ValueError, "symbol"):
            reader.locate("TOOLONGSYM")
        with self.assertRaises(TypeError):
            itchl3.check(path)
        with self.assertRaisesRegex(ValueError, "market"):
            itchl3.check(path, market="X")
        with self.assertRaises(TypeError):
            itchl3.Reader(path, True)


if __name__ == "__main__":
    unittest.main()
