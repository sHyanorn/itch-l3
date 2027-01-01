# Why the books of the main market's day take longer than itch-book's, and what takes that away

The plan and its lines are in PLAN.md, pushed before the first measurement. The section "As built" has the figures of the product. All after it comes from rough builds of commit 68e93ce with `rough.patch`, and the four changes were decided on it (D074 to D077).

**Three parts of the book thread cost the time: the search in the order index, the search for a price level, and pages of 4 KiB.** Without the first two the thread takes 0.37 of its time on the main market's day.

**Four changes put the package ahead of itch-book there.** All trades take 0.69 of itch-book's time where they took 1.28, and the best level of every symbol with all trades 0.85 where they took 1.41. The peak memory of the second job grows from 390 to 490 MiB, against 1,695.

**One line needs a reading.** On the BX day the peak of the best levels grows by 12% at most, inside the fifth. Four small jobs that start from 62 to 77 MiB grow by 16 to 17 MiB, which is 22 to 27%.

## As built

Commit e01c9e4 against 5261d69, the commit before the four changes. Both are the wheels that CI built with GCC 14.2.1, each in its own environment. Seven rounds in turns with 3.1.0 and itch-book 0.2.1 on the machine below, whose setting for transparent huge pages is `madvise`. Times are of the whole process. The ratios to 3.1.0 and to itch-book are in docs/BENCHMARKS.md, section 20.

Nasdaq's day of 2019-12-30 (`wheel-nasdaq.json`):

| Job | Before | As built | Ratio | Peak memory, MiB |
|---|---|---|---|---|
| Best level of every symbol, and all trades | 117.32 s | 77.35 s | 0.68 (0.64 to 0.72) | 387 and 479 |
| All trades | 82.89 s | 49.91 s | 0.62 (0.60 to 0.67) | 225 and 312 |
| Trades to Parquet | 87.30 s | 52.80 s | 0.63 (0.60 to 0.67) | 331 and 412 |
| Every message as columns, with every book | 94.14 s | 59.95 s | 0.64 (0.60 to 0.73) | 381 and 460 |

Nasdaq's day of 2019-10-30, fetched after the code was final, three rounds (`wheel-nasdaq-october.json`, the peaks from the timed runs):

| Job | Before | As built | Ratio | Peak memory, MiB |
|---|---|---|---|---|
| Best level of every symbol, and all trades | 118.72 s | 82.20 s | 0.69 (0.68 to 0.69) | 380 and 448 |
| All trades | 85.18 s | 55.83 s | 0.62 (0.61 to 0.66) | 223 and 297 |
| Trades to Parquet | 90.54 s | 59.11 s | 0.64 (0.64 to 0.65) | 505 and 596 |
| Every message as columns, with every book | 99.13 s | 66.03 s | 0.66 (0.63 to 0.67) | 419 and 446 |

Nasdaq BX's day of 2019-12-30 (`wheel-bx.json`). The line was 3% slower at most at the median, and no job passes it:

| Job | Before | As built | Ratio | Peak memory, MiB |
|---|---|---|---|---|
| Every message as columns | 2.43 s | 2.40 s | 1.00 (0.98 to 1.12) | 146 and 146 |
| Best level of every symbol, and all trades | 4.77 s | 4.88 s | 0.98 (0.77 to 1.07) | 216 and 233 |
| Order messages of every symbol to Parquet | 7.84 s | 7.68 s | 0.99 (0.89 to 1.02) | 507 and 523 |
| Best level of ten symbols | 3.66 s | 3.56 s | 0.98 (0.94 to 1.12) | 70 and 85 |
| All trades with the quote before each, one table | 3.31 s | 3.07 s | 0.96 (0.91 to 1.31) | 177 and 194 |
| The books alone | 3.07 s | 2.96 s | 0.96 (0.93 to 1.04) | 54 and 69 |
| Every message as columns, with every book | 3.91 s | 3.77 s | 0.95 (0.92 to 0.99) | 156 and 169 |
| Trades to Parquet | 3.63 s | 3.42 s | 0.95 (0.89 to 0.97) | 172 and 190 |
| Daily bars of every symbol | 3.60 s | 3.34 s | 0.94 (0.93 to 1.06) | 371 and 386 |
| Order messages of one symbol | 3.08 s | 3.01 s | 0.93 (0.91 to 1.09) | 57 and 72 |
| All trades | 3.05 s | 2.85 s | 0.93 (0.83 to 0.97) | 66 and 82 |

