# v3 development: results

Plan: PLAN.md beside this file, committed at `7cf6123` before any change or run.

## Step 1: the reference-number probe

`itchl3_ref_probe` at `106089e`, `native` build of a clean clone, run by `code/probe.sh` on 2026-12-06 from 23:11:40Z to 23:13:25Z at nice 19, while another task's job held the machine (no timing). Records in `probe/`: `bx.json`, `main.json`, `synth.json`, each file's `/usr/bin/time` output and the run log lines of the main file's run. The home directory is written as `~` in the committed copies, so the SHA-256 in `itchl3-runlog.jsonl` is that of `main.json` as written, before that change.

- The synthetic day gives the page counts computed by hand in `code/probe_synth.py`.
- Peak of live orders: 76,126 on BX and 1,924,078 on the main file, equal to the correctness runs'.
- Largest reference: 89,116,748 on BX and 308,631,072 on the main file, both below 2^32. Orders added: 13,996,869 and 140,270,523; of them 9,243,152 and 102,516,294 have a reference not above every earlier one.

Peak pages holding a live order, and the bytes they take with the page table for references below 2^32 (4 bytes per reference and per table entry):

| References per page | BX peak pages | BX MiB | Main peak pages | Main MiB |
|---|---|---|---|---|
| 512 | 25,723 | 82.2 | 262,674 | 545.0 |
| 1,024 | 20,756 | 97.1 | 189,644 | 756.8 |
| 2,048 | 15,841 | 131.8 | 123,241 | 970.8 |
| 4,096 | 11,484 | 183.4 | 70,185 | 1,100.6 |
| 8,192 | 7,664 | 241.5 | 36,957 | 1,156.9 |
| 16,384 | 4,652 | 291.8 | 18,706 | 1,170.1 |

By the page-size rule of PLAN.md, the main file's fewest peak bytes: 512 references per page (2^9), 571,510,784 bytes. Below 1.5 GiB, so the stage goes on. The minimum lies at the smallest size measured; the rule considers only 2^9 to 2^14 and is not changed.

## Steps 2 to 4: the changes and their tests

The code of both changes is `024fd7b`: the type `O` and the NOII values added since 2018 (PLAN.md, "23 message types"), and `PagedOrderIndex` with pages of 512 references (PLAN.md, "`PagedOrderIndex`"). Built and tested on 2026-12-07 from 23:55Z (2026-12-06) to 00:14Z in WSL at nice 19 with 4 jobs, from a `git archive` copy, with `-DITCHL3_WERROR=ON`, GCC 13.3.0:

| Preset | Warnings | Tests |
|---|---|---|
| `portable` | 0 | 272 of 272 pass |
| `native` | 0 | 272 of 272 pass |
| `debug-asan` | 0 | 272 of 272 pass; `HugeMemory.PoolAndIndexTakeNoFaultAfterConstruction` skips itself under ASan, as at `base` |

clang-format 23.1.5 (`--dry-run --Werror`, 75 files) and ruff 0.17.6 (`ruff check .`) clean at `13572e3` with the slot scripts; the 62 tests of `tools/` pass. CI's Clang, clang-tidy and libFuzzer jobs need Clang, which this machine lacks; they run on `main` after the merge.

### Deliberate breaks

Each new test was run once against the code with the behaviour it guards removed (portable build, 2026-12-07 from 00:14Z to 00:25Z); each failed for the reason it states, and the code was restored after each.

| Break | Test | How it failed |
|---|---|---|
| Near Execution Time read at offset 31 | `Golden.DirectListingCapitalRaise` | the time decoded as 17,293,822,713,211,412,254 against 36,891,829,149,184 |
| the `O` entry of `fuzz/itch.dict` commented out | `FuzzDictionary.HasEveryTypeWithItsLength` | no entry for `O` with length 48 |
| a page's live count not decreased on erase | `PagedOrderIndex.*` (3 tests) | live pages 43 against the model's 0 at the end; 1,510 against 1,509 during the run; 2 against 1 after an erase |
| erase leaves the page entry | `PagedOrderIndex.MatchesAHashMapOn*` (2 tests) | an erased reference found at slot 615,706 and 15,081 where the model has none |
| the index's room checked after the pool and the level have changed | `PagedIndex.AFullIndexStopsTheRunAndLeavesTheBooksWhole` | the refused add left an empty level (`check_invariants`) |
| a `std::vector` grown when a page is taken | `NoAllocation/*` | the 3 paged books allocated 361,303 to 540,391 times after start; the 3 open books pass |
| the cap checks of `ensure_room` and `find_slot` removed (at `76668e3`) | `PagedOrderIndex.RefusesAReferenceAtTheCapOrWithNoFreePage`, `PagedIndex.AFullIndexStopsTheRunAndLeavesTheBooksWhole` | reference 4096 under a cap of 4096 accepted while a page is free: no `CapacityError`, 2 live pages against 1, 3 live orders against 2 |

## Step 5: correctness of `024fd7b` against `base`

