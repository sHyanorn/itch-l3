"""The scripts of a rented pod (PROTOCOL.md version 3, section 10): container/logpack.py's lines
through a log that loses or changes them, container/pod_start.sh against stubs of `runpodctl` and
`curl` with a job of two lines, and container/run_v3.sh's jobs printed (DRY_RUN), job h up to its
step speed with a stand-in build, and job h run on tools/synth_o.py's day, in a repository of its
own (under another name than the held-out file's: no build without the tag protocol-v3 reads a
file of that name). The last needs the built references, as tools/test_drop_o.py:
  ITCHL3=build/portable/itchl3 ITCHL3_REFERENCES=DIR python3 -m unittest discover -s tools"""

import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOGPACK = os.path.join(REPO, "container", "logpack.py")
ITCHL3 = os.environ.get("ITCHL3")
REFERENCES = os.environ.get("ITCHL3_REFERENCES")
KEY = "k9-not-a-real-key-4421"
NOW = 1765000000  # what the stub of `date` prints for +%s

STUB_RUNPODCTL = """#!/bin/bash
echo "runpodctl $*" >> "$STUB_LOG"
"""
STUB_CURL = """#!/bin/bash
# Records its arguments and its standard input apart, answers 200.
echo "curl $*" >> "$STUB_LOG"
cat > "$STUB_LOG.stdin"
printf 200
"""
# A job that applies container/proc_scan.py's rule to the processes of the pod's start: those
# whose arguments hold the text of container/pod_start.sh.
STUB_SCAN_JOB = """#!/bin/bash
mkdir -p "$WORK/out/records"
python3 -I "$(dirname "$0")/scan_start.py" "$(dirname "$0")" > "$WORK/out/records/scan.json"
echo "itch-l3 pod $1: done" > "$WORK/result.txt"
"""
SCAN_START = """import json, os, sys
sys.path.insert(0, sys.argv[1])
import proc_scan
with open(os.path.join(sys.argv[1], "pod_start.sh")) as f:
    text = f.read()
start = {pid: a for pid, a in proc_scan.arguments().items() if text.strip() in a}
print(json.dumps({"processes": len(start),
                  "found": len(proc_scan.findings(start, env={})[0]),
                  "found_with_the_text_left_out": proc_scan.findings(start, [text], env={})}))
"""
STUB_JOB = """#!/bin/bash
# Stands in for container/run_v3.sh: one step line, one record, the result line.
echo "$1: step line" >&3
echo "output of the job"
sleep "${STUB_SLEEP:-0}"
mkdir -p "$WORK/out/records/runs"
echo '{"job": "'"$1"'", "limit": "'"$HARD_LIMIT_S"'", "begin": "'"$POD_BEGIN_S"'"}' > "$WORK/out/records/result.json"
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

    def test_a_file_over_8_mib_is_in_no_pack_and_keeps_its_line_of_the_manifest(self):
        big = self.write("root/a/check-big.json", b"{" + b" " * (8 << 20) + b"}")
        with open(big, "rb") as f:
            line = f"{hashlib.sha256(f.read()).hexdigest()}  a/check-big.json  {(8 << 20) + 2}"
        for level in ("core", "full", "all"):
            packed = self.logpack("pack", self.path("root"), self.path(level + ".tar.xz"), "--level", level)
            self.assertEqual(packed.returncode, 0, packed.stderr)
            self.assertIn("larger than 8 MiB, in the manifest only: a/check-big.json", packed.stdout)
            got = self.unpack(self.emit(level), level)
            self.assertEqual(got.returncode, 0, got.stderr)
            files = self.files(self.path(level))
            self.assertNotIn("a/check-big.json", files)
            self.assertIn(line, files["MANIFEST.txt"].decode().splitlines())
        # Its name is still held to the rule: what is no record is refused, whatever its size.
        os.rename(big, self.path("root/a/day.bin"))
        self.assertEqual(self.logpack("pack", self.path("root"), self.path("p.tar.xz")).returncode, 1)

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
        self.git = ["git", "-C", self.path("repo"), "-c", "user.name=test", "-c", "user.email=test@example.invalid",
                    "-c", "commit.gpgsign=false"]
        for args in (["init", "--quiet"], ["add", "."], ["commit", "--quiet", "-m", "job"]):
            subprocess.run(self.git + args, check=True)
        self.commit = run(self.git + ["rev-parse", "HEAD"]).stdout.strip()
        self.write("bin/runpodctl", STUB_RUNPODCTL, 0o755)
        self.write("bin/curl", STUB_CURL, 0o755)
        self.env = {
            **os.environ, "PATH": self.path("bin") + os.pathsep + os.environ["PATH"],
            "WORK": self.path("work"), "STUB_LOG": self.path("stops.txt"),
            "REPO_URL": "https://example.invalid/itch-l3", "COMMIT": self.commit, "JOB": "p1", "POD": "2",
            "HARD_LIMIT_S": "600", "WINDOW_S": "2", "BEAT_S": "1", "STOP_GAP_S": "0", "STOP_AGAIN_S": "1",
            "NO_SLEEP_AT_END": "1",
            "RUNPOD_POD_ID": "pod123", "RUNPOD_API_KEY": KEY,
            "GIT_CONFIG_COUNT": "1", "GIT_CONFIG_KEY_0": f"url.file://{self.path('repo')}.insteadOf",
            "GIT_CONFIG_VALUE_0": "https://example.invalid/itch-l3",
        }

    def start(self, **env):
        """As a pod is started: `bash -c` with the file's whole text as its argument."""
        with open(os.path.join(REPO, "container", "pod_start.sh")) as f:
            return run(["bash", "-c", f.read()], env={**self.env, **env}, timeout=120)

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
        before = int(time.time())
        records = self.records(got.stdout, "p1-2-full", "full")
        self.assertEqual(set(records), {"MANIFEST.txt", "records/result.json", "records/runs/r00.json"})
        # The job is given the hard limit and the second the pod started, for its step speed.
        given = json.loads(records["records/result.json"])
        self.assertEqual(given["limit"], "600")
        self.assertTrue(before - 120 <= int(given["begin"]) <= before, given)
        self.assertEqual(set(self.records(got.stdout, "p1-2-core", "core")), {"MANIFEST.txt", "records/result.json"})
        stops = self.stops()
        self.assertEqual(stops[:2], ["runpodctl pod stop pod123", "runpodctl stop pod pod123"])
        self.assertIn("-X POST", stops[2])
        self.assertTrue(stops[2].endswith(' -d {"action":"stop"} https://api.runpod.io/v2/pods/pod123/action'))
        with open(self.path("stops.txt.stdin")) as f:
            self.assertIn(f"Bearer {KEY}", f.read())
        self.assertNotIn(KEY, got.stdout + got.stderr + "\n".join(stops))

    def test_an_image_without_curl_runs_no_job_and_says_so(self):
        """PROTOCOL.md version 3, section 10.1 names an image that holds curl."""
        tools = self.path("tools")
        os.makedirs(tools)
        for d in os.environ["PATH"].split(os.pathsep):
            for name in os.listdir(d) if os.path.isdir(d) else []:
                if name != "curl" and not os.path.lexists(os.path.join(tools, name)):
                    os.symlink(os.path.join(d, name), os.path.join(tools, name))
        os.remove(self.path("bin", "curl"))
        got = self.start(PATH=self.path("bin") + os.pathsep + tools)
        self.assertEqual(got.returncode, 0, got.stderr)
        self.assertIn("this image has no curl; the job is not run", got.stdout)
        self.assertIn("job ended with status 1", got.stdout)
        self.assertNotIn("clone at", got.stdout)
        self.assertFalse(os.path.exists(self.path("work", "itch-l3")))

    def test_started_as_a_pod_is_the_scan_passes_only_with_the_public_text_left_out(self):
        self.write("repo/container/run_v3.sh", STUB_SCAN_JOB)
        self.write("repo/container/scan_start.py", SCAN_START)
        for name in ("proc_scan.py", "pod_start.sh"):
            shutil.copy(os.path.join(REPO, "container", name), self.path("repo", "container"))
        subprocess.run(self.git + ["add", "."], check=True)
        subprocess.run(self.git + ["commit", "--quiet", "-m", "scan"], check=True)
        got = self.start(COMMIT=run(self.git + ["rev-parse", "HEAD"]).stdout.strip())
        self.assertIn("job ended with status 0", got.stdout)
        with open(self.path("work", "out", "records", "scan.json")) as f:
            scan = json.load(f)
        # The command's shell and the timer's: both carry the text, which names the key's variable.
        self.assertGreaterEqual(scan["processes"], 2)
        self.assertEqual(scan["found"], scan["processes"])
        self.assertEqual(scan["found_with_the_text_left_out"], [[], {}])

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

    def test_at_the_hard_limit_the_stops_are_asked_again_and_a_later_job_prints_no_record(self):
        got = self.start(HARD_LIMIT_S="1", STUB_SLEEP="4", WINDOW_S="30")
        limit, ended = (got.stdout.index(text) for text in ("stopping: the hard limit of 1 s", "job ended"))
        self.assertLess(limit, ended)
        self.assertGreaterEqual(got.stdout.count("stopping: the hard limit of 1 s"), 2)
        self.assertIn("the hard limit of 1 s has passed; no records are printed", got.stdout)
        self.assertNotIn("ITCHL3-PACK", got.stdout)
        self.assertNotIn("the reading window", got.stdout)

    def test_the_window_ends_at_the_hard_limit(self):
        got = self.start(HARD_LIMIT_S="4", WINDOW_S="600")
        self.assertIn("records/result.json", self.records(got.stdout, "p1-2-core", "core"))
        self.assertNotIn("the reading window", got.stdout)
        self.assertNotIn("no records are printed", got.stdout)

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


