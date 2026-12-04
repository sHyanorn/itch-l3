# v2 development: restructure and changes for speed, plan

Written 2026-12-04 from 07:24Z to 07:28Z (`date -u`), before any change below is made and before any of its runs. Results go to RESULTS.md beside this file.

v2 development starts from `801025c` (called `base` below). This plan does two things, in this order. First, it separates the book from the study built on it, changes nothing that any command writes, and shows in one slot that throughput and latency stay where they were. Second, it makes five changes for speed, one at a time, each with a prediction and a rule for keeping it written here before its runs, and checks after each one that the book still gives the same results.

## Starting point

What the explanation experiments found (`bench-results/explain/RESULTS.md`, frozen code, slot of 2026-12-04):

- Spreading the order index over 64 MiB accounts for 183 per mille of the gap in `handler` throughput between BX and the main file (19.7 of 107.7 ns per message) and for 542 per mille of the gap in median latency. The rest is not isolated.
- First-touch page faults fall inside the timed part, cost 0.27% of message time and do not set the p99.99.
- `-O3` makes decoding slower and `-march=native` shows no difference. Read from the disassembly, not tested: at `-O3` GCC leaves `dispatch` out of line in the `decode` loop, one call per message, about 1 ns.
- Peak resident memory on the main file is 183.2 MiB.
- The maximum time per message is the System Event `M`, 92% of it the state digest (94 ms).

What the code does at `base`:

- `Handler` (`include/itchl3/handler.hpp`) holds the book together with the study's vocabulary: A1 kinds, A2 classes K1 to K4, A3, `C` counts, market hours, trading states and digests, as public members. It tells the level structures apart with `std::is_constructible_v`. One library, `itchl3_core`, holds the book, the command line, the benchmark, the guard and the run log.
- At every System Event the handler computes the digest of every book (`handler.hpp:223`), in timed runs too.
- An add searches the order index twice (`add`, then `OrderIndex::insert`). A removal finds the order, searches its level by price, searches the level structure again to erase an emptied level, and probes the index again from the home slot to erase the reference.
- `ArrayLevels` places its window when the window is empty and moves it only after it empties again (`levels.hpp:200`), while DECISIONS.md D009 says the base moves when prices leave its range. A count made on `957c7d6`, whose `ArrayLevels` behaves the same, found 57.5% of BX's lookups served by the sorted array outside the window, 95.7% of them within 64 ticks of the side's best price; `window` below counts it again.
- The pool and the index are mapped on 4 KiB pages at first touch (`make_unique_for_overwrite`, `calloc`). Transparent huge pages are `madvise` on this kernel, with defrag `madvise` (read 2026-12-04T07:20:30Z), and nothing asks for them.
- Read on 2026-12-04 between 07:13Z and 07:20Z in the four builds of the explanation experiments (`nm -C`, `objdump -d`): in both `portable` and `native`, `run_bench` calls `dispatch<Handler<SortedLevels>&>` out of line, so `handler` and `latency` modes pay one call per message in both builds. Only `decode`'s visitor differs between `-O2` (inlined) and `-O3` (called).

## Labels

Each label names the commit that adds its change; RESULTS.md gives the hashes.

| Label | What it adds |
|---|---|
| `base` | `801025c`, the start of v2 development |
| `split` | the last commit of Part 1: the book separated from the study |
| `inline` | `dispatch` forced inline |
| `search` | one index search per message |
| `huge` | 2 MiB pages for pool, index and level arena; pool and index touched at construction |
| `prefetch` | the index slot of a message 8 frames ahead prefetched |
| `window` | `ArrayLevels` recentres its window |
| `tip` | the last kept commit, with the default level structure that D009's comparison chooses |

## Method

### Builds and inputs

