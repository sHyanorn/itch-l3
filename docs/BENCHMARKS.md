# Benchmarks and results

Sections 1 to 10 report every result of version 1 of PROTOCOL.md, made when the project was named itch-book and its program `itchbook`, on the two files of 2019-12-30. The results on the final file, `12302019.NASDAQ_ITCH50.gz`, are judged by the criteria of PROTOCOL.md, which were tagged before that file was decompressed or decoded. The results on the development file, `20191230.BX_ITCH_50.gz`, are development results (PROTOCOL.md section 1.1). In sections 1 to 10, "PROTOCOL.md section N" is a section of version 1.

Sections 11 to 14 report version 2 of PROTOCOL.md on the held-out files of 2020-01-30, its run on a Linux container, and the comparison with other implementations under COMPARE.md. Section 15 points to the development results of version 3, and sections 16 and 17 report version 3 on its held-out file, `S112825-v50.txt.gz` of 2025-11-28, checked on one rented pod and timed on three. Sections 18 and 19 report version 4, which compares every symbol of `S112825-v50.txt.gz` and of the final file with two more implementations. Section 20 times the Python package beside itch-book and belongs to no protocol. None of the earlier versions' results changes. Every result is copied from a committed file, named beside it; times are UTC.

## Verdicts on the final file

| Criterion | Status | Source |
|---|---|---|
| Completeness (C1, C2, C3, C5) | met | `bench-results/final/check.json`, `completeness` |
| R-a | met: 0 A1 failures, 0 K4 messages | `bench-results/final/rb/summary.json`, `r_a` |
| R-b | met for each of the 10 symbols compared | `bench-results/final/rb/summary.json`, `r_b` |
| Benchmark configurations | 8 of 8 have figures | `bench-results/final-slot-1/summary.json`, `figures` |

Each verdict comes from the first complete run of its kind after the freeze (PROTOCOL.md section 1.6). No run on the final file was repeated, so no rerun stands beside them.

## 1. Machine

One laptop, as PROTOCOL.md section 6.1 describes it: Intel Core Ultra 7 256V with 4 performance cores and 4 low-power efficient cores, 8 threads, AVX2 without AVX-512, 16 GB LPDDR5X at 8533 MT/s; Windows 11; WSL2 with Ubuntu 24.04, 8 vCPUs and about 11 GiB of memory; GCC 13.3.0.

The slot on the final file recorded in `bench-results/final-slot-1/machine.txt`: kernel `6.18.58.1-microsoft-standard-WSL2`, compiler `gcc (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0`, 8 CPUs, 12 MiB of L3 cache, and `constant_tsc` and `nonstop_tsc` among the CPU flags, which the timer of PROTOCOL.md section 6.4 requires. Every timed run was pinned to vCPU 2; which physical core ran that vCPU was left to Windows (section 6.5).

## 2. Freeze and run log

The annotated tag `protocol-freeze` (tag object e0878b3) points to commit 416edac on `main`; its tagger date is 2026-12-03T18:22:42Z. The maintainer's own push record gives 2026-12-03T18:22:45Z for its push. GitHub's public activity list for the repository shows branch pushes only and no tag push. The first run on the final file started at 2026-12-04T01:09:25Z (`bench-results/final/runs.jsonl`, line 1).

Every `itchbook` run on the final file records commit 416edac in the run log, and every benchmark run's file records a clean tree that contains the tag (`build.clean` and `build.frozen` in `bench-results/final-slot-1/runs/`; `build.json`). The two script runs record the commit their clone was on: 6747dd1 for `scripts/martinobdl.sh` and ad31098 for `tools/meatpy_dump.py`. Both descend from 416edac and differ from it only in `docs/TASKS.md` and `bench-results/final/`.

The frozen set has not changed since the tag. Between 416edac and b8ec951, the commit that holds every result below, only `docs/TASKS.md` and files under `bench-results/` changed. No result is therefore marked "freeze broken" (section 1.7).

The tag's note names PROTOCOL.md, SPEC.md, DATA.md and the code as the frozen set. The frozen set is the one that PROTOCOL.md section 1.2 defines: PROTOCOL.md, SPEC.md sections 4 and 7, the code, and the choices of section 6.8. DATA.md and the other sections of SPEC.md are outside it. Since the tag, SPEC.md has not changed, and DATA.md has changed only in the final file's message count and uncompressed size, which its own text left to be filled in by `itchbook check` after the freeze.

No published result of another project on the final file was read before the freeze (PROTOCOL.md section 1.3).

`bench-results/final/runs.jsonl` holds 166 lines: 83 runs, each with a start line and an end line, every one with exit status 0 (section 7). It was committed after each top-level run outside the benchmark slot and once after the slot. `tools/compare.py` reads the rows that the three implementations wrote, not the final file or its decompressed copy, so section 1.5 does not log it; its output is `bench-results/final/rb/summary.json`.

The history of this repository from 2026-12-03T16:58:52Z on was rewritten to replace a local path in the records of three commits, and pushed to GitHub on 2026-12-06. Every rewritten commit kept its author and dates and, from 1ee20e2 on, its tree, and got a new identifier. `docs/commit-map.txt` maps every earlier commit and tag object cited in this repository to its current identifier. The tags `protocol-freeze`, `protocol-v2`, `compare-v1` and `v1.0.0` were made again on the mapped commits with their original tagger dates and messages, and the earlier commits and tag objects could be fetched from GitHub on 2026-12-16 by the full identifiers in that file.

## 3. Method

The method is PROTOCOL.md section 6. What matters for reading the figures:

- Builds: `portable` (`-O2 -DNDEBUG`) and `native` (`-O3 -march=native -DNDEBUG`), from the same commit, with the choices of section 6.8: `memcpy` decoding, zlib-ng 2.3.3 linked statically, and the sorted array as the level structure.
- `inflate` times decompression only; its messages per second divide the correctness run's message count by that time. `decode` times framing and decoding and leaves decompression out of the timed part. `handler` times framing, decoding and the book and also leaves decompression out; each run file also records the wall time end to end, from opening the file to the last message (`wall_ns`). `latency` times every message; the time of a System Event message includes its state digest.
- Each slot runs one warm-up round of every configuration (round 0, not counted), then 10 rounds; `latency` runs in rounds 1 to 5 only. A figure is the median over valid rounds with the minimum and maximum. Two configurations are called different only if their ranges do not overlap (section 6.5).
- The timer is the time stamp counter, calibrated against `CLOCK_MONOTONIC` over 1 s before and after each run. A percentile is the lower bound of its histogram bucket, which is less than 0.8% wide. The cost of an empty timed region is reported and not subtracted (section 6.4).

The slot on the final file ran from 2026-12-04T01:52:36Z to 02:41:52Z (`bench-results/final-slot-1/machine.txt`). Its precheck passed on the first attempt (`precheck.txt`, `precheck-windows.txt`): WSL had been up for 362 s, its 1-minute load average was 0.00, Windows' CPU samples summed to 19,432 hundredths over 60 of 60 samples (the pass mark is below 60,000), the laptop was on mains power, and the Windows check was written 4 s before the WSL check. All 78 runs were valid and none was repeated (`runs.jsonl`).

## 4. Final file: completeness and R-a

From `bench-results/final/check.json`: 3,524,013,057 input bytes in 1 gzip member, 8,251,407,909 decompressed bytes, 268,744,780 messages.

| Check | Result | Status |
|---|---|---|
| C1 | Every payload had its type's length | met |
| C2 | CRC-32 and length of the gzip member correct; the stream ends at the end of a frame | met |
| C3 | First message System Event `O`, last `C`; `O`, `S`, `Q`, `M`, `E`, `C` once each, in that order | met |
| C4 | No end frame after the last message | reported |
| C5 | 0 messages with an unannounced stock locate code | met |
| C6 | 0 timestamp decreases | reported |

Messages by type:

| `S` | `R` | `H` | `Y` | `L` | `V` | `W` | `K` | `J` | `h` | `A` |
|---|---|---|---|---|---|---|---|---|---|---|
| 6 | 8,906 | 8,966 | 9,013 | 215,161 | 1 | 0 | 3 | 34 | 0 | 117,145,568 |

| `F` | `E` | `C` | `X` | `D` | `U` | `P` | `Q` | `B` | `I` | `N` |
|---|---|---|---|---|---|---|---|---|---|---|
| 1,485,888 | 5,722,824 | 99,917 | 2,787,676 | 114,360,997 | 21,639,067 | 1,218,602 | 17,836 | 0 | 4,024,315 | 0 |

R-a (`r_a` in `check.json`; K3 and K4 after R-b in `rb/summary.json`):

- A1: 0 failures of any kind.
- A2: 5,722,824 `E` messages passed A1 and all 5,722,824 were at the best price of their side. K1, K2, K3 and K4 hold 0 messages in every symbol.
- `C` messages passing A1: 91,408 printable at the best price, 0 printable not at it, 8,236 non-printable at it, 273 non-printable not at it.
- A3 (information): 5,712,259 of the 5,722,824 `E` messages that passed A2 named the order at the head of its queue.
- Trade messages: 1,218,602 `P`, 17,836 `Q`, 0 `B`.
- Peak live orders over the file: 1,924,078. Live orders after the last message: 0. Orders added with 0 shares: 0.

The report's `symbols` list has 8,907 entries; 8,892 symbols have at least one book message, so N is 8,892 for the ranking of R-b (`ranking.n`).

## 5. Final file: R-b

The ranks compared are 1, 2, 3, 5, 10, 30, 100, 300, 1000 and 3000 (PROTOCOL.md section 5.3). From `bench-results/final/rb/summary.json`; MeatPy's per-symbol times also in `rb/meatpy-runs.jsonl`, martinobdl/ITCH's in `rb/martinobdl-runs.jsonl`:

| Rank | Symbol | Rows | Agree | Unpaired | R2 | R1 | High-priced rows (all Agree) | MeatPy exceptions | martinobdl/ITCH, s | MeatPy, s | Status |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | QQQ | 2,373,946 | 2,373,946 | 0 | 0 | 0 | 0 | 10 | 35.143 | 100.235 | met |
| 2 | SPY | 2,132,141 | 2,132,141 | 0 | 0 | 0 | 0 | 0 | 24.031 | 73.459 | met |
| 3 | IWM | 1,938,573 | 1,938,573 | 0 | 0 | 0 | 0 | 0 | 23.207 | 56.17 | met |
| 5 | AAPL | 1,512,179 | 1,512,179 | 0 | 0 | 0 | 0 | 24 | 23.947 | 131.624 | met |
| 10 | XLK | 942,648 | 942,648 | 0 | 0 | 0 | 781 | 0 | 19.82 | 40.745 | met |
| 30 | VNQ | 648,510 | 648,510 | 0 | 0 | 0 | 0 | 0 | 17.57 | 39.619 | met |
| 100 | EFA | 351,458 | 351,458 | 0 | 0 | 0 | 0 | 0 | 16.672 | 34.584 | met |
| 300 | URBN | 179,352 | 179,352 | 0 | 0 | 0 | 9 | 0 | 15.172 | 30.594 | met |
| 1000 | GPRO | 58,817 | 58,817 | 0 | 0 | 0 | 0 | 1 | 14.373 | 30.196 | met |
| 3000 | SPTI | 15,113 | 15,113 | 0 | 0 | 0 | 353 | 0 | 14.625 | 27.246 | met |

- Every row of every symbol agreed with both references. No symbol had an alignment mismatch, an unpaired row with either reference, or a K3 candidate. The list of R2 mechanisms is empty (`mechanisms`), so an R2 row would have been unexplained; there was none.
- Every MeatPy exception is an `ExecutionPriorityExceptionList`. MeatPy raises it after applying each execution (PROTOCOL.md section 5.2), and the rows of QQQ, AAPL and GPRO agree with this book's in every row. Exceptions are reported and do not decide the status (section 5.7).
- martinobdl/ITCH's time is one `BookConstructor` run per symbol, each with exit status 0. MeatPy's time per symbol is its second pass over the intermediate file. Its first pass, shared by the ten symbols, read the whole 8,251,407,909-byte decompressed stream as 268,744,780 messages, found no end frame, and took 669.726 s (`rb/meatpy-runs.jsonl`, line 1). Section 5.7 asks for each reference's wall time per symbol and did not foresee a shared pass, so the first pass is reported once, beside the per-symbol times.

## 6. Final file: benchmarks

From `bench-results/final-slot-1/summary.json`; messages per second, median over valid rounds (minimum to maximum):

| Mode | Valid rounds | `portable` | `native` | |
|---|---|---|---|---|
| `inflate` | 10 of 10 each | 19,341,970 (19,074,176 to 19,387,341) | 19,298,518 (19,217,462 to 19,349,194) | no difference shown |
| `decode` | 10 of 10 each | 158,133,568 (156,453,649 to 158,789,997) | 134,951,774 (134,552,484 to 135,462,700) | ranges do not overlap |
| `handler` | 10 of 10 each | 6,636,590 (6,547,774 to 6,654,418) | 6,752,563 (6,683,455 to 6,793,663) | ranges do not overlap |
| `latency` | 5 of 5 each | 4,335,399 (4,323,357 to 4,346,644) | 4,346,342 (4,317,751 to 4,353,976) | no difference shown |

The empty timed region cost a median p50 of 13 ns and p99 of 15 ns in every configuration. Per-run wall times end to end are in section 7; the summary gives no median for them, and none is reported.

Time per message in `latency` mode, over all messages: p99 595 ns (593 to 600) in `native` and 600 ns (600 to 603) in `portable`, so no difference is shown. By type, in nanoseconds, median (minimum to maximum) over 5 rounds; the types with no message in the file (`W`, `h`, `B`, `N`) have no row.

`native`:

