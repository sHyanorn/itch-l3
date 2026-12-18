"""scripts/fetch.sh held-out-v3 against a stubbed `curl`: the tag it needs, the order of its
requests, the record and the check of the .done file (also against the decompressed stream, and
when the host has none), and done-format, which reads the .done file of another day. The script
under test is a copy in a repository of its own whose only change is the size of the data file,
so that the stub can serve a small one.
scripts/fetch.sh speed against a `curl` that states the bytes and seconds it is told to.
scripts/martinobdl.sh on a file with the name of the held-out file of 2025-11-28, in a repository
of its own too, so that no test writes this repository's run logs."""

import gzip
import hashlib
import json
import os
import re
import shutil
import subprocess
import tempfile
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAME = "S112825-v50.txt.gz"
DONE = "S112825-v50.txt.done"
PLAIN = bytes(range(256)) * 4
DATA = gzip.compress(PLAIN, mtime=0)
DATA = DATA[:9] + b"\xff" + DATA[10:]  # the OS byte: 255 from Python 3.13 on, 3 before

STUB_CURL = r"""#!/bin/bash
# Serves $STUB_DATA for the data file, $STUB_DONE with status $STUB_DONE_STATUS for the .done file,
# ending then with $STUB_DONE_EXIT (default 0), and 404 for the .md5sum file; appends each URL to
# $STUB_LOG.
out= url=
while [ $# -gt 0 ]; do
  case "$1" in
    --output) out=$2; shift 2 ;;
    --write-out | --proto | --max-filesize) shift 2 ;;
    --*) shift ;;
    *) url=$1; shift ;;
  esac
done
echo "$url" >> "$STUB_LOG"
case "$url" in
  *.md5sum) printf 'not found' > "$out"; printf 404 ;;
  *.done) [ "$STUB_DONE_STATUS" != 200 ] || cp "$STUB_DONE" "$out"; printf '%s' "$STUB_DONE_STATUS"
    exit "${STUB_DONE_EXIT:-0}" ;;
  *) cp "$STUB_DATA" "$out"; printf 200 ;;
esac
"""


