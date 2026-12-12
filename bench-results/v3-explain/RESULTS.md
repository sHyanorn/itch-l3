# Explaining the paged index's p99: results

Plan: PLAN.md beside this file, written before any run on a real file. Job `w1` of `container/run_v3.sh` ran on 2026-12-12 on three pods at commit `1390911`, on the development main file `12302019.NASDAQ_ITCH50.gz`. Every figure below is from a pod's `summary.json`; the verdicts over the three pods are applied here by the plan's rules, and no script applies them.

## Outcome

The rise of the all-message p99 with the paged index, 56 ns on the laptop on 2026-12-07, exists on none of the three pods. By rule 3 of the plan it is **not reproduced on this kind of CPU**. No s is computed, H1 and H2 are not judged, and no other machine is sought. The laptop's observation stays in README's Limits with its date, as not explained on a second machine.

| Pod | All-message p99, `open` | `paged` | Median of the rounds' differences | Paired test | Exists |
|---|---|---|---|---|---|
| 1 | 765 ns | 761 ns | 0 ns | 5 of 10 differences not zero, p = 10/32, no difference | no |
| 2 | 510 ns | 480 ns | -30 ns | 10 of 10 negative, p = 2/1024, `paged` lower | no |
| 3 | 530 ns | 500 ns | -30 ns | 9 negative and 1 positive, p = 74/1024, no difference | no |

The medians are over the 10 rounds of X2. On pod 2 the test finds a difference in the other direction.

## The pods

All three are Runpod CPU pods of type `cpu3c` with 4 vCPUs, 8 GB of memory and a 40 GB container disk, at 0.12 US dollars per hour, from the image `runpod/base:3.1.0-ubuntu2404`, with GCC 13.3.0 and CMake 3.28.3 (`packages.txt`).

| | Pod 1 | Pod 2 | Pod 3 |
|---|---|---|---|
| Identifier | `lyw45dgx1131xw` | `xypdoykj4kfsv2` | `kkwzvev10odlt7` |
| Data centre | US-MD-1 | US-IL-1 | US-GA-2 |
| Seed | 31 | 32 | 33 |
| CPU model | AMD EPYC 7702P | AMD EPYC 9355 | AMD EPYC 9354 |
| Benchmark CPU, of the control group's list | 63 of 3,63,67,127 | 9 of 0,9,32,41 | 7 of 1,7,33,39 |
| Control group | v2 | v1 | v2 |
| 1-minute load average at the start | 28.80 | 0.49 | 4.40 |
| 1-minute load average before the runs, lowest to highest | 21.24 to 40.67 | 1.24 to 2.37 | 2.30 to 10.98 |
| Script start, UTC | 11:10:04 | 11:10:22 | 11:11:47 |
| Job, start to end | 4,860 s | 3,002 s | 3,598 s |

- Pod 2 runs under control groups version 1: `pod.txt` could not read `cpuset.cpus.effective`, `cpu.max` or `memory.max`, and took the CPU list from `cpuset/cpuset.effective_cpus`. Its count of throttled periods was readable, as on the other two.
- Pod 1's host was the busiest and its CPU the oldest of the three; its figures are the slowest in every table.
- Every job ended with status 0, with 9,000 s as its hard limit. No pod was replaced.

Steps in seconds, from each pod's `steps.txt`:

| Step | Pod 1 | Pod 2 | Pod 3 |
|---|---|---|---|
| Packages | 12 | 7 | 14 |
| Build | 143 | 66 | 95 |
| Build of the probe | 54 | 24 | 36 |
| Speed step | 1 | 1 | 1 |
| Download of the BX file | 8 | 10 | 9 |
| Download of the main file | 52 | 73 | 89 |
| Correctness runs and I1 | 134 | 76 | 98 |
| X1, X2 and the anchor | 4,446 | 2,740 | 3,251 |

The speed step measured 62,621,764, 27,358,431 and 40,503,690 bytes per second and so estimated 63, 144 and 97 s for the two downloads (3,914,574,096 bytes); they took 60, 83 and 98 s.