| Type | Message | p50 | p90 | p99 | p99.9 | p99.99 | Maximum |
|---|---|---|---|---|---|---|---|
| All | | 171 (171 to 173) | 363 (363 to 365) | 595 (593 to 600) | 1,337 (1,337 to 1,356) | 15,038 (14,961 to 15,580) | 93,374,827 (92,302,581 to 95,219,332) |
| `S` | System Event | 54,573 (48,682 to 65,426) | 93,350,906 (92,077,188 to 94,620,688) | as p90 | as p90 | as p90 | 93,374,827 (92,302,581 to 95,219,332) |
| `R` | Stock Directory | 19 (18 to 19) | 20 (19 to 20) | 21 (20 to 21) | 26 (26 to 27) | 46 (29 to 87) | 46 (29 to 87) |
| `H` | Stock Trading Action | 20 (19 to 20) | 21 (21 to 21) | 30 (29 to 31) | 390 (307 to 431) | 1,560 (1,177 to 7,209) | 1,567 (1,180 to 7,228) |
| `Y` | Reg SHO Short Sale Price Test | 18 (17 to 18) | 18 (18 to 18) | 23 (23 to 23) | 26 (25 to 26) | 33 (28 to 49) | 33 (28 to 49) |
| `L` | Market Participant Position | 18 (17 to 18) | 18 (18 to 18) | 19 (19 to 21) | 23 (23 to 50) | 27 (27 to 53) | 7,621 (5,642 to 144,928) |
| `V` | MWCB Decline Level | 24 (23 to 36) | 24 (23 to 36) | 24 (23 to 36) | 24 (23 to 36) | 24 (23 to 36) | 24 (23 to 36) |
| `K` | IPO Quoting Period Update | 23 (23 to 24) | 24 (24 to 24) | 24 (24 to 24) | 24 (24 to 24) | 24 (24 to 24) | 24 (24 to 24) |
| `J` | LULD Auction Collar | 23 (23 to 24) | 25 (24 to 25) | 27 (25 to 27) | 27 (25 to 27) | 27 (25 to 27) | 27 (25 to 27) |
| `A` | Add Order | 164 (164 to 164) | 214 (213 to 214) | 331 (331 to 336) | 663 (658 to 678) | 14,263 (14,186 to 14,728) | 768,140 (689,508 to 2,197,562) |
| `F` | Add Order with MPID | 167 (167 to 167) | 242 (241 to 243) | 736 (731 to 741) | 2,170 (2,151 to 2,199) | 22,945 (22,634 to 23,410) | 311,134 (163,079 to 2,173,752) |
| `E` | Order Executed | 176 (175 to 176) | 431 (428 to 436) | 564 (559 to 569) | 707 (692 to 712) | 15,038 (14,573 to 15,348) | 396,512 (216,294 to 449,700) |
| `C` | Order Executed With Price | 105 (103 to 107) | 351 (346 to 356) | 545 (537 to 554) | 697 (687 to 741) | 13,410 (11,317 to 17,364) | 68,282 (17,549 to 75,303) |
| `X` | Order Cancel | 102 (102 to 103) | 306 (306 to 310) | 486 (486 to 499) | 649 (649 to 673) | 11,938 (11,627 to 12,712) | 188,320 (95,710 to 271,951) |
| `D` | Order Delete | 192 (191 to 193) | 404 (404 to 409) | 576 (574 to 583) | 746 (741 to 770) | 15,116 (15,038 to 15,658) | 1,204,434 (1,024,702 to 2,311,814) |
| `U` | Order Replace | 310 (310 to 312) | 559 (557 to 561) | 1,240 (1,235 to 1,249) | 2,364 (2,354 to 2,422) | 17,674 (17,519 to 18,526) | 702,696 (673,699 to 2,426,577) |
| `P` | Trade (non-cross) | 23 (23 to 24) | 25 (25 to 25) | 27 (27 to 27) | 31 (31 to 40) | 110 (95 to 115) | 64,951 (43,330 to 2,235,874) |
| `Q` | Cross Trade | 24 (23 to 24) | 26 (26 to 26) | 28 (28 to 30) | 39 (33 to 67) | 132 (127 to 164) | 155 (132 to 47,659) |
| `I` | NOII | 18 (18 to 18) | 23 (23 to 23) | 26 (25 to 26) | 28 (27 to 29) | 68 (56 to 73) | 76,830 (69,300 to 185,250) |

`portable`:

| Type | Message | p50 | p90 | p99 | p99.9 | p99.99 | Maximum |
|---|---|---|---|---|---|---|---|
| All | | 173 (171 to 173) | 363 (363 to 365) | 600 (600 to 603) | 1,317 (1,308 to 1,317) | 15,038 (14,883 to 15,271) | 119,600,878 (118,301,908 to 126,973,298) |
| `S` | System Event | 40,620 (37,519 to 44,651) | 119,387,468 (118,117,613 to 126,373,270) | as p90 | as p90 | as p90 | 119,600,878 (118,301,908 to 126,973,298) |
| `R` | Stock Directory | 18 (18 to 20) | 18 (18 to 21) | 18 (18 to 21) | 23 (23 to 29) | 26 (26 to 47) | 26 (26 to 47) |
| `H` | Stock Trading Action | 19 (19 to 22) | 20 (20 to 23) | 32 (29 to 39) | 284 (226 to 380) | 1,676 (1,114 to 8,333) | 1,677 (1,114 to 8,354) |
| `Y` | Reg SHO Short Sale Price Test | 18 (17 to 19) | 18 (18 to 21) | 23 (23 to 24) | 26 (26 to 28) | 32 (29 to 104) | 32 (29 to 104) |
| `L` | Market Participant Position | 18 (17 to 18) | 18 (18 to 19) | 19 (18 to 20) | 23 (23 to 26) | 27 (27 to 31) | 9,574 (7,531 to 12,085) |
| `V` | MWCB Decline Level | 23 (23 to 24) | 23 (23 to 24) | 23 (23 to 24) | 23 (23 to 24) | 23 (23 to 24) | 23 (23 to 24) |
| `K` | IPO Quoting Period Update | 24 (23 to 25) | 24 (23 to 27) | 24 (23 to 27) | 24 (23 to 27) | 24 (23 to 27) | 24 (23 to 27) |
| `J` | LULD Auction Collar | 23 (23 to 24) | 25 (24 to 26) | 27 (26 to 28) | 27 (26 to 28) | 27 (26 to 28) | 27 (26 to 28) |
| `A` | Add Order | 165 (165 to 167) | 216 (215 to 218) | 339 (336 to 339) | 649 (644 to 654) | 14,263 (14,263 to 14,496) | 726,696 (682,797 to 1,944,935) |
| `F` | Add Order with MPID | 168 (167 to 168) | 245 (243 to 245) | 712 (707 to 717) | 2,131 (2,034 to 2,151) | 22,325 (21,085 to 22,635) | 354,784 (159,706 to 484,406) |
| `E` | Order Executed | 174 (173 to 174) | 404 (404 to 406) | 562 (562 to 564) | 702 (702 to 707) | 14,651 (14,496 to 14,961) | 286,737 (200,904 to 670,043) |
| `C` | Order Executed With Price | 100 (99 to 101) | 346 (346 to 348) | 547 (545 to 552) | 687 (683 to 697) | 13,333 (11,705 to 15,814) | 66,257 (24,608 to 128,334) |
| `X` | Order Cancel | 102 (102 to 102) | 306 (305 to 306) | 501 (499 to 503) | 654 (654 to 663) | 11,860 (11,550 to 12,868) | 182,988 (161,631 to 564,559) |
| `D` | Order Delete | 192 (191 to 193) | 406 (406 to 409) | 586 (583 to 588) | 750 (750 to 765) | 15,038 (14,961 to 15,348) | 745,841 (611,523 to 1,014,584) |
| `U` | Order Replace | 308 (308 to 310) | 559 (559 to 562) | 1,216 (1,211 to 1,216) | 2,296 (2,286 to 2,306) | 17,596 (17,286 to 17,984) | 791,285 (493,189 to 2,316,480) |
| `P` | Trade (non-cross) | 24 (24 to 24) | 26 (26 to 26) | 28 (28 to 29) | 35 (34 to 46) | 130 (129 to 142) | 68,357 (59,503 to 203,683) |
| `Q` | Cross Trade | 24 (23 to 24) | 26 (26 to 26) | 27 (27 to 28) | 34 (33 to 57) | 131 (77 to 159) | 158 (121 to 8,721) |
| `I` | NOII | 18 (18 to 18) | 23 (23 to 24) | 26 (25 to 26) | 29 (28 to 31) | 68 (58 to 76) | 114,127 (64,544 to 171,292) |

In both builds the maximum over all messages is the maximum of the 6 System Event messages (`messages_by_type.S` in `check.json`), whose times include their state digests. With 6 messages, their p90 to p99.99 all fall in the bucket of the largest, so the table gives that value once.

## 7. Every run in the run log

`bench-results/final/runs.jsonl`, 2026-12-04. Lines are the start line and the end line of each run.

| Lines | Run | Commit | Start | End |
|---|---|---|---|---|
| 1, 2 | `itchbook check` | 416edac | 01:09:25Z | 01:10:27Z |
| 3, 4 | `itchbook dump` | 416edac | 01:10:54Z | 01:12:04Z |
| 5, 8 | `scripts/martinobdl.sh` | 6747dd1 | 01:12:20Z | 01:16:59Z |
| 6, 7 | `itchbook inflate` | 416edac | 01:12:20Z | 01:13:05Z |
| 9, 10 | `tools/meatpy_dump.py` | ad31098 | 01:17:25Z | 01:38:00Z |

- `itchbook check`: complete (`completed` in `check.json`); the run that counts for completeness and R-a.
- `itchbook dump`: complete (`completed` in `rb/dump.json`); 10 row files, each hashed in the end line.
- `scripts/martinobdl.sh`: complete; it wraps the `itchbook inflate` run on lines 6 and 7, which wrote the decompressed copy, and ten `BookConstructor` runs, each with exit status 0. Section 1.5 says a script wraps each martinobdl/ITCH run; this script wraps the ten in one pair of lines with one exit status, and each run's own exit status and time are in `rb/martinobdl-runs.jsonl`, whose SHA-256 is in the end line.
- `tools/meatpy_dump.py`: complete; `completed` is true for all 10 symbols (`rb/meatpy-runs.jsonl`).

The benchmark slot's 78 runs follow. Round 0 is the warm-up. Every run had exit status 0 and was valid (`bench-results/final-slot-1/runs.jsonl`); the timed part, messages per second and wall time are `ns`, `messages_per_second` and `wall_ns` in each run's file under `bench-results/final-slot-1/runs/`. An `inflate` run's file holds no message count, so it has no messages per second of its own.

