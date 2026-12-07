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

## Step 5: correctness of `024fd7b` against `base`

Clean clones of `base` and `024fd7b` from a bundle of this branch, built in `native` (target `itchl3`, 0 warnings), run at nice 19 one at a time on 2026-12-07 from 00:31Z to 00:40Z. Records in `verify/`: `v3.json` (each report's SHA-256, what differs, times and peak memory) and the run log lines of the main file's runs (`itchl3-runlog.jsonl`, the home directory written as `~`). Reports and rows are not committed.

- BX, `check` with each structure: `base`'s report and `024fd7b`'s with either index differ only in `"O": 0` among the types, the index's name and, for `paged`, `peak_index_pages` 25,723, the probe's count for 512 references per page.
- BX, `dump` of the ten R-b symbols at depth 5 with each structure and index: every CSV file byte-equal to `base`'s, 2,029,589 lines; the SHA-256 of the list of their SHA-256s is `c08fee7e…`, the value v2 development recorded (`bench-results/v2-dev/verify/slot5.json`). The dump reports differ only in the output paths.
- The main file, `check` with each index: the report equals `bench-results/final/check.json` apart from the file's path as given, `"O": 0`, the index's name and, for `paged`, `peak_index_pages` 262,674, again the probe's count. 127 s and 598,680 KiB peak resident with `open`; 116 s and 1,423,352 KiB with `paged`, whose pool in `check` is the default 524,288 pages (1 GiB) written at start.
- BX, `tools/compare.py` against the rows of martinobdl/ITCH (`scripts/martinobdl.sh`) and MeatPy (`tools/meatpy_dump.py`), made once from `base` with the builds already on this machine, on 2026-12-07 from 02:15Z to 02:53Z at nice 10, then 19 (MeatPy stopped once for another task's slot and run again whole): R-a and R-b met for `base` and for `024fd7b` with each index, 2,029,579 rows of 2,029,579 agreeing, `base`'s count in v2 development. The rows and the decompressed copy are deleted.

## Step 7: the slot's scripts on a synthetic file

`code/` holds the scripts of v2 development cut to this plan's one slot (`v3dev.py`, `run.sh`, `job.sh`, `slot.sh`, `build.sh`, `smoke.sh`); `v3dev.py` adds the index to each label, checks that a run reports its label's index, reads `base`'s correctness reports with `"O": 0` for the v3 build, and computes the rule of PLAN.md. `V3` in `v3dev.py` is written before the slot. The schedule gives each job the runs of the plan's table: 73, 12, 12, 9, 9, 9 and 22.

`smoke.sh v3` ran every job on the file of `tools/synth_a1.py` on 2026-12-07 from 00:40Z to 00:50Z, with clones of `base` and `024fd7b` built by `build.sh` (0 warnings in `native` and `portable`), a fake slot marker and a precheck that always passes. All 196 runs, the reruns included, were invalid for one reason: other vCPUs busy, as other tasks' jobs held the machine. Judged again with the busy check off, all 196 were valid (commit, flags, index, counts by type with `O`, state digests), every configuration had its rounds, and the summary computed the rule. The figures of a synthetic file on a busy machine mean nothing and are not recorded.
