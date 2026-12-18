# R-c on the development files

Development results of PROTOCOL.md version 4, section 2, before the tag `protocol-v4`. They are judged against no criterion. `$WORK` in the JSON files stands for the directory the runs used, outside the repository.

## Machine and files

A cloud session's container: 4 vCPUs of an Intel Xeon at 2.30 GHz, 16,868,503,552 bytes of memory, Linux 6.18.44, GCC 13.3.0, CMake 3.28.3. It fetched both files itself with `scripts/fetch.sh` on 2026-12-18, and each SHA-256 was the one in DATA.md.

| File | SHA-256 | Messages | Order messages | Symbols with order messages |
|---|---|---|---|---|
| `20191230.BX_ITCH_50.gz` | b7a56daf…76302f | 29,156,757 | 26,748,132 | 7,380 |
| `20200130.BX_ITCH_50.gz` | 88441729…c257a8 | 53,268,643 | 48,681,898 | 7,315 |

The drivers were built at commit `cd6ad86` from a clean tree by `comparison/diff/build.sh` with the `native` preset; groovg/itch-book at `b502b00`, bbalouki/itchcpp at `c77aec5`, fixed-decimal at `a25e158`.

## Rows

`comparison/diff/run.py run FILE --timing` on each file (`run.json`, `cmp.json`):

| File | Valid | Rows | Agree | Alone this book | Alone groovg | Alone itchcpp | All differ | Symbols disagreeing |
|---|---|---|---|---|---|---|---|---|
| `20191230.BX_ITCH_50.gz` | yes | 26,748,132 | 26,748,132 | 0 | 0 | 0 | 0 | 0 of 7,380 |
| `20200130.BX_ITCH_50.gz` | yes | 48,681,898 | 48,681,898 | 0 | 0 | 0 | 0 | 0 of 7,315 |

Every stream had the correctness check's count of order messages, and so did every symbol. The implementations' own counts were 0 on both files: this book refused no message and listed no `E` waiting on K3; groovg skipped no frame and counted no missing reference, reused reference, rejected add or clamped execution. Both files hold no order added with 0 shares and no message that fails A1 (`itchl3 check`). The mechanism list of version 4 section 2.6 therefore stays empty.

## Time and memory

Each driver alone, without and with the depth reads and rows (rows to `/dev/null`), run one after another on an otherwise idle machine; peak resident memory from the driver's `getrusage`. The three drivers and the comparator together, in `run.py`, are paced by the slowest of the four.

| File | Implementation | Without depth | With depth | Ratio | Peak resident |
|---|---|---|---|---|---|
| `20191230.BX` | this book | 7.24 s | 8.01 s | 1.11 | 558,333,952 bytes |
| | groovg | 4.56 s | 6.50 s | 1.43 | 269,869,056 bytes |
| | itchcpp | 7.75 s | 12.49 s | 1.61 | 138,256,384 bytes |
| | three drivers and comparator | | 35.9 s | | comparator 25,899,008 bytes |
| `20200130.BX` | this book | 12.63 s | 15.53 s | 1.23 | 558,448,640 bytes |
| | groovg | 7.92 s | 10.81 s | 1.36 | 359,313,408 bytes |
| | itchcpp | 15.58 s | 21.39 s | 1.37 | 137,154,560 bytes |
| | three drivers and comparator | | 62.4 s | | comparator 25,792,512 bytes |

The first step of the plan set three conditions before any of this was built: the depth reads at most ten times slower, the processes fitting in memory, and fewer than 1% of symbols disagreeing. All three held on `20191230.BX_ITCH_50.gz`, the file of that step.

## Tests

- `tests/diff-test.log`: the comparator's tests, 0 failures.
- `tests/plant-*.log`: the planted errors of version 4 section 2.4 on a synthetic day and on both files. On `20191230.BX_ITCH_50.gz`, locate 3277: the planted `E` gave 2,730 disagreeing rows from frame 340,301, its first `E`; a drop of every 10th order message in groovg, and in itchcpp, gave 204,835 rows each from frame 100,013, the first message dropped. On `20200130.BX_ITCH_50.gz`, locate 8274: first `E` at frame 256,669, first message dropped at frame 254,680. In every run all disagreeing rows were on the planted locate and in the planted implementation's class, and the other symbols' rows were those of the unplanted run.
- `tests/k3-synthetic.log`: the reading of version 4 section 3 on a synthetic day with three crossed books: three K3; with groovg's third crossing add dropped, two K3 and one K4 for groovg; which reference's hash matched this book's for each class of row; and an invalid run, which is not read.
- `tests/mutation-*.log`: the tests run against three defects made for the purpose and never committed. A hash without bid level 5 (`level5`): 3 failures of the comparator's tests. A comparator that ignores the third stream (`blind2`): 4 failures of its tests and 3 of the planted drop in itchcpp. A comparator that ignores alignment and the end of a stream (`noalign`): 6 failures of its tests. A comparator that ignores alignment only (`alignonly`, after a test of rows out of step was added): 6 failures of its tests. The planted tests do not exercise alignment; the comparator's tests do.

## Not verified

- An error that all three implementations share is invisible to R-c.
- A difference below the fifth level, or in the order counts or queues, is not compared.
- The references' behaviour on orders added with 0 shares and on messages that fail A1 is known from reading their code only: neither file holds such a message.
- The time and memory of the evaluation days are estimates from these files.
- A row covers the book of its message's own locate: a change one message makes to another symbol's book in an implementation shows at that symbol's next order message only.
- `run.py`, `k3.py` and `test_plant.py` do not check the tree they run from; the run logs record the drivers' commit and clean state only. The guard checks that the build's commit contains the tag, not that the tag was pushed; `tag.txt` records that. That a day's SHA-256 is the one in DATA.md is checked by whoever runs it, from the record `scripts/fetch.sh` writes.
- `comparison/fetch_build.sh` takes the first `flags.make` and `link.txt` that `find` meets, which in a long-lived build directory can be the stale copy under `consumer/` (it was here, for `comparison/diff/build.sh`, which now reads the top-level files). On a fresh pod both are fresh; the script is left as the comparison of version 2 froze it.
- Every end line the drivers appended to `bench-results/held-out/runs.jsonl` on 2026-12-18 gives for each output the SHA-256 of an empty file (`e3b0c442…`): the drivers hashed their report before closing it. The lines stay as written; the drivers now close every output first. The reports' contents are the files under this directory.
- CI clones groovg/itch-book, bbalouki/itchcpp and fixed-decimal on every run of the job `diff`, and a pull request's commits run twice, once for the push and once for the pull request.