| Lines | Round | Configuration | Start | End | Timed part, ns | Messages per second | Wall time, ns |
|---|---|---|---|---|---|---|---|
| 11, 12 | 0 | inflate-portable | 01:52:38Z | 01:52:55Z | 13,974,847,858 |  |  |
| 13, 14 | 0 | decode-portable | 01:52:55Z | 01:53:13Z | 1,728,385,239 | 155,488,934 |  |
| 15, 16 | 0 | handler-portable | 01:53:13Z | 01:54:10Z | 40,740,818,720 | 6,596,450 | 55,135,920,190 |
| 17, 18 | 0 | latency-portable | 01:54:10Z | 01:55:29Z | 62,117,803,991 | 4,326,372 | 76,388,791,158 |
| 19, 20 | 0 | inflate-native | 01:55:29Z | 01:55:45Z | 14,032,029,219 |  |  |
| 21, 22 | 0 | decode-native | 01:55:45Z | 01:56:04Z | 2,017,897,009 | 133,180,622 |  |
| 23, 24 | 0 | handler-native | 01:56:04Z | 01:57:01Z | 40,376,839,749 | 6,655,914 | 54,751,664,890 |
| 25, 26 | 0 | latency-native | 01:57:01Z | 01:58:21Z | 62,860,029,913 | 4,275,288 | 77,175,500,561 |
| 27, 28 | 1 | inflate-portable | 01:58:21Z | 01:58:37Z | 14,089,456,147 |  |  |
| 29, 30 | 1 | decode-portable | 01:58:37Z | 01:58:55Z | 1,704,416,092 | 157,675,570 |  |
| 31, 32 | 1 | handler-portable | 01:58:55Z | 01:59:52Z | 40,475,979,730 | 6,639,611 | 54,736,983,616 |
| 33, 34 | 1 | latency-portable | 01:59:52Z | 02:01:11Z | 61,828,104,584 | 4,346,644 | 76,033,919,640 |
| 35, 36 | 1 | inflate-native | 02:01:11Z | 02:01:27Z | 13,961,927,631 |  |  |
| 37, 38 | 1 | decode-native | 02:01:27Z | 02:01:45Z | 1,993,745,747 | 134,793,907 |  |
| 39, 40 | 1 | handler-native | 02:01:45Z | 02:02:42Z | 40,210,455,024 | 6,683,455 | 54,568,908,280 |
| 41, 42 | 1 | latency-native | 02:02:42Z | 02:04:01Z | 62,241,838,602 | 4,317,751 | 76,515,768,775 |
| 43, 44 | 2 | decode-portable | 02:04:01Z | 02:04:19Z | 1,717,727,782 | 156,453,649 |  |
| 45, 46 | 2 | handler-portable | 02:04:19Z | 02:05:17Z | 40,761,545,105 | 6,593,096 | 55,049,890,252 |
| 47, 48 | 2 | latency-portable | 02:05:17Z | 02:06:35Z | 62,161,132,589 | 4,323,357 | 76,403,719,776 |
| 49, 50 | 2 | inflate-native | 02:06:35Z | 02:06:52Z | 13,927,816,238 |  |  |
| 51, 52 | 2 | decode-native | 02:06:52Z | 02:07:10Z | 1,997,323,062 | 134,552,484 |  |
| 53, 54 | 2 | handler-native | 02:07:10Z | 02:08:06Z | 39,818,221,559 | 6,749,291 | 54,094,735,020 |
| 55, 56 | 2 | latency-native | 02:08:06Z | 02:09:25Z | 61,723,982,585 | 4,353,976 | 75,954,650,340 |
| 57, 58 | 2 | inflate-portable | 02:09:25Z | 02:09:41Z | 13,889,667,065 |  |  |
| 59, 60 | 3 | handler-portable | 02:09:41Z | 02:10:38Z | 40,385,913,971 | 6,654,418 | 54,691,172,072 |
| 61, 62 | 3 | latency-portable | 02:10:38Z | 02:11:57Z | 61,988,462,453 | 4,335,399 | 76,210,634,546 |
| 63, 64 | 3 | inflate-native | 02:11:57Z | 02:12:13Z | 13,925,897,917 |  |  |
| 65, 66 | 3 | decode-native | 02:12:13Z | 02:12:31Z | 1,993,698,437 | 134,797,106 |  |
| 67, 68 | 3 | handler-native | 02:12:31Z | 02:13:27Z | 39,558,154,588 | 6,793,663 | 53,819,109,353 |
| 69, 70 | 3 | latency-native | 02:13:27Z | 02:14:46Z | 61,804,958,538 | 4,348,272 | 76,003,698,272 |
| 71, 72 | 3 | inflate-portable | 02:14:46Z | 02:15:02Z | 13,888,437,040 |  |  |
| 73, 74 | 3 | decode-portable | 02:15:02Z | 02:15:20Z | 1,698,234,483 | 158,249,513 |  |
| 75, 76 | 4 | latency-portable | 02:15:20Z | 02:16:39Z | 61,915,945,777 | 4,340,477 | 76,151,393,196 |
| 77, 78 | 4 | inflate-native | 02:16:39Z | 02:16:55Z | 13,889,197,396 |  |  |
| 79, 80 | 4 | decode-native | 02:16:55Z | 02:17:13Z | 1,989,565,150 | 135,077,144 |  |
| 81, 82 | 4 | handler-native | 02:17:13Z | 02:18:09Z | 39,733,957,358 | 6,763,604 | 53,981,119,885 |
| 83, 84 | 4 | latency-native | 02:18:09Z | 02:19:28Z | 61,832,403,125 | 4,346,342 | 76,055,927,491 |
| 85, 86 | 4 | inflate-portable | 02:19:28Z | 02:19:44Z | 13,893,865,360 |  |  |
| 87, 88 | 4 | decode-portable | 02:19:44Z | 02:20:02Z | 1,694,085,852 | 158,637,048 |  |
| 89, 90 | 4 | handler-portable | 02:20:02Z | 02:21:00Z | 41,043,681,993 | 6,547,774 | 55,471,080,232 |
| 91, 92 | 5 | inflate-native | 02:21:00Z | 02:21:16Z | 13,984,405,332 |  |  |
| 93, 94 | 5 | decode-native | 02:21:16Z | 02:21:35Z | 1,993,265,180 | 134,826,405 |  |
| 95, 96 | 5 | handler-native | 02:21:35Z | 02:22:31Z | 39,779,648,462 | 6,755,835 | 54,066,158,989 |
| 97, 98 | 5 | latency-native | 02:22:31Z | 02:23:49Z | 61,907,118,845 | 4,341,096 | 76,139,997,499 |
| 99, 100 | 5 | inflate-portable | 02:23:50Z | 02:24:06Z | 13,894,903,767 |  |  |
| 101, 102 | 5 | decode-portable | 02:24:06Z | 02:24:24Z | 1,695,750,936 | 158,481,280 |  |
| 103, 104 | 5 | handler-portable | 02:24:24Z | 02:25:21Z | 40,506,710,295 | 6,634,574 | 54,771,662,705 |
| 105, 106 | 5 | latency-portable | 02:25:21Z | 02:26:40Z | 62,128,555,551 | 4,325,624 | 76,358,290,823 |
| 107, 108 | 6 | decode-native | 02:26:40Z | 02:26:58Z | 1,985,985,228 | 135,320,633 |  |
| 109, 110 | 6 | handler-native | 02:26:58Z | 02:27:54Z | 39,823,108,305 | 6,748,463 | 54,090,017,523 |
| 111, 112 | 6 | inflate-portable | 02:27:54Z | 02:28:11Z | 13,997,580,360 |  |  |
| 113, 114 | 6 | decode-portable | 02:28:11Z | 02:28:29Z | 1,695,421,297 | 158,512,093 |  |
| 115, 116 | 6 | handler-portable | 02:28:29Z | 02:29:26Z | 40,482,100,828 | 6,638,607 | 54,758,176,840 |
| 117, 118 | 6 | inflate-native | 02:29:26Z | 02:29:42Z | 13,938,342,941 |  |  |
| 119, 120 | 7 | handler-native | 02:29:42Z | 02:30:38Z | 39,716,279,152 | 6,766,615 | 53,986,694,704 |
| 121, 122 | 7 | inflate-portable | 02:30:38Z | 02:30:55Z | 14,010,836,926 |  |  |
| 123, 124 | 7 | decode-portable | 02:30:55Z | 02:31:13Z | 1,700,769,697 | 158,013,621 |  |
| 125, 126 | 7 | handler-portable | 02:31:13Z | 02:32:10Z | 40,658,871,528 | 6,609,745 | 54,926,149,694 |
| 127, 128 | 7 | inflate-native | 02:32:10Z | 02:32:26Z | 13,914,611,579 |  |  |
| 129, 130 | 7 | decode-native | 02:32:26Z | 02:32:45Z | 1,988,407,052 | 135,155,817 |  |
| 131, 132 | 8 | inflate-portable | 02:32:45Z | 02:33:01Z | 13,861,868,648 |  |  |
| 133, 134 | 8 | decode-portable | 02:33:01Z | 02:33:19Z | 1,692,454,089 | 158,789,997 |  |
| 135, 136 | 8 | handler-portable | 02:33:19Z | 02:34:16Z | 40,424,931,513 | 6,647,995 | 54,684,992,480 |
| 137, 138 | 8 | inflate-native | 02:34:16Z | 02:34:32Z | 13,925,440,519 |  |  |
| 139, 140 | 8 | decode-native | 02:34:32Z | 02:34:50Z | 1,989,001,413 | 135,115,429 |  |
| 141, 142 | 8 | handler-native | 02:34:50Z | 02:35:47Z | 40,027,818,948 | 6,713,950 | 54,320,275,502 |
| 143, 144 | 9 | inflate-portable | 02:35:47Z | 02:36:03Z | 13,923,811,278 |  |  |
| 145, 146 | 9 | decode-portable | 02:36:03Z | 02:36:21Z | 1,700,726,613 | 158,017,624 |  |
| 147, 148 | 9 | handler-portable | 02:36:21Z | 02:37:19Z | 40,575,849,455 | 6,623,269 | 54,864,484,174 |
| 149, 150 | 9 | inflate-native | 02:37:19Z | 02:37:35Z | 13,922,836,630 |  |  |
| 151, 152 | 9 | decode-native | 02:37:35Z | 02:37:53Z | 1,983,902,422 | 135,462,700 |  |
| 153, 154 | 9 | handler-native | 02:37:53Z | 02:38:50Z | 39,777,292,507 | 6,756,236 | 54,055,780,341 |
| 155, 156 | 10 | decode-portable | 02:38:50Z | 02:39:08Z | 1,704,970,344 | 157,624,313 |  |
| 157, 158 | 10 | handler-portable | 02:39:08Z | 02:40:05Z | 40,471,792,201 | 6,640,298 | 54,736,705,055 |
| 159, 160 | 10 | inflate-native | 02:40:05Z | 02:40:21Z | 13,923,741,837 |  |  |
| 161, 162 | 10 | decode-native | 02:40:21Z | 02:40:39Z | 1,994,733,559 | 134,727,156 |  |
| 163, 164 | 10 | handler-native | 02:40:39Z | 02:41:36Z | 39,840,212,405 | 6,745,565 | 54,116,689,330 |
| 165, 166 | 10 | inflate-portable | 02:41:36Z | 02:41:52Z | 13,889,910,896 |  |  |

## 8. Development file (development results)

These results are not judged against the criteria (PROTOCOL.md section 1.1).

Correctness, from `bench-results/dev-slot-1/slot.check.json` (`itchbook check` on the development file): 390,561,039 input bytes, 862,946,629 decompressed bytes, 29,156,757 messages. Completeness met (C1, C2, C3, C5 met; no end frame; 0 timestamp decreases). A1: 0 failures. A2: all 578,839 `E` messages that passed A1 at the best price; K1 to K4 hold 0. A3: 578,839 of 578,839 at the head of the queue. Peak live orders 76,126; orders added with 0 shares 0. R-b on the development file gave no R2 row (PROTOCOL.md section 5.6); its per-symbol counts are not in the repository.

Benchmarks, from `bench-results/dev-slot-1/summary.json`: one slot on 2026-12-03, `native` build at 9f62ef8, whose C++ code differs from 416edac only in the final file's fingerprint in `include/itchbook/guard.hpp`. 128 runs; one was invalid, the warm-up `decode-memcpy` run, with the other vCPUs busy for 680,000,000 of 4,144,684,428 ns (`runs.jsonl`). Messages per second, median (minimum to maximum):

| Configuration | Valid rounds | Messages per second |
|---|---|---|
| `inflate`, zlib-ng | 10 of 10 | 19,258,157 (16,918,758 to 19,388,388) |
| `inflate`, zlib | 10 of 10 | 12,269,012 (11,448,897 to 12,372,178) |
| `decode`, `memcpy` | 10 of 10 | 120,705,320 (108,072,840 to 126,699,387) |
| `decode`, packed struct | 10 of 10 | 129,163,596 (121,075,428 to 130,185,143) |
| `handler`, sorted array | 10 of 10 | 23,959,585 (20,635,919 to 24,187,349) |
| `handler`, price-indexed array | 10 of 10 | 18,067,210 (13,847,817 to 18,254,541) |
| `handler`, map | 10 of 10 | 16,369,453 (13,578,493 to 16,619,007) |
| `handler-memory`, sorted array | 10 of 10 | 25,283,468 (24,737,769 to 25,697,219) |
| `handler-memory`, price-indexed array | 10 of 10 | 19,269,678 (17,682,300 to 19,434,921) |
| `handler-memory`, map | 10 of 10 | 17,551,899 (17,314,683 to 17,656,371) |
| `latency`, sorted array | 5 of 5 | 11,641,040 (11,615,622 to 11,697,451) |
| `latency`, price-indexed array | 5 of 5 | 9,700,524 (9,660,144 to 9,729,640) |
| `latency`, map | 5 of 5 | 9,474,231 (8,240,403 to 9,546,065) |

Time per message over all messages in `latency` mode, ns, median (minimum to maximum):

| Level structure | p50 | p99 | p99.9 | Maximum |
|---|---|---|---|---|
| Sorted array | 56 (55 to 56) | 188 (188 to 197) | 353 (312 to 375) | 1,191,578 (1,153,631 to 1,850,908) |
| Price-indexed array | 66 (66 to 67) | 291 (287 to 293) | 608 (549 to 663) | 5,874,353 (5,821,023 to 6,076,345) |
| Map | 75 (74 to 79) | 237 (232 to 368) | 486 (402 to 804) | 1,172,612 (1,127,927 to 4,832,920) |

These figures made the choices of PROTOCOL.md section 6.8: `memcpy` decoding, zlib-ng and the sorted array. On this file 82.5% of updates land at the best price and 97.5% within 4 levels of it (DECISIONS.md D009, from `bench-results/dev/distance.json`).

## 9. Limits

1. One laptop. Every figure is from the machine of section 1, under WSL2, on one vCPU whose physical core, performance or low-power, Windows chose. The ranges cover 10 rounds (5 for `latency`) in one slot.
2. Work outside WSL. The busy check of PROTOCOL.md section 6.7 sees only WSL's vCPUs, and section 6.7 asks the slot to exclude work outside WSL by arrangement. This slot departs from that: every other WSL job was held off, but work on the Windows side was not stopped and was not measured (`bench-results/final-slot-1/README.md`). Windows' CPU use was sampled only by the precheck, before the slot.
3. High-priced rows. XLK has 781, URBN 9 and SPTI 353 rows with a price at or above 10,000.0000. For these rows the comparison with martinobdl/ITCH covers six significant digits only, which cannot show the cents (PROTOCOL.md section 5.5); the comparison with MeatPy covers them in full, as integers.
4. Shared errors. A row counts as Agree when this book agrees with both references. An error that all three implementations share leaves every row in agreement, and R-b cannot see it (section 5.6). A1 and A2 do not use the references; only K3 reads their rows. A1 checks that each message names a live order, with enough shares for `E`, `C` and `X`, and A2 that each `E` message executes at the best price, so an error elsewhere in the book, such as in a level behind the best price, is outside them.
5. Orders added with 0 shares. martinobdl/ITCH removes a level whose total reaches 0, and this book and MeatPy keep a level of orders added with 0 shares (section 5.6); with the R2 list empty, any row this produced on the final file would have been an unexplained R2. The final file holds 0 such orders, so the case did not arise; on another file it can.
6. Development file and final file. On the development file, `native` with the sorted array gave 23,959,585 messages per second in `handler` mode and a p99 over all messages of 188 ns in `latency` mode; on the final file the same configurations gave 6,752,563 and 595 ns. Between the development slot's commit 9f62ef8 and 416edac, the C++ code differs only in the guard's fingerprint, and 7 files under `tools/` and `scripts/` changed, the slot scripts among them. The two files also differ in size: 29,156,757 against 268,744,780 messages, and 76,126 against 1,924,078 peak live orders. No run isolates the cause of either difference, and none is claimed.
7. Builds. On the final file `portable` decoded faster than `native` (158,133,568 against 134,951,774 messages per second) and `native` ran `handler` faster (6,752,563 against 6,636,590); in both the ranges do not overlap. No file shows why.
8. The guard checks the local tag. `itchbook` sees a local tag and also accepts a lightweight one; section 2 says what shows the public tag.
9. End to end. `handler-memory` ran on the development file only (section 6.3).
10. The development file's slot. Its precheck read the load average with WSL up about 1 s, so the load average covered no full minute (`bench-results/dev-slot-1/README.md`). Every run used for its figures passed its own busy check.
11. Memory. DATA.md lists memory figures among what is published; no committed file holds one, and none is published here.

## 10. Running R-b

After `itchbook check` on a file has written `check.json`, R-b runs for the symbols in its `ranking.compared`, here QQQ and SPY on the development file:

```bash
F="$ITCH_DATA/20191230.BX_ITCH_50.gz"
scripts/references.sh refs
build/native/itchbook dump "$F" --symbols QQQ,SPY --out rb/ours
scripts/martinobdl.sh build/native/itchbook refs/martinobdl/bin/BookConstructor "$F" rb/martinobdl QQQ SPY
refs/venv/bin/python tools/meatpy_dump.py "$F" --symbols QQQ,SPY --out rb/meatpy
python3 tools/compare.py --check check.json --dump rb/ours/dump.json --ours rb/ours \
  --martinobdl rb/martinobdl --meatpy rb/meatpy --out rb/summary.json QQQ SPY
```

