# v2 development: results

The question: does separating the book from the study keep its speed, and which of five changes for speed, each kept or dropped by a rule written before its runs, make it faster. Part 1 separated the book from the study built on it (a `PriceLevels` concept, spans for payloads, `Book` with a listener, three targets, one dispatch per frame, the state digest outside the timed part, queries on the book) and changed nothing any command writes; no figure that its rule reads became slower. Part 2 kept four changes, the dispatch and the decoders forced inline, one index search per message, 2 MiB pages for pool, index and level arena, and the price-indexed array's window recentred on the best price, and reverted one, the index slot of a message 8 frames ahead prefetched, which showed no difference; the sorted array stays the default. Measured in one slot, `tip` (58bab7f, the sorted array) against `base` (801025c): `handler` throughput with the digests added back is 14.6% higher on BX and 21.1% higher on the main file, `native` decode 21.8% and 21.7% higher; on the main file every percentile of the time per message is lower (p50 from 180 to 161 ns, p99 from 634 to 554 ns) and the maximum falls from 97 ms, the digest at System Event `M`, to 4.4 ms. A main file `handler` run peaks 9.9 MiB higher; in slot 3 the 2 MiB pages alone added 9.3 MiB (inferred: pool and index touched whole). After the second code review a sixth change touches the level arena's first mebibytes before the first message: it removes 26 of the 47 minor faults inside a main file `handler` run's timed loop, changes no timed figure and is kept, and the main file's maximum time per message does not fall (slot 5). The main limit: every figure comes from one laptop under WSL2 and from two days of data, one BX day and one main-file day; a gain is called faster only where the ranges of 10 rounds (5 for `latency`) are apart, several predictions missed (`search` on BX, `prefetch`, `window`'s 15% to 40%), and two causes stay untraced (the slower `portable` decode and the faster BX `handler` at `split`).

Results of the slots that PLAN.md fixed before any change or run, one section per slot. Every figure is copied or computed from `SLOT/summary.json` (which `code/v2dev.py summary` computes from `SLOT/runs.jsonl` and the run files) unless it names another file. Medians with minimum and maximum over valid rounds; "different" means the ranges do not overlap (PROTOCOL.md 6.5). These are development results; none of v1's results changes.

## Limits

- One machine and two days of data, as the first paragraph says; the ranges hold for this laptop under WSL2, on one vCPU whose core Windows chose.
- Untraced: why `portable` decode became slower at `split` (removing the out-of-line decoders did not restore it) and why BX `handler` became faster at `split`.
- Slot 1 departs from PROTOCOL.md 6.6 in one job (`s1-main-h2`, below).
- Not done from the second code review, each more than an hour of work: `BookConfig`'s defaults are the correctness run's sizes (pool and index of 256 MiB each, written in the constructor, and a 512 MiB arena), heavy for a program that follows a few symbols, and the queries take the side as a `char`, so any value other than `'B'` reads the asks; and there are no install or package rules, so `find_package(itchl3)` is not possible and only `add_subdirectory` is tested. The listener's events after a change must be `noexcept`, which `Book` checks at compile time; no test shows that a throwing listener fails to compile.

## Slot 1: `base` (801025c) against `split` (22e3c40)

Found: the restructure is not slower anywhere the rule reads, so `split` lands. Two results differ from the prediction: `handler` on BX is faster by 2.5%, and `decode` on BX is faster in `native` and slower in `portable`; the disassembly shows that GCC now inlines the decode loop differently. Moving the digest out of the timed part takes the main file's maximum time per message from 96 ms to 2.2 ms.

### The slot

2026-12-04, 09:09:57Z to 10:14:05Z, in a slot reserved for timing. 112 runs; 111 valid. The one invalid run is a warm-up (`s1-bx`, `handler-native-base`, other vCPUs busy), whose validity decides nothing.

| Job | Runs | Valid | From | To | Precheck |
|---|---|---|---|---|---|
| `s1-bx` | 78 | 77 | 09:09:57Z | 09:16:13Z | first attempt |
| `s1-main-h1` | 12 | 12 | 09:17:19Z | 09:29:10Z | first attempt |
| `s1-main-h2` | 10 | 10 | 09:46:06Z | 09:55:54Z | fifth attempt, in a second start (below) |
| `s1-main-l1` | 6 | 6 | 09:56:57Z | 10:04:59Z | first attempt |
| `s1-main-l2` | 6 | 6 | 10:06:02Z | 10:14:05Z | first attempt |

`s1-main-h2`'s precheck passed at its fifth attempt, in two starts of the job (`s1-main-h2/precheck.txt`). The first start failed at 09:30:13Z (WSL's load average 1.38), 09:36:18Z and 09:42:19Z (WSL up for less than 300 s). WSL had restarted (uptime 2 s at 09:36:18Z); inferred: it stops when no WSL client is open, as during the 5-minute wait between attempts. From 09:38:30Z it stayed up. A second start of the jobs from `s1-main-h2`, begun at 09:39Z, failed at 09:40:03Z (uptime 92 s) and passed at 09:46:04Z; the first start was stopped after its third failure. This departs from PROTOCOL.md 6.6 and PLAN.md, which give a job three attempts and then move its measurement to a later slot: the job was started again before its first start had failed three times, and its runs, rounds 6 to 10 of the main file's `handler`, are kept. No run overlapped another. `itchl3` wrote 68 lines to its run logs for the 34 runs on the main file, all with exit status 0 (`itchl3-runlog.jsonl`).