class FetchHeldOutV3(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.repo = self.path("repo")
        os.makedirs(os.path.join(self.repo, "scripts"))
        with open(os.path.join(REPO, "scripts", "fetch.sh")) as f:
            script = f.read()
        self.assertEqual(script.count("SIZE=4735308661\n"), 1)
        with open(os.path.join(self.repo, "scripts", "fetch.sh"), "w") as f:
            f.write(script.replace("SIZE=4735308661\n", f"SIZE={len(DATA)}\n"))
        self.git("init", "--quiet")
        self.git("add", "scripts/fetch.sh")
        self.git("-c", "user.name=test", "-c", "user.email=test@example.invalid",
                 "-c", "commit.gpgsign=false", "commit", "--quiet", "-m", "fetch")
        os.makedirs(self.path("bin"))
        with open(self.path("bin", "curl"), "w") as f:
            f.write(STUB_CURL)
        os.chmod(self.path("bin", "curl"), 0o755)
        with open(self.path("data"), "wb") as f:
            f.write(DATA)
        self.out = self.path("held-out-v3")

    def tearDown(self):
        self.dir.cleanup()

    def path(self, *parts):
        return os.path.join(self.dir.name, *parts)

    def git(self, *args):
        subprocess.run(["git", "-C", self.repo, *args], check=True, capture_output=True)

    def fetch(self, done, status="200", tagged=True, mode=("held-out-v3",), ended="0", v4=True):
        """Runs the script; returns its exit status, the URLs it requested and what it left."""
        if tagged:
            self.git("tag", "--force", "protocol-v3")
        if tagged and v4:
            self.git("tag", "--force", "protocol-v4")
        with open(self.path("done"), "wb") as f:
            f.write(done)
        env = dict(os.environ, PATH=self.path("bin") + os.pathsep + os.environ["PATH"],
                   ITCH_HELD_OUT_V3=self.out, ITCH_HELD_OUT_V4=self.out,
                   ITCH_DATA=self.path("development"), STUB_LOG=self.path("log"),
                   STUB_DATA=self.path("data"), STUB_DONE=self.path("done"), STUB_DONE_STATUS=status,
                   STUB_DONE_EXIT=ended)
        r = subprocess.run(["bash", os.path.join(self.repo, "scripts", "fetch.sh"), *mode],
                           env=env, capture_output=True, text=True, check=False)
        urls = []
        if os.path.exists(self.path("log")):
            with open(self.path("log")) as f:
                urls = [line.rsplit("/", 1)[1].strip() for line in f]
            os.remove(self.path("log"))
        out = (self.out if mode[0] in ("held-out-v3", "held-out-v4")
               else self.path("development", "done-format"))
        left = sorted(os.listdir(out)) if os.path.isdir(out) else []
        return r.returncode, urls, left

    def record(self, name=NAME + ".fetch.txt", directory=None):
        with open(os.path.join(directory or self.out, name)) as f:
            return dict(line.rstrip("\n").split(": ", 1) for line in f)

    def test_the_size_and_name_are_those_of_the_guard(self):
        with open(os.path.join(REPO, "include", "itchl3", "guard.hpp")) as f:
            self.assertIn('{"' + NAME + '", {4\'735\'308\'661, std::nullopt}}', f.read())
        with open(os.path.join(REPO, "scripts", "fetch.sh")) as f:
            self.assertIsNotNone(re.search(r"NAME=" + re.escape(NAME) + r"\n.*\n\s+SIZE=4735308661\n", f.read()))

    def test_nothing_is_requested_before_the_tag_protocol_v3(self):
        status, urls, left = self.fetch(b"", tagged=False)
        self.assertEqual((status, urls, left), (1, [], []))

    def test_version_4_requests_nothing_before_the_tag_protocol_v4(self):
        status, urls, left = self.fetch(b"", mode=("held-out-v4",), v4=False)
        self.assertEqual((status, urls, left), (1, [], []))

    def test_version_3s_target_requests_nothing_before_the_tag_protocol_v4(self):
        status, urls, left = self.fetch(b"", v4=False)
        self.assertEqual((status, urls, left), (1, [], []))

    def test_version_4_requests_nothing_from_a_dirty_tree(self):
        self.git("tag", "protocol-v4")
        with open(os.path.join(self.repo, "untracked"), "w") as f:
            f.write("x")
        status, urls, left = self.fetch(b"", mode=("held-out-v4",))
        self.assertEqual((status, urls, left), (1, [], []))

    def test_version_4_fetches_as_version_3_from_a_clean_tree_with_its_tag(self):
        self.git("tag", "protocol-v4")
        sha = hashlib.sha256(DATA).hexdigest()
        status, urls, left = self.fetch(sha.encode() + b"\n", mode=("held-out-v4",))
        self.assertEqual(status, 0)
        self.assertEqual(urls, [DONE, NAME + ".md5sum", NAME])
        self.assertEqual(left, [DONE, DONE + ".fetch.txt", NAME, NAME + ".fetch.txt"])
        self.assertEqual(self.record()["done"], "match")

    def test_the_done_file_is_requested_first_and_a_stated_sha256_must_match(self):
        sha = hashlib.sha256(DATA).hexdigest()
        status, urls, left = self.fetch(sha.upper().encode() + b"\r\n")
        self.assertEqual(status, 0)
        self.assertEqual(urls, [DONE, NAME + ".md5sum", NAME])
        self.assertEqual(left, [DONE, DONE + ".fetch.txt", NAME, NAME + ".fetch.txt"])
        r = self.record()
        # The 64 digits are one digest: no run of 32 of them is taken as an MD5.
        self.assertEqual((r["done"], r["done_digests"], r["sha256"]), ("match", sha, sha))
        self.assertEqual((r["stream_md5"], r["stream_sha256"]), ("not computed", "not computed"))
        self.assertEqual((r["done_bytes"], r["done_http_status"], r["md5sum_http_status"]),
                         ("66", "200", "404"))
        self.assertEqual(r["done_sha256"], hashlib.sha256(sha.upper().encode() + b"\r\n").hexdigest())
        self.assertEqual(r["done_text"], sha.upper() + "\\r\\n")
        own = self.record(DONE + ".fetch.txt")
        self.assertEqual({k: own[k] for k in ("done_bytes", "done_sha256", "done_digests", "done_text")},
                         {k: r[k] for k in ("done_bytes", "done_sha256", "done_digests", "done_text")})

    def test_a_stated_md5_must_match(self):
        md5 = hashlib.md5(DATA).hexdigest()
        status, _, left = self.fetch(md5.encode() + b"  " + NAME.encode() + b"\n")
        self.assertEqual((status, left), (0, [DONE, DONE + ".fetch.txt", NAME, NAME + ".fetch.txt"]))
        self.assertEqual(self.record()["done"], "match")

    def test_a_digest_of_none_of_the_four_is_recorded_and_a_download_that_decompresses_whole_kept(self):
        # Also where the digits follow a letter or an underscore.
        for other, before in ((hashlib.sha256(DATA + b"x").hexdigest(), ""),
                              (hashlib.md5(DATA + b"x").hexdigest(), ""),
                              (hashlib.md5(DATA + b"x").hexdigest(), "md5_"),
                              (hashlib.sha256(DATA + b"x").hexdigest(), "0x")):
            shutil.rmtree(self.out, ignore_errors=True)
            status, urls, left = self.fetch((before + other).encode() + b"\n")
            self.assertEqual((status, urls), (0, [DONE, NAME + ".md5sum", NAME]), before + other)
            self.assertEqual(left, [DONE, DONE + ".fetch.txt", NAME, NAME + ".fetch.txt"])
            self.assertEqual(self.record(DONE + ".fetch.txt")["done_digests"], other)
            r = self.record()
            self.assertEqual((r["done"], r["done_digest_1"], r["done_text"]),
                             ("differs", other + ", none of the four", before + other + "\\n"))
            self.assertNotIn("done_digest_2", r)
            self.assertEqual((r["sha256"], r["bytes"].split()[0]), (hashlib.sha256(DATA).hexdigest(), str(len(DATA))))
            self.assertEqual((r["stream_md5"], r["stream_sha256"]),
                             (hashlib.md5(PLAIN).hexdigest(), hashlib.sha256(PLAIN).hexdigest()))

    def test_a_digest_of_none_of_the_four_deletes_a_download_that_does_not_decompress_whole(self):
        # The same size, with the CRC-32 or the length field of the gzip trailer changed; once alone,
        # once after the download's MD5, whose line the record of the stop keeps.
        for at, what in ((-8, "CRC-32"), (-4, "length")):
            broken = bytearray(DATA)
            broken[at] ^= 1
            with open(self.path("data"), "wb") as f:
                f.write(broken)
            md5 = hashlib.md5(broken).hexdigest()
            for other, before in ((hashlib.sha256(DATA + b"x").hexdigest(), None), ("f" * 64, md5)):
                stated = (before + " " if before else "") + other
                shutil.rmtree(self.out, ignore_errors=True)
                status, urls, left = self.fetch(stated.encode() + b"\n")
                self.assertEqual((status, urls), (1, [DONE, NAME + ".md5sum", NAME]), (what, stated))
                self.assertEqual(left, [DONE, DONE + ".fetch.txt", NAME + ".fetch-failed.txt"], (what, stated))
                failed = self.record(NAME + ".fetch-failed.txt")
                self.assertIn(f"states '{other}'", failed["stopped"])
                self.assertIn("does not decompress whole", failed["stopped"])
                self.assertEqual((failed["sha256"], failed["done_digests"]), (hashlib.sha256(broken).hexdigest(), stated))
                self.assertEqual((failed["stream_md5"], failed["stream_sha256"]),
                                 ("none: not a gzip stream", "none: not a gzip stream"))
                self.assertEqual(failed.get("done_digest_1"), before and before + ", the MD5 of the download")
                self.assertNotIn("done_digest_2", failed)

    def test_each_digest_is_recorded_with_what_it_equals(self):
        # Each pair puts a digest of the stream before one of the download in done_digests' order,
        # and one of the download before one of the stream.
        kinds = {hashlib.md5(DATA).hexdigest(): "the MD5 of the download",
                 hashlib.sha256(DATA).hexdigest(): "the SHA-256 of the download",
                 hashlib.md5(PLAIN).hexdigest(): "the MD5 of the decompressed stream",
                 hashlib.sha256(PLAIN).hexdigest(): "the SHA-256 of the decompressed stream",
                 hashlib.md5(PLAIN + b"x").hexdigest(): "none of the four"}
        orders = set()
        for pair, summary in (((hashlib.sha256(PLAIN), hashlib.sha256(DATA)), "match (decompressed stream)"),
                              ((hashlib.md5(DATA), hashlib.md5(PLAIN)), "match (decompressed stream)"),
                              ((hashlib.md5(DATA), hashlib.sha256(DATA)), "match"),
                              ((hashlib.sha256(DATA), hashlib.md5(PLAIN + b"x")), "differs"),
                              ((hashlib.sha256(PLAIN), hashlib.md5(PLAIN + b"x")), "differs")):
            digests = [h.hexdigest() for h in pair]
            shutil.rmtree(self.out, ignore_errors=True)
            status, _, left = self.fetch(" ".join(digests).encode() + b"\n")
            self.assertEqual((status, left), (0, [DONE, DONE + ".fetch.txt", NAME, NAME + ".fetch.txt"]), digests)
            r = self.record()
            listed = r["done_digests"].split()
            self.assertEqual(sorted(listed), sorted(digests))
            self.assertEqual([r[f"done_digest_{i}"] for i in (1, 2)], [f"{d}, {kinds[d]}" for d in listed])
            self.assertEqual(r["done"], summary, digests)
            if summary.startswith("match"):
                orders.add(tuple("stream" in kinds[d] for d in listed))
        self.assertEqual(orders, {(True, False), (False, True), (False, False)})

    def test_a_done_file_without_a_digest_is_recorded(self):
        # Neither words nor 40 hexadecimal digits are a digest, and an empty file states none.
        for text in (b"transfer complete 2025-11-28 " + hashlib.sha1(DATA).hexdigest().encode() + b"\n", b""):
            shutil.rmtree(self.out, ignore_errors=True)
            status, _, left = self.fetch(text)
            self.assertEqual((status, left), (0, [DONE, DONE + ".fetch.txt", NAME, NAME + ".fetch.txt"]), text)
            r = self.record()
            self.assertEqual((r["done"], r["done_digests"], r["done_bytes"]), ("no digest stated", "none", str(len(text))))
            self.assertNotIn("done_digest_1", r)

    def test_a_stated_digest_of_the_decompressed_stream_matches(self):
        # The .done file carries the name of the .txt, so its digest may be that of the stream.
        for digest in (hashlib.sha256(PLAIN).hexdigest(), hashlib.md5(PLAIN).hexdigest(),
                       hashlib.md5(PLAIN).hexdigest() + " " + hashlib.sha256(DATA).hexdigest()):
            shutil.rmtree(self.out, ignore_errors=True)
            status, urls, left = self.fetch(digest.encode() + b"\n")
            self.assertEqual((status, urls), (0, [DONE, NAME + ".md5sum", NAME]), digest)
            self.assertEqual(left, [DONE, DONE + ".fetch.txt", NAME, NAME + ".fetch.txt"])
            r = self.record()
            self.assertEqual((r["done"], r["stream_md5"], r["stream_sha256"]),
                             ("match (decompressed stream)", hashlib.md5(PLAIN).hexdigest(),
                              hashlib.sha256(PLAIN).hexdigest()))

    def test_a_download_that_does_not_decompress_has_no_stream_digests(self):
        junk = b"\x00" * len(DATA)
        with open(self.path("data"), "wb") as f:
            f.write(junk)
        status, _, left = self.fetch(hashlib.sha256(junk + b"x").hexdigest().encode())
        self.assertEqual((status, left), (1, [DONE, DONE + ".fetch.txt", NAME + ".fetch-failed.txt"]))
        failed = self.record(NAME + ".fetch-failed.txt")
        self.assertEqual((failed["stream_md5"], failed["stream_sha256"]),
                         ("none: not a gzip stream", "none: not a gzip stream"))

    def test_a_done_file_the_host_does_not_have_is_recorded_and_the_data_file_fetched(self):
        status, urls, left = self.fetch(b"", status="404")
        self.assertEqual((status, urls), (0, [DONE, NAME + ".md5sum", NAME]))
        self.assertEqual(left, [DONE + ".fetch.txt", NAME, NAME + ".fetch.txt"])
        r = self.record()
        self.assertEqual((r["done"], r["done_http_status"], "done_bytes" in r, r["sha256"]),
                         ("not available (HTTP 404)", "404", False, hashlib.sha256(DATA).hexdigest()))
        own = self.record(DONE + ".fetch.txt")
        self.assertEqual((own["http_status"], "done_bytes" in own), ("404", False))

    def test_another_answer_for_the_done_file_stops_before_the_data_file(self):
        # A redirect is not followed, and no answer but 404 is taken for a missing file.
        for answer in ("301", "302", "401", "403", "500", "000"):
            shutil.rmtree(self.out, ignore_errors=True)
            status, urls, left = self.fetch(b"", status=answer)
            self.assertEqual((status, urls, left), (1, [DONE], [NAME + ".fetch-failed.txt"]), answer)
            failed = self.record(NAME + ".fetch-failed.txt")
            self.assertEqual((failed["done_http_status"], failed["http_status"]), (answer, "not requested"))

    def test_a_done_request_that_curl_ended_with_an_error_stops_before_the_data_file(self):
        # 200 or 404, but the transfer failed or broke off (curl 18, 56): neither is an answer.
        for answer in ("200", "404"):
            for ended in ("18", "56"):
                shutil.rmtree(self.out, ignore_errors=True)
                status, urls, left = self.fetch(hashlib.sha256(DATA).hexdigest().encode(), status=answer, ended=ended)
                self.assertEqual((status, urls, left), (1, [DONE], [NAME + ".fetch-failed.txt"]), (answer, ended))
                failed = self.record(NAME + ".fetch-failed.txt")
                self.assertEqual(failed["done_http_status"], f"{answer}, curl ended with status {ended}")
                self.assertNotIn("done_bytes", failed)

    def test_after_a_fetch_that_stopped_without_a_done_file_nothing_is_requested(self):
        with open(self.path("data"), "wb") as f:
            f.write(DATA + b"x")
        status, urls, left = self.fetch(b"", status="404")
        self.assertEqual((status, urls), (1, [DONE, NAME + ".md5sum", NAME]))
        self.assertEqual(left, [DONE + ".fetch.txt", NAME + ".fetch-failed.txt"])
        failed = self.record(NAME + ".fetch-failed.txt")
        self.assertEqual(failed["done_http_status"], "404")
        self.assertNotIn("done_bytes", failed)
        status, urls, _ = self.fetch(b"", status="404")
        self.assertEqual((status, urls), (1, []))

    def test_a_second_fetch_requests_nothing(self):
        self.fetch(hashlib.sha256(DATA + b"x").hexdigest().encode())
        status, urls, _ = self.fetch(b"")
        self.assertEqual((status, urls), (1, []))

    def test_done_format_reads_the_done_file_of_another_day_and_no_data(self):
        other = "S120825-v50.txt.done"
        status, urls, left = self.fetch(b"abc\tdef\n\xff", tagged=False, mode=("done-format", other))
        self.assertEqual((status, urls, left), (0, [other], [other, other + ".fetch.txt"]))
        r = self.record(other + ".fetch.txt", self.path("development", "done-format"))
        self.assertEqual((r["http_status"], r["done_bytes"], r["done_digests"], r["done_text"]),
                         ("200", "9", "none", "abc\\tdef\\n?"))
        status, urls, _ = self.fetch(b"", tagged=False, mode=("done-format", other))
        self.assertEqual((status, urls), (1, []))

    def test_done_format_records_another_answer_than_200(self):
        other = "S120125-v50.txt.done"
        status, urls, left = self.fetch(b"", status="404", tagged=False, mode=("done-format", other))
        self.assertEqual((status, urls, left), (1, [other], [other + ".fetch.txt"]))
        r = self.record(other + ".fetch.txt", self.path("development", "done-format"))
        self.assertEqual((r["http_status"], "done_bytes" in r), ("404", False))

    def test_done_format_never_requests_the_held_out_files_done_file_or_another_name(self):
        for name, expected in ((DONE, 1), (NAME, 2), ("S120825-v50.txt.gz", 2), ("../" + DONE, 2), ("", 2)):
            status, urls, left = self.fetch(b"", mode=("done-format", name))
            self.assertEqual((status, urls, left), (expected, [], []), name)


STUB_CURL_SPEED = r"""#!/bin/bash
# Writes one byte, prints "$STUB_ANSWER" (status, bytes, seconds) and ends with $STUB_ENDED;
# appends its arguments to $STUB_LOG.
echo "$*" >> "$STUB_LOG"
while [ $# -gt 1 ]; do
  [ "$1" != --output ] || printf x > "$2"
  shift
done
printf '%s' "$STUB_ANSWER"
exit "${STUB_ENDED:-0}"
"""


class FetchSpeed(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        os.makedirs(self.path("bin"))
        with open(self.path("bin", "curl"), "w") as f:
            f.write(STUB_CURL_SPEED)
        os.chmod(self.path("bin", "curl"), 0o755)

    def tearDown(self):
        self.dir.cleanup()

    def path(self, *parts):
        return os.path.join(self.dir.name, *parts)

    def speed(self, answer, *args, ended="0"):
        """Runs the script; returns its exit status, its record and the calls of curl."""
        env = dict(os.environ, PATH=self.path("bin") + os.pathsep + os.environ["PATH"],
                   ITCH_DATA=self.path("development"), STUB_LOG=self.path("log"), STUB_ANSWER=answer,
                   STUB_ENDED=ended)
        r = subprocess.run(["bash", os.path.join(REPO, "scripts", "fetch.sh"), "speed", *args],
                           env=env, capture_output=True, text=True, check=False)
        record, calls = {}, []
        out = self.path("development", "speed")
        if os.path.isdir(out):
            self.assertEqual(os.listdir(out), ["speed.fetch.txt"])
            with open(os.path.join(out, "speed.fetch.txt")) as f:
                record = dict(line.rstrip("\n").split(": ", 1) for line in f)
            shutil.rmtree(out)
        if os.path.exists(self.path("log")):
            with open(self.path("log")) as f:
                calls = f.read().splitlines()
            os.remove(self.path("log"))
        return r.returncode, record, calls

    def test_one_ranged_request_of_the_development_file_and_no_byte_kept(self):
        status, record, calls = self.speed("206 33554432 1.500000")
        self.assertEqual((status, len(calls)), (0, 1))
        self.assertIn("--range 0-33554431 --max-time 30 ", calls[0])
        self.assertTrue(calls[0].endswith("/ITCH/Nasdaq%20BX%20ITCH/20191230.BX_ITCH_50.gz"), calls[0])
        self.assertEqual((record["http_status"], record["bytes"], record["bytes_per_second"]),
                         ("206", "33554432", "22369621"))
        self.assertNotIn("fits", record)

    def test_bytes_that_arrive_in_time_fit(self):
        # The files of job w1 at the rate of the pod of 2026-12-05, 4,636,480,714 bytes in 190 s.
        status, record, _ = self.speed("206 33554432 1.375", "3914574096", "8900")
        self.assertEqual(status, 0)
        self.assertEqual((record["measured"], record["downloads_seconds"], record["seconds_left"], record["fits"]),
                         ("yes", "161", "8900", "yes"))

    def test_bytes_that_would_arrive_after_the_seconds_left_do_not_fit(self):
        # The rate of pod p1 on 2026-12-12: curl ended at its 30 s (status 28) with 3,028,000 bytes.
        status, record, _ = self.speed("206 3028000 30.000312", "3914574096", "8900", ended="28")
        self.assertEqual(status, 3)
        self.assertEqual((record["curl_status"], record["bytes_per_second"], record["downloads_seconds"],
                          record["fits"]), ("28", "100932", "38785", "no"))
        # The last second that fits, and the first that does not: the request's 30.000312 s count
        # as 31 against the seconds left.
        records = {}
        for left, fits, expected in (("38816", "yes", 0), ("38815", "no", 3)):
            status, records[left], _ = self.speed("206 3028000 30.000312", "3914574096", left, ended="28")
            self.assertEqual((status, records[left]["fits"]), (expected, fits), left)
        for left, record in records.items():
            self.assertEqual(record["seconds_left_after_measuring"], str(int(left) - 31))

    def test_the_seconds_of_the_measurement_are_not_left_for_the_downloads(self):
        # 3,028,000 bytes in 30 s, 100,933 bytes per second: 38,784 s for the files of job w1. As
        # many seconds left when the step began do not fit, since the request took 30 of them.
        for left, fits, expected in (("38784", "no", 3), ("38813", "no", 3), ("38814", "yes", 0)):
            status, record, _ = self.speed("206 3028000 30.0", "3914574096", left, ended="28")
            self.assertEqual((status, record["downloads_seconds"], record["seconds_left"], record["fits"]),
                             (expected, "38784", left, fits), left)
            self.assertEqual(record["seconds_left_after_measuring"], str(int(left) - 30))

    def test_without_seconds_the_time_is_recorded_and_nothing_judged(self):
        status, record, _ = self.speed("206 33554432 2.0", "390561039")
        self.assertEqual((status, record["downloads_seconds"], record["fits"]), (0, "24", "not asked"))

    def not_measured(self, answer, ended, why):
        status, record, calls = self.speed(answer, "390561039", "9000", ended=ended)
        self.assertEqual((status, len(calls)), (1, 1), answer)
        self.assertIn(record["bytes_per_second"], ("none", "0"), answer)
        self.assertEqual(record["measured"], "no, " + why, answer)
        self.assertNotIn("fits", record)
        self.assertNotIn("downloads_seconds", record)

    def test_no_rate_is_measured_from_another_answer_or_from_no_bytes(self):
        for answer, ended, why in (("404 9 0.2", "0", "the answer was HTTP 404"),
                                   ("302 0 0.1", "0", "the answer was HTTP 302"),
                                   ("206 0 30.0", "28", "less than one byte per second"),
                                   ("206 20 30.0", "28", "less than one byte per second"),
                                   ("000 0 30.0", "28", "the answer was HTTP 000"),
                                   ("", "6", "curl ended with status 6, neither whole nor at its 30 s")):
            self.not_measured(answer, ended, why)

    def test_a_connection_that_breaks_measures_nothing(self):
        # The server promised 32 MiB, sent 1 MiB and closed (curl 18); the transfer failed (curl 56).
        for answer, ended in (("206 1048576 0.002171", "18"), ("206 1048576 0.5", "56"), ("200 5000000 1.0", "18")):
            self.not_measured(answer, ended, f"curl ended with status {ended}, neither whole nor at its 30 s")

    def test_a_short_piece_as_the_whole_answer_measures_nothing(self):
        # A 206 whose whole answer is 1,000 bytes, and one byte fewer than was asked for.
        self.not_measured("206 1000 0.01", "0", "the answer ended after 1000 of 33554432 bytes")
        self.not_measured("206 33554431 1.0", "0", "the answer ended after 33554431 of 33554432 bytes")

    def test_a_small_page_with_status_200_measures_nothing(self):
        self.not_measured("200 5000 0.01", "0", "the answer ended after 5000 of 33554432 bytes")
        self.not_measured("200 1000 0.000000", "0", "the answer ended after 1000 of 33554432 bytes")

    def test_the_whole_file_from_a_server_that_ignores_the_range_measures(self):
        status, record, _ = self.speed("200 390561039 16.0", "3914574096", "8900")
        self.assertEqual((status, record["measured"], record["bytes_per_second"], record["downloads_seconds"],
                          record["fits"]), (0, "yes", "24410064", "161", "yes"))

    def test_bytes_that_stopped_coming_are_measured_over_the_30_s(self):
        # 1 MiB came and then nothing until curl's limit (status 28): a rate, and too slow a one.
        status, record, _ = self.speed("206 1048576 30.0002", "390561039", "9000", ended="28")
        self.assertEqual((status, record["measured"], record["bytes_per_second"], record["downloads_seconds"],
                          record["fits"]), (3, "yes", "34952", "11175", "no"))

    def test_a_second_measurement_and_other_arguments_are_refused(self):
        for args in (("x",), ("0",), ("", "10"), ("10", "-1"), ("10", "10", "10")):
            status, record, calls = self.speed("206 1 1", *args)
            self.assertEqual((status, record, calls), (2, {}, []), args)
        os.makedirs(self.path("development", "speed"))
        with open(self.path("development", "speed", "speed.fetch.txt"), "w") as f:
            f.write("file: x\n")
        status, _, calls = self.speed("206 1 1")
        self.assertEqual((status, calls), (1, []))


class MartinobdlHeldOutV3(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.repo = os.path.join(self.dir.name, "repo")
        for part in (("scripts", "martinobdl.sh"), ("include", "itchl3", "guard.hpp")):
            os.makedirs(os.path.join(self.repo, *part[:-1]))
            shutil.copy(os.path.join(REPO, *part), os.path.join(self.repo, *part))
        self.git("init", "--quiet")
        self.git("add", ".")
        self.git("-c", "user.name=test", "-c", "user.email=test@example.invalid",
                 "-c", "commit.gpgsign=false", "commit", "--quiet", "-m", "scripts")
        self.git("tag", "protocol-freeze")
        self.git("tag", "protocol-v2")
        self.data = os.path.join(self.dir.name, "data")
        os.makedirs(self.data)
        self.log = os.path.join(self.repo, "bench-results", "held-out-v3", "runs.jsonl")

    def tearDown(self):
        self.dir.cleanup()

    def git(self, *args):
        subprocess.run(["git", "-C", self.repo, *args], check=True, capture_output=True)

    def run_script(self, name, *flags):
        """With `false` for both binaries: nothing is read, each run ends with status 1."""
        path = os.path.join(self.data, name)
        with open(path, "wb") as f:
            f.write(DATA)
        return subprocess.run(
            ["bash", os.path.join(self.repo, "scripts", "martinobdl.sh"), *flags, "false", "false",
             path, os.path.join(self.data, "out"), "SYM"], capture_output=True, text=True, check=False)

    def test_the_file_of_20251128_needs_the_tag_protocol_v3(self):
        r = self.run_script(NAME, "--drop-o")
        self.assertEqual(r.returncode, 3)
        self.assertIn("lacks the tag protocol-v3", r.stderr)
        self.assertFalse(os.path.exists(os.path.join(self.data, "out")))
        self.assertFalse(os.path.exists(os.path.join(self.repo, "bench-results")))

    def test_with_the_tag_its_runs_go_to_the_run_log_of_v3(self):
        self.git("tag", "protocol-v3")
        r = self.run_script(NAME, "--drop-o")
        self.assertEqual(r.returncode, 1)  # `false` stands for the binaries
        with open(self.log) as f:
            start, end = (json.loads(line) for line in f)
        self.assertEqual(start["command"][:2], ["scripts/martinobdl.sh", "--drop-o"])
        self.assertEqual([os.path.basename(o["path"]) for o in end["outputs"]],
                         ["martinobdl-runs.jsonl", "inflate-drop.json", "raw.itch_SYM_book_5.csv",
                          "raw.itch_SYM_message.csv"])
        self.assertEqual(os.listdir(os.path.join(self.repo, "bench-results")), ["held-out-v3"])

    def test_the_run_log_of_v3_alone_leaves_the_tree_clean(self):
        self.git("tag", "protocol-v3")
        self.assertEqual(self.run_script(NAME, "--drop-o").returncode, 1)
        self.assertEqual(self.run_script(NAME, "--drop-o").returncode, 1)  # the log is there now
        with open(self.log) as f:
            self.assertEqual([json.loads(line)["event"] for line in f], ["start", "end"] * 2)
        with open(os.path.join(os.path.dirname(self.log), "other.jsonl"), "w") as f:
            f.write("{}\n")
        r = self.run_script(NAME, "--drop-o")
        self.assertEqual(r.returncode, 3)
        self.assertIn("is dirty", r.stderr)

    def test_another_file_is_not_logged(self):
        r = self.run_script("other.gz")
        self.assertEqual(r.returncode, 1)
        self.assertFalse(os.path.exists(os.path.join(self.repo, "bench-results")))
        with open(os.path.join(self.data, "out", "martinobdl-runs.jsonl")) as f:
            self.assertEqual(json.loads(f.read())["processed"], None)


if __name__ == "__main__":
    unittest.main()