- **Where the system gives no huge pages** (`never`, `wheel-nasdaq-never.json`, three rounds), the trades of the main market's day take 0.69 (0.60 to 0.72) times as long as before and the best levels with the trades 0.79 (0.72 to 0.81) times.
- **The peaks are from runs of their own,** `peaks-nasdaq.json` of one round and `peaks-bx.json` of three, in which the builds share one copy of numpy and polars. In `wheel-*.json` the environment of e01c9e4 counts about 7 MiB more at `import itchl3` alone. The same is so there with the package of 5261d69 in it: the system maps more of numpy's and OpenBLAS's files at once in that environment, and the process's own memory is the same.
- The index and the levels on small pages for the first 2 MiB of each block are the one thing that the rough version did not have.

What was checked with the same wheel:

- **The columns** have the bytes of 3.1.0 on both days of 2019-12-30 (`columns.txt`).
- **Damaged files** end as in 3.1.0 in 156 cases, and so does memory that runs out (`damaged.txt`).
- **Files made to need much memory** are in the table of D074 (`index_cases.json`).
- **A Ctrl-C loses a batch as often as before.** The first run said otherwise, 10 of 943 against 3 of 978 before the changes, over the line of no more than before (`interrupts.json`). The plan then set a line for the gap in which a batch is lost. It is 0.97 to 1.07 times as long as before in four calls, and under 1 µs in `advance` in both (`interrupt_window.json`). Ten more runs lost 55 of 9,664 against 58 of 9,671, where a single run of one build lost from 2 to 13 (`interrupts-again.json`). The plan supposed that shorter calls were the cause. They are not: a call takes 0.91 to 1.01 times as long as before.

Ten faults were planted to see the tests fail, one at a time. Four were in the index and three in the count of the levels. Three more followed a second reader's findings: an order that needs a larger table and a new chunk gets one of them alone, in both ways, and `reset()` clears the index last (D085). Each made the tests red, and the code without them passed.

A second reader's times on a second machine are in `second-machine.json` and docs/BENCHMARKS.md, section 20.

**The Parquet jobs beside itch-book's `--no-md5`** are in `no-md5-bx.json` and `no-md5-nasdaq.json`. A first run came right after a restart of the machine, and its first programs read the files from the disk, 16.8 s where the same job took 4.3 to 5.2 later. It was stopped and begun again with the files in memory. Its seven rounds on BX gave 0.78 for the trades and 0.70 for the orders at the median, without the MD5 (`no-md5-bx-cold.json`; `no-md5-nasdaq-cold.json` has two programs of one round).

**After the merge with 3.1.0 as released** (593ed6b) every column of every table has its bytes still, on three days and with the same number of rows (`merge.txt`). Now the `Reader` without its book is in it on the main market's days too.

| Rows | BX, 2019-12-30 | Nasdaq, 2019-12-30 | Nasdaq, 2019-10-30 |
|---|---|---|---|
| `Reader`, with its book and without | 29,156,757 | 268,744,780 | 293,989,079 |
| `top_levels` of every symbol, and `orders` | 26,748,132 | 263,241,937 | 288,464,117 |
| `top_levels` of ten symbols at each second | 387,216 | 516,314 | 507,522 |
| `trades` | 715,910 | 7,038,481 | 8,970,575 |