### Throughput

`handler`, `native`, messages per second. `split` computes each state digest outside the timed part; "with digests added back" adds each run's digest cycles to its timed cycles, which gives the work of `base`'s timed part (PLAN.md, slot 1).

| File | `base` | `split` as measured | `split` with digests added back | Added back against `base` |
|---|---|---|---|---|
| BX | 21,504,763 (20,580,211 to 21,755,370) | 22,068,050 (21,812,420 to 22,257,872) | 22,038,593 (21,779,487 to 22,228,724) | faster |
| Main file | 6,313,417 (6,154,678 to 6,397,426) | 6,469,211 (6,248,022 to 6,540,451) | 6,451,312 (6,231,332 to 6,522,053) | no difference shown |

`decode`, BX, messages per second:

| Build | `base` | `split` | |
|---|---|---|---|
| `native` | 128,243,794 (127,435,238 to 128,980,131) | 139,076,979 (137,322,011 to 139,396,069) | faster |
| `portable` | 151,937,581 (150,969,918 to 152,366,759) | 145,151,586 (142,514,579 to 145,931,700) | slower |

### Time per message

`latency`, `native`, ns, over all messages:

| | BX `base` | BX `split` | Main `base` | Main `split` |
|---|---|---|---|---|
| p50 | 59 (58 to 60) | 59 (58 to 59) | 176 (175 to 176) | 175 (174 to 175) |
| p90 | 112 (109 to 125) | 111 (109 to 114) | 375 (375 to 377) | 373 (373 to 375) |
| p99 | 220 (215 to 256) | 221 (216 to 226) | 617 (615 to 625) | 615 (612 to 620) |
| p99.9 | 363 (360 to 457) | 370 (358 to 373) | 1,385 (1,385 to 1,414) | 1,385 (1,375 to 1,405) |
| p99.99 | 3,334 (2,228 to 8,140) | 2,868 (2,296 to 3,294) | 15,503 (14,961 to 15,891) | 15,426 (15,116 to 16,279) |
| Maximum | 1,247,684 (1,184,049 to 1,529,814) | 849,934 (223,295 to 2,254,995) | 96,261,172 (94,731,182 to 98,240,353) | 2,205,019 (1,826,253 to 2,421,021) |
| Slowest System Event | the maximum | 250 (209 to 340) | the maximum | 403 (257 to 459) |

Every percentile shows no difference on either file. The main file's maximum is different: in `base` it is the System Event `M` with its digest, as the explanation experiments found (E5); in `split` it is a message of another type, and the slowest System Event takes 403 ns.

The digests, taken outside the timed part, ns, median over the valid `handler` runs on the main file: `M` 96,999,879, `Q` 14,373,491, `E` 4,172,591, `C` 39,628, `O` 25,747, `S` 21,682; on BX, `M` 1,234,141 and `Q` 303,267, the others below 0.05 ms. In `latency` runs the main file's `M` digest took 95,735,334 ns.

Peak resident memory of a main file `handler` run: 187,600 KiB in `base`, 188,332 KiB in `split` (every run of each, within 0.3 MiB); minor faults 62,617 and 62,788. The difference, 0.7 MiB, is in line with the symbol table the book now keeps (65,536 symbols of 8 bytes) and its list of announced locates.

### Against the prediction

- Prediction: `handler` with the digests added back and `latency` p50 to p99.99 show no difference on both files. Result: as predicted on the main file and for every BX percentile; BX `handler` is faster, 22,038,593 against 21,504,763 (2.5%), with the ranges 24,117 apart. Missed for BX `handler`.
- Prediction: `decode` shows no difference on BX in either build, unless spans change what GCC inlines. Result: `native` faster by 8.4%, `portable` slower by 4.5%. Missed; GCC inlines differently, as the next section shows.
- Prediction: the main file's maximum falls from about 95 ms to under 5 ms and is not a System Event; digests at 80 to 120 ms for `M`, 12 to 20 ms for `Q`, 3 to 7 ms for `E`; `handler` as measured 0.2% to 0.4% above the figure with digests added back. Result: 2.2 ms, not a System Event; 97.0, 14.4 and 4.2 ms; 0.28%. As predicted.

### What the disassembly shows

From `objdump/dispatch.txt` and `objdump/decode.txt` (`nm -C -S`, `objdump -d -C` of the four builds; no timing):

- `decode`: in `base`, the decode loop `time_decode` is a function of its own; at `-O2` it holds `dispatch` inline, and at `-O3` it calls `dispatch` out of line once per message (377 and 2,181 bytes out of line), as the explanation experiments found. In `split`, GCC inlines `time_decode` into the bench at both levels and leaves no `dispatch` for it out of line in either build. So the out-of-line call that made `native` decode slower is gone without any change aimed at it, and `native` decode is faster; why `portable` decode became slower is not traced (its loop was already inline in `base`).
- `handler` and `latency`: in both labels and both builds the bench calls the book's `dispatch` out of line once per message: `dispatch<Handler<SortedLevels>&>` in `base` (1,627 bytes in `portable`, 1,500 in `native`), `dispatch<Study<SortedLevels>&>` in `split` (1,906 and 2,038). This was read before the slot too (PLAN.md, Starting point). What makes BX `handler` faster in `split` is not traced.