## The file and the correctness runs

- On every pod the main file came with HTTP 200 and 3,524,013,057 bytes, SHA-256 `ef03df46a27e6bda4dead017f84c2e3979df7211f02c7868b51d53fceb99c689`, and the BX file with 390,561,039 bytes, SHA-256 `b7a56dafeaa8300308e24828b21f5595909b0fff3b5182b5c2f160917f76302f`, both as in docs/DATA.md. The host answered 404 for both `.md5sum` files (`fetch/`).
- `itchl3 check` of the `024fd7b` build ended with status 0 with both indexes: 268,744,780 messages, completeness met (C1, C2, C3, C5), R-a met, a peak of 1,924,078 live orders. The whole reports are the same on the three pods: SHA-256 `397717c5…e052b3ea` with the open index and `fc44f594…a56bdb0` with the paged one in every `MANIFEST.txt`. The two core reports differ in the index's name and in `peak_index_pages` and in nothing else.
- I1 met on every pod, with a peak of 262,674 pages, the number the plan expected.
- 57 runs per pod: one of each X1 configuration, and a warm-up round and 10 rounds of each X2 and anchor configuration. All 57 are valid on every pod, so none was repeated, and no count of throttled periods rose (`runs.jsonl`).

## X2, isolation

Medians over the 10 rounds, in ns:

| Pod | Configuration | p50, all | p99, all | p99, D | p99, E | p99, X |
|---|---|---|---|---|---|---|
| 1 | `open` | 190 | 765 | 685 | 655 | 575 |
| 1 | `paged` | 105 | 761 | 705 | 689 | 569 |
| 1 | `paged-tc` | 110 | 715 | 665 | 669 | 575 |
| 2 | `open` | 139 | 510 | 489 | 498 | 379 |
| 2 | `paged` | 69 | 480 | 489 | 498 | 390 |
| 2 | `paged-tc` | 69 | 460 | 469 | 498 | 399 |
| 3 | `open` | 150 | 530 | 490 | 480 | 389 |
| 3 | `paged` | 80 | 500 | 490 | 485 | 389 |
| 3 | `paged-tc` | 80 | 490 | 463 | 490 | 389 |

- **p50.** `paged` is lower than `open` in every round on every pod: median differences of -80, -70 and -70 ns, each with p = 2/1024.
- **p99.** The table under Outcome. The ranges over the rounds: pod 1 `open` 741 to 769 and `paged` 729 to 781; pod 2 498 to 519 and 480 to 489; pod 3 520 to 599 and 500 to 589.
- **By type.** With `paged`, the median p99 of D is 20 ns higher on pod 1 and equal on pods 2 and 3; E's is 34, 0 and 5 ns higher; X's is 6 ns lower, 11 ns higher and equal. The laptop's rises were 78, 97 and 39 ns.
- **`paged-tc`.** Its all-message p99 is below `paged`'s on every pod (715, 460 and 490 ns), and D's p99 is 40, 20 and 27 ns below. The plan judges it only where the rise exists, so these are figures and not a verdict on H2. Its p50 is 5 ns above `paged`'s on pod 1 and equal on pods 2 and 3; the wider table entry is the likely reason on pod 1.
- The summaries' `s` is null and their X2 predictions are "not applicable: the rise of the p99 is not reproduced here" on every pod.

## X1, attribution

One run per configuration and pod, with the bookkeeping between messages that the plan describes, so these figures are compared with each other and not with X2's. p99 of `paged` minus `open`, in ns:

| Type | Ages | Pod 1 | Pod 2 | Pod 3 |
|---|---|---|---|---|
| D | all | 32 | -9 | 10 |
| D | below 2^12 | -60 | -110 | -21 |
| D | 2^12 to below 2^18 | -20 | -110 | -29 |
| D | 2^18 or more | 40 | 0 | 19 |
| E | all | 40 | 0 | 30 |
| E | 2^18 or more | 52 | 0 | 30 |
| X | all | 0 | 0 | 0 |
| X | 2^18 or more | 0 | 9 | 0 |
| C | all | 0 | -29 | -10 |
| U | all | -48 | -50 | -79 |

