# Runs on the held-out files

These are the records of the runs on the two held-out files of 2020-01-30, `20200130.BX_ITCH_50.gz` and `01302020.NASDAQ_ITCH50.gz`, under PROTOCOL.md version 2. The held-out BX file's runs came first, its slot included, then the main file's (section 1.6). On both files completeness, R-a and R-b are met, and every one of the 156 benchmark runs is valid. The figures are from one laptop under WSL2 (section 6.1) on 2026-12-04, with the departures listed under The slots, and the main file's results carry the deviation of section 1.3.

Both builds, `portable` and `native`, were made from a clean clone at c3a3189, the commit that the tag `protocol-v2` points to. Each binary was built with that commit, a clean tree and both tags; each benchmark run file records the commit with `clean` and `frozen` true. `scripts/martinobdl.sh` and `tools/meatpy_dump.py` ran from later commits of the same clone, which differ from c3a3189 only in `bench-results/held-out/`; the commit in each of their run-log lines is the one they ran from.

- `tag.txt`: the output of `git ls-remote origin refs/tags/protocol-v2` and of `date -u`, 18:50:44Z, written before the first run (section 1.3). The tag object is dated 18:41:35Z.
- `runs.jsonl`: every run on either file that the guard let through (section 1.5), `itchl3`, `scripts/martinobdl.sh` and `tools/meatpy_dump.py`, each with a start line and an end line: 332 lines, 166 runs, each ending with exit status 0. The runs used relative paths, so no line holds a home path. After the main file's correctness run, the check that keeps home paths out of the record refused once, on a line in `bx-slot-1/machine.txt`; the run's report and log lines were committed unchanged 36 s after it ended, before the next run.
- `bx/` and `main/`: `check.json`, the report of the correctness run of `itchl3 check`; in `rb/`, the count files of R-b: `dump.json` from `itchl3 dump`, `martinobdl-runs.jsonl` from `scripts/martinobdl.sh`, `meatpy-runs.jsonl` from `tools/meatpy_dump.py`, and `summary.json` from `tools/compare.py`, which also classifies R-a.
- `bx-slot-1/` and `main-slot-1/`: the benchmark slot of each file.

## Results

| | Held-out BX file | Held-out main file |
|---|---|---|
| Messages | 53,268,643 | 423,285,709 |
| Completeness (C1, C2, C3, C5) | met | met |
| C4, end frame after the last message | no | no |
| C6, timestamp decreases | 0 | 0 |
| R-a: A1 failures; K4 | 0; 0 | 0; 0 |
| R-a: `E` messages at the best price | 831,687 of 831,687 | 8,415,610 of 8,415,610 |
| R-a | met | met |
| R-b: symbols met | 10 of 10 | 10 of 10 |
| R-b: rows, all agreeing with both references | 4,642,640 | 18,908,365 |
| R-b | met | met |

No row was unpaired, R2 or R1. On the main file, 8,194 rows are high-priced, all agreeing; against martinobdl/ITCH they are compared to six significant digits only (PROTOCOL.md version 1 section 5.5). MeatPy raised 46 priority exceptions on the main file (QQQ 5, TQQQ 5, AMD 28, TVIX 8) and none on the BX file; they are counted in `meatpy-runs.jsonl`, and the rows of those symbols still agree.

The held-out main file's results stand with the deviation of PROTOCOL.md version 2 section 1.3 beside them: at 18:07:37Z, before the tag, a test of the guard decoded a copy of the file's first 2,000,000 bytes under another name; its report and log were deleted unread, and section 1.7 does not count that run as a decoding of the file.

The rows compared in R-b, martinobdl/ITCH's decompressed copy and logs, MeatPy's intermediate file and exception lists, and the comparison's details, 63 files per held-out file, were deleted after each file's comparison was checked (DATA.md).

## The slots

Each slot directory holds the files that `scripts/bench_slot.sh v2` wrote, and beside them `precheck-windows-1.txt`, which `scripts/precheck.ps1` wrote on Windows just before. Two changes were made by script before publishing: the Windows precheck's line ends, CRLF to LF, and in the precheck line of `machine.txt`, the WSL user's home path, written `/home/user`. No other file differs from what the slot wrote. Each run's JSON file matches the SHA-256 in its end line in `runs.jsonl` above. On Linux, `python3 tools/bench_summary.py summary bench-results/held-out/bx-slot-1 bench-results/held-out/bx/check.json` rewrites `summary.json` byte for byte, and likewise for `main-slot-1` with `main/check.json`. The figures are in each slot's `summary.json` (`configs`), from the machine in its `machine.txt`.

| | Held-out BX file | Held-out main file |
|---|---|---|
| Slot (UTC, 2026-12-04) | 19:09:20Z to 19:18:05Z | 20:11:59Z to 21:26:21Z |
| Precheck | passed on the first attempt | passed on the first attempt |
| WSL uptime (`/proc/uptime`); 1-minute load average | 740 s; 0.12 | 4,496 s; 0.15 |
| Windows CPU over 60 samples; written before the WSL check | 4.19%; 0 s | 4.42%; 0 s |
| Runs (8 warm-up, 70 in rounds); valid; repeated | 78; 78; 0 | 78; 78; 0 |

Every run of both slots passed the busy check of section 6.7, which looks at the other vCPUs during each run.

Departures from PROTOCOL.md version 2 in the slots:

- Section 6.6 (version 1 section 6.6, applied unchanged) requires WSL to have been up for at least 300 s. `/proc/uptime` counts from the start of WSL's virtual machine, and the Ubuntu distribution in it had started later: in the process lists of `bx-slot-1/precheck.txt` and `main-slot-1/precheck.txt`, its oldest process had run for 71 s and 134 s. This departs from section 6.6, whose 300 s were meant for the distribution: `scripts/precheck.sh` read the virtual machine's uptime, so both prechecks passed.
- Section 6.7 (version 1 section 6.7, applied unchanged) has each slot exclude jobs outside WSL by arrangement; here work on the Windows side was not stopped and was not measured during either slot, a departure from that rule. During each slot, no other WSL job ran.
