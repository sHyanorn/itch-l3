# Explaining the paged index's p99: plan

Written 2026-12-11 from 22:14Z (`date -u`), before any run of these experiments on a real file. The code is in `code/` beside this file and has run on a synthetic day only (`code/smoke.sh`). Results go to RESULTS.md.

## The result to explain

The v3 development slot of 2026-12-07 (`bench-results/v3-dev/RESULTS.md`, laptop, WSL2, main file `12302019.NASDAQ_ITCH50.gz`, `native`) found that the paged order index lowers the p50 of `latency` from 161 to 74 ns and raises its p99 from 554 to 610 ns, the ranges 43 ns apart. "Why p99 rises is not traced." By message type, medians of the 5 rounds in `bench-results/v3-dev/v3/main-l*`:

| p99, ns | `open` | `paged` | paged minus open |
|---|---|---|---|
| all messages | 554 | 610 | 56 |
| D, delete | 547 | 625 | 78 |
| E, executed | 528 | 625 | 97 |
| X, cancel | 474 | 513 | 39 |
| A, add | 317 | 267 | -50 |
| U, replace | 1,056 | 959 | -97 |

The types that only name a resting order rise; the types that add one fall.

## Hypotheses

- **H1, the find.** `OrderIndex` reads one hashed line of a 64 MiB table. `PagedOrderIndex` reads the page table entry (4 bytes; one line covers 8,192 references) and then the entry in the page (512 references in 2,048 bytes; the index takes 548 MiB in all on the main file). For an order added long ago both lines are cold, and the pages in use are spread over the pool. H1 applies to every message that names a resting order; X, which never empties a page's count, rose 39 ns.
- **H2, the erase's bookkeeping.** An erase decrements the page's count of live entries, which sits in a separate array (`info_`, 12 bytes per page), a third line. When the count reaches 0 it also writes the table entry and the stack of free pages. H2 applies to D and to the E, C and U that remove an order; D rose 78 ns, 39 more than X.

## Where it runs

The laptop of the result is no longer used for measurements. The experiments run on three Runpod CPU pods of type `cpu3c` (4 vCPUs, 8 GB of memory, 40 GB of container disk), one in each of three data centres, so on three hosts. They are containers on hosts shared with other tenants (PROTOCOL.md version 2, section 10, describes one). Two consequences shape this plan:

- The rise may not exist there. groovg/itch-book reports its paged index 1.8 times faster than its hash on bare metal and 1.07 times on a 2.0 GHz EPYC virtual machine, the kind of CPU `cpu3c` pods have had. So the first question on each pod is whether the rise exists, and the predictions, first drawn up in nanoseconds of the laptop, are stated as shares of the pod's own difference: "at least 50 of D's 78 ns" becomes 0.6, and "20 to 50 ns of the 78" becomes 25% to 65%.
- Absolute figures of a pod are not compared with the laptop's rows.

Each pod is one start command (the text of `container/pod_start.sh`, with job `w1` of `container/run_v3.sh`): it clones the public repository at the commit it is given, installs the packages, builds, downloads the main file itself and checks its SHA-256 against docs/DATA.md, runs the steps below, prints the records into its log as the lines of `container/logpack.py`, keeps them readable for a window and stops itself. The records count as taken where the lines read back give the SHA-256 they state. The first three pods created count. A pod that stops early is reported as partial; a replacement needs a new written release and is listed beside it.

## What runs on each pod

- **Builds.** `code/build.sh`: a clone at `024fd7b`, the commit the slot measured, target `itchl3`, preset `native`; then `code/probe.cpp` compiled with the same flags against that build's libraries, as v1's explain probe was. The probe's self-test (`probe selftest`) runs at the end of the build. A second clone, at the commit of `main` that the pod's start command names, is built in `native` for the anchor; its `include/` and `src/` differ from `024fd7b` in the guard's list of files, command-line options and one comment, not in the book, the indexes or the timed loops.
- **Correctness runs.** `itchl3 check` of the `024fd7b` build on the main file, with `--index open` and with `--index paged`. The two reports must differ in nothing but the index's name and `peak_index_pages` (expected 262,674), and every timed run's message count and state digests must equal theirs.
- **X1, attribution**, `probe attribute`, one run with `open` and one with `paged`. The loop is that of `itchl3 bench --mode latency`. After each message that names a resting order (E, C, X, D, U), outside the timed part, the probe takes the age of its reference (the largest reference added so far minus the reference) and whether the count of pages in use fell during the message, and adds the message's time to the histogram of its type, age class (the bit width of the age) and page-freed flag. It also keeps, per type, three pooled classes: age below 2^12, from 2^12 to below 2^18, and 2^18 or more. The bookkeeping touches memory between messages, in both runs alike, so X1's figures are compared with each other and not with X2's.
- **X2, isolation**, `probe latency` with `open`, `paged` and `paged-tc`: one warm-up round, then 10 rounds. `paged-tc` (`code/paged_tc.hpp`, probe only) is `PagedOrderIndex` with each page's live count kept beside its table entry, so an erase that leaves its page in use writes only the two lines its find read. Two things differ besides: a table entry is 8 bytes, so one line of the table covers 4,096 references and the table takes 64 MiB, not 32. If `paged-tc` is slower than `paged` at the p50, that cost is the likely reason and RESULTS.md says so.
- **Anchor**, `itchl3 bench --mode handler --levels sorted` of the `main` build, `--index open` and `--index paged`: one warm-up round, then 10 rounds. It gives the size of the paged index's gain on this kind of machine for the development file, to set beside the held-out day's on the same kind of machine. PROTOCOL.md version 3 takes the first of its registered predictions from it.

