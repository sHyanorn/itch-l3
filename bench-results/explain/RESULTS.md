# Explaining three v1 results: results

Asked: why the development file ran the book 3.55 times faster than the final file (BENCHMARKS.md Limit 6), why `portable` decoded faster than `native` (Limit 7), how much memory the runs use (Limit 11), and whether page faults and the System Event digest set the tail and the maximum of the time per message. Found: spreading the order index over 64 MiB accounts for 183 per mille of the throughput gap between the files (and 542 per mille of the gap in median latency), and the rest is not isolated; first-touch page faults fall inside the timed part but set neither the p99.99 nor the throughput; `-O3` slows decoding and `-march=native` shows no difference, with one out-of-line call per message as the mechanism read from the disassembly; the final file's runs peak at 183.2 MiB; the maximum is the digest at the System Event `M`. Main limit: these are development results from one WSL2 laptop, and E1 changes only the index's spread on BX, so four fifths of the throughput gap and the p99.99 remain measured, still unexplained.

The runs were made on 2026-12-04, 05:35:08Z to 06:41:24Z UTC, in a slot reserved for timing, on the frozen code of `protocol-freeze` (416edac). PLAN.md fixed the method, the predictions and the decision rules before the first run. Every figure below is copied or computed from `summary.json` (which `code/explain.py summary` computes from `runs.jsonl` and the run files), except those that name another file; the probe's numbers are in `probe/runs/`. Medians with minimum and maximum over valid rounds; "different" means the ranges do not overlap (PROTOCOL.md 6.5). These are development results; none of v1's results changes.

## E1. The index's spread over 64 MiB explains about a fifth of the gap

`handler`, `native`, messages per second:

| Configuration | Lazy | Prefaulted |
|---|---|---|
| BX, `--peak 76126` (index 4 MiB) | 23,434,977 (23,122,973 to 23,693,775) | 23,719,094 (19,865,842 to 24,187,729) |
| BX, `--peak 1924078` (index 64 MiB) | 15,743,322 (15,256,699 to 15,932,671) | 16,174,329 (14,540,533 to 16,412,344) |
| Final file | 6,672,625 (5,571,957 to 6,719,104) | |

- Per message: BX 42.7 ns at 76126 and 63.5 ns at 1924078 (prefaulted 42.2 and 61.8 ns); final file 149.9 ns.
- Share of the gap, as the rule computes it against the lazy gap of 107.2 ns: **183 per mille prefaulted**, 194 per mille lazy; in both pairs the ranges are apart. On the log-scale reading of the same question, BX would have had to fall below 12.5 million; it ran at 15.7 million (prefaulted 16.2 million against 12.6).
- `latency` mode, median p50 and p99 in ns: BX 58 and 232 at 76126, 124 and 304 at 1924078 (prefaulted 56, 220; 120, 296); final file 176 and 629. Share of the gap: p50 542 per mille prefaulted (559 lazy), p99 191 (181).
- Prediction: prefaulted share 300 to 700 per mille; lazy share 150 to 250 per mille higher; prefaulting at 76126 worth 2% to 6%. Result: 183; 11 higher; +1.2% with the ranges overlapping. All three predictions missed. First-touch faults cost far less than predicted (E2).
- Verdict (rule: 150 ≤ s < 500): **the index's spread over 64 MiB accounts for part of the gap**: 19.7 of the 107.7 ns per message that separate the prefaulted BX run from the final file. The other 88.0 ns lie in what `--peak` cannot change on BX: 1.76 to 1.92 million live orders in the pool and the index against 76,126, a level arena of 50.1 MiB against 4.4 MiB (probe), and the message mix. Measured, still unexplained.
- Inferred, not isolated by any run: at the median the 64 MiB index adds 64 ns per message in `latency` mode, which serialises every message with `lfence`, and only 19.7 ns in `handler` mode, where consecutive messages' cache misses can overlap.

## E2. Page faults fall inside the timed part but do not set the tail

E2a, minor faults per run, median of every run:

| File | `decode` | `handler` | `handler` minus `decode` | In messages (probe) |
|---|---|---|---|---|
| Final file | 916 | 62,617 | 61,701 | 60,109 |
| BX, 76126 | 1,002 | 6,375 | 5,373 | 3,780 |
| BX, 1924078 | 1,002 | 37,097 | 36,095 | 34,500 |

The rest, about 1,600 per run, falls outside the messages, before or after the loop; where exactly is not measured (the probe counts 9 to 10 faults between messages). On the final file the probe's 60,109 faults are within 1% of the pages touched: the pool's 15,032 once, the index's 16,384 twice (a read maps the zero page and the write after it copies it), and the arena's 12,832 (52,558,848 bytes handed out), 60,632 in all. Faults by type: `A` 48,982, `F` 7,941, `U` 3,145, `D` 37, `H` 4.

