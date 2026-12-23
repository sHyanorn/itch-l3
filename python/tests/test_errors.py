"""T2: what stops a read is raised as the C++ exception of the same name, after the messages
decoded before it are returned, and raised again by every later read; a message the book refuses is
counted; the API refuses what it cannot answer.

Run: python3 -m unittest discover -s python/tests
"""

import gzip
import os
import struct
import tempfile
import unittest
import zlib

import itchl3


def frame(payload):
    return struct.pack(">H", len(payload)) + payload


def message(mtype, body):
    return mtype + struct.pack(">HH", 1, 0) + (1000).to_bytes(6, "big") + body


EVENT = frame(message(b"S", b"O"))  # 14 bytes with its length field


def add(ref, side=b"B"):
    return frame(message(b"A", struct.pack(">Q", ref) + side + struct.pack(">I", 100) + b"AAPL    "
                         + struct.pack(">I", 1_000_000)))


# After an event and an Add Order, each of the three errors that can stop a book halfway.
STOPPED = {
    itchl3.TruncatedStream: EVENT + add(1) + add(2)[:10],
    itchl3.DataError: EVENT + add(1) + add(2, side=b"Z") + add(3),
    itchl3.FrameError: EVENT + add(1) + frame(message(b"A", bytes(24))) + add(3),
}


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
        self.assertEqual(reader.read()["S"]["index"].tolist(), [0, 1])
        for call in (reader.read, lambda: reader.advance(1), reader.read, lambda: next(reader)):
            with self.assertRaises(error) as caught:
                call()
            self.assertIn(text, str(caught.exception))
        self.assertEqual(reader.messages, 2)

    def test_frame_error_for_a_wrong_length(self):
        path = self.file(EVENT * 2 + frame(message(b"A", bytes(24))) + EVENT)
        self.assert_stops(path, itchl3.FrameError, "offset 28: type 0x41 'A' has length 35, expected 36")

    def test_truncated_stream(self):
        path = self.file(EVENT * 333_001 + EVENT[:10])  # five blocks of 1 MiB
        for call in (
            lambda reader: len(reader.read()["S"]["index"]),
            lambda reader: sum(len(batch["S"]["index"]) for batch in self.batches(reader)),
        ):
            reader = itchl3.Reader(path)
            self.assertEqual(call(reader), 333_001)
            self.assert_stopped(reader, itchl3.TruncatedStream)
            for _ in range(2):
                with self.assertRaises(itchl3.TruncatedStream) as caught:
                    reader.read()
                self.assertIn("frame at offset 4662014 with 10 bytes", str(caught.exception))

    def test_a_batch_of_one_message_before_an_error_is_returned(self):
        reader = itchl3.Reader(self.file(EVENT + EVENT[:10]))
        self.assertEqual(reader.read()["S"]["index"].tolist(), [0])
        with self.assertRaises(itchl3.TruncatedStream):
            reader.read()
        reader = itchl3.Reader(self.file(EVENT * 3 + EVENT[:10]))
        self.assertEqual(reader.read(2)["S"]["index"].tolist(), [0, 1])
        self.assertEqual(reader.read(2)["S"]["index"].tolist(), [2])
        with self.assertRaises(itchl3.TruncatedStream):
            reader.read(2)

    def test_advance_raises_at_once(self):
        path = self.file(EVENT * 333_001 + EVENT[:10])
        reader = itchl3.Reader(path)
        with self.assertRaises(itchl3.TruncatedStream):
            reader.advance(1 << 20)
        self.assertEqual(reader.messages, 333_001)

    def test_a_stopped_book_cannot_be_read(self):
        for error, data in STOPPED.items():
            with self.subTest(error=error.__name__):
                path = self.file(data)
                reader = itchl3.Reader(path, book=True)
                with self.assertRaises(error):
                    reader.advance(1 << 30)
                self.assertEqual(reader.messages, 2)
                self.assert_stopped(reader, error)
                reader = itchl3.Reader(path, book=True)
                self.assertEqual(reader.read(1 << 30)["A"]["ref"].tolist(), [1])
                self.assert_stopped(reader, error)

    def assert_stopped(self, reader, error):
        """Every call but messages raises the error that stopped the reader."""
        for call in (reader.read, lambda: reader.advance(1), lambda: reader.best(1, "B"),
                     lambda: reader.depth(1, "B", 5), lambda: reader.locate("AAPL"),
                     lambda: reader.symbol(1), lambda: reader.refused):
            with self.assertRaises(error):
                call()

    def batches(self, reader):
        """The batches of an iteration until the error that ends it, which is not raised."""
        out = []
        try:
            out.extend(reader)
        except RuntimeError:
            pass
        return out

    def test_a_file_of_an_older_version(self):
        # ITCH 4.1: a message for each second, then a System Event of 6 bytes.
        path = self.file(frame(b"T" + bytes(4)) + frame(b"S" + bytes(4) + b"O"))
        with self.assertRaisesRegex(itchl3.FrameError, "'S' has length 6, expected 12; the file may be of an "
                                                       "older version of ITCH, and this reads 5.0$"):
            itchl3.Reader(path).read()

    def test_gzip_error_for_a_damaged_member(self):
        member = bytearray(gzip.compress(EVENT * 3))
        member[-8] ^= 0xFF  # the CRC-32 of the trailer
        path = self.file(bytes(member), compress=False)
        reader = itchl3.Reader(path)
        self.assertEqual(reader.read()["S"]["index"].tolist(), [0, 1, 2])
        for _ in range(2):
            with self.assertRaises(itchl3.GzipError) as caught:
                reader.read()
            self.assertIn("gzip member 1: incorrect data check", str(caught.exception))

    def test_gzip_error_for_a_truncated_member(self):
        # Retail Interest messages, the member cut halfway.
        retail = frame(message(b"N", b"AAPL    A"))
        data = gzip.compress(retail * 3_000_000)
        data = data[: len(data) // 2]
        decodable = len(zlib.decompressobj(wbits=31).decompress(data)) // len(retail)
        self.assertGreater(decodable, 1 << 20)
        reader = itchl3.Reader(self.file(data, compress=False))
        batches = self.batches(reader)
        self.assertEqual(sum(len(batch["N"]["index"]) for batch in batches), decodable)
        for _ in range(2):
            with self.assertRaisesRegex(itchl3.GzipError, "input ends inside a gzip member"):
                reader.read()

    def test_gzip_error_for_an_empty_file(self):
        reader = itchl3.Reader(self.file(b"", compress=False))
        for _ in range(2):
            with self.assertRaises(itchl3.GzipError) as caught:
                reader.read()
            self.assertEqual(str(caught.exception), "the input is empty")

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

    def test_a_delete_of_an_unknown_order_is_counted(self):
        delete = frame(message(b"D", (12345).to_bytes(8, "big")))
        reader = itchl3.Reader(self.file(EVENT + delete + EVENT), book=True)
        self.assertEqual(reader.read()["D"]["ref"].tolist(), [12345])
        self.assertEqual(reader.refused, {"unknown_reference": 1, "other_locate": 0,
                                          "too_many_shares": 0, "reference_already_live": 0})

    def test_the_six_errors_are_runtime_errors(self):
        for name in ("FrameError", "TruncatedStream", "GzipError", "DataError", "CapacityError",
                     "InvariantError"):
            self.assertTrue(issubclass(getattr(itchl3, name), RuntimeError), name)

    def test_what_the_api_refuses(self):
        path = self.file(EVENT)
        for call in (lambda reader: reader.best(1, "B"), lambda reader: reader.refused):
            with self.assertRaisesRegex(RuntimeError, "book=True"):
                call(itchl3.Reader(path))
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