One price of one trade of BX's day, changed by one unit, made the comparison fail and name that column. The merge changed no compiled code and nothing that the `Reader` runs, so the times and the memory above stand.

Not checked: times on arm64, macOS or Windows, and a real day with references from 2^32 on or with more live orders, such as 2025-11-28. Files made for it have such references.

## The result

Nasdaq's day of 2019-12-30, 268,744,780 messages, three rounds in turns, the wall time after the imports (`final-trades-nasdaq.json`, `final-best_trades-nasdaq.json`). Ratios are of two runs of one round, the median with its range.

| Job | Today | Changes 1 to 3 | Changes 1 to 4 | itch-book | Today over itch-book | Changes 1 to 4 over itch-book | Peak memory, MiB |
|---|---|---|---|---|---|---|---|
| All trades | 56.1 s | 33.6 s | 29.3 s | 43.8 s | 1.28 (1.28 to 1.29) | 0.69 (0.67 to 0.74) | 227, 316, 316 and 1,500 |
| Best level of every symbol, and all trades | 78.6 s | 50.1 s | 47.6 s | 55.7 s | 1.41 (1.36 to 1.45) | 0.85 (0.83 to 0.87) | 390, 484, 490 and 1,695 |

On the BX day no job gets slower (`jobs-bx.json`, seven rounds, the whole process). Changes 1 to 4 over today: 0.84 for every message with every book, 0.87 for the best level of ten symbols, and 0.92 to 1.00 for the other jobs but two. `jobs.py` runs its older programs for the best levels with the trades and for the daily bars in the column `before`, so its 0.58 and 0.51 there are not these changes. The best levels with the trades were measured with the same program in `package-best_trades-bx.json`: 0.97 (0.93 to 0.99) with the changes 1 to 3.

Every column of the package has the bytes of 3.1.0 on the BX day (`columns-set_o3-bx.json` against `../r7/columns-3.1.0.json`), and the books at the end of market hours are the same in every build on both days.

## Where the time of the book thread goes

The thread alone, over the unpacked day, without the reading of the file (`../code/book_cost.cpp`). Each row takes one part away. Times over those of today's code, medians with their ranges over three rounds on the main market's day and five on BX's (`causes-*.json`).

| Part taken away | Trades, main market | Best levels with trades, main market | Trades, BX | Best levels with trades, BX |
|---|---|---|---|---|
| Today's code | 209.9 ns a message | 248.4 ns | 81.1 ns | 99.1 ns |
| The search in the order index | 0.51 (0.50 to 0.52) | 0.50 (0.49 to 0.52) | 0.63 | 0.65 (0.63 to 0.66) |
| The search for the price level | 0.78 (0.76 to 0.78) | 0.82 (0.79 to 0.84) | 0.95 | 0.94 (0.90 to 0.96) |
| Both searches | 0.37 (0.36 to 0.41) | 0.40 (0.38 to 0.41) | 0.58 | 0.60 (0.59 to 0.63) |
| Pages of 4 KiB, for 2 MiB | 0.86 (0.80 to 0.87) | 0.84 (0.84 to 0.84) | 0.94 | 0.92 (0.89 to 0.96) |

