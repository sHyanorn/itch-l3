# The pipeline of pod H on a development file: results

Job `p1` of `container/run_v3.sh` (PROTOCOL.md version 3, section 10.5) ran before the tag `protocol-v3` on 2026-12-12, on `20191230.BX_ITCH_50.gz`. It was started twice, each time on a new pod of type `cpu3c` (4 vCPUs, 8 GB, 40 GB of container disk, 0.12 US dollars per hour) in the data centre EU-RO-1. The held-out file and its `.done` file were not requested.

## What it shows

- **The pipeline works on a pod.** The second start ran every step with status 0 in 4,186 s: packages, build, the two references at their pinned versions, download, `itchl3 check` with both indexes, I1, and R-b with the references reading the copy that `--drop O` writes.
- **The known results came out.** 29,156,757 messages, completeness met, R-a met; I1 met with a peak of 25,723 pages; R-b met with 2,029,579 rows on the 10 ranked symbols, all agreeing with both references (`rb/summary.json`).
- **The log carries the records.** The pack `p1-1-full` (9,632 bytes, 54 lines) was read whole from the log and gave the SHA-256 the pod stated, `a3ce9a02201768b90cda6c0d5f34bff562d42d078bb474506147753a2a8fb1cd`. On the first start a test pack of 12,000 bytes in 67 lines was read whole the same way.
- **A pod may not set the platform's stop time.** Both starts asked the pod API for `stopAt` with the pod's own key and were answered HTTP 403 (second start: `log-lines.txt`; first start: the line was read in the log and not kept). The request was removed from `container/pod_start.sh` afterwards.
- **The `.done` files of three other days do not exist.** `S120825-v50.txt.done`, `S121125-v50.txt.done` and `S071321-v50.txt.done` were each requested once and answered HTTP 404 (`fetch/`). What a `.done` file of this directory holds is still not known.
- **The download was slow.** 390,561,039 bytes took 3,869 s, about 101,000 bytes per second. A pod in US-MD-1 had fetched 4,636,480,714 bytes in 190 s on 2026-12-05 (`bench-results/compare/pod/pod.log`). The cause is not known; the speed step of `scripts/fetch.sh` and the rule that later pods are in North America were written after this.

## The first start

Pod `ud14rh8gc22mj4`, commit `5a86f3a`, script start 04:05:52Z. The job stopped 2 s later at its first step, `preflight`, with "CPU 65 is outside this process's affinity 25,65,121,161". CPU 65 is in that list: the check piped the list into `grep -q` under `pipefail`, and failed when `grep` closed the pipe early. `4d9572e` fixes it. Nothing was installed, built or downloaded. The pack `p1-1-core` (476 bytes, 3 lines, SHA-256 `0e02e4d5450538e6009b5947255d8e8b332c4ad0d20f4389af34b5f88fc6d22f`) was taken; its files are in `first-start/`. The pod was deleted about 112 s after its creation; the account's balance fell by 0.0037 US dollars.

## The second start

Pod `vh1hl4b3qrgya8`, commit `4d9572e`, AMD EPYC 9655P, benchmark CPU 43 of the control group's 31,43,127,139, a list that is not contiguous, as on the first start. The 1-minute load average at the start was 163.31. Steps in seconds, from `steps.txt`:

| Step | Start, UTC | Seconds |
|---|---|---|
| Packages | 04:58:16 | 8 |
| Build | 04:58:24 | 79 |
| References | 04:59:43 | 4 |
| Download of the BX file | 04:59:47 | 3,869 |
| The three `.done` requests | 06:04:16 | 39 |
| `itchl3 check` twice and I1 | 06:04:55 | 7 |
| R-b | 06:05:02 | 178 |

- The BX file came with HTTP 200 and 390,561,039 bytes, SHA-256 `b7a56dafeaa8300308e24828b21f5595909b0fff3b5182b5c2f160917f76302f`, as in docs/DATA.md; its `.md5sum` was answered 404.
- The pod stopped itself at the end of its read window and was billed 0.2727 US dollars over 7,820 s.

## The records

This directory holds the 20 record files of the pack `p1-1-full` and the pod's `MANIFEST.txt`; every file equals its line in the manifest. The two whole reports of `itchl3 check` (1,907,951 and 1,907,977 bytes) are larger than 1 MiB and are in no pack; `check.core.json` and `check-paged.core.json` stand for them. `rb/rows.txt` lists the SHA-256, size and line count of every file of the comparison; the rows themselves were deleted with the pod. `first-start/` holds the first start's `steps.txt`, the tail of its job's output and its manifest.
