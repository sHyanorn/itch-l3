# v2 development: results

Results of the slots that PLAN.md fixed before any change or run, one section per slot. Every figure is copied or computed from `SLOT/summary.json` (which `code/v2dev.py summary` computes from `SLOT/runs.jsonl` and the run files) unless it names another file. Medians with minimum and maximum over valid rounds; "different" means the ranges do not overlap (PROTOCOL.md 6.5). These are development results; none of v1's results changes.

## Slot 1: `base` (801025c) against `split` (22e3c40)

Found: the restructure is not slower anywhere the rule reads, so `split` lands. Two results differ from the prediction: `handler` on BX is faster by 2.5%, and `decode` on BX is faster in `native` and slower in `portable`; the disassembly shows that GCC now inlines the decode loop differently. Moving the digest out of the timed part takes the main file's maximum time per message from 96 ms to 2.2 ms.

### The slot

2026-12-04, 09:09:57Z to 10:14:05Z, in a slot reserved for timing. 112 runs; 111 valid. The one invalid run is a warm-up (`s1-bx`, `handler-native-base`, other vCPUs busy), whose validity decides nothing.

| Job | Runs | Valid | From | To | Precheck |
|---|---|---|---|---|---|
| `s1-bx` | 78 | 77 | 09:09:57Z | 09:16:13Z | first attempt |
| `s1-main-h1` | 12 | 12 | 09:17:19Z | 09:29:10Z | first attempt |
| `s1-main-h2` | 10 | 10 | 09:46:06Z | 09:55:54Z | fifth attempt (below) |
| `s1-main-l1` | 6 | 6 | 09:56:57Z | 10:04:59Z | first attempt |
| `s1-main-l2` | 6 | 6 | 10:06:02Z | 10:14:05Z | first attempt |

`s1-main-h2`'s precheck failed four times before it passed (`s1-main-h2/precheck.txt`): at 09:30:13Z WSL's load average was 1.38; at 09:36:18Z, 09:40:03Z and 09:42:19Z WSL had been up for less than 300 s, because it had stopped while no WSL client was open during the 5-minute wait between attempts and started again. From 09:38:30Z an idle client kept WSL running. The jobs were started again from `s1-main-h2` at 09:39Z; the attempt at 09:42:19Z came from the first start's job, still waiting, which was then stopped. No run overlapped another. `itchl3` wrote 68 lines to its run logs for the 34 runs on the main file, all with exit status 0 (`itchl3-runlog.jsonl`).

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
- `native`: the loop calls `AddOrder::decode` for every `A` (419 per mille of BX's messages) and `AddOrderMpid::decode` for every `F`, where `base` called `dispatch` for every message. That is 58% fewer calls, and the time per message fell from 7.80 to 7.19 ns, about 1.05 ns per call removed, in line with the explanation experiments' estimate of about 1 ns.
- `handler` and `latency`: `dispatch<Study<SortedLevels>&>`, called once per message in both builds, itself calls `AddOrder::decode` for every `A` in `native` and `AddOrderMpid::decode` for every `F` in both; `base`'s `dispatch<Handler<SortedLevels>&>` called no decoder.

These are the calls the disassembly shows; whether they are the whole cause, slot 2 measures. For `inline` this means: PLAN.md's change puts the switch and the decoding in every loop that calls `dispatch`, and the disassembly is to show no out-of-line call in the `decode`, `handler` and `latency` loops of both builds. At `split` the decoding no longer sits inside `dispatch` alone, so `inline` marks `decode_header` and each message's `decode` `[[gnu::always_inline]]` together with `dispatch`. If these calls are the cause, `portable` decode at `inline` is faster than at `split` and close to `base`'s; PLAN.md's prediction for `portable` (no difference shown) stays as written and is read as measured. The `noinline` build, measured and not kept, is `inline` with `dispatch` marked `[[gnu::noinline]]` and the decoders still inline inside it, so `noinline` against `inline` differs in the call to `dispatch` per message.

Slot 2 therefore runs PLAN.md's table with `noinline` added: `decode` in both builds on BX and in `native` on the main file. The main file's `decode` then has four configurations (`native` at `split`, `inline` and `noinline`, `portable` at `inline`), 44 runs, in two jobs, `s2-main-d1` (warm-up and rounds 1 to 5) and `s2-main-d2` (rounds 6 to 10). `code/v2dev.py` reads `inline` and `search` by their rules and reports `noinline` against `inline` apart, with no rule.