- **The order index.** It is a hash table with probing. Each message searches it, and a removal moves the entries behind it. Perfect slots take all of that away.
- **The levels.** A side keeps its levels in one sorted array and searches it from the best price. On BX a message passes 0.4 to 0.5 better levels on average, on the main market's day 8 to 9 (`days.json`, where more than 255 count as 255).
- **The pages.** The index takes 0.92 alone, the levels 0.96 and the orders 0.97. The package asks the system for no large pages (D047).
- **Waiting for memory alone does not explain it.** Asking ahead for the index, the order and its level, in four stages, took nothing off once the three changes were in: 0.99 (0.95 to 1.01). A likely reason is that the two searches end at branches that the processor cannot guess. A simulated predictor misses 3.55 branches a message at the start of the main market's day, and 2.34 with the changes (`branches.txt`). The machine has no counters to confirm it.
- **Small parts.** Frames, decoding and the branch by message type take 10.6 ns a message. The study and its rows add about 40 ns in the best levels.
- **Outside the book.** The two threads hardly wait on the copies between them: 0.7 s of 58 s. The thread that unpacks waits 34 s of the 58 for the books today and 12 of 35 with the changes 1 to 3 (`waits.txt`, one run each). So the books still set the time.
- **How the index grows, and how ended orders are given back.** Today's index doubles ten times on this day, and the last time takes about 50 ms (D051). An ended order's place is the next one taken. Neither was taken apart here.
- **The rows of `top_levels`.** Writing them to their columns takes a fifth of the job with the changes: 0.80 (0.75 to 0.81) without them (`package-rows-nasdaq.json`).

## itch-book

It ran here without trouble. On the unpacked main market's day its books take 41.4 s, 154 ns a message (`itch_book_parts-nasdaq.json`), where this package's book takes 200 ns (`book-nasdaq.json`). Its unpacking takes 37.9 s by itself. From its source, version 0.2.1:

- It finds an order through pages of 8,192 neighbouring references, each a four-byte number of the order. There is nothing to probe.
- An order remembers its level, and a level keeps its place, so a removal searches nothing but when the level ends.
- **That is what its memory buys.** At the peak 36,957 such pages hold a live order, which is 1,155 MiB for 1.9 million orders. Pages of 64 references need 130 MiB, and the table that finds them 18 MiB (`days.json`).
- It asks for no large pages, and it leaves out the check that a message's symbol is the order's.

Its own benchmark of its stores was not built, since a header of another repository is missing here.

## What I would do

The gain of a change is the time that the set takes off compared with the set without it, in the package on the main market's day. "Alone" is the change on today's code. The figures are in `package-*-nasdaq.json`, and for change 4 in `final-*-nasdaq.json`.

| Change | Trades: alone, and last | Best levels with trades: alone, and last | Peak memory, main market and BX | Lines | Risk |
|---|---|---|---|---|---|
| 1. An order index of pages of 64 references for the package. Pages come 2 MiB at a time and are used again, and references from 2^32 on go to today's index | 19% and 18% | 20% and 21% | +90 and +12 MiB | about 140 new, and the index tests run on it | Medium. New code under every table. The C++ library keeps its indexes and its default |
| 2. Pages of 2 MiB for the index, the orders and the levels where memory follows the file | 20% and 14% | 17% and 16% | +5 and +3 MiB | about 5 | Low. It changes D047. Where the system grants no large pages, nothing changes |
| 3. The levels are counted three at a time from the best price, with three empty ones ahead of the array | 9% and 11% | 7% and 4% | none | about 20 | Low. It is in the C++ library too, whose benchmarks must be run again |
| 4. `-O3` for the module | not measured alone; 11% last | not measured alone; 6% last | none | 1 | Low. D067 left it out at 0 to 4%, measured on BX |

- Every change passes the line of 5% in at least one of the two jobs. Change 3 was near it in three rounds, so it ran five more against the set: 1.12 (1.07 to 1.19) times as long without it for the trades, and 1.04 (1.01 to 1.05) for the best levels (`package-count-*.json`).
- **Change 1 is the one to think about.** Changes 2 and 3 without it take 0.76 (0.72 to 0.76) and 0.84 (0.81 to 0.86) of today's time in the two jobs. Against itch-book that is 0.96 (0.90 to 1.05) in the trades and 1.15 (1.07 to 1.23) in the best levels.
- The first 2 MiB of each block can stay on small pages, so that a small file holds no more than now. That is not in the rough version.

## What I would leave

Over the set, the book thread in the trades of the main market's day, three rounds (`sets-trades-nasdaq.json`), or the package where it says so.