Clean clones of `base` and `024fd7b` from a bundle of this branch, built in `native` (target `itchl3`, 0 warnings), run at nice 19 one at a time on 2026-12-07 from 00:31Z to 00:40Z. Records in `verify/`: `v3.json` (each report's SHA-256, what differs, times and peak memory) and the run log lines of the main file's runs (`itchl3-runlog.jsonl`, the home directory written as `~`). Reports and rows are not committed.

- BX, `check` with each structure: `base`'s report and `024fd7b`'s with either index differ only in `"O": 0` among the types, the index's name and, for `paged`, `peak_index_pages` 25,723, the probe's count for 512 references per page.
- BX, `dump` of the ten R-b symbols at depth 5 with each structure and index: every CSV file byte-equal to `base`'s, 2,029,589 lines; the SHA-256 of the list of their SHA-256s is `c08fee7e…`, the value v2 development recorded (`bench-results/v2-dev/verify/slot5.json`). The dump reports differ only in the output paths.
- The main file, `check` with each index: the report equals `bench-results/final/check.json` apart from the file's path as given, `"O": 0`, the index's name and, for `paged`, `peak_index_pages` 262,674, again the probe's count. 127 s and 598,680 KiB peak resident with `open`; 116 s and 1,423,352 KiB with `paged`, whose pool in `check` is the default 524,288 pages (1 GiB) written at start.
- BX, `tools/compare.py` against the rows of martinobdl/ITCH (`scripts/martinobdl.sh`) and MeatPy (`tools/meatpy_dump.py`), made once from `base` with the builds already on this machine, on 2026-12-07 from 02:15Z to 02:53Z at nice 10, then 19 (MeatPy stopped once for another task's slot and run again whole): R-a and R-b met for `base` and for `024fd7b` with each index, 2,029,579 rows of 2,029,579 agreeing, `base`'s count in v2 development. The rows and the decompressed copy are deleted.

## Step 7: the slot's scripts on a synthetic file

`code/` holds the scripts of v2 development cut to this plan's one slot (`v3dev.py`, `run.sh`, `job.sh`, `slot.sh`, `build.sh`, `smoke.sh`); `v3dev.py` adds the index to each label, checks that a run reports its label's index, reads `base`'s correctness reports with `"O": 0` for the v3 build, and computes the rule of PLAN.md. `V3` in `v3dev.py` is written before the slot. The schedule gives each job the runs of the plan's table: 73, 12, 12, 9, 9, 9 and 22.

`smoke.sh v3` ran every job on the file of `tools/synth_a1.py` on 2026-12-07 from 00:40Z to 00:50Z, with clones of `base` and `024fd7b` built by `build.sh` (0 warnings in `native` and `portable`), a fake slot marker and a precheck that always passes. All 196 runs, the reruns included, were invalid for one reason: other vCPUs busy, as other tasks' jobs held the machine. Judged again with the busy check off, all 196 were valid (commit, flags, index, counts by type with `O`, state digests), every configuration had its rounds, and the summary computed the rule. The figures of a synthetic file on a busy machine mean nothing and are not recorded.

## Step 8: the slot

Found: `paged` takes the main file's `handler` from 7,509,577 to 9,841,249 messages per second (31.0%) and its `latency` p50 from 161 to 74 ns, but its p99 rises from 554 to 610 ns. By the rule, **`open` stays the default and `paged` is selectable**. `open` and `v3` show no difference in time from `base`.

### The slot

2026-12-07, `base` (84b2228) and `024fd7b` (`open`, `paged`, `v3`), `native`, records in `v3/`. 146 runs, all valid, digests equal to the correctness runs' (PROTOCOL.md 6.7). Before the first job, a start condition added for this slot: WSL's 1-minute load average below 0.5 and its 5-minute average below 1.0 (`v3/start-gate.txt`).

| Job | Runs | Valid | From | To | Precheck |
|---|---|---|---|---|---|
| `bx` | 73 | 73 | 03:57:52Z | 04:04:13Z | first attempt |
| `main-h1` | 12 | 12 | 04:18:14Z | 04:28:26Z | second attempt |
| `main-h2` | 12 | 12 | 04:29:28Z | 04:39:25Z | first attempt |
| `main-h3` | 9 | 9 | 04:40:27Z | 04:48:03Z | first attempt |
| `main-l1` | 9 | 9 | 04:49:04Z | 04:59:31Z | first attempt |
| `main-l2` | 9 | 9 | 05:00:32Z | 05:11:00Z | first attempt |
| `main-decode` | 22 | 22 | 05:12:01Z | 05:18:39Z | first attempt |

The slot stopped at 04:04:58Z for other use of the machine, which began at 04:04:34Z, after `bx`'s last run had ended. `main-h1` was then in its first Windows precheck, which was stopped and wrote nothing. The jobs from `main-h1` started again at 04:11:12Z; `main-h1`'s first precheck failed on Windows CPU (12.14% over 60 s) and its second passed at 04:18:14Z. A start of all jobs again at 04:10:17Z was stopped in `bx`'s Windows precheck at 04:10:58Z, before any run, since `bx` stands. Windows CPU in the passing prechecks 3.27% to 7.69%, WSL's 1-minute load 0.04 to 0.44. `itchl3` wrote 146 lines to its run logs for the 73 runs on the main file, all with exit status 0 (`v3/itchl3-runlog.jsonl`).

### Throughput

`handler`, messages per second, median (range):

| File | `base` | `open` | `paged` |
|---|---|---|---|
| BX | 24,182,676 (20,002,679 to 26,731,370) | 23,631,742 (13,641,644 to 26,447,417) | 22,135,527 (18,492,002 to 26,068,719) |
| Main file | 7,570,742 (7,159,377 to 7,602,180) | 7,509,577 (7,286,118 to 7,559,912) | 9,841,249 (9,429,485 to 10,003,172) |

`decode`, messages per second: BX 154,507,559 (142,891,558 to 156,443,222) in `base`, 152,063,507 (136,156,078 to 156,287,934) in `v3`; main file 159,811,484 (158,911,845 to 160,796,445) and 160,029,135 (158,774,157 to 160,861,660). No difference shown.

### Time per message

`latency`, ns, over all messages:

| | BX `base` | BX `open` | BX `paged` | Main `base` | Main `open` | Main `paged` |
|---|---|---|---|---|---|---|
| p50 | 53 (53 to 62) | 53 (53 to 58) | 50 (50 to 51) | 161 (161 to 162) | 161 (161 to 162) | 74 (73 to 74) |
| p90 | 91 (90 to 153) | 92 (92 to 133) | 97 (96 to 123) | 334 (331 to 336) | 331 (331 to 334) | 319 (314 to 319) |
| p99 | 181 (171 to 319) | 181 (171 to 278) | 238 (234 to 324) | 557 (554 to 562) | 554 (552 to 562) | 610 (605 to 612) |
| p99.9 | 312 (287 to 528) | 317 (284 to 469) | 392 (387 to 501) | 1,124 (1,109 to 1,128) | 1,119 (1,114 to 1,133) | 1,036 (1,022 to 1,061) |
| p99.99 | 540 (496 to 12,015) | 629 (511 to 8,798) | 588 (571 to 925) | 15,038 (14,496 to 15,658) | 14,961 (14,651 to 15,426) | 13,178 (12,868 to 13,643) |
| Maximum | 287,417 | 235,448 | 276,087 | 31,159,027 | 2,282,178 | 1,772,332 |

On the main file `paged` is lower at p50, p90, p99.9 and p99.99 and higher at p99 only, the ranges 43 ns apart. Why p99 rises is not traced.

Peak resident memory of a main file `handler` run: 210,384 KiB with `open`, 708,048 KiB with `paged` (every run of each within 0.2 MiB), of which `bench` reports 574,662,872 bytes for the paged index. On BX 30,064 and 114,004 KiB.

### Against the prediction

- Main file, `paged` against `open`: `handler` 0% to 15% faster; result 31.0%. `latency` p50 0 to 30 ns lower; result 87 ns lower. Both missed, above the range. Peak resident memory up by the probe's bytes less the open index's 64 MiB, 492,580 KiB; result 497,664 KiB. As predicted.
- BX, `paged` against `open`: no difference shown; as predicted for `handler` and p99, missed for p50 (3 ns lower, ranges apart).
- `open` and `v3` against `base`: no difference shown in time. As predicted. Peak resident memory of `open` is above `base`'s in `handler` and `latency`, by 128 to 266 KiB (medians; ranges apart on BX and in the main file's `latency`), in line with a 23rd column of the per-locate counts by type (65,536 × 4 bytes).

### Verdict

Rule (PLAN.md): `paged` becomes the default if the main file's `handler` is faster, nothing is slower on either file and the main file's peak resident memory is at most 2 GiB. The `handler` and memory conditions hold; the main file's p99 is slower. **`open` stays the default of `itchl3` and `BookConfig`; `paged` is selectable with `--index paged`.** No regression against `base` to trace (`v3/summary.json`, `regressions_against_base` empty).

## Step 9: review

One independent review of `84b2228..9d7ff9b`, read only, found no defect in a recorded result: the paged index's arithmetic, freeing and reuse, the `O` offsets, the rule in `v3dev.py`, and every run's validity and `summary.json` recomputed from the records. Fixed at `76668e3`, a test and a comment only, so the code measured stays `024fd7b`'s in behaviour:

- The cap tests refused the reference at the cap only while no page was free, so they passed without the cap check. Both now refuse it while a page is free, and fail without the check (row above). Tests at `76668e3` in `debug-asan`, `portable` and `native`: 272 of 272 pass, 0 warnings; clang-format and ruff clean; the 62 tests of `tools/` pass.
- `BookConfig::index_pages`: 524,288 pages is about twice the main file's peak of 262,674, not twice.

Known limits, not changed:

- With `paged`, a `U` whose new reference is at or above the cap, or needs a page when none is free, raises `CapacityError` after the original order is removed. The run stops either way; adds are refused before any change.
- `check` and `dump` with `--index paged` use the default pool of 524,288 pages and stop if a day needs more; `bench` sizes the pool with `--peak-pages`.
- `itchl3_ref_probe` counts a `U`'s new page before it frees the old one, so its peak can exceed the index's by one page. At 512 references per page its peaks equal the index's on both files (step 5), so the page size stands.