class ProcScan(Dir):
    """container/proc_scan.py on a process started here; the pod's own start is in PodStart."""

    def scan(self, *argv, env=None):
        sleeper = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(60)", *argv])
        try:
            got = run([sys.executable, "-I", os.path.join(REPO, "container", "proc_scan.py")],
                      env={**os.environ, **(env or {})})
        finally:
            sleeper.kill()
            sleeper.wait()
        return sleeper.pid, got

    def test_an_argument_that_names_a_credential_is_found_by_its_process_id(self):
        for argv in (["--api-key=abc"], ["--token", "abc"], ["PASSWORD: abc"]):
            pid, got = self.scan(*argv)
            self.assertEqual(got.returncode, 1, argv)
            self.assertRegex(got.stderr, rf"processes [0-9 ]*\b{pid}\b[0-9 ]* have an argument that looks like")
            self.assertNotIn("abc", got.stderr)

    def test_an_argument_that_holds_a_credentials_value_is_found(self):
        pid, got = self.scan("--header", f"Bearer {KEY}", env={"SOME_API_KEY": KEY})
        self.assertEqual(got.returncode, 1)
        self.assertRegex(got.stderr, rf"processes [0-9 ]*\b{pid}\b[0-9 ]* hold the value of \$SOME_API_KEY")
        self.assertNotIn(KEY, got.stderr + got.stdout)

    def test_the_rule_on_given_arguments(self):
        sys.path.insert(0, os.path.join(REPO, "container"))
        try:
            import proc_scan
        finally:
            sys.path.pop(0)
        args = {1: "bash -c text with RUNPOD_API_KEY:-} in it", 2: "sleep 7200", 3: "curl -K - -d x",
                4: f"curl -H {KEY}", 5: "python3 -I tools/compare.py --check a.json"}
        self.assertEqual(proc_scan.findings(args, env={"SOME_API_KEY": KEY, "HOME": "/root-home"}),
                         ([1], {"SOME_API_KEY": [4]}))
        self.assertEqual(proc_scan.findings(args, ["text with RUNPOD_API_KEY:-} in it\n"], env={}), ([], {}))
        # A short value is no evidence: it would be found in any argument.
        self.assertEqual(proc_scan.findings({1: "sleep 7200"}, env={"A_KEY": "720"}), ([], {}))


