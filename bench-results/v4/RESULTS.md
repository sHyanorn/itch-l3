# R-c and the K3 reading on the evaluation days

Results of PROTOCOL.md version 4 on its two evaluation days, after the tag `protocol-v4`. In this file "section N" is a section of version 4. `$WORK` in each `run.json` stands for the directory the runs used, outside the repository; every other file is as the run wrote it. The run logs give the SHA-256 of `check.json` and of the drivers' reports (`itchl3.json`, `groovg.json`, `itchcpp.json`, `*.k3-export.json`); `cmp.json`, `k3.json`, `run.json` and the fetch records are hashed in no log. Times are UTC, on 2026-12-18.

## Status

| Day | R-c | Rows | Agree | Symbols | Symbols disagreeing | Section 3: `E` messages read | K3 | K4 |
|---|---|---|---|---|---|---|---|---|
| `S112825-v50.txt.gz`, 2025-11-28 | met | 343,399,559 | 343,399,559 | 12,056 | 0 | 23 | 23 | 0 |
| `12302019.NASDAQ_ITCH50.gz`, 2019-12-30 | met | 263,241,937 | 263,241,937 | 8,892 | 0 | 0 | 0 | 0 |

Each status comes from the first run of the three drivers on its day after the tag. That run was valid. No other R-c run was made on either day; each driver ran once more for the export of section 3 (section 1.4). Section 5 holds no entry made after the tag, so nothing is marked "after fix" or "freeze broken".

Version 3's result on 2025-11-28 stands: R-a not met, with these 23 Order Executed messages in K4 (`docs/BENCHMARKS.md`, section 16). The reading of section 3 is published beside it.

## Tag, build and machine

- Tag: `protocol-v4`, tag object `87d5e4d` on commit `3590a5f`. `tag.txt` holds the output of `git ls-remote` with the tag on the public repository and the time 07:56:28Z. Version 4's first request for either day came after it, at 08:31:10Z. PROTOCOL.md version 4's terms say neither reference had read these days here, but both had run over 2019-12-30 on 2026-12-05 in version 2's comparison, which counted messages and compared no book (`bench-results/compare/pod/12302019.NASDAQ/runs.jsonl`).
- Build: commit `1e83b24`, which contains the tag and adds after it `bench-results/v4/tag.txt`, one line of `docs/TASKS.md` and `.github/workflows/release.yml`, none of them in the frozen set, from a clean clone with full history, preset `native` (`tests/configure.txt`); 282 of 282 tests passed (`tests/ctest.txt`). `comparison/diff/build.sh` built the drivers with groovg/itch-book at `b502b00`, bbalouki/itchcpp at `c77aec5` and fixed-decimal at `a25e158`, each checkout unmodified; `diff-test` gave 0 failures (`tests/diff-test.txt`). The build's record (`tests/build_info.txt`) reads a clean tree whose commit contains the tags `protocol-freeze`, `protocol-v2`, `protocol-v3` and `protocol-v4`, and every line of the run logs names commit `1e83b24`.
- Machine: a cloud session's container with 4 vCPUs of an Intel Xeon at 2.30 GHz, 16,868,499,456 bytes of memory, Linux 6.18.44, GCC 13.3.0, CMake 3.28.3 and Python 3.13.18. The compiler is in `tests/configure.txt`; the other machine figures are the session's own records and are not committed. No pod was rented (section 1.3).

## Files

| Day | Requested | Script | Bytes | SHA-256 | Messages | Order messages |
|---|---|---|---|---|---|---|
| 2025-11-28 | 08:31:10Z | `scripts/fetch.sh held-out-v4` | 4,735,308,661 | e965ea6f…4baaa4 | 353,357,889 | 343,399,559 |
| 2019-12-30 | 09:04:36Z | `scripts/fetch.sh final` | 3,524,013,057 | ef03df46…99c689 | 268,744,780 | 263,241,937 |

Each size matched the directory listing, and each MD5, SHA-256 and SHA-256 of the first MiB was the one in DATA.md (`S112825/S112825-v50.txt.gz.fetch.txt`, `12302019/12302019.NASDAQ_ITCH50.gz.fetch.txt`). The host answered 404 for the `.md5sum` file of both days and for `S112825-v50.txt.done` (`S112825/S112825-v50.txt.done.fetch.txt`), as it did before. `scripts/fetch.sh final` requires the development file `20191230.BX_ITCH_50.gz` and its check with completeness met: the container fetched it at 09:04:13Z with the SHA-256 of DATA.md (`12302019/20191230.BX_ITCH_50.gz.fetch.txt`) and checked it; neither step writes a run log.

## Correctness checks

`itchl3 check` on each day (`check.json`), which gives the counts of section 2.3:

| | 2025-11-28 | 2019-12-30 |
|---|---|---|
| Run | 08:34:52Z to 08:37:15Z, exit status 0 | 09:06:30Z to 09:08:04Z, exit status 0 |
| Completeness | met | met |
| A1 failures | 0 | 0 |
| Orders added with 0 shares | 0 | 0 |
| `E` messages waiting on K3 (`crossed_or_locked_pending_r_b`) | 23 | 0 |

Each report equals the earlier one of its day, the input file's path apart: for 2025-11-28, in every field that version 3's `bench-results/held-out-v3/check.core.json` keeps; for 2019-12-30, in every field of version 1's `bench-results/final/check.json`, to which it adds two fields, `messages_by_type.O` (0) and `r_a.index` (`open`).

## R-c

`comparison/diff/run.py run` on each day, without `--timing` (`run.json`, `cmp.json`):

