"""The scripts of a rented pod (PROTOCOL.md version 3, section 10): container/logpack.py's lines
through a log that loses or changes them, container/pod_start.sh against stubs of `runpodctl` and
`curl` with a job of two lines, and container/run_v3.sh's jobs printed (DRY_RUN) and job h run on
tools/synth_o.py's day, in a repository of its own (under another name than the held-out file's:
no build without the tag protocol-v3 reads a file of that name). The last needs the built
references, as tools/test_drop_o.py:
  ITCHL3=build/portable/itchl3 ITCHL3_REFERENCES=DIR python3 -m unittest discover -s tools"""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOGPACK = os.path.join(REPO, "container", "logpack.py")
ITCHL3 = os.environ.get("ITCHL3")
REFERENCES = os.environ.get("ITCHL3_REFERENCES")
KEY = "k9-not-a-real-key-4421"

STUB_RUNPODCTL = """#!/bin/bash
echo "runpodctl $*" >> "$STUB_LOG"
"""
STUB_CURL = """#!/bin/bash
# Records its arguments and its standard input apart, answers 200.
echo "curl $*" >> "$STUB_LOG"
cat > "$STUB_LOG.stdin"
printf 200
"""
STUB_JOB = """#!/bin/bash
# Stands in for container/run_v3.sh: one step line, one record, the result line.
echo "$1: step line" >&3
echo "output of the job"
sleep "${STUB_SLEEP:-0}"
mkdir -p "$WORK/out/records/runs"
echo '{"job": "'"$1"'"}' > "$WORK/out/records/result.json"
echo run > "$WORK/out/records/runs/r00.json"
echo "itch-l3 pod $1: ${STUB_RESULT:-done}" > "$WORK/result.txt"
[ "${STUB_RESULT:-done}" = done ]
"""


def run(command, env=None, **kwargs):
    return subprocess.run(command, check=False, capture_output=True, text=True, env=env, **kwargs)


