"""T8: a file that does not start with the gzip magic bytes is read as the plain BinaryFILE stream.
The same synthetic day written as gzip and as plain gives the same messages, the same rows of the
book and the same report of check, but for the file's own bytes and C2, which is not applicable to
the plain file; a plain file cut inside a frame stops as the gzip file of the same bytes does.

Run: python3 -m unittest discover -s python/tests
"""

import gzip
import tempfile
import unittest
from pathlib import Path

import itchl3
from days import stepped_rows, write

# The keys of the report that depend on how the stream is stored.
STORED = ("file", "input_bytes", "gzip_members")


def batches(path):
    return [{t: {c: a.tolist() for c, a in cols.items()} for t, cols in b.items()}
            for b in itchl3.Reader(path)]


class PlainInput(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        cls.gz = write("synth", cls.dir.name)
        cls.stream = gzip.decompress(cls.gz.read_bytes())
        cls.plain = cls.file("synth.itch", cls.stream)

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    @classmethod
    def file(cls, name, data):
        path = Path(cls.dir.name) / name
        path.write_bytes(data)
        return path

    def test_the_reader_gives_the_same_messages(self):
        self.assertEqual(batches(self.plain), batches(self.gz))

    def test_the_book_gives_the_same_rows(self):
        self.assertEqual(stepped_rows(self.plain), stepped_rows(self.gz))

    def test_check_gives_the_same_report_with_c2_not_applicable(self):
        of_gz = itchl3.check(self.gz, market="Q")
        of_plain = itchl3.check(self.plain, market="Q")
        self.assertEqual(of_gz["checks"]["C2"]["status"], "met")
        self.assertEqual(of_plain["checks"]["C2"]["status"], "not applicable")
        self.assertEqual(of_plain["gzip_members"], 0)
        self.assertEqual(of_plain["input_bytes"], len(self.stream))
        self.assertEqual(of_plain["completeness"], "met")
        self.assertTrue(of_gz["r_a"]["digests"])
        self.assertEqual(of_plain["r_a"]["digests"], of_gz["r_a"]["digests"])
        for report in (of_gz, of_plain):
            for key in STORED:
                del report[key]
            del report["checks"]["C2"]
        self.assertEqual(of_plain, of_gz)

    def test_a_plain_file_cut_inside_a_frame_stops_as_its_gzip_file(self):
        pos = 0
        while pos < len(self.stream) // 2:  # to the first frame after the middle, and one byte in
            pos += 2 + int.from_bytes(self.stream[pos : pos + 2], "big")
        cut = self.stream[: pos + 3]
        plain = self.file("cut.itch", cut)
        packed = self.file("cut.gz", gzip.compress(cut))
        errors = []
        for path in (plain, packed):
            with self.assertRaises(itchl3.TruncatedStream) as caught:
                itchl3.Reader(path).advance(1 << 30)
            errors.append(str(caught.exception))
            report = itchl3.check(path, market="Q")
            self.assertEqual(report["checks"]["C2"]["status"], "not met")
            errors.append(report["stop_reason"])
        self.assertEqual(errors[0], errors[2])
        self.assertEqual(errors[1], errors[3])
        self.assertIn("stream ends inside the frame", errors[0])


if __name__ == "__main__":
    unittest.main()