E2b, the probe on the final file:
- 42,367 messages had a fault, more than the 26,874 slowest (0.01%). Of those 26,874, **2,336 (87 per mille) had a fault**.
- A faulting message takes about 1.9 µs at the median (p50 1,879 ns, p99 38,294 ns, maximum 470,938 ns, 1.42 faults each). Messages without a fault: p99.99 14,186 ns, against 14,961 ns over all messages.
- Faulting messages took 168 ms of the run's 62.2 s of message time (0.27%), their own work included.

E2c, `latency-native` on the final file, lazy against prefaulted, 5 rounds each:

| | Lazy | Prefaulted | |
|---|---|---|---|
| p50, ns | 176 (175 to 184) | 176 (175 to 176) | no difference shown |
| p99, ns | 629 (617 to 654) | 629 (629 to 634) | no difference shown |
| p99.9, ns | 1,453 (1,405 to 1,598) | 1,395 (1,375 to 1,424) | no difference shown |
| p99.99, ns | 16,356 (15,969 to 17,829) | 16,356 (15,969 to 16,589) | no difference shown |
| Maximum, ns | 96,231,662 (94,573,255 to 101,485,809) | 95,213,515 (94,435,746 to 100,438,503) | no difference shown |
| Messages per second | 4,109,150 (3,952,964 to 4,220,305) | 4,181,620 (4,147,018 to 4,184,158) | no difference shown |

- Prediction: 50,000 to 70,000 faults in messages; 37,000 to 52,000 faulting messages; at least 900 per mille of the slowest 0.01% with a fault; p99.99 without a fault below 3,000 ns; p99.99 below 3,000 ns once prefaulted; faults 1% to 4% of message time; BX 3,500 to 4,000 at 76126 and 33,000 to 36,000 at 1924078. Result: the counts were right (60,109; 42,367; 3,780; 34,500). The tail and cost predictions missed: 87 per mille; p99.99 without a fault 14,186 ns; p99.99 unchanged by prefaulting; 0.27%.
- Verdict (E2b below 500 per mille, E2c no difference shown; the two agree): **first-touch faults do not set the p99.99.** The slowest 0.01% are about 430 messages of 15 µs or more per second of message time, nine in ten without a fault. Host timer interrupts and work outside WSL (BENCHMARKS.md Limits 1 and 2) were not measured: measured, still unexplained.

## E3. `-O3` makes decoding slower; `-march=native` shows no difference

`decode`, messages per second:

| Build | BX | Final file |
|---|---|---|
| `portable`, `-O2` | 151,332,248 (142,721,662 to 152,505,717) | 157,408,786 (154,557,929 to 159,220,574) |
| `o2native`, `-O2 -march=native` | 149,937,621 (143,901,267 to 150,974,778) | 156,058,662 (153,650,357 to 156,618,592) |
| `o3`, `-O3` | 129,811,915 (126,606,813 to 130,803,943) | 135,000,316 (133,539,923 to 135,418,808) |
| `native`, `-O3 -march=native` | 127,590,061 (126,180,388 to 129,762,667) | 134,185,052 (133,390,375 to 134,693,749) |