- Builds `native` and `portable` from the presets (PROTOCOL.md 6.2), target `itchl3` only, GCC 13.3.0, from the pinned dependency sources already on this machine (no download), at nice 19 with 4 jobs, 0 warnings each. Each label is a git clone at its commit, made from a bundle of this branch with the tag `protocol-freeze` and clean when built. A run on the main file appends to the clone's `bench-results/final/runs.jsonl`, after which the clone is no longer clean, so every build of a slot is made before its first run.
- Inputs: `20191230.BX_ITCH_50.gz` (BX) and `12302019.NASDAQ_ITCH50.gz` (the main file, v1's final file), both development data from v2 on, read through links in `data/`. Correctness runs: `bench-results/dev-slot-1/slot.check.json` and `bench-results/final/check.json`. Peaks 76,126 and 1,924,078. The 2020-01-30 files are not touched.

### Runs

- As the explanation experiments ran them (`bench-results/explain/PLAN.md`, "What runs, and how"), which is PROTOCOL.md section 6: pinned to vCPU 2; one warm-up run of every configuration; 10 rounds, `latency` in rounds 1 to 5 only, the list rotated by one position per round; validity by section 6.7, through `invalid_reason` of `tools/bench_summary.py`, against each label's own commit and flags; figures are the median, minimum and maximum over valid rounds, with at least 8 of 10 or 4 of 5; two configurations differ only if their ranges do not overlap. `/usr/bin/time` around every process records faults, peak resident memory and context switches.
- Level structure `sorted` and the file's own peak unless a configuration says otherwise.
- Jobs of at most about 15 minutes. A configuration's rounds may therefore be split over two or three jobs of the same slot: its warm-up run is in the first, and each job passes its own precheck (section 6.6, `scripts/precheck.ps1` then `scripts/precheck.sh`, three attempts 5 minutes apart). Every run starts only while the slot marker file exists (it marks the machine as reserved for timing); if the file is gone, the job stops and is run again whole, in a new directory, in a later slot.
- Scripts: those of the explanation experiments (`bench-results/explain/code/`), copied to `code/` here and extended to several labels per slot: `build.sh`, `job.sh`, `run.sh`, `slot.sh` and `v2dev.py` (schedule, record, summary). Before the first slot every job runs on a synthetic file (`tools/synth_a1.py`) under a fake marker, so the scripts are tested without a figure of either real file.
- Records, committed after each slot as a whole: `runs.jsonl` (one line per run), one directory per job (prechecks, `machine.txt`, `schedule.txt`, every result file with its stderr and its `/usr/bin/time` output), `itchl3-runlog.jsonl` (the start and end lines that `itchl3` writes for its runs on the main file, copied as written; `bench-results/final/runs.jsonl` keeps v1's record unchanged), `summary.json` and `objdump/`. Counts, times and digests only; no market data.

### Correctness after every change

Outside the slots, at nice 19 with at most 4 threads, on a fresh copy of the commit:

1. Tests in the presets `debug-asan`, `portable` and `native`: all pass, the allocation test included; 0 warnings; clang-format clean. CI's Clang, clang-tidy and libFuzzer jobs cannot run on this machine (no Clang); they run on main after the merge.
2. Each new test is run once against the code without its change, or with the behaviour it guards removed, and must fail with the message it states.
3. R-a and R-b on BX. `itchl3 check` with each of the three level structures: the report equals `base`'s apart from the build fields and the structure's name. `itchl3 dump` of BX's ten R-b symbols (PROTOCOL.md 5.3: SPY, QQQ, TQQQ, GDX, UVXY, IWF, USB, KR, RPAI, ZYME) at depth 5 with each structure: every file byte-equal to `base`'s (SHA-256). `tools/compare.py` as PROTOCOL.md section 5 runs it, against the rows of martinobdl/ITCH and MeatPy, made once from `base` with the pinned builds already on this machine (`scripts/martinobdl.sh`, `tools/meatpy_dump.py`): R-a and R-b met, with `base`'s counts. Reports, SHA-256s and comparison summaries go to `verify/LABEL/`; rows are deleted after use.
4. The main file. Every valid timed run's state digests equal the correctness run's (PROTOCOL.md 6.7), so every slot checks the book on the main file too. `itchl3 check` on the main file once at `split` and once at `tip`: the report equals `bench-results/final/check.json` apart from the build fields.

A change that fails any of these is fixed before it goes into a slot.

### Keeping a change

- Each change is kept or dropped by its own rule below, read from its slot. A dropped change is undone by a revert commit, so the commit its runs name stays in the history.
- The changes of one slot are measured as a chain, each against the one before it. If a change is dropped, those measured after it keep their verdicts as measured on top of it; the next slot measures the kept code again as its starting point, and the last slot compares `base` with `tip`.
- Faster or slower is said only when the ranges are apart.

## Part 1. Restructure, behaviour unchanged

Commits, each building, passing the tests and the checks above:

1. **A `PriceLevels` concept.** The six operations of the three level structures and their result types become a C++20 concept, checked by `static_assert` for all three; every structure takes `(Arena&, const LevelsConfig&)`, which replaces the `is_constructible_v` test.
2. **Payloads as spans.** `std::span<const std::uint8_t>` through the frame reader, `dispatch`, the book and the checks; each message's `decode` takes a fixed-extent span of its length, so the length per type is part of the type.
3. **The book and its listener.** The stock locate count and the type index move next to the messages. `Book<Levels, Listener>` holds every symbol's book, the pool and the index, applies each book message, and calls its listener, a template parameter called inline, at each event: an order added, executed, canceled, deleted or replaced, a level changed, added or removed, and a message refused with its kind (unknown reference, other locate, too many shares, reference already live). The default listener does nothing, so a program that uses the book pays for none of it. The R-a counters become a listener in the study: A1 kinds by type, the A2 classes with the market hours and trading states they need, A3, the `C` counts and the orders added with 0 shares. `Handler` goes.
4. **Three targets.** `itchl3::book`: messages, framing, gzip input, pool, index, arena, levels and `Book`. `itchl3::study`: checks C1 to C6, the R-a listener, the state digest, `check`, `dump`, the distance recorder and JSON. The `itchl3` executable over an internal library: command line, `bench`, the guard, the run log, SHA-256 and the timer. The subdirectory consumer test links `itchl3::book` alone.
5. **One dispatch per frame in `check` and `dump`.** Each frame is checked against the length table and decoded once; the decoded message goes to the checks, the book and the dump.
6. **The digest outside the timed part.** A switch in the study: `check` and `dump` compute the digest inside each System Event, as now. `bench` turns it off and computes the digest right after the System Event's message, outside the timed part, and reports each digest's cycles and time apart. Every timed run's digests are still checked against the correctness run's. From `split` on, timed figures no longer include a diagnostic.
7. **Queries.** On the book: `best(locate, side)`, `depth(locate, side, span<LevelView>)` and a symbol table filled from Stock Directory messages (locate to symbol and back). Beside the pull reader: a push parser, `FrameParser::feed(span)`, for a source that delivers bytes in pieces; a test feeds a stream cut at every byte position and requires the frames and offsets of the pull reader.

Install rules and a package config come with packaging, after these changes.

The bench runs the book with the R-a listener, the same work as v1's `Handler`, so `base` and `split` are compared on equal work. A figure for the book alone is not part of this plan.

### Slot 1: `base` against `split`

Configurations: on BX, `handler` and `latency` for both labels, and `decode` in `native` and `portable` for both; on the main file, `handler` and `latency` for both. `objdump/` adds the per-message loop of `handler` mode in both labels, by instruction count and calls.

`split`'s `handler` throughput is compared with `base`'s after adding its digests' cycles back to its timed cycles, which puts the work of `base`'s timed part back in. Percentiles of the time per message are compared as measured: six System Events are too few to move a percentile up to p99.99 measurably (the slowest 0.01% are 2,916 messages on BX and 26,874 on the main file). The maximum is reported apart.

Prediction:
- `handler` with the digests added back, and `latency` p50, p99, p99.9 and p99.99: no difference shown, on both files.
- `decode`, both builds, BX: no difference shown. If spans change what GCC inlines, a difference can appear; the disassembly then shows it.
- `split` as measured: on the main file the maximum falls from about 95 ms to under 5 ms and is not a System Event; the digest times come out at 80 to 120 ms for `M`, 12 to 20 ms for `Q` and 3 to 7 ms for `E` (the explanation experiments' E5); `handler` throughput as measured is 0.2% to 0.4% above the figure with the digests added back (about 115 ms in about 40 s).

Rule, read from `handler` with the digests added back and `latency` p50 and p99 on both files: `split` lands if none of them is slower than `base`. A slower one is traced in the disassembly against `base`, fixed, and measured again in a later slot, before any change for speed. A faster one is reported with what the disassembly shows.

## Part 2. Changes for speed

In this order. `huge` comes before `prefetch`: measured first, 2 MiB pages test the TLB part of the gap on code without prefetching, which would hide part of the same misses; the prefetch is then measured on the memory layout it will run on.

### `inline`: force `dispatch` inline

- Change: `dispatch` is declared `[[gnu::always_inline]]`, so the switch and the decoding sit in every loop that calls it, at every optimisation level. The disassembly confirms no out-of-line call in the `decode`, `handler` and `latency` loops of both builds.
- Why: the explanation experiments inferred from the disassembly one call per message at `-O3` in `decode`; the `handler` path calls `dispatch` out of line in both builds (Starting point).
- If at `split` GCC already inlines the `decode` visitor at `-O3` (slot 1's disassembly), the intervention runs the other way: a build with `[[gnu::noinline]]`, measured and not kept, tests the same mechanism.
- Prediction: `decode` in `native` faster by 10% to 20% on both files (the main file's 7.41 ns per message falling to 6.35 ns would be 16.7%), its range then overlapping `portable`'s or above it; `decode` in `portable` no difference shown; BX `handler` no difference shown, or faster by up to 5% (one call in 42.7 ns per message); BX `latency` p50 and p99 no difference shown.
- The mechanism is confirmed by intervention if `native` `decode` becomes faster and its range then overlaps or lies above `portable`'s, on both files; it accounts for part of the gap if `native` becomes faster but stays below `portable` with ranges apart; it is not confirmed if no difference is shown.
- Keep if `native` `decode` is faster on both files and no configuration is slower.

### `search`: one index search per message

- Change: `OrderIndex::find_slot` returns the probe position, either the order's slot or the empty slot that ends its probe run, and `insert_at` and `erase_at` use it. An add probes once and checks the index's capacity once. `E`, `C`, `X`, `D` and `U` keep the position from their lookup and erase there. A reduction or removal finds the order's level once and passes it on, and an emptied level is erased at its position: an index in the sorted array, a slot in the window; the map erases by key as before. For `U` the new reference is probed again after the original is erased, since backward-shift deletion can move an entry in front of the empty slot found before; a test puts both references in one probe run.
- Why: per message the book searches two to four times where one search and direct access would do. 98% of the main file's messages are `A`, `D` or `U` (`bench-results/final/check.json`: 43.6%, 42.6%, 8.1%).
- Prediction: BX `handler` faster by 3% to 10% (2 to 4 ns of 42.7; the probes saved hit lines already in L1); main file `handler` faster by 1% to 4%, ranges possibly overlapping (the first probe's miss stays); BX `latency` p50 lower by 1 to 4 ns; main file `latency` no difference shown.
- Keep unless a configuration is slower.

### `huge`: 2 MiB pages, pool and index touched at construction

- Change: pool, index and level arena become 2 MiB-aligned anonymous mappings with `madvise(MADV_HUGEPAGE)`. Pool and index are written once per 4 KiB page in the constructor. The arena is not: its use is not known at start, and touching all 512 MiB would add 512 MiB to every run; its first touches come in 2 MiB pieces, about 25 on the main file (50.1 MiB used). `bench` reports the minor faults between the start and the end of its message loop and the process's huge-page bytes after construction (`AnonHugePages` of `/proc/self/smaps_rollup`). No allocation is added after start.
- Why: E1's 19.7 ns from the index's spread holds cache misses and TLB misses, which E1 did not separate; on the main file the pool (58.7 MiB touched) and the arena (50.1 MiB) add to it. Pool and index take 32,768 pages of 4 KiB and 64 of 2 MiB. Faults cost 0.27% (E2), so this tests the TLB part.
- Prediction: huge-page bytes at least the pool's and the index's in every run; minor faults of a main file `handler` run from about 62,600 to under 2,000 (a `decode` run takes about 920); main file `handler` faster by 3% to 12%; BX at peak 1,924,078 (index 64 MiB) faster by 3% to 15%; BX at 76,126 no difference shown; main file `latency` p50 lower by 5 to 25 ns, p99.99 no difference shown; peak resident memory of a main file `handler` run up by 5 to 10 MiB (the pool's 64 MiB touched whole); `check` and `dump`, whose pool and index take 512 MiB together (D007), then hold all of it from the start. Low confidence on the speed: under WSL2 the host's own translation of guest memory stays, and guest pages cannot change it.
- Keep if huge-page bytes cover at least 90% of pool and index in every run and no configuration is slower. If huge pages are not granted, the result is "not applied on this machine", and the change is kept only if no configuration is slower.

### `prefetch`: the index slot of a message 8 frames ahead

- Change: the frame loop of `check`, `dump` and `bench` looks 8 frames ahead within the block, and for a book message there the book prefetches the index slot at the home position of its reference (and of `U`'s new reference). Eight frames are at least 300 ns ahead at BX's 42.7 ns per message, longer than a memory access, and few enough to stay in L1. The prefetch runs before each message, so in `latency` mode its cost falls in the block's time and not in the message's.
- Why: E1 found the index's spread costs 64 ns at the median in `latency` mode, which serialises messages, and 19.7 ns in `handler` mode, where misses overlap; a prefetch issued earlier can hide that miss. The pool access that follows depends on the index's answer and is not prefetched.
- Prediction: main file `handler` faster by 5% to 15%; BX at 1,924,078 faster by 10% to 35%; BX at 76,126 no difference shown, or slower by up to 3% (its index sits in cache); main file `latency` p50 lower by 10 to 50 ns.
- Keep if main file `handler` is faster and BX at 76,126 is not slower; otherwise revert.

### `window`: `ArrayLevels` recentres its window

- Change: occupancy of the 256-tick window lives in a 256-bit mask (four words), a slot shrinks to the 24-byte `Level`, and the best and next levels come from `countl_zero` and `countr_zero`. When a side's best tick leaves the middle half of the window, the window recentres on it: levels that fall outside move to the sorted array, and levels of the sorted array inside the new window move in. A const query `in_window(price)` and a count of recentrings make the policy testable. A test rests a stub quote far from the market, then trades at the market, and requires the market's levels to be in the window; it fails on the code before `window`.
- Why: D009 describes a window that moves with prices; the code never moves a window that holds a level.
- Counted outside the slot, by a probe in `code/` on BX: lookups served by the window and by the sorted array, at the kept commit before `window` (through a copy of its header with `in_window` added) and at `window`.
- Prediction: lookups served by the sorted array from about 575 per mille to under 50; fewer than one recentring per 1,000 messages; `array` `handler` on BX faster by 15% to 40% and its `latency` p99 lower; arena use unchanged (a window of 256 slots still takes one 8 KiB block). In D009's comparison `sorted` stays the default: `array`'s range below `sorted`'s, or overlapping it with a higher median p99 (low confidence).
- Keep the recentring if `array`'s `handler` on BX is not slower and the sorted array serves under 100 per mille of lookups; otherwise revert it and correct D009's text to the policy the code has.
- Then D009's comparison runs again on BX with the kept code: `map`, `sorted` and `array`, `handler` 10 rounds and `latency` 5 rounds, chosen by the rule of PROTOCOL.md 6.8. A dated update line on D009 says what the v1 comparison measured (a window that moved only when empty), what this one measured and which structure is the default. If the default changes, `tip` is the commit that changes it.

### Slot 4's comparison of `base` and `tip`

The last slot measures `base` and `tip` together on both files (`handler`, `latency`, `decode` in `native`), so the phase's before and after come from one slot. `tip`'s `handler` throughput is reported as measured and with its digests added back.

## Slots and machine time

Run times from the explanation experiments' slot: BX `decode` 4.1 s, `handler` 5.5 s, `latency` 7.5 s; main file `decode` 18.2 s, `handler` 58.3 s, `latency` 81.7 s; about 2 minutes per job for the prechecks, the machine record and the inputs' SHA-256.

| Slot | Job | File | Configurations | Runs | Minutes |
|---|---|---|---|---|---|
| 1 | `s1-bx` | BX | `handler`, `latency` × {`base`, `split`}; `decode` `native` and `portable` × {`base`, `split`} | 78 | 9 |
| 1 | `s1-main-h1`, `s1-main-h2` | main | `handler` × {`base`, `split`}: warm-up and rounds 1 to 5; rounds 6 to 10 | 12, 10 | 14, 12 |
| 1 | `s1-main-l1`, `s1-main-l2` | main | `latency` × {`base`, `split`}: warm-up and rounds 1 to 2; rounds 3 to 5 | 6, 6 | 10, 10 |
| 2 | `s2-bx` | BX | `decode` `native` and `portable` × {`split`, `inline`}; `handler`, `latency` × {`split`, `inline`, `search`} | 95 | 11 |
| 2 | `s2-main-decode` | main | `decode`: `native` `split`, `native` `inline`, `portable` `inline` | 33 | 12 |
| 2 | `s2-main-h1`, `s2-main-h2` | main | `handler` × {`inline`, `search`}, split as in slot 1 | 12, 10 | 14, 12 |
| 2 | `s2-main-l1`, `s2-main-l2` | main | `latency` × {`inline`, `search`}, split as in slot 1 | 6, 6 | 10, 10 |
| 3 | `s3-bx` | BX | `handler`, `latency` × {`search`, `huge`, `prefetch`} × peaks 76,126 and 1,924,078 | 102 | 13 |
| 3 | `s3-main-h1` to `h3` | main | `handler` × {`search`, `huge`, `prefetch`}: warm-up and rounds 1 to 3; 4 to 7; 8 to 10 | 12, 12, 9 | 14, 14, 11 |
| 3 | `s3-main-l1`, `s3-main-l2` | main | `latency` × {`search`, `huge`, `prefetch`}: warm-up and rounds 1 to 2; 3 to 5 | 9, 9 | 14, 14 |
| 4 | `s4-bx-levels` | BX | `handler`, `latency` × {`map`, `sorted`, `array` at `window`; `array` at the kept commit before it} | 68 | 10 |
| 4 | `s4-bx-confirm` | BX | `handler`, `latency`, `decode` `native` × {`base`, `tip`} | 56 | 7 |
| 4 | `s4-main-decode` | main | `decode` `native` × {`base`, `tip`} | 22 | 9 |
| 4 | `s4-main-h1`, `s4-main-h2` | main | `handler` × {`base`, `tip`}, split as in slot 1 | 12, 10 | 14, 12 |
| 4 | `s4-main-l1`, `s4-main-l2` | main | `latency` × {`base`, `tip`}, split as in slot 1 | 6, 6 | 10, 10 |

Machine time: slot 1 about 55 minutes, slot 2 about 70, slot 3 about 80, slot 4 about 70; about 4 hours 35 minutes in all, plus the gaps between jobs. Slot 1 runs after Part 1; slots 2 to 4 each after their changes pass the checks above. Outside the slots, per slot: builds of about 5 minutes per label and build, the test on a synthetic file (about 10 minutes), and the correctness checks of each change (about 15 minutes each).

## Departures, stated once

- From PROTOCOL v1: `/usr/bin/time` around every run; a configuration's rounds can span two or three jobs of one slot, each with its own precheck; from `split` on, `bench` computes the state digests outside the timed part, and comparisons with `base` add their time back. These are development results, judged against nothing in PROTOCOL v1, and change none of v1's results.
- From the explanation experiments' method: several labels in one slot, each built in its own clone.

## Added 2026-12-04 at 16:08Z, before its runs: `touch`, the level arena touched before the first message

- Starting point: since `huge` the level arena is mapped in 2 MiB pages and not touched, so its first touches fall inside the timed loop, 2 MiB at a time: 46 to 49 minor faults in the loop of a main file `handler` run and 22 to 25 on BX (slots 3 and 4), each timed outside the repository at 167 to 542 µs on average and 0.84 ms at worst (the second code review's probe). The main file's maximum time per message is 4.4 ms (2.2 to 9.4) at `tip` in slot 4, against 2.2 ms at `split` in slot 1.
- Change: `bench --arena-touch MIB` touches the first MIB mebibytes of the level arena, one byte per 4 KiB page, when the book is built, before the timed part (`BookConfig::arena_touch_bytes`). The slot passes 64 on the main file, whose sorted array used 50.1 MiB of arena in the explanation experiments, and 8 on BX (4,647,424 bytes in the first code review's count).
- Labels: `fixed`, 9c61b33, `tip`'s code with the fixes of the second code review, none of them a change for speed; `touch`, the commit that adds the option.
- Prediction: loop minor faults of a main file `handler` run fall by 20 to 30 and on BX by 2 to 4 (inferred: about 20 faults on each file are not the arena's, since BX takes 22 to 25 with about 3 arena pieces); `handler` throughput and `latency` p50 to p99.99 no difference shown on either file (the faults cost about 10 ms of a 36 s run); the main file's maximum time per message lower, its range below `fixed`'s (low confidence: it varied from 2.2 to 9.4 ms between rounds); peak resident memory of a main file `handler` run up by 10 to 16 MiB (64 MiB touched against about 50 MiB used).
- Keep if every `touch` run on the main file takes at least 20 fewer loop minor faults than the median `fixed` run, and no configuration is slower (`handler`; `latency` p50 and p99) on either file. The maximum is reported with no rule.
- Slot 5: on BX, `handler` and `latency` × {`fixed`, `touch`}, 34 runs in one job (`s5-bx`); on the main file, `handler` × {`fixed`, `touch`} split as in slot 1 (`s5-main-h1`, warm-up and rounds 1 to 5, 12 runs; `s5-main-h2`, rounds 6 to 10, 10 runs) and `latency` likewise (`s5-main-l1`, warm-up and rounds 1 to 2, 6 runs; `s5-main-l2`, rounds 3 to 5, 6 runs). Method and checks as above. About 50 minutes of jobs.