The rows these commands write, the decompressed copy that `scripts/martinobdl.sh` writes and the intermediate file of MeatPy's `ITCH50Writer` are market data: they stay on the computer that made them and are deleted after the comparison (DATA.md).

## 11. Version 2: the held-out files

PROTOCOL.md version 2 judges the two files of 2020-01-30, `20200130.BX_ITCH_50.gz` (the held-out BX file) and `01302020.NASDAQ_ITCH50.gz` (the held-out main file), by version 1's criteria, with the changes to the benchmarks in its section 6. The annotated tag `protocol-v2` (tag object 38948c3, tagger date 2026-12-04T18:41:35Z) points to commit c3a3189. `git ls-remote` showed it on the public repository at 18:50:44Z (`bench-results/held-out/tag.txt`), and the first run on a held-out file started at 18:59:57Z (`bench-results/held-out/runs.jsonl`, line 1). Every `itchl3` run in `bench-results/held-out/runs.jsonl` was built from c3a3189 in a clean tree. `bench-results/held-out/README.md` describes each record and how it was checked.

Deviation (PROTOCOL.md version 2, section 1.3): at 18:07:37Z, before the tag, a test of the guard decoded a copy of the first 2,000,000 bytes of the held-out main file under another name; its report and its log were deleted unread. Section 1.7 does not count that run as a decoding of the file, and the main file's results are published with the deviation beside them.

| | Held-out BX file | Held-out main file |
|---|---|---|
| Messages | 53,268,643 | 423,285,709 |
| Completeness (C1, C2, C3, C5) | met | met |
| C4, end frame after the last message | no | no |
| C6, timestamp decreases | 0 | 0 |
| R-a: A1 failures; K4 | 0; 0 | 0; 0 |
| R-a: `E` messages at the best price | 831,687 of 831,687 | 8,415,610 of 8,415,610 |
| R-a | met | met |
| Peak live orders | 69,067 | 1,925,638 |
| R-b: symbols met | 10 of 10 | 10 of 10 |
| R-b: rows, all agreeing with both references | 4,642,640 | 18,908,365 |
| R-b | met | met |

From `bench-results/held-out/bx/` and `main/`: `check.json` for the messages, completeness, A1, the `E` messages at the best price and the peak; `rb/summary.json` for K4, R-a's status and R-b. The symbols compared were SPY, QQQ, TQQQ, VXX, IWO, AMD, VWO, HEFA, GCC and BEP on the BX file, and QQQ, SPY, TQQQ, AMD, TVIX, XLY, UWT, UGLD, MTOR and CAJ on the main file (`ranking.compared`). No row was unpaired, R2 or R1. On the main file 8,194 rows are high-priced, all agreeing; against martinobdl/ITCH they are compared to six significant digits only. MeatPy raised 46 priority exceptions on the main file and none on the BX file.

**Benchmarks on the laptop.** One slot per file on 2026-12-04, the BX file's from 19:09:20Z to 19:18:05Z and the main file's from 20:11:59Z to 21:26:21Z, each by `scripts/bench_slot.sh v2` on the machine of section 1. Each precheck passed on the first attempt; each slot made 78 runs, all valid, none repeated (`bench-results/held-out/bx-slot-1/` and `main-slot-1/`, `runs.jsonl` and `summary.json`). Messages per second, median over valid rounds (minimum to maximum), 10 rounds (`latency`: 5):

| Mode | Build | held-out main file | held-out BX file |
|---|---|---|---|
| `inflate` | `portable` | 18,432,863 (18,104,572 to 19,054,296) | 18,757,268 (18,685,263 to 18,840,560) |
| `inflate` | `native` | 18,841,228 (18,281,981 to 18,940,824) | 18,780,091 (18,439,040 to 18,861,437) |
| `decode` | `portable` | 122,740,846 (120,041,248 to 124,842,874) | 118,650,164 (116,455,520 to 119,392,993) |
| `decode` | `native` | 155,247,798 (149,860,001 to 158,145,156) | 149,648,341 (147,807,148 to 151,177,956) |
| `handler` | `portable` | 7,125,086 (6,932,846 to 7,409,150) | 22,659,587 (21,644,378 to 22,985,611) |
| `handler` | `native` | 7,302,258 (7,100,624 to 7,419,832) | 23,830,360 (23,660,815 to 24,133,261) |
| `latency` | `portable` | 4,593,781 (4,551,390 to 4,648,986) | 11,086,818 (10,941,619 to 11,186,643) |
| `latency` | `native` | 4,566,083 (4,447,538 to 4,599,223) | 11,011,607 (10,593,957 to 11,448,402) |

`native` decoded faster than `portable` on both files, and ran `handler` faster on the BX file; the ranges of every other pair of builds overlap. Time per message over all messages in `latency` mode, ns, median (minimum to maximum) over 5 rounds; the figures by type are in each slot's `summary.json`:

| Build, file | p50 | p90 | p99 | p99.9 | p99.99 | Maximum |
|---|---|---|---|---|---|---|
| `portable`, held-out main file | 163 (162 to 164) | 336 (334 to 339) | 569 (562 to 583) | 1,196 (1,172 to 1,288) | 14,496 (14,031 to 14,573) | 2,231,496 (1,754,270 to 2,465,170) |
| `native`, held-out main file | 163 (163 to 165) | 339 (336 to 343) | 564 (562 to 581) | 1,225 (1,201 to 1,269) | 14,573 (14,186 to 15,116) | 2,276,974 (1,954,138 to 10,530,339) |
| `portable`, held-out BX file | 58 (58 to 59) | 108 (105 to 113) | 216 (209 to 219) | 353 (348 to 365) | 857 (712 to 1,027) | 1,743,712 (1,013,436 to 2,385,292) |
| `native`, held-out BX file | 56 (56 to 58) | 107 (102 to 121) | 224 (207 to 249) | 426 (346 to 469) | 1,375 (697 to 6,511) | 715,609 (546,956 to 1,916,772) |

