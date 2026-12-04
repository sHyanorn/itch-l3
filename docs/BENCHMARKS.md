# Benchmarks and results

This file reports every result of itch-book on the two files of DATA.md. The results on the final file, `12302019.NASDAQ_ITCH50.gz`, are judged by the criteria of PROTOCOL.md, which were tagged before that file was decompressed or decoded. The results on the development file, `20191230.BX_ITCH_50.gz`, are development results (PROTOCOL.md section 1.1). Every result is copied from a committed file, named beside it; times are UTC.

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