- On both files `-O3` is slower than `-O2` with and without `-march=native`, ranges apart; `-march=native` shows no difference at either level. `portable` against `native` reproduces v1's result on the final file and shows the same on BX.
- Prediction: `-march=native`. Result: `-O3`. The prediction missed.
- Verdict (rule: adding the flag alone slows decoding at both levels of the other): **`-O3` is the flag**, on both files.
- Mechanism, inferred from the disassembly (`objdump/counts.txt`, `objdump/*.txt`); no build tested it on its own. At `-O2` the per-message `dispatch` is inlined into `time_decode`'s frame loop: no call. At `-O3`, GCC inlines `time_decode` into `run_bench` and leaves `dispatch<time_decode's visitor>` as a separate function, called once per message from that loop. On the final file the time per message rises from 6.35 to 7.41 ns, about 1 ns per call and return. `-march=native` replaces the 64 to 65 `bswap` instructions with 79 to 80 `movbe` and changes nothing measurable.

## E4. Memory

Peak resident memory (`ru_maxrss`), median of every run of the configuration, MiB:

| File | `inflate` | `decode` | `handler` | `latency` | Prefaulted `handler`, `latency` |
|---|---|---|---|---|---|
| Final file, `native` | 6.1 (one run) | 6.2 | 183.2 | 184.1 | 653.4 (`latency`) |
| Final file, `portable` | 5.9 (one run) | 6.2 | 183.2 (one run) | 184.0 (one run) | |
| BX, `native`, 76126 | | 6.2 | 23.2 | 24.1 | 532.5, 533.4 |
| BX, `native`, 1924078 | | | 83.2 | 84.2 | 652.5, 653.4 |

- The final file's 183.2 MiB: the pool's touched pages, 58.7 MiB (1,924,078 orders of 32 bytes), the index, 64 MiB, the level arena's use, 50.1 MiB (probe), and the rest, 10.4 MiB, not broken down (the `decode` run's 6.2 MiB covers binary, libraries and buffers). Every configuration's runs lie within 0.3 MiB of its median.
- BX at 1924078, 83.2 MiB: the index 64 MiB, the pool's touched pages 2.3 MiB (76,126 orders), the arena 4.4 MiB (probe), the rest 12.5 MiB, not broken down. Prefaulted BX at 76126, 532.5 MiB: the whole 512 MiB arena, pool and index 4 MiB each, the same rest.
- Prediction: `inflate` and `decode` below 30 MiB; final file 150 to 220 MiB; BX 20 to 30 MiB at 76126 and 85 to 95 MiB at 1924078; prefaulted 650 to 700 MiB. Result: within range except BX at 1924078 (83.2 and 84.2 MiB, below 85) and prefaulted BX at 76126 (532.5 and 533.4 MiB). The plan overestimated the rest at 1924078 and missed that at 76126 the pool and index are 4 MiB each.
- No decision rule. This fills BENCHMARKS.md Limit 11.

## E5. The maximum is the System Event digest

The probe on the final file: the slowest message of the run, 102,522,849 ns, is the System Event `M` (end of market hours), with 1,758,807 live orders. `digest()` alone right after it took 94,341,231 ns, 92% of the message's time. The other System Events: `Q` 14,983,157 ns (414,433 live orders), `E` 4,650,678 ns (51,200), and `O`, `S`, `C` below 0.4 ms with no live orders. The bench's maximum in `latency-native` was 96,231,662 ns (94,573,255 to 101,485,809); v1's was 93,374,827.

- Prediction: `M`, 80 to 120 ms, digest alone within 20%. Result as predicted.
- Verdict: **confirmed.** The published maximum is the state digest that the bench computes inside the timed message at each System Event (src/app.cpp:217, include/itchbook/handler.hpp:190-195), about 54 ns per live order.

## What follows for the code

- E1: the index's 64 MiB spread is a fifth of the throughput gap and half of the gap in median latency. The other four fifths were not isolated; the final file's 1.9 million live orders in pool, index and arena are the first candidate.
- E2: prefaulting would gain at most about 0.27% of message time and leave the p99.99 where it is. The TLB share of E1's 19.7 ns is not measured, so what huge pages would gain is not known.
- E3: the published `native` decode figure is set by `-O3`; the instruction set changes nothing measurable. The disassembly points to one out-of-line call per message (inferred, see E3).
- E5: the published maximum is the digest, computed at every System Event in timed runs (include/itchbook/handler.hpp:194); a switch that turns it off in timed runs would remove it.

## The slot

| Job | Start | End | Runs | Valid | Precheck |
|---|---|---|---|---|---|
| `bx` | 05:35:08Z | 05:45:15Z | 112 | 112 | third attempt (see below) |
| `final-decode` | 05:46:19Z | 05:59:45Z | 44 | 44 | first attempt |
| `final-handler` | 06:06:48Z | 06:20:25Z | 15 | 15 | second attempt: the first read a load average of 0.51 |
| `final-latency` | 06:21:26Z | 06:37:46Z | 12 | 12 | first attempt |
| `probe` | 06:38:48Z | 06:41:24Z | 3 | 3 | first attempt |

All 186 runs were valid and none was repeated. Every job passed the precheck of PROTOCOL.md 6.6 before its first run (`JOB/precheck.txt`). `bx` failed twice first. At 05:23:05Z Windows averaged 26.44% CPU and WSL's load average was 1.86, with two compilers (`cc1plus`) running in WSL (`bx/precheck.txt`). At 05:29:06Z WSL had been up 170 s: it had restarted near 05:26:16Z. Other jobs ran in WSL from 05:23:37Z to 05:24:48Z, as recorded outside this repository; every run here began at 05:35:08Z or later. From 05:26Z to 06:41Z an idle client kept WSL running, so that its uptime kept counting. `itchbook` wrote 142 lines to its own run log for the 71 runs on the final file, every one with exit status 0 (`itchbook-runlog.jsonl`). After the first job, `code/slot.sh` started the other four one after the other.

## Files

`runs.jsonl` (one line per run), `JOB/` (prechecks, `machine.txt`, `schedule.txt`, `runs/` with each result file, its stderr and its `/usr/bin/time` output), `itchbook-runlog.jsonl`, `summary.json`, `objdump/`, `code/` (`slot.sh` ran jobs 2 to 5 in order; `objdump.sh` wrote `objdump/`). Files hold counts, times and digests only. The scripts in `code/` take the work directory, the dependency sources, the inputs and the slot marker from their caller; when they ran, these were fixed paths of the machine. No run file needed a path rewritten: none holds a home directory or a user name.
