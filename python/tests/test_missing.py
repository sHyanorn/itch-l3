"""T8: a file that lacks messages says so (D054, D055). The sample day without its messages 700 to
999, and the sample day cut at the end of a frame, each give one MissingMessagesWarning at the line
that read the file to its end; the whole day, gzip and plain, gives none. `itchl3 check` and
`itchl3 dump` exit with 4 where the book refused messages, and `check` with 0 on the whole day and on
a day whose crossed book leaves executions to R-b.

Run: ITCHL3_CLI=build/portable/itchl3 python3 -m unittest discover -s python/tests
"""

import gzip
import linecache
import os
import subprocess
import sys
import tempfile
import unittest
import warnings
from pathlib import Path

import itchl3
from days import ROOT, write
from test_top import add, delete, directory, event, frame

CLI = os.environ.get("ITCHL3_CLI")
SAMPLE = ROOT / "examples" / "sample.itch.gz"
REFUSED = (r"^the book refused 127 of the 1718 messages \(unknown_reference 127\): \S+ lacks messages or "
           "repeats some, and the book, quotes and trades after them may be wrong$")
CUT = (r"^\S+ does not end with System Event C, a day's last message: it holds only part of a day, and "
       "so do the results$")

# Each way to read a file to its end with a book.
WITH_BOOK = {
    "top_levels": lambda path: list(itchl3.top_levels(path, ["SYM1"], market="Q")),
    "trades": lambda path: list(itchl3.trades(path, ["SYM1"], n=100)),
    "read": lambda path: itchl3.Reader(path, book=True).read(),
    "iteration": lambda path: list(itchl3.Reader(path, book=True)),
    "advance": lambda path: itchl3.Reader(path, book=True).advance(1 << 30),
}
WITHOUT_BOOK = {
    "read, no book": lambda path: itchl3.Reader(path).read(),
    "iteration, no book": lambda path: list(itchl3.Reader(path)),
}


def warned(call, *args):
    with warnings.catch_warnings(record=True) as caught:
        warnings.simplefilter("always")
        call(*args)
    return caught