### Verdict

Rule (PLAN.md, slot 1), read from `handler` with the digests added back and `latency` p50 and p99 on both files: none is slower than `base`. **`split` lands.** The faster BX `handler` and the `decode` results are reported as found. For the change `inline`: at `split` the decode loop no longer calls `dispatch` out of line, so, as PLAN.md provides, its decode test runs the other way (a `[[gnu::noinline]]` build, measured and not kept), while the book's `dispatch` in `handler` and `latency` modes is still called out of line in both builds.

## Between slots 1 and 2: why `portable` decode became slower at `split`

Read on 2026-12-04 from 10:19Z to 10:24Z (`date -u`) in slot 1's four builds, before any change of Part 2 and without timing: `objdump -d -C`, the jump table of the decode loop, and `slot1/objdump/calls.txt`, which `code/objdump.sh` now writes beside `dispatch.txt`.

Found: at `split` the decode loop calls some message decoders out of line, while `base`'s `portable` loop called nothing. Each message length now has its own `decode_header<N>`, since the fixed-extent span makes the length part of the type, and GCC inlines each instantiation on its own terms.

- `portable`: the loop, now inside `run_bench`, calls `decode_header<19>` for every Order Delete `D` (Broken Trade `B` decodes the same 19 bytes the same way, and both entries of the jump table lead to that code), `AddOrderMpid::decode` for every `F`, `decode_header<12>` for `S` and `StockDirectory::decode` for `R`. `D` is 405 per mille of BX's messages (11,821,540 of 29,156,757, `bench-results/dev-slot-1/slot.check.json`). In `base` one `decode_header` served every type and was inlined into each case. The time per message went from 6.58 to 6.89 ns; spread over the `D` messages, 0.76 ns per call.
- `native`: the loop calls `AddOrder::decode` for every `A` (419 per mille of BX's messages), `AddOrderMpid::decode` for every `F`, and the decoders of `R`, `H` and `h`, where `base` called `dispatch` for every message. That is 58% fewer calls, and the time per message fell from 7.80 to 7.19 ns, about 1.05 ns per call removed, in line with the explanation experiments' estimate of about 1 ns.
- `handler` and `latency`: `dispatch<Study<SortedLevels>&>`, called once per message in both builds, itself calls `AddOrder::decode` for every `A` in `native`, `AddOrderMpid::decode` for every `F` and `StockDirectory::decode` for every `R` in both, and the decoders of `H` and `h` in `native`; `base`'s `dispatch<Handler<SortedLevels>&>` called no decoder.

These are the calls the disassembly shows; whether they are the whole cause, slot 2 measures. For `inline` this means: PLAN.md's change puts the switch and the decoding in every loop that calls `dispatch`, and the disassembly is to show no out-of-line call in the `decode`, `handler` and `latency` loops of both builds. At `split` the decoding no longer sits inside `dispatch` alone, so `inline` marks `decode_header` and each message's `decode` `[[gnu::always_inline]]` together with `dispatch`. If these calls are the cause, `portable` decode at `inline` is faster than at `split` and close to `base`'s; PLAN.md's prediction for `portable` (no difference shown) stays as written and is read as measured. The `noinline` build, measured and not kept, is `inline` with `dispatch` marked `[[gnu::noinline]]` and the decoders still inline inside it, so `noinline` against `inline` differs in the call to `dispatch` per message.

Slot 2 therefore runs PLAN.md's table with `noinline` added: `decode` in both builds on BX and in `native` on the main file. The main file's `decode` then has four configurations (`native` at `split`, `inline` and `noinline`, `portable` at `inline`), 44 runs, in two jobs, `s2-main-d1` (warm-up and rounds 1 to 5) and `s2-main-d2` (rounds 6 to 10). `code/v2dev.py` reads `inline` and `search` by their rules and reports `noinline` against `inline` apart, with no rule.

## Slot 2: `inline` (7ac9d2d), `noinline` (7661bd7) and `search` (4fb133e)

Found: forcing the dispatch and the decoders inline makes `native` decode faster by 11% on BX and 12% on the main file and puts it above `portable`, so the explanation experiments' mechanism is confirmed by intervention; putting the call to `dispatch` back costs 1.0 to 1.4 ns per message. `inline` and `search` are kept: no configuration is slower. `search` is faster in the main file's time per message from p50 to p99.9; its median throughput is 4.0% higher on BX and 3.7% higher on the main file, inside the ranges (no difference shown). `portable` decode is not faster at `inline`, so removing the out-of-line decoders that the trace found did not bring it back to `base`'s speed; whether they contribute is not isolated, and the cause of the slower `portable` decode at `split` is still not traced.

### The slot

2026-12-04, 11:06:19Z to 12:13:16Z, in a slot reserved for timing. 197 runs; 195 valid. Every job passed its precheck at the first attempt. The two invalid runs are round 1 of `s2-main-d1`, `decode-native-inline` and `decode-native-noinline`: other vCPUs were busy for 4.27 s and 3.40 s of about 18.8 s. Each was repeated at the end of its round, and the repeat was valid.

| Job | Runs | Valid | From | To |
|---|---|---|---|---|
| `s2-bx` | 117 | 117 | 11:06:19Z | 11:15:40Z |
| `s2-main-d1` | 26 | 24 | 11:16:43Z | 11:24:41Z |
| `s2-main-d2` | 20 | 20 | 11:25:44Z | 11:31:49Z |
| `s2-main-h1` | 12 | 12 | 11:32:52Z | 11:44:25Z |
| `s2-main-h2` | 10 | 10 | 11:45:28Z | 11:55:08Z |
| `s2-main-l1` | 6 | 6 | 11:56:10Z | 12:04:11Z |
| `s2-main-l2` | 6 | 6 | 12:05:14Z | 12:13:16Z |

`itchl3` wrote 160 lines to its run logs for the 80 runs on the main file, all with exit status 0 (`itchl3-runlog.jsonl`). The state digests of every valid run equal the correctness run's. `objdump/calls.txt`: at `inline` and `search` neither build calls `dispatch` or a decoder anywhere in the bench; at `noinline` the decode loop and the book's loops call `dispatch` once per message and no decoder.

### Decode

Messages per second, median (minimum to maximum), and ns per message at the median:

| File, build | `split` | `inline` | `noinline` |
|---|---|---|---|
| BX, `native` | 138,350,936 (136,517,928 to 139,778,628), 7.23 | 153,958,818 (151,781,878 to 155,381,737), 6.50 | 126,306,857 (121,951,401 to 126,600,004), 7.92 |
| BX, `portable` | 144,552,393 (142,893,948 to 145,713,253), 6.92 | 143,206,298 (141,966,961 to 143,864,232), 6.98 | 124,484,338 (120,942,440 to 125,154,086), 8.03 |
| Main file, `native` | 142,041,165 (141,199,159 to 142,402,670), 7.04 | 159,672,896 (158,513,341 to 161,144,470), 6.26 | 130,833,142 (129,744,499 to 131,278,343), 7.64 |
| Main file, `portable` | | 149,518,655 (147,062,535 to 149,997,464), 6.69 | |

- `inline` against `split`: `native` faster on both files, by 0.73 and 0.78 ns per message; `portable` on BX no difference shown.
- `inline`, `native` against `portable`: above on both files, by 7.5% on BX and 6.8% on the main file.
- `noinline` against `inline`: slower in all three, by 1.42 ns per message (`native`, BX), 1.05 ns (`portable`, BX) and 1.38 ns (`native`, main file). `noinline`'s `native` decode on BX is 1.5% below `base`'s in slot 1 (128,243,794; another slot, so not compared by range), where `base` also called `dispatch` once per message.

### Throughput and time per message

`handler`, `native`, messages per second:

| File | `split` | `inline` | `search` |
|---|---|---|---|
| BX | 22,042,010 (21,746,315 to 22,129,521) | 23,096,577 (21,127,707 to 23,246,209) | 24,030,751 (21,938,369 to 24,399,018) |
| Main file | | 6,527,869 (6,201,903 to 6,586,183) | 6,768,306 (6,518,147 to 6,890,793) |

`latency`, `native`, ns:

| | BX `split` | BX `inline` | BX `search` | Main `inline` | Main `search` |
|---|---|---|---|---|---|
| p50 | 59 (59 to 59) | 58 (58 to 58) | 56 (56 to 58) | 175 (175 to 176) | 173 (173 to 174) |
| p90 | 113 (112 to 115) | 112 (109 to 114) | 109 (106 to 125) | 380 (377 to 380) | 373 (370 to 375) |
| p99 | 226 (221 to 230) | 227 (220 to 227) | 230 (219 to 262) | 620 (620 to 625) | 610 (605 to 617) |
| p99.9 | 377 (368 to 402) | 377 (368 to 390) | 399 (363 to 460) | 1,395 (1,385 to 1,395) | 1,240 (1,220 to 1,279) |
| p99.99 | 2,887 (2,558 to 5,000) | 2,868 (2,199 to 5,193) | 3,139 (2,151 to 7,480) | 15,038 (14,651 to 15,193) | 14,728 (14,418 to 15,891) |
| Maximum | 608,347 | 643,317 | 638,799 | 2,194,539 | 2,250,393 |

- `inline` against `split`, BX: `handler` no difference shown (4.8% at the median; `inline`'s lowest round is below `split`'s range); `latency` p50 faster by 1 ns, the other percentiles no difference shown.
- `search` against `inline`: `handler` no difference shown on either file (4.0% and 3.7% at the median); BX `latency` no difference shown at any percentile; main file `latency` faster at p50, p90, p99 and p99.9, no difference shown at p99.99.

Peak resident memory of a main file `handler` run: 188,356 KiB at `inline`, 188,340 KiB at `search`; minor faults 62,788 and 62,789.

### Against the prediction

- `inline`. Prediction: `native` decode faster by 10% to 20% on both files, its range then overlapping `portable`'s or above it; `portable` decode no difference shown; BX `handler` no difference shown or faster by up to 5%; BX `latency` p50 and p99 no difference shown. Result: 11.3% and 12.4%, above `portable`; `portable` no difference shown; BX `handler` no difference shown; p99 no difference shown, p50 faster by 1 ns. As predicted except BX p50, missed by being faster.
- The trace's expectation, written before this slot, that `portable` decode at `inline` would be faster than at `split` and close to `base`'s: not met. Removing the out-of-line `decode_header<19>` call per `D` did not restore `base`'s `portable` decode; the slowdown is not traced.
- `noinline` (no prediction of its own; the mechanism run the other way): one call per message costs 1.0 to 1.4 ns, in line with the explanation experiments' estimate of about 1 ns.
- `search`. Prediction: BX `handler` faster by 3% to 10%; main file `handler` faster by 1% to 4%, ranges possibly overlapping; BX `latency` p50 lower by 1 to 4 ns; main file `latency` no difference shown. Result: BX `handler` 4.0% at the median, ranges overlapping, so no difference shown: missed. Main file `handler` 3.7% at the median, ranges overlapping: as predicted. BX p50 2 ns lower at the median, ranges overlapping: missed. Main file `latency` faster at p50 to p99.9: missed, by being faster.

### Verdicts

From `summary.json`, `rule`:

- `inline`, rule (PLAN.md): keep if `native` decode is faster on both files and no configuration is slower. Faster on both; none slower. **Kept.** The mechanism is **confirmed by intervention**: `native` decode became faster and lies above `portable` on both files.
- `noinline`: measured, not kept; reverted by caa8d28 before this slot.
- `search`, rule: keep unless a configuration is slower. None is slower. **Kept.**

Slot 3 starts from `search`.

## Slot 3: `huge` (05c0155) and `prefetch` (9d9a4be)

Found: 2 MiB pages make the main file's `handler` 11.5% faster and its time per message lower at every percentile from p50 to p99.99; huge pages were granted for all of pool and index in every run. Prefetching the index slot 8 frames ahead shows no difference on either file, so it is reverted. `huge` is kept.

### The slot

2026-12-04, 12:56:11Z to 14:04:39Z, in a slot reserved for timing. 153 runs, all valid; every job passed its precheck at the first attempt. A first start at 12:51Z ran nothing: `run.sh` looked for the precheck script before entering its work directory and stopped in its first two jobs before any precheck in WSL; 2131842 fixed it and the slot started again. `itchl3` wrote 102 lines to its run logs for the 51 runs on the main file, all with exit status 0. The state digests of every valid run equal the correctness run's.

| Job | Runs | Valid | From | To |
|---|---|---|---|---|
| `s3-bx` | 102 | 102 | 12:56:11Z | 13:06:30Z |
| `s3-main-h1` | 12 | 12 | 13:07:33Z | 13:18:26Z |
| `s3-main-h2` | 12 | 12 | 13:19:29Z | 13:30:24Z |
| `s3-main-h3` | 9 | 9 | 13:31:27Z | 13:39:40Z |
| `s3-main-l1` | 9 | 9 | 13:40:42Z | 13:52:09Z |
| `s3-main-l2` | 9 | 9 | 13:53:12Z | 14:04:39Z |

### Huge pages and faults

In every run of `huge` and `prefetch` the process held pool and index in huge pages in full once the book was built: 8,388,608 bytes at peak 76,126 and 134,217,728 at 1,924,078 (`memory.huge_page_bytes`, 1,000 per mille of `pool_bytes` plus `index_bytes`). Minor faults inside the message loop: 23 to 27 on BX, 47 to 49 on the main file, the level arena's first touches in 2 MiB pieces. Over the whole process (`/usr/bin/time`), a main file `handler` run takes 2,771 minor faults at `huge` against 62,788 at `search`, and peaks at 197,912 KiB against 188,352 KiB (9.3 MiB more; medians over every run).

### Throughput and time per message

`handler`, `native`, messages per second:

| File, peak | `search` | `huge` | `prefetch` |
|---|---|---|---|
| BX, 76,126 | 23,700,682 (16,449,157 to 24,174,919) | 24,622,177 (24,327,512 to 25,038,638) | 24,479,455 (23,357,648 to 24,879,920) |
| BX, 1,924,078 | 15,415,031 (14,734,693 to 15,555,618) | 16,762,716 (16,363,302 to 16,878,102) | 16,674,998 (16,591,004 to 16,831,207) |
| Main file | 6,711,715 (6,500,482 to 6,781,738) | 7,483,431 (7,169,743 to 7,595,824) | 7,516,192 (7,190,213 to 7,566,226) |

`latency`, `native`, ns:

| | BX 76,126 `search` | `huge` | `prefetch` | BX 1,924,078 `search` | `huge` | `prefetch` | Main `search` | `huge` | `prefetch` |
|---|---|---|---|---|---|---|---|---|---|
| p50 | 56 (56 to 58) | 55 (55 to 57) | 54 (54 to 55) | 135 (135 to 135) | 128 (128 to 130) | 127 (127 to 129) | 175 (175 to 175) | 161 (161 to 162) | 161 (161 to 162) |
| p90 | 109 (106 to 122) | 107 (101 to 115) | 101 (99 to 105) | 182 (182 to 182) | 169 (168 to 170) | 167 (167 to 168) | 377 (375 to 377) | 331 (329 to 331) | 331 (329 to 334) |
| p99 | 225 (220 to 265) | 221 (208 to 239) | 211 (208 to 218) | 329 (329 to 329) | 308 (306 to 322) | 306 (304 to 312) | 615 (612 to 620) | 552 (549 to 557) | 552 (552 to 564) |
| p99.9 | 377 (365 to 482) | 363 (343 to 421) | 353 (346 to 365) | 552 (549 to 554) | 440 (436 to 583) | 436 (433 to 457) | 1,259 (1,250 to 1,269) | 1,109 (1,099 to 1,124) | 1,114 (1,104 to 1,143) |
| p99.99 | 2,248 (2,141 to 7,093) | 876 (663 to 5,813) | 702 (617 to 983) | 9,341 (9,069 to 9,534) | 8,682 (8,449 to 9,496) | 8,527 (8,449 to 8,914) | 15,116 (15,038 to 15,348) | 14,341 (14,263 to 14,651) | 14,728 (14,418 to 15,736) |

- `huge` against `search`: `handler` faster on all three, by 3.9% (BX, 76,126), 8.7% (BX, 1,924,078) and 11.5% (main file, 149.0 to 133.6 ns per message). `latency`: main file faster at p50 to p99.99; BX at 1,924,078 faster at p50, p90 and p99; BX at 76,126 no difference shown.
- `prefetch` against `huge`: no difference shown in any configuration.

### Against the prediction

- `huge`. Prediction: huge-page bytes at least the pool's and the index's in every run: met. Minor faults of a main file `handler` run from about 62,600 to under 2,000: 62,788 to 2,771, missed (the loop itself takes 47 to 49). Main file `handler` faster by 3% to 12%: 11.5%, as predicted. BX at 1,924,078 faster by 3% to 15%: 8.7%, as predicted. BX at 76,126 no difference shown: faster by 3.9%, missed. Main file `latency` p50 lower by 5 to 25 ns: 14 ns, as predicted; p99.99 no difference shown: faster, missed. Peak resident memory up by 5 to 10 MiB: 9.3 MiB, as predicted. `check` and `dump` holding pool and index from the start: not measured.
- `prefetch`. Prediction: main file `handler` faster by 5% to 15%; BX at 1,924,078 faster by 10% to 35%; BX at 76,126 no difference shown or slower by up to 3%; main file `latency` p50 lower by 10 to 50 ns. Result: no difference shown anywhere (main file 0.4% at the median, BX at 1,924,078 0.5% lower, p50 161 ns in both). Only the BX at 76,126 part holds.

### Verdicts

From `summary.json`, `rule`:

- `huge`, rule (PLAN.md): keep if huge-page bytes cover at least 90% of pool and index in every run and no configuration is slower. Covered 1,000 per mille in every run; none slower. **Kept.**
- `prefetch`, rule: keep if the main file's `handler` is faster and BX at 76,126 is not slower; otherwise revert. The main file's `handler` shows no difference. **Dropped**, reverted by 998d800.

Slot 4 starts from `huge`, at 998d800 (its code equal to 05c0155's).

## Slot 4: `window` (58bab7f), D009's comparison, and `base` (801025c) against `tip`

Found: recentring the window moves the price-indexed array's lookups from the sorted array into the window (580 to 3 per mille on BX) and makes its `handler` 8.7% faster, so the recentring is kept; its p99 per message is 11 ns higher. Run again with it, D009's comparison keeps the sorted array as the default: the array's range lies below the sorted array's. `tip` is therefore 58bab7f with the sorted array. Against `base` it is faster in `handler` and `native` decode on both files, and on the main file at every percentile of the time per message.

### The slot

2026-12-04, 14:42:22Z to 15:43:10Z, in a slot reserved for timing. 180 runs, all valid; every job passed its precheck at the first attempt. The first job decided `tip` by the rules below: `window`'s build with `--levels sorted`, as each later job's `schedule.txt` shows. `itchl3` wrote 112 lines to its run logs for the 56 runs on the main file, all with exit status 0. The state digests of every valid run equal the correctness run's. `objdump/calls.txt`: `base` calls `dispatch` once per message in the book's loops of both builds and in the `native` decode loop; `huge` and `window` call neither `dispatch` nor a decoder in the bench.

| Job | Runs | Valid | From | To |
|---|---|---|---|---|
| `s4-bx-levels` | 68 | 68 | 14:42:22Z | 14:49:03Z |
| `s4-bx-confirm` | 56 | 56 | 14:50:05Z | 14:54:48Z |
| `s4-main-decode` | 22 | 22 | 14:55:51Z | 15:02:34Z |
| `s4-main-h1` | 12 | 12 | 15:03:36Z | 15:14:56Z |
| `s4-main-h2` | 10 | 10 | 15:15:59Z | 15:25:23Z |
| `s4-main-l1` | 6 | 6 | 15:26:25Z | 15:34:17Z |
| `s4-main-l2` | 6 | 6 | 15:35:19Z | 15:43:10Z |

`itchl3 check` on the main file at `tip`, after the timed jobs: the report equals `bench-results/final/check.json` apart from the file field (`verify/slot4.json`, `main_file`).

### The window's lookups

Counted before the slot by `code/probe.sh` on BX (`probe/`): every level lookup of the book, by whether its price lives in the window or in the sorted array. At `huge` the probe used a copy of its `levels.hpp` with `in_window()` added.

| | `huge` (05c0155) | `window` (58bab7f) |
|---|---|---|
| Lookups served by the window | 11,950,588 | 28,376,571 |
| Lookups served by the sorted array | 16,539,216 (580 per mille) | 113,233 (3 per mille) |
| Windows placed or moved | not counted | 77,194 (2.6 per 1,000 messages) |
| Level arena used, bytes | 118,008,576 | 116,797,728 |

Both counts cover 28,489,804 lookups in 29,156,757 messages. The count of placements and moves includes each window's first placement.

### D009's comparison

BX, `native`, `handler` messages per second and `latency` ns over all messages; `map`, `sorted` and `array` at `window`, and `array` at `huge` for `window`'s rule:

| | `map` | `sorted` | `array` | `array` at `huge` |
|---|---|---|---|---|
| `handler` | 16,659,048 (16,521,991 to 16,866,027) | 24,375,431 (23,954,883 to 24,720,623) | 20,699,911 (19,667,777 to 20,971,968) | 19,048,581 (18,720,123 to 19,293,421) |
| p50 | 75 (75 to 75) | 55 (55 to 55) | 62 (62 to 62) | 63 (63 to 64) |
| p99 | 291 (281 to 301) | 210 (207 to 216) | 308 (305 to 329) | 297 (294 to 302) |
| p99.9 | 508 (486 to 549) | 348 (339 to 370) | 506 (503 to 540) | 499 (499 to 503) |
| p99.99 | 7,131 (6,860 to 8,100) | 702 (634 to 804) | 6,279 (1,695 to 7,984) | 4,360 (2,403 to 7,441) |

- `array` at `window` against `huge`: `handler` faster by 8.7% (52.50 to 48.31 ns per message); `latency` p50 faster by 1 ns, p99 slower by 11 ns, the other percentiles no difference shown.
- Peak resident memory of a `handler` run: `sorted` 27,840 KiB, `map` 29,884 KiB, `array` 146,624 KiB at `window` and 143,548 KiB at `huge`; each side's window takes an 8 KiB block of the arena.

### `base` against `tip`

Messages per second, `native`:

| File, mode | `base` | `tip` as measured | `tip` with digests added back | |
|---|---|---|---|---|
| BX, `handler` | 21,377,178 (21,187,470 to 21,576,655) | 24,526,653 (24,368,590 to 24,830,470) | 24,491,876 (24,335,533 to 24,793,947) | faster |
| Main file, `handler` | 6,222,965 (5,954,348 to 6,276,595) | 7,562,959 (7,336,905 to 7,593,129) | 7,539,066 (7,313,646 to 7,568,266) | faster |
| BX, `decode` | 128,321,405 (126,927,605 to 128,933,155) | 156,280,018 (155,310,792 to 156,939,428) | | faster |
| Main file, `decode` | 133,376,174 (131,711,667 to 133,778,681) | 162,300,335 (160,839,444 to 162,749,632) | | faster |

Per message at the median (`tip` as measured): BX `handler` 46.78 to 40.77 ns, main file `handler` 160.70 to 132.22 ns, BX `decode` 7.79 to 6.40 ns, main file `decode` 7.50 to 6.16 ns.

`latency`, `native`, ns, over all messages:

| | BX `base` | BX `tip` | Main `base` | Main `tip` |
|---|---|---|---|---|
| p50 | 59 (59 to 60) | 55 (55 to 56) | 180 (180 to 181) | 161 (161 to 162) |
| p90 | 113 (110 to 122) | 101 (101 to 106) | 387 (387 to 392) | 331 (329 to 331) |
| p99 | 224 (219 to 247) | 210 (204 to 222) | 634 (634 to 644) | 554 (549 to 557) |
| p99.9 | 375 (365 to 438) | 353 (336 to 390) | 1,424 (1,414 to 1,453) | 1,109 (1,104 to 1,124) |
| p99.99 | 4,031 (2,771 to 7,093) | 692 (654 to 901) | 16,046 (15,426 to 16,976) | 14,651 (14,496 to 14,961) |
| Maximum | 1,256,367 (1,214,880 to 6,931,771) | 706,166 (652,842 to 2,266,490) | 97,462,449 (94,270,392 to 99,679,406) | 4,407,323 (2,211,742 to 9,428,698) |
| Slowest System Event | 1,256,367 (1,214,880 to 1,283,944) | 304 (266 to 1,813) | the maximum | 420 (353 to 486) |

- BX: p50, p90 and p99.99 faster; p99, p99.9 and the maximum no difference shown.
- Main file: faster at every percentile and at the maximum. In `base` the maximum is the System Event `M` with its digest; at `tip` the digest of `M` takes 95,701,029 ns outside the timed part (median over the `handler` runs).
- Peak resident memory of a main file `handler` run: 187,656 KiB at `base`, 197,828 KiB at `tip`; minor faults 62,615 and 2,768.

### Against the prediction

- `window`. Prediction: lookups served by the sorted array from about 575 per mille to under 50: 580 to 3, as predicted. Fewer than one recentring per 1,000 messages: 2.6 per 1,000, missed. `array` `handler` on BX faster by 15% to 40%: 8.7%, missed. Its `latency` p99 lower: 11 ns higher, missed. Arena use unchanged: 1.0% lower (116,797,728 against 118,008,576 bytes); predicted unchanged. In D009's comparison `sorted` stays the default, `array`'s range below `sorted`'s: as predicted.
- `base` against `tip`: PLAN.md predicts no figure; reported as measured.

### Verdicts

From `summary.json`, `rule`:

- `window`, rule (PLAN.md): keep the recentring if `array`'s `handler` on BX is not slower and the sorted array serves under 100 per mille of lookups. Faster, and 3 per mille. **Kept.**
- D009, PROTOCOL.md 6.8: all three structures take part; the sorted array has the highest median `handler` throughput and its range overlaps neither other range, so it is the only candidate. **The sorted array stays the default**; no commit changes it. DECISIONS.md D009 has the dated update line.
- `tip` is 58bab7f with the sorted array.

## Slot 5: `touch` (3d1cc29) against `fixed` (9c61b33)

Found: touching the first 64 MiB of the level arena before the first message removes 26 of the 47 minor faults inside a main file `handler` run's timed loop (3 of 23 on BX) and changes no throughput or percentile, so `touch` is kept. The main file's maximum time per message does not fall: 3.1 ms (2.3 to 3.5) against 2.3 ms (0.8 to 10.7), ranges overlapping.

### The slot

2026-12-04, 16:38:44Z to 17:20:26Z, in a slot reserved for timing. 69 runs; 68 valid. Every job passed its precheck at the first attempt. The invalid run is round 8 of `handler-native-touch` in `s5-bx` (the counter's rate before and after differed by more than 0.1%); it was repeated at the end of its round, and the repeat was valid. `itchl3` wrote 68 lines to its run logs for the 34 runs on the main file, all with exit status 0. The state digests of every valid run equal the correctness run's.

| Job | Runs | Valid | From | To |
|---|---|---|---|---|
| `s5-bx` | 35 | 34 | 16:38:44Z | 16:42:01Z |
| `s5-main-h1` | 12 | 12 | 16:43:04Z | 16:53:38Z |
| `s5-main-h2` | 10 | 10 | 16:54:41Z | 17:03:31Z |
| `s5-main-l1` | 6 | 6 | 17:04:34Z | 17:11:59Z |
| `s5-main-l2` | 6 | 6 | 17:13:02Z | 17:20:26Z |

### Faults and memory

Minor faults inside the message loop (`memory.loop_minor_faults`), median (minimum to maximum) over every run, warm-up included:

| | `fixed` | `touch` |
|---|---|---|
| BX, `handler` | 23 (23 to 25) | 20 (20 to 22) |
| BX, `latency` | 25 (25 to 27) | 23 (22 to 24) |
| Main file, `handler` | 47 (47 to 49) | 21 (21 to 22) |
| Main file, `latency` | 48 (47 to 49) | 22 (21 to 23) |

Bytes in huge pages once the book is built: on the main file 134,217,728 at `fixed` (pool and index) and 201,326,592 at `touch` (and the 64 MiB touched), on BX 8,388,608 and 16,777,216. Peak resident memory of a main file `handler` run: 197,852 KiB at `fixed`, 210,116 KiB at `touch`, 12.0 MiB more.

### Throughput and time per message

`handler`, `native`, messages per second:

| File | `fixed` | `touch` |
|---|---|---|
| BX | 24,047,129 (23,435,210 to 24,391,192) | 24,325,722 (23,499,577 to 24,740,952) |
| Main file | 7,551,977 (7,305,381 to 7,594,583) | 7,541,122 (7,333,486 to 7,588,055) |

`latency`, `native`, ns, over all messages:

| | BX `fixed` | BX `touch` | Main `fixed` | Main `touch` |
|---|---|---|---|---|
| p50 | 55 (55 to 56) | 55 (55 to 58) | 161 (161 to 161) | 161 (161 to 161) |
| p90 | 105 (102 to 106) | 102 (101 to 130) | 331 (329 to 331) | 331 (331 to 331) |
| p99 | 220 (211 to 227) | 211 (208 to 270) | 554 (549 to 554) | 554 (552 to 554) |
| p99.9 | 380 (351 to 419) | 351 (343 to 455) | 1,109 (1,099 to 1,119) | 1,109 (1,109 to 1,119) |
| p99.99 | 949 (649 to 1,376) | 707 (649 to 7,674) | 14,806 (14,186 to 14,961) | 14,651 (14,573 to 14,961) |
| Maximum | 663,197 (599,602 to 1,818,307) | 647,874 (487,948 to 830,547) | 2,254,064 (799,003 to 10,679,975) | 3,147,118 (2,305,163 to 3,469,698) |

No difference shown in any configuration.

### Against the prediction

- Loop minor faults of a main file `handler` run fall by 20 to 30: 47 to 21 at the median, 26 fewer, as predicted; on BX by 2 to 4: 23 to 20, as predicted. About 20 faults per run remain on each file, as inferred.
- `handler` throughput and `latency` p50 to p99.99 no difference shown on either file: as predicted.
- The main file's maximum time per message lower, its range below `fixed`'s: 3,147,118 against 2,254,064 ns at the median, ranges overlapping; missed. The second code review's inference that the arena's 2 MiB faults set the larger maximum is not supported: with 26 of them gone, the maximum stays between 2.3 and 3.5 ms. What sets it is not traced.
- Peak resident memory of a main file `handler` run up by 10 to 16 MiB: 12.0 MiB, as predicted.

### Verdict

From `summary.json`, `rule`:

- `touch`, rule (PLAN.md): keep if every `touch` run on the main file takes at least 20 fewer loop minor faults than the median `fixed` run of its mode, and no configuration is slower. At most 22 (`handler`) and 23 (`latency`) against medians of 47 and 48; none slower. **Kept.**
