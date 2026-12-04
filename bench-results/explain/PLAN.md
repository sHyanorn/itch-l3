# Explaining three v1 results: plan

Written 2026-12-04 from 05:07:23Z to 05:21Z (`date -u`), before any run of these experiments on either file. The code is in `code/` beside this file. Results go to RESULTS.md.

v1 left three results unexplained (BENCHMARKS.md section 9): the development file ran the book 3.55 times faster than the final file (Limit 6); `portable` decoded faster than `native` (Limit 7); and no memory figure exists (Limit 11). A fourth question comes from the code: whether the tail of the time per message and its maximum come from page faults (the pool, the index and the level arena are mapped on first touch: include/itchbook/orders.hpp:35 and 88, include/itchbook/arena.hpp:26) and from the System Event digest (include/itchbook/handler.hpp:194). Each experiment below changes one factor and states its prediction and decision rule before it runs.

## What runs, and how

- **Code.** The tag `protocol-freeze` (416edac), unchanged. `code/build.sh` clones it in WSL from a git bundle and builds the `itchbook` target in one directory per flag set, from the pinned dependency sources already on the machine (no download), nice 19, 4 jobs:

  | Build | Flags (C and C++) | Use |
  |---|---|---|
  | `portable` | `-O2 -DNDEBUG` (preset) | E3, E4 |
  | `native` | `-O3 -march=native -DNDEBUG` (preset) | all |
  | `o2native` | `-O2 -march=native -DNDEBUG` | E3 |
  | `o3` | `-O3 -DNDEBUG` | E3 |

  Every build is made before the first run: a run on the final file appends to `clone/bench-results/final/runs.jsonl` (the run log of PROTOCOL.md 1.5 compiled into the binary), after which the clone is no longer clean and a rebuild would record that. Each run's file records commit, clean tree, tag and flags, and is checked against them.
- **Inputs.** `20191230.BX_ITCH_50.gz` (BX) and `12302019.NASDAQ_ITCH50.gz` (final), both development data from v2 on, read through links in `data/`. The correctness reports are the committed `bench-results/dev-slot-1/slot.check.json` and `bench-results/final/check.json`. The 2020-01-30 files are not touched.
- **Method.** PROTOCOL.md section 6: pinned to vCPU 2; one warm-up round, then 10 rounds, `latency` in rounds 1 to 5 only, the list rotated by one position per round; validity by section 6.7, checked by `invalid_reason` of the tag's `tools/bench_summary.py`; figures are the median, minimum and maximum over valid rounds, with at least 8 of 10 or 4 of 5; two configurations differ only if their ranges do not overlap. Each job starts with the precheck of section 6.6 (`scripts/precheck.ps1` on Windows, then `scripts/precheck.sh` of the tag), three attempts 5 minutes apart.
- **Added to every run.** `/usr/bin/time` around the process records minor and major page faults, peak resident memory (`ru_maxrss`), user and system time and context switches. These are counts of the whole process; the timed part is not changed.
- **Two tools of this experiment** (no file under `src/`, `include/`, `tools/` or `scripts/` changes):
  - `code/prefault.c`, a shim preloaded with `LD_PRELOAD`: it writes one byte per 4 KiB page of every allocation of at least 1 MiB as it is made, so the order pool (64 MiB on the final file), the order index (64 MiB) and the 512 MiB level arena are mapped in the handler's constructor, before the timed part. The handler allocates nothing after start (docs/SPEC.md, D012, with a test that counts allocations), so inside the timed part the one change is that these pages no longer fault. It reports what it touched on stderr.
  - `code/probe.cpp`, linked against the tag's `native` library: the loop of `latency` mode (src/bench.cpp `time_frames`) with the handler sized as `itchbook bench` sizes it, which also reads the software page-fault counter (it works in this WSL; hardware counters do not) after every message, outside the timed region, so each fault is charged to its message. It ranks the slowest messages/10,000 exactly, splits the time distribution into messages with and without a fault, and for each System Event times `digest()` again on its own. Its times are not benchmark figures: the counter read between messages disturbs caches; it answers which messages fault and how slow they are.

## E1. Does the size of the tables explain the gap between the files?

Question: `handler`, `native`, 23,959,585 messages per second on BX against 6,752,563 on the final file; `latency` p50 56 against 171 ns, p99 188 against 595 ns. How much of that comes from the size of the tables that `--peak` sets?

