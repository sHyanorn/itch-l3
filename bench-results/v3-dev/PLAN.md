# v3 development: 23 message types and a paged order index, plan

Written 2026-12-06 from 23:07Z (`date -u`), before any change below is made and before any of its runs. Results go to RESULTS.md beside this file.

v3 development starts from `84b2228` (called `base` below), the head of `main` after release 1.0.0. This plan does two things. It decodes all 23 message types of the specification's newest revision, and it adds beside the open-addressing order index a direct index paged by reference number, chosen per run, whose default one slot decides by a rule written here before its runs.

## Starting point

- The specification that nasdaqtrader.com serves now (file created 2024-02-28) has 2023-04-28 as its newest revision; no revision of 2025 exists. Since the revision of 2018-05-03 that SPEC.md section 4 follows: NOII Cross Type gains `A` (2022-01-07); the ETP Leverage Factor stays a 4-byte integer (2022-07-14); type `O`, Direct Listing with Capital Raise Price Discovery, 48 bytes, and NOII Imbalance Direction `P` (2023-04-28). `O` is the only new type; no length changed.
- The book finds an order through `OrderIndex` (`include/itchl3/orders.hpp`): open addressing with linear probing and Fibonacci hashing, one search per message since v2's `search`. In `bench` the index has twice the pool's slots, 64 MiB on the main file (`src/app.cpp:230`).
- The explanation experiments put 19.7 of the 107.7 ns per message between BX and the main file in `handler` on the index's spread (`bench-results/explain/RESULTS.md`, E1). Since v2's `huge`, the main file takes 132.22 ns per message in `handler` (`bench-results/v2-dev/RESULTS.md`, slot 4, `tip`).
- groovg/itch-book (README, read 2026-12-06) keeps 8,192 references per page and frees a page when its last order dies; its default beats its flat hash 1.8 times on bare metal and 1.07 times on a 2.0 GHz EPYC virtual machine. WSL2 is a virtual machine.
- Peaks of live orders from the correctness runs: 76,126 on BX (`bench-results/dev-slot-1/slot.check.json`) and 1,924,078 on the main file (`bench-results/final/check.json`).

## Labels

| Label | What it is |
|---|---|
| `base` | `84b2228`, the start of v3 development |
| `open` | the v3 commit measured, run with `--index open` |
| `paged` | the same build, run with `--index paged` |
| `v3` | the same build in `decode` mode, which has no index |

RESULTS.md gives the hash of the v3 commit.

## Step 1: the reference-number probe

`bench/ref_probe.cpp` reads one file once with the book (`sorted`, the open index) and a listener, and reports: messages; orders added (new references); adds whose reference is not above every earlier one; the largest reference; the peak of live orders; and for pages of 2^9 to 2^14 references, the peak over the day of pages holding a live order, with the bytes that peak takes: peak pages × 2^k × 4 bytes (one 4-byte pool slot per reference) plus the page table for references up to 2^32, 2^(32−k) × 4 bytes. It refuses the held-out files and appends its runs on the main file to `bench-results/final/runs.jsonl` of its tree, as `itchl3` does.

Page-size rule, fixed before the probe runs: the page size with the fewest peak bytes on the main file; a tie goes to the larger page. If every size takes more than 1.5 GiB on the main file, the stage stops and asks.

Done when the peak of live orders equals the correctness run's on both files, and a synthetic day (`code/probe_synth.py`) gives the page counts computed by hand in that script. Records: `probe/bx.json`, `probe/main.json`, `probe/synth.json`.

## Method

### Builds and inputs