class RunV3(Dir):
    def job(self, job, **env):
        return run(["bash", os.path.join(REPO, "container", "run_v3.sh"), job],
                   env={**os.environ, "WORK": self.path("work"), **env})

    def test_every_job_prints_its_commands(self):
        want = {
            "p1": ["scripts/references.sh", "scripts/fetch.sh development", "--index paged --index-pages 1048576",
                   "scripts/martinobdl.sh --drop-o", "R-a and R-b are met with 2029579 rows",
                   "scripts/fetch.sh done-format S120825-v50.txt.done"],
            "w1": ["v3-explain/code/build.sh", "scripts/fetch.sh final", "262674 index pages", "explain.py run",
                   "--seed 7"],
            "h": ["python3.12-venv", "scripts/fetch.sh held-out-v3", "--index paged --index-pages 1048576",
                  "check.core.json", "scripts/martinobdl.sh --drop-o"],
            "w2": ["cmake --preset portable", "scripts/fetch.sh held-out-v3", "ITCHL3_SEED=7",
                   "scripts/bench_slot.sh v3"],
        }
        nbytes = {"p1": "390561039", "w1": str(390561039 + 3524013057), "h": "4735308661", "w2": "4735308661"}
        for job, texts in want.items():
            got = self.job(job, DRY_RUN="1", POD="2", SEED="7")
            self.assertEqual(got.returncode, 0, got.stdout + got.stderr)
            for text in texts:
                self.assertIn(text, got.stdout, job)
            self.assertIn(f"itch-l3 pod {job}: done", got.stdout.splitlines()[-1])
            if job in ("w1", "w2"):
                self.assertNotIn("scripts/references.sh", got.stdout)
            # Every job that records the list of processes scans it before its downloads.
            scan = "no process argument holds a credential"
            if job == "h":
                self.assertNotIn(scan, got.stdout)
            else:
                self.assertLess(got.stdout.index(scan), got.stdout.index("scripts/fetch.sh"), job)
            # The first request of every job measures the speed, for the bytes the job downloads.
            fetches = [line for line in got.stdout.splitlines() if line.startswith("+ bash scripts/fetch.sh")]
            self.assertEqual(fetches[0], "+ bash scripts/fetch.sh speed " + nbytes[job], job)
            self.assertEqual(sum("fetch.sh speed" in line for line in fetches), 1, job)
            self.assertEqual("done-format" in got.stdout, job == "p1")
            self.assertNotIn("S112825-v50.txt.done", got.stdout)
        self.assertFalse(os.path.exists(self.path("work")))

    def test_the_benchmark_cpu_is_looked_up_in_an_affinity_of_separate_cpus(self):
        """The affinity pod p1 had: four CPUs, no range. The CPU of section 10.3 is the second."""
        self.write("bin/taskset", "#!/bin/bash\necho \"pid $2's current affinity list: $AFFINITY\"\n", 0o755)
        os.makedirs(self.path("cgroup"))
        env = {"DRY_RUN": "1", "PATH": self.path("bin") + os.pathsep + os.environ["PATH"],
               "CGROUP_DIR": self.path("cgroup")}
        for _ in range(20):
            got = self.job("p1", AFFINITY="25,65,121,161", **env)
            self.assertEqual(got.returncode, 0, got.stdout + got.stderr)
            self.assertIn("benchmark CPU 65 in the affinity 25,65,121,161", got.stdout)
        self.write("cgroup/cpuset.cpus.effective", "0-3\n")
        got = self.job("p1", AFFINITY="25,65,121,161", **env)
        self.assertEqual(got.returncode, 1)
        self.assertIn("CPU 2 is outside this process's affinity 25,65,121,161", got.stdout)

    def test_the_seconds_left_before_the_hard_limit_go_to_the_speed_step(self):
        got = self.job("w1", DRY_RUN="1", POD="1", SEED="7", HARD_LIMIT_S="9000",
                       POD_BEGIN_S=str(int(time.time()) - 100))
        left = re.search(r"^\+ bash scripts/fetch.sh speed 3914574096 (\d+)$", got.stdout, re.MULTILINE)
        self.assertTrue(left, got.stdout)
        self.assertTrue(8890 <= int(left.group(1)) <= 8900, left.group(1))
        got = self.job("w1", DRY_RUN="1", POD="1", SEED="7", HARD_LIMIT_S="50",
                       POD_BEGIN_S=str(int(time.time()) - 100))
        self.assertIn("+ bash scripts/fetch.sh speed 3914574096 0\n", got.stdout)

    def stub_date(self):
        """A `date` that prints $STUB_NOW for +%s and is the real one otherwise."""
        real = shutil.which("date")
        self.write("bin/date", '#!/bin/bash\n[ "$*" != +%s ] || { echo "$STUB_NOW"; exit 0; }\n'
                   f'exec {real} "$@"\n', 0o755)
        return {"STUB_NOW": str(NOW), "PATH": self.path("bin") + os.pathsep + os.environ["PATH"]}

    def test_the_speed_step_of_h_and_w2_keeps_their_later_steps_and_the_read_window(self):
        """100 s after the pod's start, with the hard limits of version 3 section 10.1."""
        env = {"DRY_RUN": "1", "POD": "1", "SEED": "7", "POD_BEGIN_S": str(NOW - 100), **self.stub_date()}
        for job, limit, after, nbytes in (("h", 14400, 2502, 4735308661), ("w2", 16367, 12270, 4735308661),
                                         ("p1", 9000, 0, 390561039), ("w1", 9000, 0, 3914574096)):
            got = self.job(job, HARD_LIMIT_S=str(limit), **env)
            self.assertEqual(got.returncode, 0, got.stdout + got.stderr)
            keep = after + 3600 if after else 0
            self.assertIn(f"\n+ bash scripts/fetch.sh speed {nbytes} {limit - 100 - keep}\n", got.stdout, job)
            kept = f"speed: {keep} s are kept before the hard limit, {after} s for the steps after the downloads " \
                   "and 3600 s for the read window\n"
            self.assertEqual(kept in got.stdout, bool(after), job)

    def test_a_job_with_rounds_needs_its_pod_and_seed(self):
        for env in ({"SEED": "7"}, {"POD": "4", "SEED": "7"}, {"POD": "1"}, {"POD": "1", "SEED": "x"}):
            clean = {k: v for k, v in os.environ.items() if k not in ("POD", "SEED")}
            got = run(["bash", os.path.join(REPO, "container", "run_v3.sh"), "w2"],
                      env={**clean, "WORK": self.path("work"), "DRY_RUN": "1", **env})
            self.assertEqual(got.returncode, 2, env)
        self.assertEqual(self.job("p2", DRY_RUN="1").returncode, 2)

    def test_a_second_pod_h_keeps_its_records_apart_and_there_is_no_third(self):
        first = self.job("h", DRY_RUN="1")
        second = self.job("h", DRY_RUN="1", POD="2")
        self.assertEqual((first.returncode, second.returncode), (0, 0), first.stderr + second.stderr)
        self.assertIn("bench-results/held-out-v3/check.json", first.stdout)
        self.assertNotIn("h-2", first.stdout)
        self.assertIn("bench-results/held-out-v3/h-2/check.json", second.stdout)
        self.assertNotIn("bench-results/held-out-v3/check.json", second.stdout)
        third = self.job("h", DRY_RUN="1", POD="3")
        self.assertEqual(third.returncode, 2)
        self.assertIn("POD 1 or 2", third.stderr)

    def clone(self, build):
        """This tree's scripts in a repository of its own, with the tags a job needs before
        protocol-v3 and BUILD as its build/native; returns the repository."""
        repo = self.path("repo")
        for name in ("container", "include", "scripts", "tools"):
            shutil.copytree(os.path.join(REPO, name), os.path.join(repo, name),
                            ignore=shutil.ignore_patterns("__pycache__"))
        os.makedirs(os.path.join(repo, "build"))
        os.symlink(build, os.path.join(repo, "build", "native"))
        self.write("repo/.gitignore", "build/\n")
        git = ["git", "-C", repo, "-c", "user.name=test", "-c", "user.email=test@example.invalid",
               "-c", "commit.gpgsign=false"]
        for args in (["init", "--quiet"], ["add", "."], ["commit", "--quiet", "-m", "tree"],
                     ["tag", "protocol-freeze"], ["tag", "protocol-v2"]):
            subprocess.run(git + args, check=True)
        return repo

    def test_job_h_downloads_only_if_its_later_steps_and_the_read_window_still_fit(self):
        """At 33,554,432 bytes per second the held-out file takes 142 s, and the request 1 s. Of pod
        H's 14,400 s, 2,502 are kept for the steps after the download and 3,600 for the read window,
        so the download fits up to 8,155 s after the pod's start and not a second later. The build
        stands in for one: its itchl3 ends with status 3, so a job that downloads stops at check."""
        self.write("build/itchl3", "#!/bin/bash\nexit 3\n", 0o755)
        self.write("build/machine_check", "#!/bin/bash\n", 0o755)
        self.write("bin/curl", "#!/bin/bash\necho \"$*\" >> \"$STUB_LOG\"\nprintf '206 33554432 1.0'\n", 0o755)
        self.write("day.gz", "")
        repo = self.clone(self.path("build"))
        records = []
        for elapsed, fits in ((8155, True), (8156, False)):
            work = self.path(f"work-{elapsed}")
            got = run(["bash", os.path.join(repo, "container", "run_v3.sh"), "h"],
                      env={**os.environ, "WORK": work, "TEST_FILE": self.path("day.gz"), "TEST_SPEED": "1",
                           "REFS": self.path("no-references"), "HARD_LIMIT_S": "14400",
                           "POD_BEGIN_S": str(NOW - elapsed), "STUB_LOG": self.path("curl.txt"), **self.stub_date()})
            self.assertEqual(got.returncode, 1, got.stdout[-2000:] + got.stderr[-2000:])
            with open(os.path.join(work, "result.txt")) as f:
                result = f.read().strip()
            if fits:
                self.assertEqual(result, "itch-l3 pod h: stopped at check: the correctness run ended with status 3")
            else:
                self.assertEqual(result, "itch-l3 pod h: stopped at speed: at 33554432 bytes per second the downloads "
                                 "of 4735308661 bytes would take about 142 s; 6244 s left before the hard limit, "
                                 "6102 s of them kept; nothing is downloaded")
            with open(os.path.join(work, "out", "bench-results", "held-out-v3", "fetch", "speed.fetch.txt")) as f:
                records.append((elapsed, fits, dict(line.rstrip("\n").split(": ", 1) for line in f)))
        for elapsed, fits, record in records:
            self.assertEqual((record["seconds_left"], record["seconds_left_after_measuring"], record["fits"]),
                             (str(14400 - elapsed - 6102), str(14400 - elapsed - 6103), "yes" if fits else "no"))
        with open(self.path("curl.txt")) as f:
            self.assertEqual(len(f.read().splitlines()), 2)

    def test_job_h_goes_on_after_a_correctness_run_with_completeness_not_met(self):
        """itchl3 check ends with status 4 when completeness is not met. Version 3 section 1.6
        lets such a run go on to the job's other runs, so job h stops after check, at R-b, where
        this build's stand-in fails."""
        self.write("build/itchl3", "#!/bin/bash\nexit 4\n", 0o755)
        self.write("build/machine_check", "#!/bin/bash\n", 0o755)
        self.write("bin/curl", "#!/bin/bash\nprintf '206 33554432 1.0'\n", 0o755)
        self.write("day.gz", "")
        repo = self.clone(self.path("build"))
        work = self.path("work")
        got = run(["bash", os.path.join(repo, "container", "run_v3.sh"), "h"],
                  env={**os.environ, "WORK": work, "TEST_FILE": self.path("day.gz"), "TEST_SPEED": "1",
                       "REFS": self.path("no-references"), "HARD_LIMIT_S": "14400",
                       "POD_BEGIN_S": str(NOW), **self.stub_date()})
        self.assertEqual(got.returncode, 1, got.stdout[-2000:] + got.stderr[-2000:])
        with open(os.path.join(work, "result.txt")) as f:
            result = f.read()
        self.assertTrue(result.startswith("itch-l3 pod h: stopped at r-b: "), result)
        with open(os.path.join(work, "out", "bench-results", "held-out-v3", "steps.txt")) as f:
            self.assertIn("check: status 4", f.read())

    def job_h(self, references, **more):
        """Job h on tools/synth_o.py's day in a repository of its own; returns the run, the
        directory of its records and its environment."""
        repo = self.clone(os.path.dirname(os.path.abspath(ITCHL3)))
        day = self.path("synth.NASDAQ_ITCH50.gz")
        subprocess.run([sys.executable, os.path.join(REPO, "tools", "synth_o.py"), day], check=True)
        env = {**os.environ, "WORK": self.path("work"), "TEST_FILE": day, "REFS": references, **more}
        got = run(["bash", os.path.join(repo, "container", "run_v3.sh"), "h"], env=env)
        return got, self.path("work", "out", "bench-results", "held-out-v3"), env

    @unittest.skipUnless(ITCHL3, "set ITCHL3")
    def test_a_job_whose_downloads_would_pass_the_hard_limit_downloads_nothing(self):
        """The rate pod p1 had on 2026-12-12, with 9,000 s for the held-out file's 4.7 GB."""
        self.write("bin/curl", "#!/bin/bash\necho \"$*\" >> \"$STUB_LOG\"\nprintf '206 3028000 30.000312'\nexit 28\n", 0o755)
        got, out, _ = self.job_h(self.path("no-references"), TEST_SPEED="1", HARD_LIMIT_S="9000",
                                 POD_BEGIN_S=str(int(time.time())), STUB_LOG=self.path("curl.txt"),
                                 PATH=self.path("bin") + os.pathsep + os.environ["PATH"])
        self.assertEqual(got.returncode, 1, got.stdout[-2000:] + got.stderr[-2000:])
        with open(self.path("work", "result.txt")) as f:
            result = f.read()
        self.assertTrue(result.startswith("itch-l3 pod h: stopped at speed: at 100932 bytes per second the "
                                          "downloads of 4735308661 bytes would take about 46916 s; "), result)
        self.assertIn(" s left before the hard limit, 6102 s of them kept; nothing is downloaded", result)
        with open(os.path.join(out, "fetch", "speed.fetch.txt")) as f:
            self.assertIn("fits: no\n", f.read())
        with open(self.path("curl.txt")) as f:
            calls = f.read().splitlines()
        self.assertEqual(len(calls), 1)
        self.assertTrue(calls[0].endswith("20191230.BX_ITCH_50.gz"), calls[0])
        with open(os.path.join(out, "steps.txt")) as f:
            self.assertNotIn("fetch-held-out", f.read())

    def not_measured(self, answer, ended, why):
        """Job h with a curl that prints this answer and ends this way: stopped at speed, one request."""
        self.write("bin/curl", f"#!/bin/bash\necho \"$*\" >> \"$STUB_LOG\"\nprintf '{answer}'\nexit {ended}\n", 0o755)
        got, out, _ = self.job_h(self.path("no-references"), TEST_SPEED="1", HARD_LIMIT_S="14400",
                                 POD_BEGIN_S=str(int(time.time())), STUB_LOG=self.path("curl.txt"),
                                 PATH=self.path("bin") + os.pathsep + os.environ["PATH"])
        self.assertEqual(got.returncode, 1, got.stdout[-2000:] + got.stderr[-2000:])
        with open(self.path("work", "result.txt")) as f:
            self.assertEqual(f.read().strip(), "itch-l3 pod h: stopped at speed: no download speed was "
                             f"measured: {why}; nothing is downloaded")
        with open(os.path.join(out, "fetch", "speed.fetch.txt")) as f:
            self.assertIn(f"measured: no, {why}\n", f.read())
        with open(self.path("curl.txt")) as f:
            calls = f.read().splitlines()
        self.assertEqual(len(calls), 1)
        self.assertTrue(calls[0].endswith("20191230.BX_ITCH_50.gz"), calls[0])
        with open(os.path.join(out, "steps.txt")) as f:
            self.assertNotIn("fetch-held-out", f.read())

    @unittest.skipUnless(ITCHL3, "set ITCHL3")
    def test_a_job_whose_speed_request_broke_off_downloads_nothing(self):
        """The server promised 32 MiB, sent 1 MiB and closed the connection (curl 18)."""
        self.not_measured("206 1048576 0.002171", 18, "curl ended with status 18, neither whole nor at its 30 s")

    @unittest.skipUnless(ITCHL3, "set ITCHL3")
    def test_a_job_whose_speed_request_got_a_short_piece_downloads_nothing(self):
        self.not_measured("206 1000 0.01", 0, "the answer ended after 1000 of 33554432 bytes")

    @unittest.skipUnless(ITCHL3, "set ITCHL3")
    def test_a_job_whose_speed_request_got_a_small_page_downloads_nothing(self):
        self.not_measured("200 5000 0.01", 0, "the answer ended after 5000 of 33554432 bytes")

    @unittest.skipUnless(ITCHL3 and REFERENCES, "set ITCHL3 and ITCHL3_REFERENCES")
    def test_job_h_on_a_day_with_frames_of_type_o(self):
        got, out, env = self.job_h(os.path.abspath(REFERENCES))
        self.assertEqual(got.returncode, 0, got.stdout[-3000:] + got.stderr[-3000:])
        with open(self.path("work", "result.txt")) as f:
            self.assertTrue(f.read().startswith("itch-l3 pod h: done"))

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
        with open(os.path.join(out, "pod.txt")) as f:
            stat = [line for line in f if line.startswith("cpu.stat: ")]
        self.assertEqual(len(stat), 1)
        if any(os.path.exists(p) for p in ("/sys/fs/cgroup/cpu.stat", "/sys/fs/cgroup/cpu/cpu.stat")):
            self.assertNotIn("unreadable", stat[0])
        # What the job left is a pack of records: no data, no rows.
        packed = self.logpack("pack", self.path("work", "out"), self.path("p.tar.xz"), "--level", "all")
        self.assertEqual(packed.returncode, 0, packed.stderr)
        again = run(["bash", os.path.join(self.path("repo"), "container", "run_v3.sh"), "h"], env=env)
        self.assertEqual(again.returncode, 1)
        self.assertIn("a job is not run twice", again.stderr)

    @unittest.skipUnless(ITCHL3 and REFERENCES, "set ITCHL3 and ITCHL3_REFERENCES")
    def test_job_h_compares_the_other_symbols_when_a_reference_fails_on_one(self):
        """PROTOCOL.md version 3, section 5.1: the symbol is "not run" with the reason."""
        real = os.path.abspath(REFERENCES)
        os.makedirs(self.path("refs", "martinobdl", "bin"))
        os.symlink(os.path.join(real, "venv"), self.path("refs", "venv"))
        # martinobdl/ITCH's program, ending as a crash does on one symbol (its last argument).
        self.write("refs/martinobdl/bin/BookConstructor",
                   f'#!/bin/bash\n[ "${{@: -1}}" != OSYM ] || exit 139\n'
                   f'exec {real}/martinobdl/bin/BookConstructor "$@"\n', 0o755)
        got, out, _ = self.job_h(self.path("refs"))
        self.assertEqual(got.returncode, 0, got.stdout[-3000:] + got.stderr[-3000:])
        self.assertIn("martinobdl.sh: status 1", got.stdout)
        with open(os.path.join(out, "rb", "summary.json")) as f:
            summary = json.load(f)
        by_symbol = {s["symbol"]: s for s in summary["symbols"]}
        self.assertEqual(summary["r_b"], "not run")
        self.assertEqual(by_symbol["OSYM"]["status"], "not run")
        self.assertIn("martinobdl/ITCH did not run to the end", by_symbol["OSYM"]["reason"])
        self.assertEqual((by_symbol["PLAIN"]["status"], by_symbol["PLAIN"]["rows"], by_symbol["PLAIN"]["agree"]),
                         ("met", 6, 6))
        with open(os.path.join(out, "rb", "martinobdl-runs.jsonl")) as f:
            self.assertEqual([json.loads(line)["exit_status"] for line in f], [139, 0])

    @unittest.skipUnless(ITCHL3 and REFERENCES, "set ITCHL3 and ITCHL3_REFERENCES")
    def test_job_h_stops_when_a_reference_is_refused(self):
        """A status other than 0 and 1 is the guard's or a wrong argument's: nothing to compare."""
        os.makedirs(self.path("refs", "venv", "bin"))
        os.symlink(os.path.join(os.path.abspath(REFERENCES), "martinobdl"), self.path("refs", "martinobdl"))
        self.write("refs/venv/bin/python", "#!/bin/bash\nexit 3\n", 0o755)  # the guard's status
        got, out, _ = self.job_h(self.path("refs"))
        self.assertEqual(got.returncode, 1)
        self.assertIn("stopped at r-b: tools/meatpy_dump.py ended with status 3", got.stdout)
        self.assertFalse(os.path.exists(os.path.join(out, "rb", "summary.json")))


if __name__ == "__main__":
    unittest.main()