The empty timed region cost a median p50 of 13 ns and p99 of 15 ns or 16 ns in every configuration. Every run with a book reported its memory (`memory` in each run's file): on the main file a pool and an index of 67,108,864 bytes each, 67,108,864 bytes of level arena touched before the first message, 201,326,592 bytes in huge pages, and 21 to 23 minor page faults while the messages were read; on the BX file 4,194,304, 4,194,304 and 8,388,608 bytes, 16,777,216 bytes in huge pages and 20 to 22 faults. The counts cover every such run, warm-ups included.

What these figures are: version 2 times the book with the state digests outside the timed part, reported apart (`digest_times`), and with pool, index and level arena in 2 MiB pages (PROTOCOL.md version 2, section 6.3). The work timed and the files differ from version 1's, so these figures are not compared with sections 6 and 8. The slots depart from version 2's rules in two ways, described in `bench-results/held-out/README.md`: the 300 s uptime check read the uptime of WSL's virtual machine, while the Ubuntu distribution in it had been up for 71 s and 134 s; and work on the Windows side was neither stopped nor measured during either slot.

The results of version 2 refer to the tag `protocol-v2`. Release 1.0.0 adds packaging after it, which changes `CMakeLists.txt` and `cmake/`, files of the frozen set. Section 1.7 of version 2 is read as binding the runs it counts: every one of them, and every run of the comparison, ran on a commit whose frozen set equals the tag's (c3a3189 on the laptop and the container, 3abb3e9 for the comparison); the packaging came after the last of them, in de686b4 and 635257a, and leaves every compile and link command of the measured targets unchanged. No result is therefore marked "freeze broken" (DECISIONS.md D024).

## 12. Version 2: the Linux container

PROTOCOL.md version 2, section 10: a second set of figures from a native Linux kernel outside WSL2. It sets no criterion, and its figures are not compared with the laptop's.

The machine (`bench-results/container/pod.txt`, `machine_check.txt`): a Runpod `cpu3c` pod at 0.12 USD per hour, with 4 vCPUs of a host with an AMD EPYC 7702P (64 cores, 128 CPUs), a memory limit of 8,000,000,000 bytes, Ubuntu 24.04.5, kernel 6.8.0-138-generic, GCC 13.3.0 and CMake 3.28.3. The container could run on CPUs 32, 59, 96 and 123, and every timed run was pinned to CPU 59, the second-lowest (section 10.3). The time stamp counter ran at 1,996,252,150 Hz, with `constant_tsc` and `nonstop_tsc`. This book was built from a clone at c3a3189, the commit of `protocol-v2`.

The pod fetched the four files from emi.nasdaq.com itself, each with the size and SHA-256 that DATA.md gives (`fetch/`). Its `itchl3 check` reports on the two main-market files (`dev-main/check.json`, `held-out-main/check.json`) equal the laptop's correctness runs (`bench-results/final/check.json`, `bench-results/held-out/main/check.json`) in every field but the file's path.

Hardware counters: `perf_event_paranoid` was 4 and `perf_event_open` refused the cycles and instructions counters (errno 1, Operation not permitted), so `perf stat` was not run (`perf/not-run.txt`). No hardware counter figure exists.

Two slots on 2026-12-05 (the first and last run of each, in `runs/`): `12302019.NASDAQ_ITCH50.gz` from 01:01:07Z to 02:01:41Z, then `01302020.NASDAQ_ITCH50.gz` from 02:01:47Z to 03:38:50Z. The host's 1-minute load average at their starts was 33.95 and 7.83 (`precheck.txt`); it covers the whole shared host, so section 10.3 applies no precondition and no busy check. Each slot made 78 runs, all valid, none repeated (`dev-main-slot-1/` and `held-out-main-slot-1/`). Messages per second, median (minimum to maximum):

| Mode | Build | `12302019.NASDAQ_ITCH50.gz` | `01302020.NASDAQ_ITCH50.gz` |
|---|---|---|---|
| `inflate` | `portable` | 14,768,133 (14,627,214 to 14,868,726) | 13,575,475 (13,515,608 to 13,674,957) |
| `inflate` | `native` | 14,859,448 (14,808,239 to 14,920,243) | 13,691,562 (13,654,758 to 13,715,327) |
| `decode` | `portable` | 73,335,137 (73,166,434 to 73,545,366) | 72,728,706 (72,592,394 to 72,873,723) |
| `decode` | `native` | 90,196,658 (89,181,213 to 90,626,433) | 89,601,867 (89,302,953 to 89,686,258) |
| `handler` | `portable` | 5,214,766 (5,172,282 to 5,261,754) | 5,160,292 (5,108,048 to 5,177,618) |
| `handler` | `native` | 5,335,991 (5,271,394 to 5,415,955) | 5,307,482 (5,278,688 to 5,330,398) |
| `latency` | `portable` | 3,991,956 (3,971,935 to 4,009,968) | 3,969,338 (3,963,306 to 3,991,456) |
| `latency` | `native` | 4,041,025 (3,991,548 to 4,063,259) | 4,025,425 (4,023,393 to 4,035,801) |

`native` ran faster than `portable` in `decode` and `handler` on both files, and in `latency` on the held-out main file; the ranges of `inflate` overlap. Time per message over all messages in `latency` mode, ns:

| Build, file | p50 | p90 | p99 | p99.9 | p99.99 | Maximum |
|---|---|---|---|---|---|---|
| `portable`, `12302019.NASDAQ_ITCH50.gz` | 180 (180 to 180) | 380 (380 to 390) | 721 (721 to 729) | 2,051 (2,051 to 2,067) | 7,854 (7,758 to 7,950) | 8,732,244 (8,502,243 to 8,759,585) |
| `native`, `12302019.NASDAQ_ITCH50.gz` | 180 (180 to 180) | 380 (380 to 380) | 709 (709 to 721) | 1,963 (1,947 to 2,019) | 7,790 (7,694 to 8,656) | 8,626,926 (8,449,343 to 8,719,289) |
| `portable`, `01302020.NASDAQ_ITCH50.gz` | 180 (180 to 180) | 380 (380 to 380) | 741 (729 to 741) | 2,212 (2,196 to 2,212) | 7,373 (7,277 to 7,405) | 8,314,771 (8,288,793 to 8,340,460) |
| `native`, `01302020.NASDAQ_ITCH50.gz` | 180 (180 to 180) | 380 (380 to 380) | 729 (729 to 729) | 2,099 (2,099 to 2,099) | 7,213 (7,181 to 7,213) | 8,361,909 (8,299,221 to 8,483,338) |

The empty timed region cost 20 ns at p50 and 30 ns at p99 in every run. Every run with a book had a pool and an index of 67,108,864 bytes each, 67,108,864 bytes of arena touched, 201,326,592 bytes in huge pages, and 19 to 24 minor page faults while the messages were read, warm-ups included (`memory` in each run's file).

What these figures are: one rented container on a host that other tenants shared, with no isolated core and no control of frequency or SMT (section 10). The other tenants' load falls inside every run and every range.

## 13. Comparison with other implementations

COMPARE.md version 1 fixes the method: eight entries from this book and four outside implementations at pinned commits, each built as its repository publishes it, every entry run from the same file, decompressed into memory before timing, in the same rounds on one machine, and a run valid only if it reports the correctness run's message count. The annotated tag `compare-v1` (tag object b26b8bf, tagger date 2026-12-05T02:58:37Z) points to commit 3abb3e9; `git ls-remote` showed it at 02:58:40Z (`bench-results/compare/tag.txt`), and the pod was created at 02:59:08Z (`pod/created.txt`). Between c3a3189 and 3abb3e9 no file of PROTOCOL.md version 2's frozen set changed.

The machine (`pod/created.txt`, `pod/pod.txt`): a Runpod `cpu3m` pod in Secure Cloud, data centre US-MD-1, at 0.22 USD per hour, with 4 vCPUs of a host with an AMD EPYC 7702P, a memory limit of 32,000,000,000 bytes, Ubuntu 24.04.5 and kernel 6.8.0-138-generic. The container could run on CPUs 4, 18, 68 and 82, and every run was pinned to CPU 18. All five implementations and all seven drivers built (`pod/build.txt`). The pod fetched the three files itself, each with the size and SHA-256 that DATA.md gives (`pod/*.fetch.txt`).

Slots on 2026-12-05 (`pod/pod.log`): `20191230.BX_ITCH_50.gz` from 03:24:52Z to 03:36:21Z, `20200130.BX_ITCH_50.gz` from 03:36:21Z to 03:54:11Z, `12302019.NASDAQ_ITCH50.gz` from 03:54:11Z to 05:35:13Z. The host's 1-minute load average at their starts was 19.77, 17.54 and 21.54 (`precheck.txt`). The slots made 88, 88 and 68 runs. Every run in rounds 1 to 10 was valid and reported the correctness run's message count, and none was repeated. On `12302019.NASDAQ_ITCH50.gz` the warm-up runs of `cpptrader-optimized` and `cpptrader-aggressive` stopped at their capacity with exit status 4: the file holds order references of 300,000,000 or more, the size of the array `MarketManagerOptimized::_orders` that both index without a check (COMPARE.md section 4). Both are "not run" on that file (section 6).

Messages per second, median of 10 rounds (minimum to maximum), from each slot's `summary.json`:

| Entry | `20191230.BX` | `20200130.BX` | `12302019.NASDAQ` |
|---|---|---|---|
| `itchl3-book` | 15,340,879 (12,448,638 to 18,422,294) | 14,628,082 (13,394,211 to 17,926,315) | 4,999,199 (4,791,895 to 5,177,678) |
| `itchl3-harness` | 15,523,167 (15,033,840 to 18,888,722) | 15,250,772 (14,728,909 to 18,298,450) | 5,065,245 (4,844,110 to 5,220,485) |
| `cpptrader-market-manager` | 5,837,754 (5,402,439 to 7,113,323) | 6,263,217 (5,784,534 to 7,103,667) | 2,358,683 (2,218,030 to 2,446,706) |
| `cpptrader-optimized` | 9,656,341 (8,571,019 to 11,550,642) | 11,114,456 (9,379,135 to 11,983,045) | not run |
| `cpptrader-aggressive` | 14,273,354 (12,614,069 to 17,293,672) | 16,704,761 (13,943,071 to 17,800,878) | not run |
| `charles-cooper` | 22,404,521 (19,662,171 to 24,730,678) | 25,703,969 (23,688,780 to 27,733,574) | 14,504,606 (13,224,814 to 15,946,403) |
| `groovg` | 12,048,777 (10,671,519 to 12,979,490) | 12,485,639 (11,619,605 to 13,766,476) | 5,066,985 (4,710,548 to 5,327,868) |
| `itchcpp` | 6,200,854 (5,263,251 to 6,904,676) | 6,289,546 (5,336,434 to 7,041,398) | 3,207,694 (3,035,975 to 3,357,967) |

Pairs called different, their ranges sharing no value (COMPARE.md section 6): 21 of 28 on `20191230.BX`, 22 of 28 on `20200130.BX` and 12 of 15 on `12302019.NASDAQ`. The pairs not called different:

- on both BX files: `itchl3-book` and `itchl3-harness`; `itchl3-book` and `cpptrader-aggressive`; `itchl3-book` and `groovg`; `itchl3-harness` and `cpptrader-aggressive`; `cpptrader-market-manager` and `itchcpp`; `cpptrader-optimized` and `groovg`; on `20191230.BX` also `cpptrader-aggressive` and `groovg`;
- on `12302019.NASDAQ`: `itchl3-book` and `itchl3-harness`; `itchl3-book` and `groovg`; `itchl3-harness` and `groovg`.

`charles-cooper` is the fastest entry on every file, and its range shares no value with any other entry's. Its median is 1.46, 1.76 and 2.90 times `itchl3-book`'s on the three files. On the main file no difference is shown between this book and `groovg`; this book is faster than `itchcpp` and `cpptrader-market-manager`. `itchl3-book`, this book's `book` mode with its own loader and clock, and `itchl3-harness`, the same book driven by the harness of the other entries, are not different on any file.

Peak resident memory, bytes, median over the 10 rounds, the decompressed input included (8,251,407,909 bytes on the main file); memory is reported and not compared:

| Entry | `20191230.BX` | `20200130.BX` | `12302019.NASDAQ` |
|---|---|---|---|
| `itchl3-book` | 1,100,963,840 | 2,174,699,520 | 8,801,693,696 |
| `itchl3-harness` | 886,276,096 | 1,604,161,536 | 8,459,288,576 |
| `cpptrader-market-manager` | 892,362,752 | 1,610,625,024 | 8,703,834,112 |
| `cpptrader-optimized` | 10,472,140,800 | 11,189,368,832 | not run |
| `cpptrader-aggressive` | 5,670,707,200 | 6,388,985,856 | not run |
| `charles-cooper` | 5,287,976,960 | 6,005,200,896 | 12,698,261,504 |
| `groovg` | 1,129,320,448 | 1,936,728,064 | 9,619,173,376 |
| `itchcpp` | 997,197,824 | 1,713,381,376 | 8,563,728,384 |

What these figures are, by COMPARE.md section 1: messages per second for decoding a decompressed file and building every symbol's book with no output, each entry built as published and not tuned. They do not show that the other books are correct: a run is checked only by its message count. Of the five implementations only this one was checked here against other implementations; groovg's README reports agreement with Databento's XNAS.ITCH feed, which was not checked here (section 10). The entries do different work. This book, `groovg`, `itchcpp` and `cpptrader-market-manager` keep a queue or list of orders in each level; `charles-cooper` and `cpptrader-aggressive` keep a price and a total per level, and `cpptrader-optimized` a total and an order count. No run isolates how much of any gap that accounts for. The authors' own published figures come from other machines, files and harnesses and are not comparable with these (section 10).

Departures from COMPARE.md and events of the run:

- Section 7 asks for the image digest to be read from Runpod with `get-pod`. `get-pod` reported the image as `ubuntu:24.04` with no digest, so none is recorded (`pod/created.txt`). The system that ran is recorded in `pod/pod.txt` and `pod/packages.txt`.
- The first call of `comparison/pod.sh` installed the packages, cloned the repository, built every entry and started the fetch step at 03:11:59Z (`pod/pod.log`). Its first request to emi.nasdaq.com timed out before any HTTP status (curl exit status 28) and nothing was downloaded; the call's console output showed this, and no committed file records it. The script was started again at 03:21:42Z, skipped the steps already done, fetched the three files whole with HTTP status 200 and the sizes and SHA-256 of DATA.md (`pod/*.fetch.txt`), and completed. No other step failed.
- The busy check is not a departure: COMPARE.md section 5 records the other CPUs' ticks without judging them, since in a container they cover the whole host.

## 14. Limits of version 2 and the comparison

1. One laptop for the criteria and their benchmarks, as in Limit 1 of section 9; work on the Windows side was not stopped during either slot, and the 300 s uptime check read the virtual machine's uptime (section 11).
2. Shared errors and high-priced rows, as Limits 3 and 4 of section 9 describe them, apply to each held-out file: 8,194 high-priced rows on the held-out main file are compared with martinobdl/ITCH to six significant digits.
3. Shared hosts. The container and the comparison pod each ran on a host shared with other tenants, with load averages of 7.83 to 33.95 at slot starts. Their ranges include the other tenants' load, and neither machine's figures say anything about another machine.
4. The comparison's figures are throughput only, for different work, from programs built as published and checked by their message count only (section 13).
5. On the laptop the held-out BX file ran `handler` in `native` 3.3 times as fast as the held-out main file. Between the files of 2019-12-30 with version 1's code the gap was 3.55 times; spreading the order index over 64 MiB accounts for about a fifth of that gap, and the rest is not isolated (`bench-results/explain/RESULTS.md`, E1). Whether the same share holds for version 2's code, which maps the index in 2 MiB pages, is not measured.
6. No hardware counters: the container refused `perf_event_open` (section 12).
7. Limits 6, 7 and 11 of section 9 were written for version 1 and stay as written. The experiments in `bench-results/explain/RESULTS.md`, run later on version 1's code, measured part of the gap of Limit 6 (E1), traced a mechanism for Limit 7 (E3: `-O3` slows decoding, with one out-of-line call per message in the disassembly) and measured the memory of Limit 11 (E4); sections 11 to 13 publish memory figures from committed files.

## 15. v3 development

v3 development, measured on the 2019-12-30 files: `bench-results/v3-dev/RESULTS.md`. The paged index's p99 on three rented pods, on the 2019-12-30 main file: `bench-results/v3-explain/RESULTS.md`. The held-out pipeline's trial on a pod, on the 2019-12-30 BX file: `bench-results/v3-pipeline/RESULTS.md`.

## 16. Version 3: the held-out file of 2025-11-28

PROTOCOL.md version 3 judges `S112825-v50.txt.gz`, the main-market file of The Nasdaq Stock Market for 2025-11-28, a half day, by the criteria of versions 1 and 2 with the changes of its own sections 3 to 5, and times it on three rented pods. In this section and the next, "section N" is a section of version 3. Every result is copied from a committed file, named beside it; paths are relative to `bench-results/held-out-v3/`, and values set by the protocol itself are cited by its section. Times are UTC, on 2026-12-14 unless a date is given.

### 16.1 Verdicts

| Criterion | Status | Source |
|---|---|---|
| Completeness (C1, C2, C3, C5) | met | `check.core.json`, `completeness` |
| R-a | not met: 0 A1 failures, 23 K4 messages | `rb/summary.json`, `r_a` |
| R-b | met for each of the 10 symbols compared | `rb/summary.json`, `r_b` |
| I1 | met | `i1.json` |
| Benchmark configurations | 10 of 10 have figures on each of the three timing places | `pod-N/slot-1/summary.json`, `figures` |
| Section 6.8 | a difference shown in `handler` (paged higher) and in the `latency` p50 (paged lower); no difference shown in the `latency` p99 | `pod-N/slot-1/summary.json`, `comparisons` |
| Predictions of section 6.9 | 3 of 3 held | section 16.8 |

Completeness, R-a, R-b and I1 come from the first complete run of their kind on the first pod H, which ran its job to the end; no second pod H was created (`pods.txt`). The benchmark rows come from the three timing places. Every run on the file names the tag's commit, 563b357, and section 8 holds no entry made after the tag, so no result is marked "after fix" or "freeze broken".

### 16.2 Freeze, download and integrity

The annotated tag `protocol-v3` (tag object 92839cf, tagger date 02:49:50Z) points to commit 563b357. `tag.txt` holds the output of `git ls-remote` with the tag on the public repository and the time 02:52:28Z. The first pod H made its first request to the host at 03:11:13Z, the speed step's range request for the development file `20191230.BX_ITCH_50.gz`, and requested the held-out file's `.done` file at 03:11:15Z (`fetch/`). As section 1.3 says, these times are the author's own records, from the clocks of the machines and pods used.

The host answered 404 for `S112825-v50.txt.done`, which the directory had listed at 66 bytes, and for `S112825-v50.txt.gz.md5sum` (`fetch/S112825-v50.txt.gz.fetch.txt`: `done: not available (HTTP 404)`, `md5sum: not checked (HTTP 404)`). The download was therefore checked by its size, 4,735,308,661 bytes as listed, and then by C2's checks of its gzip member; no published digest was compared with it. Its MD5, SHA-256 and first-MiB SHA-256 are in DATA.md. Each timing pod fetched the file itself, got the same two answers of 404, and got the same SHA-256, e965ea6f… (`pod-N/fetch/S112825-v50.txt.gz.fetch.txt`). Four downloads, in EUR-IS-1, US-MD-1 and twice in US-GA-2, gave one SHA-256.

### 16.3 Completeness and R-a

From `check.core.json`, the core of the correctness run's report (03:17:36Z to 03:19:00Z, `runs.jsonl`), and, for K3, K4 and R-a's status, `rb/summary.json`:

| | Held-out file of 2025-11-28 |
|---|---|
| Messages | 353,357,889 |
| Compressed and decompressed bytes | 4,735,308,661 and 11,269,366,583, in one gzip member |
| C1, C2, C3, C5 | met |
| C3, System Events | `O`, `S`, `Q`, `M`, `E`, `C`, each once, in that order |
| C4, end frame after the last message | no (0 end frames) |
| C6, timestamp decreases | 0 |
| Messages of type `O` | 0 |
| R-a: A1 failures | 0 |
| R-a: `E` messages passing A1; at the best price of their side | 8,342,301; 8,342,278 |
| R-a: K1; K2; K3; K4 | 0; 0; 0; 23 |
| R-a | not met |
| A3: at the head of the queue, of the `E` messages at the best price | 8,325,082 of 8,342,278 |
| Peak live orders; live orders after the last message | 5,104,025; 0 |

The 23 `E` messages that failed A2 each executed against a book that this book showed crossed or locked (`r_a.e_messages.crossed_or_locked_pending_r_b`). K3 counts such a message only when both references' last rows of R-b show the same crossed or locked book. None of the ten compared symbols had a K3 candidate (`k3_candidates`, 0 on each), so all 23 are on symbols that R-b did not compare, and version 1 section 4.3 puts every such failure in K4. R-a is therefore not met. Only the whole report names their symbols: `check.json` is larger than 1 MiB, so it left the pod as its line in `MANIFEST.txt` (SHA-256 475ed011…, 3,329,658 bytes) and was deleted with the pod, as on every timing pod, and the core report keeps its list by symbol, of 9,280 entries, as a count (section 10.4). No record therefore names the symbols, and the counts of K1 to K4 by symbol, which version 1 section 4.5 reports, are not published for this file.

Also reported, from `check.core.json`: the messages by type (`messages_by_type`); the `C` messages that pass A1, 260,975 Printable at the best price, 0 Printable away from it, 12,696 non-printable at it and 743 non-printable away from it; 3,708,601 Trade (`P`), 24,183 Cross Trade (`Q`) and 0 Broken Trade (`B`) messages; 0 orders added with 0 shares.

### 16.4 R-b

The ranks compared are 1, 2, 3, 5, 10, 30, 100, 300, 1000 and 3000, of 12,056 symbols with a book message (`check.core.json`, `ranking`). Both references read a copy of the decompressed file without frames of type `O` (section 5.1). The file holds none, so the copy left out 0 frames, and the four counts of section 5.1 agree (`rb/inflate-drop.json`; `rb/summary.json`, `copy_without_o`). From `rb/summary.json`; MeatPy's per-symbol times also in `rb/meatpy-runs.jsonl`, martinobdl/ITCH's in `rb/martinobdl-runs.jsonl`:

| Rank | Symbol | Rows | Agree | Unpaired | R2 | R1 | High-priced rows (all Agree) | MeatPy exceptions | martinobdl/ITCH, s | MeatPy, s | Status |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | GOOGL | 5,150,801 | 5,150,801 | 0 | 0 | 0 | 0 | 25 | 48.976 | 953.971 | met |
| 2 | NVDA | 4,554,704 | 4,554,704 | 0 | 0 | 0 | 0 | 30 | 84.466 | 5,548.796 | met |
| 3 | QQQ | 4,148,626 | 4,148,626 | 0 | 0 | 0 | 6 | 2 | 37.761 | 405.036 | met |
| 5 | SPY | 3,382,509 | 3,382,509 | 0 | 0 | 0 | 0 | 0 | 30.299 | 104.113 | met |
| 10 | SOXL | 1,525,666 | 1,525,666 | 0 | 0 | 0 | 0 | 0 | 26.306 | 97.071 | met |
| 30 | NVDU | 944,222 | 944,222 | 0 | 0 | 0 | 0 | 1 | 23.907 | 70.343 | met |
| 100 | VONG | 430,480 | 430,480 | 0 | 0 | 0 | 0 | 0 | 22.39 | 60.436 | met |
| 300 | XLP | 201,447 | 201,447 | 0 | 0 | 0 | 0 | 0 | 21.742 | 58.872 | met |
| 1000 | DG | 67,933 | 67,933 | 0 | 0 | 0 | 0 | 0 | 21.659 | 56.398 | met |
| 3000 | RDN | 18,208 | 18,208 | 0 | 0 | 0 | 21 | 0 | 21.923 | 55.459 | met |

- All 20,424,596 rows agreed with both references. No symbol had an alignment mismatch, an unpaired row with either reference or a K3 candidate. The list of R2 mechanisms is empty (`mechanisms`), so an R2 row would have been unexplained; there was none.
- 27 rows are high-priced, 6 of QQQ and 21 of RDN, all agreeing; against martinobdl/ITCH they are compared to six significant digits only.
- MeatPy raised 58 exceptions, all of its class `ExecutionPriorityExceptionList`, and went on (`meatpy_exceptions`).
- MeatPy's run took from 03:28:13Z to 05:44:30Z (`runs.jsonl`), NVDA alone 5,548.796 s.

### 16.5 I1, and the checks repeated on the timing pods

`itchl3 check --index paged --index-pages 1048576` ran from 03:19:00Z to 03:20:17Z. Its report equals the correctness run's in every field but the two that section 5.4 sets apart (`i1.json`: met), and its peak was 537,173 pages of 512 references, below the capacity of 1,048,576. The whole reports are manifest lines in `MANIFEST.txt`: `check.json` 475ed011… and `check-paged.json` b8862308…

Each timing pod ran both checks on its own download before its slot (section 10.3). In each `pod-N/MANIFEST.txt` the two reports have the SHA-256 of pod H's, 475ed011… and b8862308…, so each equals pod H's byte for byte, and no pod's figures are marked "report differs". I1 is met on each pod (`pod-N/i1.json`). These runs stand beside the ones that count and replace none of them.

### 16.6 The pods

Ten pods were created for version 3, of the 12 that section 1.6 allows: the two of `p1` and the three of `w1` before the tag (section 10.5), and five for the held-out file. Of the replacements that section 1.6 allows, two over the `w1` and timing pods, one was used. From `pods.txt`, `steps.txt`, `fetch/speed.fetch.txt`, `log-lines.txt` and `slot-1/runs/` of each pod's directory:

| Pod | Identifier | Type, CPU | Data centre | Created | Job | Speed step, bytes per second | Fetch step | Slot | Deleted |
|---|---|---|---|---|---|---|---|---|---|
| First pod H | 6xeb8o4qw4zti0 | `cpu5c`, AMD EPYC 9575F | EUR-IS-1 | 03:09:44Z | all steps done, status 0 after 9,426 s | 18,470,895 | 03:11:15Z to 03:17:36Z | none | 05:51:30Z |
| Timing place 1 | eh8k8d3kz4uboj | `cpu3c`, AMD EPYC 7702P | US-MD-1 | 06:02:26Z | all steps done, status 0 after 10,576 s | 27,994,220 | 06:07:33Z to 06:10:49Z | 06:14:48Z to 08:58:45Z | 09:11:33Z |
| Timing place 2 | t6ccb97y097kj4 | `cpu3c`, AMD EPYC 9354 | US-GA-2 | 06:02:44Z | all steps done, status 0 after 7,664 s | 45,628,015 | 06:06:56Z to 06:08:26Z | 06:11:10Z to 08:11:19Z | 08:16:47Z |
| Timing place 3, stopped | 6dghw7zlmqg0ot | `cpu3c`, AMD EPYC 7702P | US-MO-1 | 06:02:55Z | stopped at `speed`, status 1 after 293 s | none measured | none | none | 06:30:33Z |
| Timing place 3, replacement | 209c4i7c3osgjb | `cpu3c`, AMD EPYC 9354 | US-GA-2 | 06:30:10Z | all steps done, status 0 after 7,589 s | 46,341,036 | 06:33:36Z to 06:34:40Z | 06:37:20Z to 08:36:40Z | 08:41:32Z |

- Every pod ran commit 563b357. Each pod's records were taken from both its packs, `core` and `full`: every file of the `full` pack is committed, `MANIFEST.txt` lists every record with its SHA-256 and size, and `log-lines.txt` holds each pack's SHA-256 and the pod's log lines that are in no record. The stopped pod's manifest names its files under `pod-3/`, where its job wrote them, apart from `diagnostic/run-log-tail.txt`; they are committed under `pod-3-stopped/`.
- The first three timing pods were created within 29 s of each other, after pod H's records were taken at 05:51Z and after the two decisions of `pods.txt` were committed at 05:53:42Z. Each is in a different data centre, all are of type `cpu3c` (section 10.1), and their seeds are 41, 42 and 43.
- Place 3's first pod stopped at the speed step: its request for the first 32 MiB of `20191230.BX_ITCH_50.gz` ended with HTTP status 000 and curl status 28, 0 bytes in 30.001992 s, so no rate was measured and nothing was downloaded (`pod-3-stopped/fetch/speed.fetch.txt`). The same request got status 206 on the other four pods. The cause is not known. It was the first `w1` or timing pod to stop at `speed`, so section 1.6 replaced it with a pod of number 3, seed 43 and the same settings; `pods.txt` (entry of 06:29:30Z) gives the reason for its data centre, US-GA-2. The replacement's slot is place 3's.
- That decision was committed in f8ee879 at 06:29:39Z, before any pack of a timing pod was unpacked. Section 1.6 asks the results to say whether a pack had been read by then. When the stop was first seen in the stopped pod's log, at 06:28:10Z, the search of that log also printed some base64 lines of that pod's own `core` pack. They were not decoded, and the pack was unpacked only after f8ee879 was pushed. It holds no timing, since its pod stopped before any download. No other timing pod's pack was read before f8ee879.

### 16.7 Benchmarks

The machines (`pod-N/pod.txt`, `machine_check.txt`): Runpod `cpu3c` pods at 0.12 USD per hour, with 4 vCPUs of a host shared with other tenants, a memory limit of 8,000,000,000 bytes and no CPU quota (`cpu.max: max 100000`). Place 1 is an AMD EPYC 7702P whose time stamp counter ran at 1,996,254,462 Hz, with benchmark CPU 47 of the control group's 0,47,64,111; places 2 and 3 are AMD EPYC 9354 at 3,245,104,972 and 3,245,102,492 Hz, with CPU 31 of 17,31,49,63 and CPU 28 of 11,28,43,60 (section 10.3). Each has `constant_tsc` and `nonstop_tsc`, and on each `perf_event_open` refused the cycles and instructions counters, which no slot reads. The host's 1-minute load average at the slot's start was 47.31, 17.57 and 6.29 (`slot-1/precheck.txt`).

Each slot ran a warm-up of the ten configurations and 10 rounds in the order of its seed (`slot-1/schedule.txt`), with `--peak 5104025` and `--peak-pages 537173` from its pod's own reports (`pod-N/runs.jsonl`). Each made 110 runs, all valid, none repeated (`slot-1/runs.jsonl`); the count of throttled periods was read on both sides of every run (`throttled_periods_read`), and every configuration had 10 valid rounds on every pod. The slots took 9,837, 7,209 and 7,160 s, below the 11,927 s that section 10.1 counts for a slot. Figures are per pod and are not compared from one pod to another (section 6.1).

Messages per second, median over the 10 rounds (minimum to maximum), from `pod-N/slot-1/summary.json`:

| Configuration | Place 1 | Place 2 | Place 3 |
|---|---|---|---|
| `inflate-portable` | 14,120,429 (13,316,659 to 14,172,748) | 18,344,634 (18,038,986 to 18,406,687) | 18,544,586 (17,673,904 to 18,643,626) |
| `inflate-native` | 14,180,922 (13,470,711 to 14,285,188) | 18,574,425 (18,461,285 to 18,665,305) | 18,811,037 (17,421,624 to 18,828,094) |
| `decode-portable` | 82,635,840 (80,062,405 to 83,105,799) | 112,833,061 (112,460,910 to 113,428,339) | 112,612,939 (109,478,312 to 113,286,974) |
| `decode-native` | 92,679,612 (91,799,720 to 93,009,417) | 118,095,118 (117,287,135 to 118,881,587) | 118,320,378 (117,779,800 to 118,563,183) |
| `handler-portable` | 3,886,364 (3,154,871 to 4,064,204) | 5,630,137 (5,426,841 to 5,793,821) | 5,678,851 (5,468,362 to 5,862,566) |
| `handler-native` | 3,826,151 (3,144,332 to 4,113,235) | 5,924,103 (5,630,067 to 6,243,140) | 6,083,347 (5,859,203 to 6,212,227) |
| `handler-native-paged` | 4,988,814 (3,677,811 to 5,076,126) | 6,624,177 (6,297,340 to 7,019,913) | 6,742,865 (6,272,395 to 7,142,270) |
| `latency-portable` | 3,226,538 (2,607,884 to 3,293,154) | 3,958,129 (3,831,587 to 4,074,747) | 3,975,028 (3,877,008 to 4,069,109) |
| `latency-native` | 3,265,060 (2,678,882 to 3,324,497) | 4,064,536 (3,971,671 to 4,180,456) | 4,034,668 (3,919,554 to 4,149,865) |
| `latency-native-paged` | 3,617,216 (2,940,834 to 3,874,592) | 4,685,025 (4,438,961 to 4,857,001) | 4,656,191 (4,390,539 to 4,838,487) |

Time per message over all messages in `latency`, ns, median (minimum to maximum):

| Configuration, figure | Place 1 | Place 2 | Place 3 |
|---|---|---|---|
| `latency-portable`, p50 | 180 (180 to 230) | 160 (160 to 170) | 160 (160 to 160) |
| `latency-portable`, p99 | 1,851 (1,843 to 2,027) | 1,237 (1,227 to 1,247) | 1,237 (1,227 to 1,257) |
| `latency-portable`, p99.9 | 4,616 (4,552 to 5,161) | 3,066 (3,037 to 3,116) | 3,076 (3,017 to 3,135) |
| `latency-portable`, p99.99 | 9,137 (8,527 to 9,874) | 6,350 (5,916 to 7,178) | 6,783 (6,034 to 7,454) |
| `latency-native`, p50 | 180 (170 to 220) | 160 (150 to 160) | 160 (150 to 160) |
| `latency-native`, p99 | 1,859 (1,851 to 1,987) | 1,158 (1,148 to 1,178) | 1,168 (1,158 to 1,227) |
| `latency-native`, p99.9 | 4,664 (4,552 to 5,065) | 2,721 (2,701 to 2,800) | 2,761 (2,701 to 3,076) |
| `latency-native`, p99.99 | 9,169 (8,592 to 10,066) | 6,626 (5,837 to 7,060) | 6,764 (5,956 to 7,454) |
| `latency-native-paged`, p50 | 120 (110 to 170) | 99 (99 to 109) | 99 (99 to 109) |
| `latency-native-paged`, p99 | 1,807 (1,747 to 1,987) | 1,188 (1,178 to 1,257) | 1,193 (1,168 to 1,262) |
| `latency-native-paged`, p99.9 | 4,424 (4,296 to 5,097) | 2,978 (2,918 to 3,017) | 2,978 (2,879 to 3,214) |
| `latency-native-paged`, p99.99 | 8,944 (8,656 to 9,553) | 6,527 (5,877 to 7,021) | 6,685 (5,837 to 7,415) |

Each time per message includes the cost of the empty timed region, 20 ns at p50 and 30 ns at p99 in every configuration on every pod, which is not subtracted (`empty_region_p50_ns`, `empty_region_p99_ns`). Memory, from each run's `memory` in `slot-1/runs/`: the default index took 268,435,456 bytes and 603,979,776 bytes of huge pages, the paged index 1,140,130,812 and 1,478,492,160 bytes, the same in every run of those configurations on all three pods. The p90 and the maximum, and every figure by message type, are in each `summary.json`; the digest times and the page faults are in the per-run files.

The four pairs of section 6.5, `portable` against `native`, each different only if their ranges share no value: `inflate` is different on place 2 (`native` higher) and not on places 1 and 3; `decode` is different on all three (`native` higher); `handler` and the `latency` p50 are different on none.

The host's 1-minute load average read before each run, median per configuration (minimum to maximum), reported and judged nothing (section 6.6; `load_1m_hundredths`):

| Configuration | Place 1 | Place 2 | Place 3 |
|---|---|---|---|
| `inflate-portable` | 21.67 (9.34 to 133.21) | 10.78 (4.06 to 24.90) | 10.18 (4.04 to 20.67) |
| `inflate-native` | 36.50 (12.88 to 108.32) | 7.68 (3.75 to 17.56) | 10.34 (3.91 to 20.80) |
| `decode-portable` | 29.96 (12.15 to 109.19) | 7.47 (3.88 to 20.41) | 8.25 (3.76 to 22.79) |
| `decode-native` | 20.49 (11.37 to 62.53) | 10.14 (3.35 to 23.50) | 9.61 (4.51 to 19.51) |
| `handler-portable` | 31.64 (9.04 to 87.85) | 8.77 (4.79 to 23.68) | 11.23 (4.07 to 22.00) |
| `handler-native` | 28.54 (12.39 to 115.47) | 9.68 (4.22 to 21.46) | 8.60 (3.79 to 27.43) |
| `handler-native-paged` | 24.49 (12.28 to 66.95) | 7.96 (3.77 to 21.43) | 13.03 (3.97 to 20.80) |
| `latency-portable` | 22.50 (8.71 to 58.36) | 10.07 (4.04 to 22.87) | 10.28 (4.46 to 20.49) |
| `latency-native` | 22.65 (11.49 to 75.78) | 9.01 (4.16 to 15.91) | 7.45 (3.74 to 22.39) |
| `latency-native-paged` | 35.75 (12.27 to 143.20) | 5.75 (3.64 to 22.83) | 10.77 (4.05 to 29.09) |

### 16.8 The paired comparisons and the predictions

Section 6.8 compares each configuration with the paged index against the same one with the open index, paged minus open, round by round, by the exact two-sided signed-rank test, and shows a difference only if all three places give p < 0.05 in the same direction. Each place had 10 pairs. Direction, median difference, p, and the count of differences that are not zero, from `pod-N/slot-1/summary.json`, `comparisons`:

| Comparison | Place 1 | Place 2 | Place 3 | Over the three places | Predicted (section 6.9) | Prediction |
|---|---|---|---|---|---|---|
| `handler`, messages per second | paged higher, +899,120, p = 2/1024, 10 nonzero | paged higher, +663,612, p = 2/1024, 10 nonzero | paged higher, +743,345, p = 2/1024, 10 nonzero | shown, paged higher | paged higher | held |
| `latency`, p50, ns | paged lower, -55, p = 2/512, 9 nonzero | paged lower, -61, p = 2/1024, 10 nonzero | paged lower, -56, p = 2/1024, 10 nonzero | shown, paged lower | paged lower | held |
| `latency`, p99, ns | paged lower, -60, p = 104/1024, 10 nonzero | paged higher, +40, p = 2/1024, 10 nonzero | paged higher, +20, p = 2/1024, 10 nonzero | no difference shown | no difference shown | held |

In `handler` the paged index gave more messages per second on all three places, each at p = 2/1024, so a difference is shown and the prediction "paged higher" held. In the `latency` p50 it was lower on all three, at p = 2/512, 2/1024 and 2/1024, so a difference is shown and the prediction "paged lower" held. In the `latency` p99 no difference is shown, and the prediction "no difference shown" held: places 2 and 3 each gave paged higher at p = 2/1024, with median differences of +40 and +20 ns, and place 1 gave paged lower at p = 104/1024, with a median difference of -60 ns. For the host of places 2 and 3, see section 17, item 3. The timing pods were of type `cpu3c`, as the `w1` pods that set the predictions were.

### 16.9 Every run

Pod H's run log, `runs.jsonl`, holds 6 runs, each with a start line, an end line and exit status 0, all from commit 563b357:

| Start | End | Run | Statuses |
|---|---|---|---|
| 03:17:36Z | 03:19:00Z | `itchl3 check`, the correctness run | completeness met; R-a not met, with R-b's rows |
| 03:19:00Z | 03:20:17Z | `itchl3 check --index paged --index-pages 1048576` | I1 met |
| 03:20:17Z | 03:21:53Z | `itchl3 dump` on the 10 symbols | R-b met, with the three runs below |
| 03:21:55Z | 03:28:13Z | `scripts/martinobdl.sh --drop-o` on the 10 symbols | |
| 03:21:55Z | 03:22:23Z | `itchl3 inflate --drop O`, inside the run above | |
| 03:28:13Z | 05:44:30Z | `tools/meatpy_dump.py --copy` on the 10 symbols | |

`tools/compare.py` then read the rows; its result is in `steps.txt` at 05:46:52Z and in `rb/summary.json`. Each timing pod's run log, `pod-N/runs.jsonl`, holds 112 runs from commit 563b357, each with exit status 0: its two runs of `itchl3 check` (section 16.5) and the 110 runs of its slot, which `slot-1/runs.jsonl` lists with their validity. The stopped pod made no run on the file. The records hold no message, price, order reference or book row (DATA.md).

## 17. Limits of version 3

1. The download was checked against no published digest. The host answered 404 for both the `.done` file and the `.md5sum` file, so the file rests on its size, its gzip checksums (C2) and the agreement of four downloads with one another (section 16.2).
2. The 23 K4 messages are on symbols that R-b did not compare, and no record names those symbols, since the report that names them was deleted with each pod (section 16.3). Whether the crossed or locked books they met were the exchange's or errors of this book is not known.
3. Places 2 and 3 most likely ran on one host. Place 3's first pod stopped at the speed step in US-MO-1, and its replacement was put in US-GA-2, place 2's data centre, for the download rates measured there (`pods.txt`, entry of 06:29:30Z), as section 10.1 allows. Both pods then ran on an AMD EPYC 9354 with 64 CPUs. The uptime in their `slot-1/precheck.txt` (4,525,824.88 s at 06:11:06Z on place 2, 4,527,395.09 s at 06:37:16Z on place 3) puts the boot of their hosts at 2026-10-22T21:00:41Z for both, within a second, since the readings' times have whole seconds; place 1's host booted at 21:04:47Z the same day, so a shared boot time alone would be weak evidence. The hosts' total idle time, the second field of those lines, rose by 84,643.68 s between the two readings, 1,570.21 s apart, which is what one host with about 54 of its 64 CPUs idle would show. Section 6.8's rule of three places therefore rested on at most two hosts.
4. Shared hosts. Each pod's figures include its host's other tenants. On place 1 the load before its runs had medians of 20.49 to 36.50 per configuration and reached 143.20, and its `handler-native` ranged from 3,144,332 to 4,113,235 messages per second. No figure says anything about another machine, and none is compared between pods.
5. The timer is the time stamp counter, and no hardware counter was read: `perf_event_open` refused them on every pod (section 16.7).
6. The cause of the stop at the speed step in US-MO-1, HTTP status 000 after 30 s with no byte received, is not known (section 16.6).
7. When that stop was first seen, some base64 lines of the stopped pod's own `core` pack were printed before the decision to replace it was committed; they were not decoded, and that pack holds no timing (section 16.6).
8. Place 1's speed step left 192 s for the downloads against about 170 s at its measured rate (`pod-1/fetch/speed.fetch.txt`, `steps.txt`); its fetch step, which also holds the requests of the `.done` and `.md5sum` files and the hashes, took 196 s. Its job still ended with the whole read window left before its hard limit (`pod-1/log-lines.txt`: 3600 s left at 08:58:45Z).
9. The tag's time and the times of the requests are the author's own records, from the clocks of the machines and pods used; the project keeps no independent attestation of them (section 1.3).
10. The file is a half day: Nasdaq closed at 1:00 p.m. Eastern Time. Every status is a statement about this file, and R-b about its ten compared symbols (section 2).
11. 27 high-priced rows are compared with martinobdl/ITCH to six significant digits only (section 16.4).
12. The paged index uses more memory than the default index: 1,140,130,812 bytes against 268,435,456 for the index in `handler` and `latency` (section 16.7).

## 18. Version 4: every symbol of the two evaluation days

PROTOCOL.md version 4 compares this book's top five levels on both sides with groovg/itch-book and bbalouki/itchcpp after every order message of every symbol (R-c), on `S112825-v50.txt.gz` of 2025-11-28 and the final file `12302019.NASDAQ_ITCH50.gz` of 2019-12-30, and reads version 3's 23 Order Executed messages again under version 1's K3 rule with these two references. In this section and the next, "section N" is a section of version 4. Every result is copied from a committed file under `bench-results/v4/`, named beside it. Times are UTC, on 2026-12-18. The development results before the tag are in `bench-results/v4-dev/RESULTS.md`.

### 18.1 Verdicts

| Day | R-c | K3 reading (section 3) | Source |
|---|---|---|---|
| 2025-11-28 | met: 343,399,559 of 343,399,559 rows agree, on 12,056 symbols | 23 `E` messages read: 23 K3, 0 K4 | `S112825/cmp.json`, `S112825/k3.json` |
| 2019-12-30 | met: 263,241,937 of 263,241,937 rows agree, on 8,892 symbols | 0 `E` messages read | `12302019/cmp.json`, `12302019/k3.json` |

Each status comes from the first run of the three drivers on its day after the tag, which was valid. No other R-c run was made on either day; each driver ran once more for the export of section 3 (section 1.4). Every run names commit `1e83b24`, which contains the tag, and section 5 holds no entry made after the tag, so nothing is marked "after fix" or "freeze broken". Version 3's result on 2025-11-28, R-a not met with 23 K4 messages (section 16.1), stands; the K3 reading is published beside it.

### 18.2 Tag, download and integrity

The annotated tag `protocol-v4` (tag object `87d5e4d`) points to commit `3590a5f`. `tag.txt` holds the output of `git ls-remote` with the tag on the public repository and the time 07:56:28Z. One cloud session's container then built commit `1e83b24` from a clean clone, ran the 282 tests (`tests/ctest.txt`) and the comparator's tests (`tests/diff-test.txt`), and fetched each day itself: 2025-11-28 with `scripts/fetch.sh held-out-v4` from 08:31:10Z, and 2019-12-30 with `scripts/fetch.sh final` from 09:04:36Z. Each size matched the listing, and each MD5, SHA-256 and first-MiB SHA-256 was the one in DATA.md (`S112825/S112825-v50.txt.gz.fetch.txt`, `12302019/12302019.NASDAQ_ITCH50.gz.fetch.txt`). The host answered 404 for both days' `.md5sum` files and for `S112825-v50.txt.done`.

### 18.3 Completeness and the counts of R-c

From each day's `check.json`, the run of `itchl3 check` whose counts R-c's validity requires (section 2.3):

| | 2025-11-28 | 2019-12-30 |
|---|---|---|
| Messages | 353,357,889 | 268,744,780 |
| Order messages | 343,399,559 | 263,241,937 |
| Completeness | met | met |
| A1 failures; orders added with 0 shares | 0; 0 | 0; 0 |
| `E` messages waiting on K3 | 23 | 0 |

Each report equals the earlier one of its day, the input file's path apart: version 3's `bench-results/held-out-v3/check.core.json` in every field it keeps, and version 1's `bench-results/final/check.json` in every field it has. The report of 2019-12-30 adds two fields that version 1's lacks, `messages_by_type.O` (0) and `r_a.index` (`open`).

### 18.4 R-c

From `run.json` and `cmp.json` of each day:

| Day | Valid | Rows | Agree | Alone this book | Alone groovg | Alone itchcpp | All differ | Symbols disagreeing |
|---|---|---|---|---|---|---|---|---|
| 2025-11-28 | yes | 343,399,559 | 343,399,559 | 0 | 0 | 0 | 0 | 0 of 12,056 |
| 2019-12-30 | yes | 263,241,937 | 263,241,937 | 0 | 0 | 0 | 0 | 0 of 8,892 |

Every stream had the correctness check's count of order messages, and so did every symbol. No row disagreed, so the list of mechanisms of section 2.6, which is empty, was never needed and the second pass had nothing to export. On both days this book refused no message; groovg skipped no frame and counted no missing reference, reused reference, rejected add or clamped execution; itchcpp processed every frame.

### 18.5 The 23 executions under version 1's K3 rule

From `S112825/k3.json`: the 23 `E` messages that R-a left waiting on K3 are all on SMX (locate 9878), as `itchl3 check` counts them. Before each of them, in the row of the last order message of SMX, the book of SMX was crossed or locked in this book and in both references, and the three hashes agreed. Under version 1's rule with R-c's references, all 23 are K3 and none is K4. Version 3 judged them with R-b's references, which compared ten other symbols, and put all 23 in K4; that verdict stands. On 2019-12-30 no `E` message waited on K3 (`12302019/k3.json`).

### 18.6 Time and memory

From `run.json` and `*.k3-export.json`. In the R-c run the three drivers and the comparator ran at once on 4 vCPUs of an Intel Xeon at 2.30 GHz, paced by the slowest; in the export pass of section 3 each driver ran alone, without depth reads. No criterion uses these figures.

| Day | Process | R-c run | Peak resident, R-c run | Export pass alone |
|---|---|---|---|---|
| 2025-11-28 | this book | 736.7 s | 650,850,304 bytes | 154.4 s |
| | groovg | 736.8 s | 2,828,718,080 bytes | 137.6 s |
| | itchcpp | 736.7 s | 632,102,912 bytes | 233.2 s |
| | comparator | 736.7 s | 33,366,016 bytes | |
| 2019-12-30 | this book | 513.1 s | 606,507,008 bytes | 107.0 s |
| | groovg | 513.2 s | 1,371,643,904 bytes | 99.5 s |
| | itchcpp | 513.2 s | 316,198,912 bytes | 162.1 s |
| | comparator | 513.1 s | 28,934,144 bytes | |

### 18.7 Every run

`bench-results/v4/runs.jsonl` holds 24 lines: a start line and an end line for each of 12 driver runs, each with exit status 0. Each day's own log, `bench-results/held-out-v3/runs.jsonl` and `bench-results/final/runs.jsonl`, holds the same lines for its day and the two lines of its run of `itchl3 check`, also with exit status 0.

| Start | End | Day | Run |
|---|---|---|---|
| 08:34:52Z | 08:37:15Z | 2025-11-28 | `itchl3 check` |
| 08:39:02Z | 08:51:19Z | 2025-11-28 | R-c: the three drivers and the comparator |
| 08:52:59Z | 09:01:45Z | 2025-11-28 | K3 export: the three drivers one after another |
| 09:06:30Z | 09:08:04Z | 2019-12-30 | `itchl3 check` |
| 09:09:11Z | 09:17:44Z | 2019-12-30 | R-c: the three drivers and the comparator |
| 09:18:36Z | 09:24:44Z | 2019-12-30 | K3 export: the three drivers one after another |

Both days were deleted after their runs, with the lists of waiting `E` messages and the export rows. The records hold no message, price, order reference, timestamp or book row (DATA.md).

## 19. Limits of version 4

1. An error that all three implementations share is invisible to R-c.
2. Levels below the fifth, order counts and queues are not compared.
3. A row covers the book of its message's own symbol: a change that an implementation makes to another symbol's book shows only at that symbol's next order message, and not at all if it has none.
4. The references' departures found by reading their code (section 2.6) were not exercised: neither day holds an order added with 0 shares or a message that fails A1.
5. `run.py` and `k3.py` check no tree state. The guard checks that the build's commit contains the tag; `tag.txt` records that the tag was pushed. That each day's SHA-256 is the one in DATA.md was checked by the runner, from the record `scripts/fetch.sh` writes.
6. Neither day has a published digest, so each rests on its size, its gzip checksums and a SHA-256 equal to that of earlier downloads.
7. The tag's time and the times of the requests and runs are the author's own records, from the container's clock.

## 20. The Python package beside itch-book

**In all jobs but one the package takes 0.45 to 0.86 of itch-book's time at the median, on two machines and three days.** The best level of every symbol with all trades takes nearly as long, 0.87 to 0.98 at the median. On the second machine it took longer than itch-book in 4 of 10 rounds on the main market's day. The two jobs that write Parquet take 0.58 to 0.84 on the first machine where itch-book leaves out the MD5 of its input (D086), and the 0.84, the order messages of the main market's day, was slower in one of three rounds.

**On the first machine it takes 0.32 to 0.60 of the time of 3.1.0 on the main market's days,** and 0.50 to 0.99 on BX's. Four changes to the books (D074 to D077) give 0.62 to 0.68 of the time without them on 2019-12-30 and 0.62 to 0.69 on 2019-10-30, and 0.93 to 1.00 on BX's day. The other changes since 3.1.0 are D067 to D071.

Its memory is less than itch-book's in every job: 0.19 to 0.28 of it on Nasdaq's day of 2019-12-30, and 0.09 to 0.85 on BX's.

Each job is the shortest program by the package's own README, a process of its own from its start to its exit. The rounds run in turns on 4 vCPUs of a 2.10 GHz Xeon under Linux, CPython 3.13.18, numpy 2.6.0 and polars 2.2.0, each package in its own environment: itchl3 from the wheel that CI built at commit 3e00b2a with GCC 14.2.1, itchl3 3.1.0 from CI's wheel of commit 4822fcc, and itch-book 0.2.1 from PyPI. The system's setting for transparent huge pages is `madvise`. Times and memory are medians. A ratio is that of two runs of one round, its median with its range. The programs are in `bench-results/python/code/jobs.py`.

Nasdaq's day of 2019-12-30, 268,744,780 messages, seven rounds (`bench-results/python/r8/wheel-nasdaq.json`, memory from `peaks-nasdaq.json`):

| Job | itchl3 | 3.1.0 | itch-book | itchl3 over itch-book | itchl3 over 3.1.0 | Peak memory, MiB |
|---|---|---|---|---|---|---|
| Best level of every symbol, and all trades | 77.35 s | 225.00 s | 90.37 s | 0.87 (0.81 to 0.95) | 0.36 (0.32 to 0.38) | 479, 568 and 1,726 |
| Trades to Parquet | 52.80 s | 163.60 s | 78.70 s | 0.66 (0.65 to 0.70) | 0.32 (0.32 to 0.34) | 412, 330 and 1,692 |
| Every message as columns, with every book | 59.95 s | 116.22 s | 99.69 s | 0.60 (0.52 to 0.68) | 0.52 (0.48 to 0.58) | 460, 377 and 2,184 |
| All trades | 49.91 s | 87.55 s | 81.26 s | 0.66 (0.56 to 0.67) | 0.60 (0.57 to 0.63) | 312, 226 and 1,498 |

Nasdaq's day of 2019-10-30, 293,989,079 messages, three rounds (`wheel-nasdaq-october.json` there). It was fetched after the code was final, and no change was measured on it before:

| Job | itchl3 | 3.1.0 | itch-book | itchl3 over itch-book | itchl3 over 3.1.0 | Peak memory, MiB |
|---|---|---|---|---|---|---|
| Best level of every symbol, and all trades | 82.20 s | 225.34 s | 91.93 s | 0.89 (0.82 to 0.89) | 0.36 (0.36 to 0.37) | 448, 557 and 1,751 |
| Trades to Parquet | 59.11 s | 177.21 s | 90.09 s | 0.66 (0.60 to 0.68) | 0.33 (0.32 to 0.33) | 596, 334 and 1,883 |
| Every message as columns, with every book | 66.03 s | 126.37 s | 108.55 s | 0.61 (0.61 to 0.61) | 0.52 (0.51 to 0.52) | 446, 384 and 2,206 |
| All trades | 55.83 s | 91.79 s | 76.39 s | 0.71 (0.55 to 0.73) | 0.60 (0.56 to 0.61) | 297, 221 and 1,529 |

Nasdaq BX's day of 2019-12-30, 29,156,757 messages, seven rounds (`wheel-bx.json`, memory from `peaks-bx.json`):

| Job | itchl3 | 3.1.0 | itch-book | itchl3 over itch-book | itchl3 over 3.1.0 | Peak memory, MiB |
|---|---|---|---|---|---|---|
| Best level of every symbol, and all trades | 4.88 s | 9.53 s | 5.15 s | 0.95 (0.93 to 1.00) | 0.51 (0.46 to 0.55) | 233, 239 and 665 |
| Daily bars of every symbol | 3.34 s | 6.04 s | 4.41 s | 0.76 (0.71 to 0.81) | 0.56 (0.53 to 0.62) | 386, 377 and 455 |
| Trades to Parquet | 3.42 s | 6.74 s | 5.26 s | 0.65 (0.58 to 0.70) | 0.50 (0.48 to 0.51) | 190, 172 and 483 |
| Every message as columns, with every book | 3.77 s | 6.10 s | 5.40 s | 0.69 (0.66 to 0.72) | 0.62 (0.62 to 0.67) | 169, 169 and 1,045 |
| Best level of ten symbols | 3.56 s | 3.85 s | 4.23 s | 0.84 (0.83 to 0.88) | 0.92 (0.85 to 0.96) | 85, 77 and 409 |
| Order messages of one symbol | 3.01 s | 3.14 s | 4.05 s | 0.75 (0.69 to 0.83) | 0.92 (0.87 to 0.98) | 72, 56 and 313 |
| All trades | 2.85 s | 3.27 s | 3.97 s | 0.71 (0.63 to 0.74) | 0.88 (0.66 to 0.91) | 82, 66 and 354 |
| Order messages of every symbol to Parquet | 7.68 s | 9.13 s | 12.77 s | 0.61 (0.59 to 0.62) | 0.86 (0.81 to 0.88) | 523, 527 and 1,077 |
| The books alone | 2.96 s | 3.12 s | 4.15 s | 0.73 (0.67 to 0.76) | 0.96 (0.91 to 0.99) | 69, 54 and 317 |
| All trades with the quote before each, one table | 3.07 s | 3.40 s | 6.03 s | 0.52 (0.50 to 0.64) | 0.91 (0.89 to 1.25) | 194, 178 and 2,200 |
| Every message as columns | 2.40 s | 2.46 s | 5.40 s | 0.45 (0.42 to 0.47) | 0.99 (0.93 to 1.11) | 146, 157 and 1,045 |

itch-book's command takes the MD5 of the whole input before it writes Parquet, and `--no-md5` leaves that out. The tables above have it as it is by default. Both ways in turns, on the two days of 2019-12-30 (`no-md5-nasdaq.json` and `no-md5-bx.json`):

| Day | Job | Rounds | itchl3 | itch-book | itch-book `--no-md5` | itchl3 over itch-book | itchl3 over itch-book `--no-md5` |
|---|---|---|---|---|---|---|---|
| Nasdaq | Trades to Parquet | 3 | 67.71 s | 111.88 s | 117.18 s | 0.63 (0.57 to 0.65) | 0.58 (0.54 to 0.67) |
| Nasdaq | Order messages of every symbol to Parquet | 3 | 116.71 s | 153.46 s | 136.87 s | 0.86 (0.76 to 0.87) | 0.84 (0.75 to 1.14) |
| Nasdaq BX | Trades to Parquet | 7 | 4.66 s | 7.46 s | 6.38 s | 0.65 (0.60 to 0.76) | 0.73 (0.67 to 0.86) |
| Nasdaq BX | Order messages of every symbol to Parquet | 7 | 10.35 s | 16.72 s | 16.37 s | 0.60 (0.58 to 0.67) | 0.63 (0.59 to 0.71) |

The machine was slower in those hours than for the tables above. On the main market's day the three rounds scatter by more than the MD5 costs, so they do not show what leaving it out saves. The order messages of that day take 835 MiB, and 4,484 with itch-book.

- **Ratios to itch-book move from one run to the next, so compare within a table.** In a run of 2026-12-31 on a machine of the same description the package took 0.82 (0.80 to 0.89) of itch-book's time for the first job on BX's day, before the four changes (`bench-results/python/r7/jobs-3.2.0.json`). In the run of the BX table above the same job without the four changes takes 0.97 (0.89 to 1.23).
- **README.md's figures** are those of the loop over every message of BX's day with every book, without the start of Python: 3.7 s and 174 MiB here, the median of nine rounds (`reader_loop.json`), and 2.6 s and 169 MiB on the second machine, of seven (`second-machine.json`). On the main market's day the same job takes 60 and 52 s with the start of Python, at 460 and 455 MiB.
- **Where the system gives no huge pages,** with its setting at `never`, all trades of Nasdaq's day of 2019-12-30 take 0.75 (0.74 to 0.76) of itch-book's time and the best levels with the trades 0.98 (0.92 to 0.98), in three rounds (`wheel-nasdaq-never.json`).
- **The memory of the two days of 2019-12-30 is from runs of their own,** in which the builds of itchl3 share one copy of numpy and polars. The October column is from the timed runs, where the environment of the new build counts about 7 MiB more at the import alone (`bench-results/python/r8/REPORT.md`, "As built"). That day has a trade that Nasdaq broke later, for which `convert` writes its file a second time and holds more (D069).
- itch-book always keeps its books, so its one program stands in both rows of every message.
- Its tables differ from this package's in form. It gives a row for each change of a best level, where `top_levels` gives one for each order message. It also gives the number of orders of a level, and prices as floats.
- **The numbers are the same.** All 22,397,555 changes of a best level on the BX day, and the 715,910 trades with the quote before each, are equal in time, price and shares (`bench-results/python/r7/jobs_check.json`, with 3.1.0). Every column of the package has the bytes that 3.1.0 gave on both days of 2019-12-30, by a hash of each (`bench-results/python/r8/columns.txt`; the main market's day without the `Reader` that keeps no book).
- itch-book unpacks the file with Python's zlib, which takes 3.7 s of the BX day by itself (`bench-results/python/r7/itch_book_parts.json`), and this package with zlib-ng, which takes 2.3 s (`parts.json` there). A Python with a faster zlib would bring the two nearer.
- Damaged files, a file with a gap, Ctrl-C and memory that runs out end as in 3.1.0, with the same rows before an error and the same text (`bench-results/python/r8/damaged.txt`, 156 cases of damaged files).

**The second machine** has 4 vCPUs of a 2.30 GHz Xeon, with the same setting for huge pages. A second reader timed the two days of 2019-12-30 there with programs of their own, which are not in this repository, in rounds in turns with the wheel of commit 30ef665, whose module has the code of 3e00b2a. The seconds of each round are in `bench-results/python/r8/second-machine.json`. Peak memory is that of itchl3, 3.1.0 and itch-book, in MiB:

| Day | Job | Rounds | itchl3 | itch-book | itchl3 over itch-book | itchl3 over 3.1.0 | Peak memory, MiB |
|---|---|---|---|---|---|---|---|
| Nasdaq | Best level of every symbol, and all trades | 10 | 60.25 s | 64.75 s | 0.97 (0.70 to 1.41) | 0.30 (0.29 to 0.39) | 478, 566 and 1,718 |
| Nasdaq | Trades to Parquet, itch-book with `--no-md5` | 3 | 39.78 s | 57.08 s | 0.70 (0.68 to 0.80) | 0.31 (0.24 to 0.31) | 417, 332 and 1,690 |
| Nasdaq | Every message as columns, with every book | 3 | 51.57 s | 81.66 s | 0.69 (0.58 to 0.72) | 0.51 (0.50 to 0.58) | 455, 391 and 2,147 |
| Nasdaq | All trades | 3 | 38.95 s | 49.41 s | 0.72 (0.70 to 0.79) | 0.57 (0.41 to 0.63) | 313, 226 and 1,499 |
| Nasdaq BX | Best level of every symbol, and all trades | 7 | 3.54 s | 3.73 s | 0.96 (0.87 to 0.97) | 0.49 (0.43 to 0.55) | 222, 242 and 673 |
| Nasdaq BX | Daily bars of every symbol | 7 | 2.29 s | 3.54 s | 0.63 (0.61 to 0.76) | 0.52 (0.50 to 0.61) | 391, 377 and 459 |
| Nasdaq BX | Every message as columns, with every book | 7 | 2.76 s | 3.86 s | 0.70 (0.67 to 0.74) | 0.65 (0.56 to 0.70) | 173, 170 and 1,052 |

The first job on Nasdaq's day ran three rounds with 3.1.0 and seven more without it. Trades to Parquet take 0.63 (0.63 to 0.82) of itch-book's time with its MD5.

Before D074 to D077 a second reader timed three of the jobs on BX's day in the same way, with the wheel of commit a9e7a61, on a machine of that description (`bench-results/python/r7/second-machine.json`):

| Job | Rounds | itchl3 over itch-book | itchl3 over 3.1.0 |
|---|---|---|---|
| Best level of every symbol, and all trades | 7 | 0.90 (0.83 to 1.20) | 0.50 (0.44 to 0.56) |
| The same again | 6 | 0.93 (0.79 to 1.18) | 0.52 (0.51 to 0.69) |
| Daily bars of every symbol | 7 | 0.66 (0.65 to 0.81) | 0.56 (0.47 to 0.64) |
| Every message as columns, with every book | 7 | 0.64 (0.61 to 0.78) | 0.69 (0.63 to 0.74) |

To repeat it, with each package in an environment of its own that also has polars, and for itch-book pyarrow:

```bash
python3 bench-results/python/code/jobs.py 20191230.BX_ITCH_50.gz jobs.json --commit COMMIT \
  --itchl3 new/bin/python --before old/bin/python --itch-book other/bin/python
```

Two machines and three days of 2019: other machines, other days and Python packages of other versions may give other ratios.