- Builds `native` and `portable` from the presets (PROTOCOL.md 6.2), target `itchl3` only, GCC 13.3.0, from the pinned dependency sources already on this machine (no download), at nice 19 with at most 4 jobs (2 while another task's heavy job runs), 0 warnings each. Each label is a git clone at its commit, made from a bundle of this branch with the tags, and clean when built.
- Inputs: `20191230.BX_ITCH_50.gz` (BX) and `12302019.NASDAQ_ITCH50.gz` (the main file), both development data, read through links, each SHA-256 checked against DATA.md before first use. Correctness runs as above. The 2020-01-30 files and the 2025-11-28 file are not touched.

### Runs

- As v2 development ran them (`bench-results/v2-dev/PLAN.md`, "Runs"), which is PROTOCOL.md section 6: pinned to vCPU 2; one warm-up run of every configuration; 10 rounds, `latency` in rounds 1 to 5 only, the list rotated by one position per round; validity by section 6.7 through `invalid_reason` of `tools/bench_summary.py`, against each label's commit and flags, the index included; figures are the median, minimum and maximum over valid rounds, with at least 8 of 10 or 4 of 5; two configurations differ only if their ranges do not overlap. `/usr/bin/time` around every process.
- Level structure `sorted`, `--peak` at the file's peak of live orders, `--peak-pages` at the file's peak of pages from its `check` with `--index paged`, `--arena-touch` 8 on BX and 64 on the main file.
- Jobs of at most about 15 minutes, each with its own precheck (section 6.6), every run only while the slot marker file exists.
- Scripts: `bench-results/v2-dev/code/` copied to `code/` here, its labels extended with an index. Before the slot every job runs on a synthetic file (`tools/synth_a1.py`) under a fake marker, so the scripts are tested without a figure of either real file.
- Records, committed after the slot: `runs.jsonl`, one directory per job (prechecks, `machine.txt`, `schedule.txt`, every result with its stderr and `/usr/bin/time` output), `itchl3-runlog.jsonl`, `summary.json`. Counts, times and digests only.

### Correctness after every change

Outside the slot, at nice 19 with at most 4 threads (2 while another task's heavy job runs), on a fresh copy of the commit:

1. Tests in the presets `debug-asan`, `portable` and `native`: all pass, the allocation tests included; 0 warnings; clang-format and ruff clean. CI's Clang, clang-tidy and libFuzzer jobs cannot run here (no Clang); they run on main after the merge.
2. Each new test is run once against the code with the behaviour it guards removed, and must fail for the reason it states (section "Deliberate breaks" of RESULTS.md).
3. BX. `itchl3 check` with each of the three level structures and each index: the report equals `base`'s for that structure apart from the build fields, the index's name and peak pages, and `"O": 0` among the types. `itchl3 dump` of BX's ten R-b symbols at depth 5 with each structure and index: every file byte-equal to `base`'s. `tools/compare.py` against the rows of martinobdl/ITCH and MeatPy made once from `base` with the builds already on this machine: R-a and R-b met with `base`'s counts. Rows are deleted after use.
4. The main file. `itchl3 check` with each index: the report equals `bench-results/final/check.json` likewise. Every valid timed run's state digests equal the correctness run's (PROTOCOL.md 6.7).

## The changes

### 23 message types

- `O`, Direct Listing with Capital Raise Price Discovery, 48 bytes: Stock at 11, Open Eligibility Status at 19, Minimum and Maximum Allowable Price at 20 and 24, Near Execution Price at 28, Near Execution Time at 32 (8 bytes), Lower and Upper Price Range Collar at 40 and 44. Decoded, counted, no effect on the book. The new NOII values pass as bytes. A type outside the 23 still stops the run (C1).
- Tests: a golden `O` built byte by byte, decoded field by field; a 47-byte `O` stops with expected 48; golden NOII with Imbalance Direction `P` and Cross Type `A`; `fuzz/itch.dict` has an entry for every type of `kMessageTypes` whose length bytes equal its length.

### `PagedOrderIndex`

- A page table up to a reference cap (`BookConfig::max_ref`, default 2^32), pages of the size the probe's rule picks from a pool fixed at start (`BookConfig::index_pages`, mapped in 2 MiB pages and written when the book is built), a live count per page; a page is freed when its count reaches 0 and is then already empty. `CapacityError` for a reference at or above the cap or no free page, raised before any change. `Book<L, Listener, Index>`; `check`, `dump` and `bench` take `--index open|paged`; `check` reports the peak of pages, which `bench --peak-pages` takes.
- Tests: random inserts and erases on near-increasing and scattered references against `std::unordered_map` and a model of live pages; the book's property, listener, digest and no-allocation tests over 3 structures × 2 indexes; `fuzz_book` builds both indexes and requires equal books.

## Predictions and rule for the default

Main file, `paged` against `open`: `handler` 0% to 15% faster (E1 put 19.7 ns of v1's gap on the index's spread; the main file now takes 132 ns per message; groovg's figure on a virtual machine argues for the low end); `latency` p50 0 to 30 ns lower; peak resident memory up by the probe's bytes less the open index's 64 MiB. BX: no difference shown. `open` and `v3` against `base`: no difference shown.

Rule: `paged` becomes the default of `itchl3` and of `BookConfig` if the main file's `handler` is faster, nothing is slower on either file (`handler`; `latency` p50 and p99) and the main file's peak resident memory is at most 2 GiB; otherwise `open` stays the default and `paged` selectable. `open` or `v3` slower than `base` is traced and fixed before landing.

## The slot and machine time

Run times from v2 development's slots; about 2 minutes per job for the prechecks, the machine record and the inputs' SHA-256.

| Job | File | Configurations | Runs | Minutes |
|---|---|---|---|---|
| `bx` | BX | `handler`, `latency` × {`base`, `open`, `paged`}; `decode` `native` × {`base`, `v3`} | 73 | 9 |
| `main-h1` to `main-h3` | main | `handler` × {`base`, `open`, `paged`}: warm-up and rounds 1 to 3; 4 to 7; 8 to 10 | 12, 12, 9 | 14, 14, 11 |
| `main-l1`, `main-l2` | main | `latency` × {`base`, `open`, `paged`}: warm-up and rounds 1 to 2; 3 to 5 | 9, 9 | 14, 14 |
| `main-decode` | main | `decode` `native` × {`base`, `v3`} | 22 | 9 |

About 1 hour 35 minutes of jobs, booked as one exclusive slot of 2 hours. Outside the slot: builds of about 5 minutes per label and build, the test on a synthetic file, and the correctness checks above.

## Departures, stated once

From PROTOCOL v2: these are development results, judged against nothing in PROTOCOL v1 or v2, and change none of their results. From v2 development's method: one slot, several labels, two of them one build run with different flags.

## Added 2026-12-06 at 23:55Z, read only, for stage 2: how the references treat `O`

Read in the builds already on this machine (martinobdl/ITCH at `2c3ab03`; MeatPy 0.5.0 as installed from its pinned wheel). Neither the 2019-12-30 files nor the held-out files of 2020-01-30 hold an `O`: their check reports met C1, which a type outside the 22 breaks. A file that holds one meets these paths.

- martinobdl/ITCH: `Reader::createMessage` (`src/Reader.cpp`) skips the two length bytes, reads the type byte and takes each type's length from its own `switch`; `O` is not among the 22 cases, so `default` (lines 419 to 424) writes `Type O not found: abort` to standard error and clears `validFile`. `BookConstructor` (`src/BookConstructor.cpp:50`) reads while `isValid()`, so the run ends there: every message after the first `O` is left unread, the book stays as it was, and the rows written up to that point stand.
- MeatPy 0.5.0: the reader (`meatpy/itch50/itch50_message_reader.py`, lines 98 to 118) takes each frame's length from its second byte and passes the payload to `ITCH50MarketMessage.from_bytes`, whose table maps `b"O"` to `DirectListingCapitalRaiseMessage` (`itch50_market_message.py:351`). That class unpacks `"!HHHI8scIIIIQII"` after the type byte (line 2365), 51 bytes against the 47 of a 48-byte `O`: `struct.unpack` raises `struct.error`, which nothing in the reader catches, so the run stops at the first `O`. Its fields (an event type, four prices, a quantity and two limits) are not those of the revision of 2023-04-28. A type outside its table raises `ValueError` (line 355).

For stage 2: on a file with an `O`, both references stop at its first `O` while this book reads on, so R-b's rows after it have no reference rows; how `tools/compare.py` and `tools/meatpy_dump.py` should treat that is stage 2's question.