What `--peak` changes (src/app.cpp:213-216, include/itchbook/orders.hpp): the pool holds `bit_ceil(peak)` orders and the index twice as many 16-byte slots. On BX, `--peak 1924078` (the final file's peak) instead of 76126 spreads the index over 4,194,304 slots, 64 MiB, instead of 4 MiB; the order flow and the book are the same. The pool's capacity grows too, but the pool reuses freed slots first and takes fresh ones only above the live count, so it still touches 76,126 slots (2.3 MiB). E1 therefore tests the index's spread over 64 MiB, not the final file's 1.9 million live orders in the pool.

A refinement: at 64 MiB the index on BX takes up to 32,768 first-touch faults (a read maps the zero page, the write after it copies) in a timed part of about 1.2 s, while the final file spreads the same faults over 40 s. Without care, E1 would measure faults that weigh 10 times less on the final file. So each peak runs twice: as the code leaves the memory (lazy) and with the shim (prefaulted). The prefaulted pair measures the steady-state cost of the spread index (cache and TLB misses); the lazy pair measures the code as it runs.

Configurations, all on BX, `native`, sorted array (job `bx`): `handler` and `latency` at peak 76126 and 1924078, each lazy and prefaulted (8 configurations; `handler` 10 rounds, `latency` 5). The final file's own figures come from the same slot: `handler-native` 10 rounds (job `final-handler`) and `latency-native` 5 rounds (job `final-latency`, its lazy configuration).

Measure. Time per message t = 10^12 / median messages per second, in picoseconds. Share of the gap = (t(BX, 1924078) − t(BX, 76126)) / (t(final) − t(BX, 76126)), computed for the prefaulted and the lazy pair (`e1` in `summary.json`, per mille). The same for latency p50 and p99. Also reported: whether the BX figure falls below the geometric middle of the two files (T_b² ≤ T_s × T_f), at least half of the gap on a log scale (12 million on v1's figures).

Prediction. Prefaulted share 300 to 700 per mille, most likely near 500: each add probes a fresh line of the 64 MiB index and misses the 12 MiB L3 (adds are 42% of BX's messages), and the index's 16,384 pages exceed the TLB's reach; the lines that hold live orders (at most 76,126, about 4.6 MiB) still fit in L3, which the final file's do not. Lazy share 150 to 250 per mille higher, from the first-touch faults. Prefaulting at peak 76126 raises BX's throughput by 2% to 6% (about 3,700 faults inside the loop).

Decision rule, prefaulted share s, its two configurations' ranges apart:
- s ≥ 500: the index's spread over 64 MiB on 4 KiB pages accounts for most of the gap; A2's working-set changes (huge pages, a smaller or paged index) target the main cause.
- 150 ≤ s < 500: it accounts for part; the rest is in what `--peak` cannot change on BX (1.9 million live orders in pool and index, the level arena, the message mix: 8.1% replaces on the final file, 6.0% on BX), and is reported as measured, still unexplained.
- s < 150, or the ranges overlap: table size does not explain the gap.

## E2. Page faults: where they fall and whether they set the tail

Question: do the book's first-touch faults fall inside the timed part, and do they make the p99.99 of 15,038 ns (final, `native`), which covers the slowest 26,874 messages (0.01%)?

Three measurements:
- E2a, counts. Minor faults of every run (`/usr/bin/time`). Baseline: `decode` runs (gzip, framing, decoding, no book) of the same file and build. Faults of the book = `handler` minus `decode`, medians, on BX (job `bx`) and the final file (jobs `final-handler`, `final-decode`).
- E2b, attribution, the probe, one run each (job `probe`): final file at 1924078; BX at 76126 and at 1924078. Reported: faults inside messages and outside them (decompression into the block buffer), messages with at least one fault, by type; how many of the slowest messages/10,000 had a fault; p50 to p99.99 and maximum of messages with and without a fault; the time of faulting messages as a share of all message time.
- E2c, intervention: `latency-native` on the final file, lazy against prefaulted, 5 rounds each (job `final-latency`).

Prediction. On the final file 50,000 to 70,000 faults inside the loop: the pool's 15,032 pages once (fresh slots taken in order up to the peak), the index's 16,384 pages twice, and 5,000 to 20,000 arena pages; 37,000 to 52,000 faulting messages, more than the 26,874 above p99.99. At least 90% of the slowest messages/10,000 have a fault; messages without a fault have p99.99 below 3,000 ns. Prefaulted p99.99 below 3,000 ns, lazy near 15,000 ns, ranges apart; p50 and p99 no difference shown; the maximum stays the System Event digest. On BX at 76126, 3,500 to 4,000 faults inside the loop (an earlier count on the same code gave 3,725); at 1924078, 33,000 to 36,000 (the index's 16,384 pages twice, the rest as at 76126). Faults cost 1% to 4% of the final file's message time.

Decision rule:
- E2b: if at least 900 per mille of the slowest messages/10,000 had a fault and faulting messages outnumber them, the p99.99 is a page-fault figure; if fewer than 500 per mille did, faults do not set it.
- E2c: prefaulted p99.99 below a third of lazy, ranges apart: first-touch faults set the p99.99 (confirmed by intervention). No difference shown: they do not, and the tail is measured, still unexplained (host timer interrupts and Windows activity remain, Limits 1 and 2).
- If E2b and E2c disagree, E2c decides, since the probe disturbs the timing it measures.

## E3. Which flag makes `native` decode slower?

Question: on the final file `decode` ran at 158,133,568 messages per second in `portable` (`-O2`) and 134,951,774 in `native` (`-O3 -march=native`), ranges apart. Which of the two flag changes does it?

What `-march=native` is here: GCC 13.3 does not know this CPU's model and passes `-march=sierraforest -mtune=generic` with the cache sizes as `--param` values (`gcc -march=native -E -v`, 2026-12-04T05:08Z, recorded in each job's `machine.txt`). The tuning is therefore generic in all four builds, as in `portable`; `-march=native` changes the instruction set (AVX2, MOVBE, BMI2 and the rest of Sierra Forest's) and the cache-size parameters only. A split of instruction set from tuning, which the first draft of this plan held as E3b, has nothing to split and is dropped.

Configurations: `decode` in the four builds of a 2 × 2 design, {`-O2`, `-O3`} × {without, with `-march=native`}: `portable`, `o2native`, `o3`, `native`; 10 rounds each, first on BX (job `bx`), then on the final file (job `final-decode`).

A refinement: the final file runs in either case. If BX shows the gap, the final file confirms that the same flag acts where the result was published; if BX does not, the final file is the only place to answer.

Measure (`e3_bx`, `e3_final` in `summary.json`): the effect of `-march=native` at `-O2` (`portable` against `o2native`) and at `-O3` (`o3` against `native`); the effect of `-O3` without and with `-march=native`; each as medians and whether the ranges are apart.

Prediction (low confidence): `-march=native` is the flag. The two builds with it decode slower than the two without at both levels of `-O`, and `-O3` against `-O2` shows no difference at either level of `-march`. Mechanism to look for in the disassembly: different code for the byte-swapped field loads (`movbe`, vector shuffles) or a different layout of the dispatch switch.

Decision rule: a flag is the cause if adding it alone slows `decode`, ranges apart, at both levels of the other flag; both flags if both do; an interaction if only `native` is slower; not reproduced if `portable` and `native` show no difference on that file. Then `objdump -d -C --no-show-raw-insn` of `time_decode` (or `run_bench`, where it is inlined) in the two builds that differ by that flag alone, kept in `objdump/`, compared by instruction count of the per-message path and the instructions that differ. If no difference in the code explains the time, the flag is reported with "mechanism measured, still unexplained".

## E4. Memory

Peak resident memory (`ru_maxrss`) of every run, reported per configuration as median and range. The final file's eight published configurations each get at least one run: `decode` in both builds (job `final-decode`), `handler-native` (job `final-handler`), `latency-native` (job `final-latency`), and `inflate-portable`, `inflate-native`, `handler-portable`, `latency-portable` once each (job `final-handler`, after its rounds). The probe adds the level arena's use (bytes handed out), so the figure can be accounted for: pool pages touched, index, arena, the rest.

Prediction: `inflate` and `decode` below 30 MiB on both files; `handler` and `latency` on the final file 150 to 220 MiB (pool 58.7 MiB touched, index 64 MiB, arena 20 to 80 MiB, per-locate vectors about 6 MiB); on BX 20 to 30 MiB at peak 76126 and 85 to 95 MiB at 1924078; prefaulted runs about 650 to 700 MiB, the whole 512 MiB arena included. Decision rule: none; a figure outside its predicted range is reported with its accounting.

## E5. The maximum of 93,374,827 ns

Question: is the maximum over all messages the System Event digest?

From the code: in `bench` the handler runs with `check_invariants_at_events = false` (src/app.cpp:217), so a System Event sets two flags and computes `digest()` over every live order of every book (include/itchbook/handler.hpp:190-195, 439-470), inside the timed message. BENCHMARKS.md section 6 already shows the maximum over all messages equal to the System Events' maximum in every round.

Run: the probe on the final file (E2b) times each of the six System Events and then `digest()` alone, with the live order count at each.

Prediction: the slowest message of the probe run is a System Event, the `M` event (end of market hours, the most live orders), at 80 to 120 ms, and `digest()` alone takes within 20% of the message's time. Decision rule: confirmed if the slowest message is a System Event and its digest alone is within 20% of its time; refuted otherwise.

## Jobs and machine time

Each job is one background task, `bash code/job.sh JOB` from Git Bash (Windows precheck, then `code/run.sh JOB` in WSL), at most about 16 minutes, run only while a slot marker file exists (it marks the machine as reserved for timing); `run.sh` checks the file before every run and stops the job if it is gone (a stopped job is run again whole, in a new directory, in a later slot). Estimates from v1's run times (BENCHMARKS.md section 7; dev-slot-1 run files: BX `decode` 4 s, `handler` 5 to 6 s, `latency` 6 to 7 s; final `inflate` 16 s, `decode` 18 s, `handler` 57 s, `latency` 79 s), plus about 1.5 minutes of precheck and the input's SHA-256 per job:

| Order | Job | File | Runs | Minutes |
|---|---|---|---|---|
| 1 | `bx`: E1 (8 configurations), E3 (4) | BX | 112 | 12 |
| 2 | `final-decode`: E3 | final | 44 | 15 |
| 3 | `final-handler`: E1 denominator, E2a, E4 | final | 15 | 15 |
| 4 | `final-latency`: E2c, E1 latency denominator | final | 12 | 18 |
| 5 | `probe`: E2b, E4 accounting, E5 | both | 3 | 7 |

Total about 67 minutes of machine time, plus the gaps between jobs. Exact commands, as `code/run.sh` issues them from the work directory:

```bash
taskset -c 2 /usr/bin/time -o OUT.time -f '%e %U %S %M %R %F %c %w' \
  [env LD_PRELOAD=bin/prefault.so] clone/build/BUILD/itchbook bench data/FILE \
  --mode MODE [--levels sorted --peak PEAK] --out OUT
taskset -c 2 /usr/bin/time -o OUT.time -f '%e %U %S %M %R %F %c %w' \
  bin/probe data/FILE PEAK MARKET > OUT
```

`code/explain.py schedule JOB` prints each job's full list (round, configuration, binary, arguments) and `run.sh` writes it to `JOB/schedule.txt` before the first run. Preparation, done before the slot, outside it: `git bundle` of the tag, `git archive` of this branch into `src/` of the work directory, `code/build.sh` (four builds, 0 warnings each, 05:10Z); `code/smoke.sh`, every job on a synthetic file (`tools/synth_a1.py`) under a fake slot marker, so no figure of either real file is seen before the runs (05:10Z to 05:20Z: 224 runs, the prefault shim touched 679,542,785 bytes in 7 allocations per run, the summary computed).

The slot needs WSL idle. During the synthetic test other work in WSL kept two vCPUs busy, and the busy check of PROTOCOL.md 6.7 marked 219 of the 224 runs invalid, as it should; in the slot the precheck's load average below 0.50 stops a job before it starts. The job `final-latency` holds the machine about 18 minutes, the longest of the five.

## Logs and files

- `runs.jsonl`: one line per run of every job (warm-ups, invalid runs and repeats included): job, round, configuration, attempt, UTC start and end, command, result file and its SHA-256, exit status, validity and its reason, messages per second, and the `/usr/bin/time` counts. Written by `explain.py record` right after each run.
- `JOB/`: `precheck.txt` and `precheck-windows-N.txt`, `machine.txt` (kernel, compiler, CPU flags, transparent huge pages, memory, the inputs' SHA-256, `lscpu`), `schedule.txt`, `runs/` with every result file, its stderr and its `/usr/bin/time` output.
- `itchbook-runlog.jsonl`: the start and end lines that `itchbook` itself wrote for its runs on the final file, copied as written. They are not appended to `bench-results/final/runs.jsonl`, which keeps v1's record unchanged. The probe does not pass through `itchbook`'s guard or run log; its runs are in `runs.jsonl` only.
- `summary.json` (`explain.py summary`): figures per configuration and the values that the decision rules above read. `objdump/`: E3's listings. RESULTS.md: per experiment the prediction, the result as median and range, the conclusion.
- Committed after the slot as a whole (PROTOCOL.md 1.5: a commit inside a slot would be another job). Files hold counts, times and digests only; no market data.

## Departures, stated once

- From PROTOCOL v1: the jobs add `/usr/bin/time`, the shim and the probe; the slot is split into jobs, each with its own precheck. Results are development results, judged against nothing in PROTOCOL v1, and change none of v1's.
- From the first design of these experiments: E1 adds the prefaulted pair; E3 runs the final file whatever BX shows; E2 adds the intervention E2c; `runs.jsonl` holds one line per run, and `itchbook`'s own start and end lines are kept beside it.