class Dir(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()

    def tearDown(self):
        self.dir.cleanup()

    def path(self, *parts):
        return os.path.join(self.dir.name, *parts)

    def write(self, name, content, mode=None):
        path = self.path(name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb" if isinstance(content, bytes) else "w") as f:
            f.write(content)
        if mode:
            os.chmod(path, mode)
        return path

    def logpack(self, *args, env=None):
        return run([sys.executable, "-I", LOGPACK, *args], env=env)

    def files(self, root):
        found = {}
        for base, _, names in os.walk(root):
            for name in names:
                with open(os.path.join(base, name), "rb") as f:
                    found[os.path.relpath(os.path.join(base, name), root)] = f.read()
        return found


class LogPack(Dir):
    def setUp(self):
        super().setUp()
        self.write("root/a/check.json", '{"messages": 1}\n')
        self.write("root/a/steps.txt", "step\n" * 400)
        self.write("root/a/runs/r00.json", '{"round": 0}\n')
        self.write("root/a/runs.jsonl", "{}\n" * (25 << 10))  # 75 KiB, under the levels' limit
        self.write("root/a/large.json", "x" * ((1 << 20) + 1))

    def emit(self, level):
        packed = self.logpack("pack", self.path("root"), self.path(level + ".tar.xz"), "--level", level)
        self.assertEqual(packed.returncode, 0, packed.stderr)
        return self.logpack("emit", self.path(level + ".tar.xz"), "--name", "t", "--width", "64").stdout.splitlines()

    def unpack(self, lines, out="out"):
        return self.logpack("unpack", self.write("log.txt", "\n".join(lines) + "\n"), self.path(out), "--name", "t")

    def test_each_level_carries_its_files_and_the_manifest_lists_all(self):
        want = {"core": {"a/check.json", "a/steps.txt", "a/runs.jsonl"}}
        want["full"] = want["core"] | {"a/runs/r00.json"}
        want["all"] = want["full"] | {"a/large.json"}
        for level, names in want.items():
            got = self.unpack(self.emit(level), level)
            self.assertEqual(got.returncode, 0, got.stderr)
            files = self.files(self.path(level))
            self.assertEqual(set(files), names | {"MANIFEST.txt"})
            self.assertEqual(len(files["MANIFEST.txt"].splitlines()), 5)
            for name in names:
                self.assertEqual(files[name], self.files(self.path("root"))[name])

    def test_lines_behind_a_prefix_and_printed_twice_are_read(self):
        lines = ["2026-01-01T00:00:00Z pod | " + line for line in self.emit("full")]
        self.assertEqual(self.unpack(["noise"] + lines + lines).returncode, 0)

    def test_a_missing_line_is_named_and_nothing_is_extracted(self):
        lines = self.emit("full")
        got = self.unpack(lines[:3] + lines[4:])
        self.assertEqual(got.returncode, 1)
        self.assertIn("1 of", got.stderr)
        self.assertIn("missing or fail their check: 3", got.stderr)
        self.assertFalse(os.path.exists(self.path("out")))

    def test_a_changed_character_is_named(self):
        lines = self.emit("full")
        head, text = lines[2].rsplit(" ", 1)
        lines[2] = head + " " + ("B" if text[0] == "A" else "A") + text[1:]
        got = self.unpack(lines)
        self.assertEqual(got.returncode, 1)
        self.assertIn("(failing: 2)", got.stderr)

    def test_a_line_passing_its_check_from_another_pack_is_refused_by_the_whole(self):
        lines = self.emit("full")
        self.write("root/a/check.json", '{"messages": 2}\n')
        other = self.emit("full")
        if len(other) == len(lines):
            got = self.unpack([lines[0], other[1]] + lines[2:])
            self.assertEqual(got.returncode, 1)
            self.assertIn("BEGIN says", got.stderr)

    def test_data_other_names_and_credentials_are_refused(self):
        for name, content in (("root/a/day.json", b"\x1f\x8b\x08rest"), ("root/a/rows.csv", "1,2\n"),
                              ("root/a/env.txt", f"key {KEY}\n")):
            path = self.write(name, content)
            got = self.logpack("pack", self.path("root"), self.path("p.tar.xz"),
                               env={**os.environ, "SOME_API_KEY": KEY})
            self.assertEqual(got.returncode, 1, name)
            self.assertNotIn(KEY, got.stderr)
            os.remove(path)

    def test_check_reads_bytes_that_are_no_pack(self):
        self.write("noise.bin", os.urandom(5000))
        lines = self.logpack("emit", self.path("noise.bin"), "--name", "t").stdout
        got = self.logpack("check", self.write("log.txt", lines), "--name", "t")
        self.assertEqual(got.returncode, 0, got.stderr)
        self.assertIn("t: 5000 bytes", got.stdout)
        self.assertEqual(self.logpack("check", self.write("log.txt", lines[:-400])).returncode, 1)


class PodStart(Dir):
    """pod_start.sh with a repository that holds the stub job, cloned by a rewritten https URL."""

    def setUp(self):
        super().setUp()
        self.write("repo/container/run_v3.sh", STUB_JOB)
        shutil.copy(LOGPACK, self.path("repo", "container"))
        git = ["git", "-C", self.path("repo"), "-c", "user.name=test", "-c", "user.email=test@example.invalid",
               "-c", "commit.gpgsign=false"]
        for args in (["init", "--quiet"], ["add", "."], ["commit", "--quiet", "-m", "job"]):
            subprocess.run(git + args, check=True)
        self.commit = run(git + ["rev-parse", "HEAD"]).stdout.strip()
        self.write("bin/runpodctl", STUB_RUNPODCTL, 0o755)
        self.write("bin/curl", STUB_CURL, 0o755)
        self.env = {
            **os.environ, "PATH": self.path("bin") + os.pathsep + os.environ["PATH"],
            "WORK": self.path("work"), "STUB_LOG": self.path("stops.txt"),
            "REPO_URL": "https://example.invalid/itch-l3", "COMMIT": self.commit, "JOB": "p1", "POD": "2",
            "HARD_LIMIT_S": "600", "WINDOW_S": "2", "BEAT_S": "1", "STOP_GAP_S": "0", "NO_SLEEP_AT_END": "1",
            "RUNPOD_POD_ID": "pod123", "RUNPOD_API_KEY": KEY,
            "GIT_CONFIG_COUNT": "1", "GIT_CONFIG_KEY_0": f"url.file://{self.path('repo')}.insteadOf",
            "GIT_CONFIG_VALUE_0": "https://example.invalid/itch-l3",
        }

    def start(self, **env):
        return run(["bash", os.path.join(REPO, "container", "pod_start.sh")], env={**self.env, **env}, timeout=120)

    def stops(self):
        with open(self.path("stops.txt")) as f:
            return f.read().splitlines()

    def records(self, log, name, out):
        got = self.logpack("unpack", self.write("log.txt", log), self.path(out), "--name", name)
        self.assertEqual(got.returncode, 0, got.stderr)
        return self.files(self.path(out))

    def test_job_records_window_and_the_three_stops_in_order(self):
        got = self.start()
        self.assertEqual(got.returncode, 0, got.stderr)
        for text in (f"clone at {self.commit}", "p1: step line", "job ended with status 0",
                     "result: itch-l3 pod p1: done", "stopping: the reading window of 2 s ended",
                     "stop 3 of 3, POST to the pod API: HTTP 200"):
            self.assertIn(text, got.stdout)
        self.assertNotIn("output of the job", got.stdout)
        self.assertEqual(set(self.records(got.stdout, "p1-2-full", "full")),
                         {"MANIFEST.txt", "records/result.json", "records/runs/r00.json"})
        self.assertEqual(set(self.records(got.stdout, "p1-2-core", "core")), {"MANIFEST.txt", "records/result.json"})
        stops = self.stops()
        self.assertEqual(stops[:2], ["runpodctl pod stop pod123", "runpodctl stop pod pod123"])
        self.assertIn("https://api.runpod.io/v2/pods/pod123/action", stops[2])
        with open(self.path("stops.txt.stdin")) as f:
            self.assertIn(f"Bearer {KEY}", f.read())
        self.assertNotIn(KEY, got.stdout + got.stderr + "\n".join(stops))

    def test_a_failed_job_prints_its_last_lines_and_still_stops(self):
        got = self.start(STUB_RESULT="stopped at build: no compiler")
        self.assertIn("job ended with status 1", got.stdout)
        self.assertIn("result: itch-l3 pod p1: stopped at build: no compiler", got.stdout)
        files = self.records(got.stdout, "p1-2-core", "core")
        self.assertIn(b"output of the job", files["diagnostic/run-log-tail.txt"])
        self.assertEqual(len(self.stops()), 3)

    def test_a_second_start_runs_no_job_and_prints_the_first_ones_records(self):
        self.start()
        os.remove(self.path("stops.txt"))
        got = self.start()
        self.assertIn("it is not run again", got.stdout)
        self.assertNotIn("p1: step line", got.stdout)
        self.assertIn("records/result.json", self.records(got.stdout, "p1-2-core", "again"))
        self.assertEqual(len(self.stops()), 3)

    def test_the_hard_limit_stops_a_job_that_still_runs(self):
        got = self.start(HARD_LIMIT_S="1", STUB_SLEEP="4", WINDOW_S="0")
        limit, ended = (got.stdout.index(text) for text in ("stopping: the hard limit of 1 s", "job ended"))
        self.assertLess(limit, ended)

    def test_without_a_commit_nothing_is_cloned_and_the_pod_stops(self):
        got = self.start(COMMIT="main")
        self.assertIn("COMMIT is not 40 hexadecimal digits", got.stdout)
        self.assertIn("no records to print", got.stdout)
        self.assertFalse(os.path.exists(self.path("work", "itch-l3")))
        self.assertEqual(len(self.stops()), 3)

    def test_the_channel_test_prints_that_many_bytes(self):
        got = self.start(CHANNEL_TEST_BYTES="3000")
        checked = self.logpack("check", self.write("log.txt", got.stdout), "--name", "channel-test")
        self.assertIn("channel-test: 3000 bytes", checked.stdout)


class RunV3(Dir):
    def job(self, job, **env):
        return run(["bash", os.path.join(REPO, "container", "run_v3.sh"), job],
                   env={**os.environ, "WORK": self.path("work"), **env})

    def test_every_job_prints_its_commands(self):
        want = {
            "p1": ["scripts/references.sh", "scripts/fetch.sh development", "--index paged --index-pages 1048576",
                   "scripts/martinobdl.sh --drop-o", "R-a and R-b are met with 2029579 rows"],
            "w1": ["v3-explain/code/build.sh", "scripts/fetch.sh final", "262674 index pages", "explain.py run",
                   "--seed 7"],
            "h": ["python3.12-venv", "scripts/fetch.sh held-out-v3", "--index paged --index-pages 1048576",
                  "check.core.json", "scripts/martinobdl.sh --drop-o"],
            "w2": ["cmake --preset portable", "scripts/fetch.sh held-out-v3", "ITCHL3_SEED=7",
                   "scripts/bench_slot.sh v3"],
        }
        for job, texts in want.items():
            got = self.job(job, DRY_RUN="1", POD="2", SEED="7")
            self.assertEqual(got.returncode, 0, got.stdout + got.stderr)
            for text in texts:
                self.assertIn(text, got.stdout, job)
            self.assertIn(f"itch-l3 pod {job}: done", got.stdout.splitlines()[-1])
            if job in ("w1", "w2"):
                self.assertNotIn("scripts/references.sh", got.stdout)
        self.assertFalse(os.path.exists(self.path("work")))

    def test_a_job_with_rounds_needs_its_pod_and_seed(self):
        for env in ({"SEED": "7"}, {"POD": "4", "SEED": "7"}, {"POD": "1"}, {"POD": "1", "SEED": "x"}):
            clean = {k: v for k, v in os.environ.items() if k not in ("POD", "SEED")}
            got = run(["bash", os.path.join(REPO, "container", "run_v3.sh"), "w2"],
                      env={**clean, "WORK": self.path("work"), "DRY_RUN": "1", **env})
            self.assertEqual(got.returncode, 2, env)
        self.assertEqual(self.job("p2", DRY_RUN="1").returncode, 2)

    @unittest.skipUnless(ITCHL3 and REFERENCES, "set ITCHL3 and ITCHL3_REFERENCES")
    def test_job_h_on_a_day_with_frames_of_type_o(self):
        repo = self.path("repo")
        for name in ("container", "include", "scripts", "tools"):
            shutil.copytree(os.path.join(REPO, name), os.path.join(repo, name),
                            ignore=shutil.ignore_patterns("__pycache__"))
        os.makedirs(os.path.join(repo, "build"))
        os.symlink(os.path.dirname(os.path.abspath(ITCHL3)), os.path.join(repo, "build", "native"))
        self.write("repo/.gitignore", "build/\n")
        git = ["git", "-C", repo, "-c", "user.name=test", "-c", "user.email=test@example.invalid",
               "-c", "commit.gpgsign=false"]
        for args in (["init", "--quiet"], ["add", "."], ["commit", "--quiet", "-m", "tree"],
                     ["tag", "protocol-freeze"], ["tag", "protocol-v2"]):
            subprocess.run(git + args, check=True)
        day = self.path("synth.NASDAQ_ITCH50.gz")
        subprocess.run([sys.executable, os.path.join(REPO, "tools", "synth_o.py"), day], check=True)
        env = {**os.environ, "WORK": self.path("work"), "TEST_FILE": day, "REFS": os.path.abspath(REFERENCES)}
        got = run(["bash", os.path.join(repo, "container", "run_v3.sh"), "h"], env=env)
        self.assertEqual(got.returncode, 0, got.stdout[-3000:] + got.stderr[-3000:])
        with open(self.path("work", "result.txt")) as f:
            self.assertTrue(f.read().startswith("itch-l3 pod h: done"))
        out = self.path("work", "out", "bench-results", "held-out-v3")

        def load(*parts):
            with open(os.path.join(out, *parts)) as f:
                return json.load(f)

        self.assertEqual(load("i1.json")["i1"], "met")
        summary = load("rb", "summary.json")
        self.assertEqual((summary["r_b"], summary["r_a"]["status"]), ("met", "met"))
        self.assertGreater(load("rb", "inflate-drop.json")["dropped_o"], 0)
        self.assertEqual(load("check.core.json")["messages"], load("check.json")["messages"])
        with open(os.path.join(out, "rb", "rows.txt")) as f:
            rows = f.read()
        for name in ("ours/", "martinobdl/raw.itch", "meatpy/"):
            self.assertIn(name, rows)
        self.assertFalse(os.path.exists(self.path("work", "rows")))
        # What the job left is a pack of records: no data, no rows.
        packed = self.logpack("pack", self.path("work", "out"), self.path("p.tar.xz"), "--level", "all")
        self.assertEqual(packed.returncode, 0, packed.stderr)
        again = run(["bash", os.path.join(repo, "container", "run_v3.sh"), "h"], env=env)
        self.assertEqual(again.returncode, 1)
        self.assertIn("a job is not run twice", again.stderr)


if __name__ == "__main__":
    unittest.main()