class MissingMessages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        stream = gzip.decompress(SAMPLE.read_bytes())
        at, pos = [], 0
        while pos < len(stream):
            at.append(pos)
            pos += 2 + int.from_bytes(stream[pos : pos + 2], "big")
        cls.gap = cls.file("gap.itch.gz", gzip.compress(stream[: at[700]] + stream[at[1000] :]))
        cls.cut = cls.file("cut.itch", stream[: at[1000]])
        cls.both = cls.file("both.itch", stream[: at[700]] + stream[at[1000] : at[1500]])
        cls.plain = cls.file("sample.itch", stream)

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    @classmethod
    def file(cls, name, data):
        path = Path(cls.dir.name) / name
        path.write_bytes(data)
        return path

    def assert_one(self, caught, text):
        self.assertEqual([w.category for w in caught], [itchl3.MissingMessagesWarning])
        self.assertRegex(str(caught[0].message), text)
        # The user's line, here the one of WITH_BOOK or WITHOUT_BOOK.
        self.assertEqual(caught[0].filename, __file__)
        self.assertIn("lambda path: ", linecache.getline(__file__, caught[0].lineno))

    def test_messages_missing_in_the_middle(self):
        for name, call in WITH_BOOK.items():
            with self.subTest(name):
                self.assert_one(warned(call, self.gap), REFUSED)
        for name, call in WITHOUT_BOOK.items():  # without a book only the end of the day tells
            with self.subTest(name):
                self.assertEqual(warned(call, self.gap), [])

    def test_a_file_cut_at_the_end_of_a_frame(self):
        for name, call in (WITH_BOOK | WITHOUT_BOOK).items():
            with self.subTest(name):
                self.assert_one(warned(call, self.cut), CUT)

    def test_both_at_once_are_one_warning(self):
        self.assert_one(warned(WITH_BOOK["read"], self.both), "^the book refused .* be wrong; .* does not end")

    def test_a_message_after_the_last_event(self):
        directory = b"\x00\x27R\x00\x01" + bytes(8) + b"SYM1    " + bytes(20)
        path = self.file("after.itch", self.plain.read_bytes() + directory)
        for name, call in (WITH_BOOK | WITHOUT_BOOK).items():
            with self.subTest(name):
                self.assert_one(warned(call, path), CUT)

    def test_two_days_in_one_file(self):
        """Each day is whole and the book refuses nothing, so the System Events alone tell."""
        day = (event(b"O") + directory(1, "SYM1") + event(b"S") + event(b"Q") + add(1, 1, b"B", 5, 100, 11)
               + delete(1, 1, 12) + event(b"M") + event(b"E") + event(b"C") + frame(b""))
        two = self.file("two.itch", day + day)
        for name, call in (WITH_BOOK | WITHOUT_BOOK).items():
            with self.subTest(call=name):
                self.assert_one(warned(call, two), r"^System Event C comes more than once in \S+two\.itch, ")

    def test_a_symbol_never_announced_hides_no_warning(self):
        def call(n):
            with self.assertRaisesRegex(ValueError, "symbol NOPE was never announced"):
                list(itchl3.top_levels(self.gap, ["SYM1", "NOPE"], market="Q", n=n))

        for n in (1 << 20, 859, 1):  # the 1,718 messages end inside a table and with one
            with self.subTest(n=n):
                (warning,) = warned(call, n)
                self.assertRegex(str(warning.message), REFUSED)

    def test_the_whole_day_gives_no_warning(self):
        for path in (SAMPLE, self.plain):
            for name, call in (WITH_BOOK | WITHOUT_BOOK).items():
                with self.subTest(name, path=path.name):
                    self.assertEqual(warned(call, path), [])

    def test_a_part_read_on_purpose_and_a_dropped_iterator_give_none(self):
        self.assertEqual(warned(lambda: itchl3.Reader(self.gap, book=True).advance(1717)), [])
        self.assertEqual(warned(lambda: next(itchl3.top_levels(self.cut, ["SYM1"], market="Q", n=9))), [])

    def test_a_reader_warns_once_and_each_reader_warns(self):
        def past_the_end():
            reader = itchl3.Reader(self.cut)
            while reader.advance(100):
                pass
            self.assertEqual(reader.read(), {})

        self.assertEqual(len(warned(past_the_end)), 1)
        self.assertEqual(len(warned(lambda: (past_the_end(), past_the_end()))), 2)

    def test_a_filter_turns_it_into_an_error(self):
        with warnings.catch_warnings():
            warnings.simplefilter("error", itchl3.MissingMessagesWarning)
            for name, call in WITH_BOOK.items():
                with self.subTest(name), self.assertRaisesRegex(itchl3.MissingMessagesWarning, REFUSED):
                    call(self.gap)

    @unittest.skipUnless(sys.platform == "linux", "other systems refuse or change such a name")
    def test_a_file_name_that_is_not_utf_8(self):
        for source in (SAMPLE, self.cut):
            path = os.path.join(self.dir.name, os.fsdecode(b"\xff-" + os.fsencode(source.name)))
            Path(path).write_bytes(source.read_bytes())
            caught = warned(WITH_BOOK["advance"], path)
            self.assertEqual([path in str(w.message) for w in caught], [True] * (source != SAMPLE))

    def test_check_gives_the_count_beside_completeness(self):
        for path, completeness, refused in ((SAMPLE, "met", 0), (self.plain, "met", 0),
                                            (self.gap, "met", 127), (self.cut, "not met", 0)):
            with self.subTest(path=path.name):
                report = itchl3.check(path, market="Q")
                self.assertEqual((report["completeness"], report["refused_messages"]),
                                 (completeness, refused))
                self.assertEqual(report["r_a"]["a1_failures_total"], refused)

    @unittest.skipUnless(CLI, "ITCHL3_CLI names no itchl3 program")
    def test_the_exit_status_of_the_program(self):
        def run(command, path, *more):
            done = subprocess.run([CLI, command, str(path), "--market", "Q", "--out",
                                   os.path.join(self.dir.name, "out-" + command), *more],
                                  check=False, capture_output=True, text=True)
            return done.returncode, done.stderr

        refused = (f"itchl3: the book refused 127 of the 1718 messages: {self.gap} lacks messages or "
                   "repeats some, and the book after them may be wrong\n")
        self.assertEqual(run("check", self.gap), (4, refused))
        self.assertEqual(run("dump", self.gap, "--symbols", "SYM1"), (4, refused))
        self.assertEqual(run("check", self.cut), (4, "itchl3: completeness not met\n"))
        self.assertEqual(run("dump", self.cut, "--symbols", "SYM1"),
                         (0, (f"itchl3: {self.cut} does not end with System Event C, a day's last message: it "
                              "holds only part of a day, and so do the rows\n")))
        crossed = write("synth_crossed", self.dir.name)
        pending = itchl3.check(crossed, market="Q")["r_a"]["e_messages"]["crossed_or_locked_pending_r_b"]
        self.assertGreater(pending, 0)
        for path in (SAMPLE, self.plain, crossed):
            with self.subTest(path=path.name):
                self.assertEqual(run("check", path), (0, ""))
                self.assertEqual(run("dump", path, "--symbols", "SYM1"), (0, ""))


if __name__ == "__main__":
    unittest.main()
