"""T8: a frame of a type outside SPEC.md section 4 is skipped by its length and counted by its type
byte (D048). The synthetic day with such a frame inserted gives the messages, the rows of the book
and the report of check of the day without it, but for C1, which is not met and gives the count and
the offset of the first; a known type of a wrong length still stops the read.

Run: python3 -m unittest discover -s python/tests
"""

import gzip
import struct
import tempfile
import unittest
from pathlib import Path

import itchl3
from days import stepped_rows, top_rows, write

UNKNOWN = b"Z" + bytes(47)


def frame(payload):
    return struct.pack(">H", len(payload)) + payload


def frames(stream):
    """The offset of each frame of a decompressed stream."""
    offsets, pos = [], 0
    while pos < len(stream):
        offsets.append(pos)
        pos += 2 + struct.unpack_from(">H", stream, pos)[0]
    return offsets


def batches(path):
    return [{t: {c: a.tolist() for c, a in cols.items()} for t, cols in b.items()}
            for b in itchl3.Reader(path)]


class UnknownType(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        cls.gz = write("synth", cls.dir.name)
        stream = gzip.decompress(cls.gz.read_bytes())
        offsets = frames(stream)
        cls.at = offsets[len(offsets) // 2]
        cls.with_unknown = Path(cls.dir.name) / "unknown.gz"
        cls.with_unknown.write_bytes(
            gzip.compress(stream[:cls.at] + frame(UNKNOWN) + stream[cls.at:]))

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    def test_the_reader_gives_the_same_messages_and_counts_the_frame(self):
        self.assertEqual(batches(self.with_unknown), batches(self.gz))
        reader = itchl3.Reader(self.gz)
        reader.advance(1 << 30)
        self.assertEqual(reader.unknown_types, {})
        reader = itchl3.Reader(self.with_unknown)
        reader.advance(1 << 30)
        self.assertEqual(reader.unknown_types, {"0x5a": 1})

    def test_an_error_after_the_frame_gives_its_offset_whatever_n_is(self):
        stream = gzip.decompress(self.gz.read_bytes())
        at = frames(stream)
        data = stream[:at[50]] + frame(UNKNOWN) + stream[at[50]:at[100]]
        path = Path(self.dir.name) / "error.gz"
        path.write_bytes(gzip.compress(data + frame(b"A" + bytes(4))))
        for n in (1 << 20, 10, 1):
            with (self.subTest(n=n),
                  self.assertRaisesRegex(itchl3.FrameError, f"frame at offset {len(data)}: type 0x41")):
                reader = itchl3.Reader(path)
                while reader.read(n):
                    pass

    def test_the_book_gives_the_same_rows(self):
        self.assertEqual(stepped_rows(self.with_unknown), stepped_rows(self.gz))
        symbols = ["SYM1", "SYM2", "SYM3"]
        self.assertEqual(top_rows(self.with_unknown, symbols), top_rows(self.gz, symbols))

    def test_check_reports_c1_not_met_with_the_count_and_runs_the_rest(self):
        of_gz = itchl3.check(self.gz, market="Q")
        report = itchl3.check(self.with_unknown, market="Q")
        self.assertTrue(report["completed"])
        self.assertEqual(report["completeness"], "not met")
        self.assertEqual(report["checks"]["C1"], {
            "status": "not met", "unknown_type_frames": 1, "first_unknown_type_offset": self.at,
            "unknown_types": {"0x5a": 1}})
        for key in ("C2", "C3", "C4", "C5", "C6"):
            self.assertEqual(report["checks"][key], of_gz["checks"][key], key)
        for key in ("messages", "messages_by_type", "symbols", "ranking"):
            self.assertEqual(report[key], of_gz[key], key)
        self.assertEqual(report["r_a"]["digests"], of_gz["r_a"]["digests"])
        self.assertEqual(report["r_a"]["status"], "not run")

    def test_a_known_type_of_a_wrong_length_still_stops(self):
        path = Path(self.dir.name) / "wrong.gz"
        path.write_bytes(gzip.compress(frame(b"A" + bytes(34))))
        with self.assertRaisesRegex(itchl3.FrameError, "type 0x41 'A' has length 35, expected 36"):
            itchl3.Reader(path).read()

    def test_an_unknown_type_cut_by_the_end_is_a_truncated_stream(self):
        for name, data in (("cut.gz", gzip.compress(frame(UNKNOWN)[:-10])),
                           ("cut.itch", frame(UNKNOWN)[:-10])):
            path = Path(self.dir.name) / name
            path.write_bytes(data)
            with self.assertRaisesRegex(itchl3.TruncatedStream, "offset 0 with 40 bytes"):
                itchl3.Reader(path).read()


if __name__ == "__main__":
    unittest.main()