`code/explain.py run` drives the three. Seeds 31, 32 and 33 go to the pods in the order they are created. From round 1 on, the order of the configurations within a round is the order of sha256("SEED:ROUND:NAME") in hexadecimal, per experiment. Every run is pinned to one vCPU, chosen as PROTOCOL.md version 2, section 10.3 chooses it. The level arena's first 64 MiB are touched before the first message, as in the v2 and v3 slots.

A run is valid if it exits 0, is pinned to that vCPU alone, its two timer calibrations differ by at most 0.1%, its messages and digests equal the correctness run's, the control group's count of throttled periods (`nr_throttled` of `cpu.stat`) did not rise during it, and the transparent huge pages it reports cover its pool, index and touched arena. The last condition keeps 4 KiB pages out of the comparison. A probe run must also report the `024fd7b` library, clean. An invalid run is repeated at the end of its round, at most twice per configuration and experiment. The 1-minute load average before each run is recorded and gates nothing.

Not run: the files of 2020-01-30 and of 2025-11-28. The probe refuses a file with the name pattern or the size of the latter.

## Measures and rules

All from `code/explain.py summary`, whole numbers. "Paired test" is the exact two-sided Wilcoxon signed-rank test (`signed_rank` of `tools/bench_summary.py`) on the differences within the rounds in which both configurations are valid; it finds a difference if p < 0.05.

1. **Does the rise exist on this pod?** The paired test of the all-message p99, `paged` minus `open`, over X2's rounds. It exists if the test finds a difference and `paged` is higher.
2. **s**, on a pod where it exists: with P the median over rounds of the all-message p99, s = (P(`paged`) − P(`paged-tc`)) / (P(`paged`) − P(`open`)). s ≥ 0.5: "H2 explains most". 0.15 ≤ s < 0.5: "H2 explains part". Below 0.15: "not H2". X1 places the rest by age.
3. **Over the three pods.** If the rise exists on all three and their bands agree, the conclusion is that band, with the median s. If the bands differ, or the rise exists on one or two pods only: "varies with the host", with each pod's figures. If it exists on none: "not reproduced on this kind of CPU"; X1 is still reported, and README's Limits keeps the laptop's observation with its date and says that it was not explained on a second machine. No other machine is sought to reproduce it.

Predictions, each judged per pod where the rise exists:

- X1: D's p99, `paged` minus `open`, is at most 0 for ages below 2^12, and for ages of 2^18 or more it is at least 0.6 times D's difference over all ages in X1.
- X2: `paged-tc` lowers D's median p99 by 25% to 65% of D's difference between `paged` and `open`, and leaves X's p99: the paired test of X's p99 between `paged-tc` and `paged` finds no difference.

If D's p99 does not rise on a pod where the all-message p99 does, the two shares are "not applicable" there and E's and X's figures are reported in their place. E's rise of 97 ns on the laptop has no prediction of its own; its figures are reported per pod.

Anchor: `paged` against `open` by the paired test of messages per second, and the median of `paged` per thousand of `open`'s.

For PROTOCOL.md version 3 section 6.9 the summary also holds the paired test of the all-message p50, `paged` minus `open`, over X2's rounds (added 2026-12-12, before any run on a real file). No rule above uses it. Section 6.9 takes its first row from the anchor and its second and third from X2's p50 and p99, which are the probe's and not those of `itchl3 bench --mode latency`.

## What this does not do

No file under `include/`, `src/`, `tools/` or `scripts/` changes because of a result here. `paged-tc` is a probe variant; whether its layout should replace the paged index's is a later question with its own plan. Hardware counters are not available on these pods (`perf_event_paranoid` 4), so no cache or TLB miss is counted; H1 and H2 are judged by the interventions and by age.

## Done when

Every timed run's digests equal the correctness run's; RESULTS.md with each pod's `summary.json`, CPU model, data centre and the invalid runs; a Limits line in README; the records under `bench-results/v3-explain/pod-N/`.