- The sign pattern the plan drew from H1 shows on pods 1 and 3 at a smaller size: for references added long before (ages of 2^18 or more) D and E are slower with `paged`, and for recent ones every type is faster. On pod 2 no type is slower with `paged` over all ages.
- The summaries mark D's two X1 predictions "met" on pods 1 and 3, and on pod 2 the first "met" and the second "not applicable: D's p99 did not rise". The plan judges the predictions only where the rise exists, which is on no pod, so none is counted as met or not met.
- 1,244,467 pages were freed during the day on every pod; 1,043,512 of the messages that freed one were D.

## Anchor

`itchl3 bench --mode handler --levels sorted` of the build at `1390911`, medians of 10 rounds in messages per second:

| Pod | `open` | `paged` | `paged` per thousand of `open` | Paired test |
|---|---|---|---|---|
| 1 | 4,920,416 | 6,451,435 | 1,311 | 10 of 10 higher, p = 2/1024 |
| 2 | 9,014,541 | 13,292,197 | 1,474 | 10 of 10 higher, p = 2/1024 |
| 3 | 8,341,509 | 10,850,502 | 1,300 | 10 of 10 higher, p = 2/1024 |

On the laptop the same file gave 1,310 per thousand (7.51 and 9.84 million).

## For PROTOCOL.md version 3, section 6.9

By that section's rule, with the test of section 6.8 on each pod and a difference shown only if all three pods give p < 0.05 and one direction:

| Row | Pod 1 | Pod 2 | Pod 3 | Over the three pods |
|---|---|---|---|---|
| `handler`, messages per second | higher, 2/1024 | higher, 2/1024 | higher, 2/1024 | shown, paged higher |
| `latency`, p50 | lower, 2/1024 | lower, 2/1024 | lower, 2/1024 | shown, paged lower |
| `latency`, p99 | lower, 10/32 | lower, 2/1024 | lower, 74/1024 | no difference shown |

The third row changes the prediction the table held from the laptop, "paged higher", to "no difference shown".

## The records

A pod's records left it as a pack printed in its log (`container/logpack.py`), and are taken where the lines read back give the SHA-256 the pod stated.

| Pod | Pack | Bytes | SHA-256 | Files |
|---|---|---|---|---|
| 1 | `w1-1-full` | 29,572 | `25b2622a11cf386fc4ad60ad00eafc1b85459aaddd3157c6268bc84d6ecbba04` | 133 of 135 |
| 2 | `w1-2-core` | 14,516 | `ba01f15d3c1781e32e3c1873836a53aea5f62cdbf18c282cbf4446a89a63e29d` | 19 of 135 |
| 3 | `w1-3-full` | 29,460 | `753106c856bc7e2aee7689d262aafadf6744e57933c24b0d37976c60f128bd90` | 133 of 135 |

- Each directory `pod-N/` holds the pack's files and the pod's `MANIFEST.txt`, which lists all 135 with their SHA-256 and size. Every file here equals its line in the manifest.
- The two whole reports of `itchl3 check` (2,528,277 and 2,528,304 bytes) are larger than 1 MiB and are in no pack; `check.core.json` and `check-paged.core.json` stand for them.
- **Pod 2: the `full` pack was not read whole.** 30 of its 161 lines had been read when the pod's read window ended, so the 114 files of its `runs/` (the report and the standard error of each of the 57 runs) are not here. Each keeps its line in the manifest. Its `summary.json`, its `runs.jsonl` with every run's validity, and the other 17 files are those of the `core` pack. The `core` packs of pods 1 and 3 were not read; their 19 files are among the 133.
- `log-lines.txt` holds, per pod, the line of its log that states the job's end and status.
- The pods stopped themselves at the end of their read windows.

## Not done

- Hardware counters were not available (`machine_check.txt`), as the plan expected, so no cache or TLB miss was counted.
- H1 and H2 are left unjudged, by the plan's rule. Whether the layout of `paged-tc` should replace the paged index's is not decided here.