| Day | Run | Valid | Rows | Agree | Alone this book | Alone groovg | Alone itchcpp | All differ | Symbols disagreeing |
|---|---|---|---|---|---|---|---|---|---|
| 2025-11-28 | 08:39:02Z to 08:51:19Z | yes | 343,399,559 | 343,399,559 | 0 | 0 | 0 | 0 | 0 of 12,056 |
| 2019-12-30 | 09:09:11Z to 09:17:44Z | yes | 263,241,937 | 263,241,937 | 0 | 0 | 0 | 0 | 0 of 8,892 |

Every stream had the correctness check's count of order messages, and so did every symbol. No row disagreed, so the empty list of section 2.6 was never needed and the second pass of section 2.8 had nothing to export.

The implementations' own counts (`itchl3.json`, `groovg.json`, `itchcpp.json`): on both days this book refused no message, and it listed 23 `E` messages waiting on K3 on 2025-11-28 and 0 on 2019-12-30, as `itchl3 check` did. groovg skipped no frame and counted no malformed frame, missing reference, reused reference, rejected add or clamped execution. itchcpp processed every frame of each day: 353,357,889 and 268,744,780.

## The 23 executions under version 1's K3 rule

`comparison/diff/k3.py` on each day (`k3.json`):

| Day | `E` messages read | Equal to the check's count, in all and by symbol | K3 | K4 | By symbol |
|---|---|---|---|---|---|
| 2025-11-28 | 23 | yes | 23 | 0 | SMX (locate 9878): 23 read, 23 K3 |
| 2019-12-30 | 0 | yes | 0 | 0 | none |

All 23 messages of 2025-11-28 are on one symbol, SMX. For each of them, the book of SMX was crossed or locked in this book and in both references in their rows of the last order message of SMX before the `E`. At those 23 rows the three hashes agreed, and the three exports gave the same best levels. Under version 1's K3 rule with R-c's references, all 23 are K3 and none is K4.

Version 3 judged these messages with R-b's references, which compared ten other symbols, and put all 23 in K4. That verdict stands; this reading is version 4's and does not change it (section 3).

The export pass ran each driver once more over the whole day, without depth reads (`*.k3-export.json`). On 2019-12-30 it had no row to export.

## Time and memory

Peak resident memory from each process's `getrusage`, wall time from `run.py` and the drivers. In the R-c run the three drivers and the comparator ran at once on the 4 vCPUs, paced by the slowest of the four. In the export pass each driver ran alone, without depth reads.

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

These are records of the runs on a shared container, made by none of the benchmark rules of earlier versions; no criterion uses them.

## Every run

| Start | End | Day | Run | Exit status |
|---|---|---|---|---|
| 08:34:52Z | 08:37:15Z | 2025-11-28 | `itchl3 check` | 0 |
| 08:39:02Z | 08:51:19Z | 2025-11-28 | R-c: the three drivers, each its own run | 0, 0, 0 |
| 08:52:59Z | 08:55:34Z | 2025-11-28 | K3 export: this book's driver | 0 |
| 08:55:34Z | 08:57:51Z | 2025-11-28 | K3 export: groovg's driver | 0 |
| 08:57:51Z | 09:01:45Z | 2025-11-28 | K3 export: itchcpp's driver | 0 |
| 09:06:30Z | 09:08:04Z | 2019-12-30 | `itchl3 check` | 0 |
| 09:09:11Z | 09:17:44Z | 2019-12-30 | R-c: the three drivers, each its own run | 0, 0, 0 |
| 09:18:36Z | 09:20:23Z | 2019-12-30 | K3 export: this book's driver | 0 |
| 09:20:23Z | 09:22:02Z | 2019-12-30 | K3 export: groovg's driver | 0 |
| 09:22:02Z | 09:24:44Z | 2019-12-30 | K3 export: itchcpp's driver | 0 |

Each driver run has a start line and an end line in `bench-results/v4/runs.jsonl`, 24 lines in all, and the same two lines in its day's own log, `bench-results/held-out-v3/runs.jsonl` or `bench-results/final/runs.jsonl`, where each run of `itchl3 check` also has its two lines. Each end line gives the SHA-256 of its run's outputs: the reports under this directory, and the list of waiting `E` messages and the export rows, which were deleted. The logs were only appended to. Each day's three export runs were committed together after the third (`fb22e08`, `8bcf74b`), a departure from section 1.2, which asks for a commit after each run. No run was invalid, stopped or repeated.

Both days were deleted after their runs, with the lists of waiting `E` messages (`k3.txt`), the windows and the export rows. What is committed holds counts, digests, symbol names and logs only (DATA.md).

## Not verified

- An error that all three implementations share is invisible to R-c.
- Levels below the fifth, order counts and queues are not compared.
- A row covers the book of its message's own locate: a change that an implementation makes to another symbol's book shows only at that symbol's next order message, and not at all if it has none.
- The departures that reading the references' code finds (section 2.6) were not exercised: neither day holds an order added with 0 shares or a message that fails A1, and groovg counted no rejected add, reused reference or clamped execution.
- `run.py` and `k3.py` check no tree state. The guard checks that the build's commit contains the tag, and `tag.txt` records that the tag was pushed. That each day's SHA-256 is the one in DATA.md was checked by the runner, from the record `scripts/fetch.sh` writes.
- Neither day has a published digest: the host answered 404 for its checksum files, so each rests on its size, its gzip checksums and a SHA-256 equal to that of earlier downloads.
- The tag's time and the times of the requests and runs are the author's own records, from the container's clock.