| Idea | Time | Why not |
|---|---|---|
| Asking ahead for index, order and level | 0.99 (0.95 to 1.01) | No gain |
| Links of the queue without branches | 1.01 (0.92 to 1.03) | No gain |
| Levels that keep their place, as in itch-book, in place of change 3 | 0.96 (0.92 to 1.12) | No clear gain, and about 110 lines |
| A column of prices beside the levels, in place of change 3 | 0.98 (0.94 to 1.23) | No clear gain, and the book thread on BX took 1.07 times as long as today's (`scout-prices-bx.json`, `soa`) |
| Pages of 32 or 128 references | 0.95 (0.93 to 1.09) and 0.94 (0.93 to 1.12) | The same time. 32 hold 14 MiB less on this day, and their table grows twice as fast with the references |
| Columns that are not set to zero first | 0.98 (0.95 to 0.99) in the best levels | Below 5% |
| The same, written past the caches | 0.96 (0.90 to 0.97) | Below 5%, and only for x86-64 |

## The memory on the BX day

Peaks of the whole process, medians of seven rounds (`jobs-bx.json`), today and with the changes:

| Job | Today | Changed | More |
|---|---|---|---|
| The books alone | 62 MiB | 78 MiB | 26% |
| Order messages of one symbol | 64 MiB | 81 MiB | 27% |
| All trades | 74 MiB | 91 MiB | 23% |
| Best level of ten symbols | 77 MiB | 94 MiB | 22% |
| Trades to Parquet | 208 MiB | 241 MiB | 16% |
| The other jobs | | | 0 to 13% |

PLAN.md reads the line of a fifth as that of the best levels with the trades, the job that the task names. Read for every job, it would rule out change 1 as it stands: its pages and table need at least 15 MiB on that day, whatever their width, where today's index has 4.

## Not checked with the rough builds

- One machine, without hardware counters, and one date. GCC 13.3 alone; CI builds the wheels with another version.
- Damaged files, full memory and Ctrl-C with the rough builds, and the columns on the main market's day. They come with the changes.
- The C++ benchmarks with change 3.
- The daily bars on BX against the same program before.
- A day with references above 2^32, and one with more live orders, such as 2025-11-28.

## The builds

`../code/book_cost.cpp` or the package, with GCC 13.3, `-O2` and these switches of `rough.patch`. `HUGE=iol` after a name asks for large pages for the index, the orders and the levels.

| Name | Switches |
|---|---|
| `base`, `rough` | Today's code, and the same after the patch with no switch. Their times are the same |
| `slots`, `pos`, `both` | `X_SLOTS` for a perfect index, `X_POS` for perfect levels, and both |
| `lines`, `count`, `set` | `X_LINES`, `X_COUNT=3`, and both. With `HUGE=iol`, `set` is the changes 1 to 3 |
| `set32`, `set128` | `set` with `X_SHIFT=5` and `X_SHIFT=7` |
| `set_o3`, `o3set` | `set` with `-O3`, as the harness and as the package: the changes 1 to 4 |
| `set_ahead`, `set_select` | `set` with `X_AHEAD`, and with `X_SELECT` |
| `lines_soa`, `lines_placed` | `X_LINES` with `X_SOA`, and with `X_PLACED` |
| `norows`, `noinit`, `direct` | The package's `set` with `X_NOROWS`, `X_NOINIT`, and `X_NOINIT` with `X_DIRECT` |
| `w16`, `w32`, `w64` | `set` with `X_SHIFT=4`, `5` and `6`. `HUGE=itol` asks for large pages for the table of pages too, and `iol` does not. Without them `w64` took 0.99 times as long, so the table stays on small pages |

`book_cost.cpp` compiles against commit 68e93ce with `rough.patch`, and not against the product, which has one index and no switches.

`final-*.json`, `jobs-bx.json` and the columns are from the last patch. The files before them had arrays of levels that took twice the memory for the three empty ones, 2 to 7 MiB more on BX.
