# Where the time of a day goes, and what would make it shorter

The question: where itchl3 3.1.0 stands beside itch-book 0.2.1 in the time of users' jobs, why it is behind where it is, and which changes would help. Nothing here was built when it was written, and the gains come from rough builds.

**Update:** the five changes are in 3.2.0 as D067 to D071, where change 5 gives the trades by `trades=True` in place of a property. Their times as built are in docs/BENCHMARKS.md, section 20.

**itchl3 is behind in three jobs, and in all three it reads the file twice.** In the jobs that read it once it takes 0.46 to 0.88 of itch-book's time. Only for every message with every book are the two level. Its memory is 0.09 to 0.85 of itch-book's in every job.

**The second cause is how the numpy columns are filled.** Each message writes one value to each of 10 to 29 columns, and every column checks its room and grows by itself. Rows that wait in a small block and are then spread one column after the other take 40 to 45% off the jobs that give a row for every message.

**Five changes put itchl3 ahead of itch-book in every job measured,** at 0.50 to 0.81 of its time where it was behind or level, with no more memory than now and no new thread. Two of the five add to the interface of the Python package and need a yes.

## Where the two stand

Nasdaq BX's day of 2019-12-30, 29,156,757 messages, `20191230.BX_ITCH_50.gz`. Both packages from their wheels, each in its own environment; itchl3's wheel is the one that CI built from commit 4822fcc. Seven rounds in turns on 4 vCPUs of a 2.10 GHz Xeon under Linux, one process a run, its start and imports included. The ratio is that of two runs of one round, its median with its range (`jobs-3.1.0.json`, from `../code/jobs.py`).

| Job | itchl3 | itch-book | Ratio | CPU time | Peak memory, MiB |
|---|---|---|---|---|---|
| Best level of every symbol, and all trades | 9.24 s | 5.54 s | 1.79 (1.58 to 1.98) | 13.8 and 9.3 s | 248 and 681 |
| Daily bars of every symbol | 5.87 s | 4.40 s | 1.32 (1.27 to 1.51) | 10.4 and 7.9 s | 419 and 492 |
| Trades to Parquet | 6.40 s | 5.39 s | 1.20 (1.16 to 1.30) | 11.6 and 8.7 s | 215 and 554 |
| Every message as columns, with every book | 5.87 s | 5.46 s | 1.03 (0.83 to 1.38) | 8.3 and 9.2 s | 174 and 1,007 |
| Best level of ten symbols | 3.78 s | 4.47 s | 0.88 (0.76 to 0.94) | 6.1 and 8.1 s | 84 and 417 |
| Order messages of one symbol | 3.15 s | 4.35 s | 0.79 (0.72 to 1.20) | 5.5 and 7.7 s | 63 and 342 |
| All trades | 3.19 s | 4.11 s | 0.76 (0.74 to 0.79) | 5.5 and 7.4 s | 72 and 359 |
| Order messages of every symbol to Parquet | 8.89 s | 12.67 s | 0.70 (0.61 to 0.74) | 21.9 and 21.8 s | 569 and 1,155 |
| The books alone | 2.98 s | 4.16 s | 0.68 (0.65 to 0.78) | 5.4 and 7.5 s | 61 and 323 |
| All trades with the quote before each, one table | 3.35 s | 6.37 s | 0.54 (0.52 to 0.64) | 5.7 and 12.0 s | 208 and 2,240 |
| Every message as columns | 2.50 s | 5.46 s | 0.46 (0.37 to 0.52) | 4.4 and 9.2 s | 166 and 1,007 |

itch-book always keeps its books, so its one run stands in both rows of every message.

**The numbers are the same** (`jobs_check.json`, from `jobs.py --check`). All 22,397,555 changes of a best level have the same message, time, prices and shares in both, and so have the 1,578,365 of the ten symbols and the 715,910 trades with their quotes. Both give the same number of messages of each type. The orders, the bars and LOBSTER's files were compared for 3.1.0 before (`../against_itch_book.json`).

The comparison of 2026-12 gave 9.4 and 8.2 s for the first job. This machine gives the same time for itchl3 and 5.5 s for itch-book. The program of that comparison is not in the repository, so the difference is not explained here.

## Where the time goes

In itchl3 two threads work at once: one unpacks the file, the other does everything else. The slower one sets the time. A part is named here because the time changed when it was taken away. The builds are 3.1.0 with `rough.patch`, whose switches `../code/parts.py` lists; every build named here gives the same bytes in every column of the day, by `../code/columns.py`. Five rounds in turns, medians, without the start and the imports (`parts-turn.json` where no other file is named). The blocks are built with `-O3` there; with `-O2`, which I would keep, they take 0 to 4% longer.

| Part of itchl3 | Seconds of a day | How it was found |
|---|---|---|
| Unpacking, on its own thread | 2.3 | A `Reader` that skips every message (`parts.json`). No job that reads the file once goes below it |
| A second reading | 2.4 to 3.4 | Best levels with trades 6.3 s from two readings and 3.9 s from one; the bars 6.0 and 2.7 s; trades to Parquet 5.6 and 2.8 s |
| Filling the columns a row at a time | 2.0 to 4.5 | With rows in blocks, every message with the books 4.8 and 2.7 s, every symbol's orders 5.4 and 3.2 s, every symbol's levels 6.1 and 3.7 s, and at five levels 9.6 and 5.2 s |
| of which: each column with its own count and growth | 1.2 to 1.4 | One count for all columns, without blocks: 3.5, 4.0, 4.9 and 8.3 s in the same order |
| of which: a new row object of 256 bytes for each row of `top_levels` | 0.5 | Every symbol's levels 4.8 s, and 4.3 s with one object used again |

Python between the batches is no cause: a batch holds 1,048,576 messages, so a day has 28. Reading the next batch while polars writes the last one took 4% off the Parquet file of every order.

In itch-book, too, one thread unpacks and one does the rest (`itch_book_parts.json`, five rounds of their own). Unpacking alone takes 3.7 s, since it uses Python's zlib, where itchl3 carries zlib-ng. That is why none of its jobs takes less than about 4 s. Without unpacking, its books take 2.8 s, and the best levels with the trades 4.4 s, from one reading. Prices as floats cost it 0.1 s.

## What I would do

The lines set before the measurements are in `../code/jobs.py`: 5% for a change, 10% for all of them together.

| Change | Gain | Lines | Risk |
|---|---|---|---|
| 1. The rows of a table wait in a block of a few hundred and are spread over the columns one column after the other. The table has one count and one capacity, and a batch starts with room for the rows of the last one | 40% off every message with the books, every symbol's orders and every symbol's best level, 45% off five levels of every symbol, 18% off the Parquet file of every order | about 170 new, 160 gone, in `module.cpp` | Low. The hashes compare every column. An error must still give the rows before it, so the block is spread there too |
| 2. `TopRows` uses one row object again. It is counted in change 1's levels | 10% off every symbol's levels by itself | about 6 in `dump.hpp` | Low. The row's content stays, null pointers included |
| 3. `convert` reads for the trades once. If the day broke a trade, it sets the mark in the finished file | 51% off trades to Parquet | about 10 in `__main__.py` | Low. A day with a broken trade needs a test of its own |
| 4. The iterator of `trades` says where the System Events are, as it says which trades were `broken`. The bars in README.md then read the file once | 52% off the daily bars | about 15, and one line less in the example | Low. **It adds a property, `events`** |
| 5. `top_levels` takes every symbol when none is named, as `trades` and `orders` do, and its iterator gives the trades of the same messages | 57% off best levels with trades, with changes 1 and 2; 38% after them | about 40 | Low in the code. **It adds a default and a property, `trades`** |

Beside itch-book in the same rounds, 3.1.0 and then with all five:

| Job | 3.1.0 over itch-book | With the changes |
|---|---|---|
| Best level of every symbol, and all trades | 1.84 (1.81 to 1.87) | 0.81 (0.78 to 1.00) |
| Daily bars of every symbol | 1.31 (1.20 to 1.43) | 0.63 (0.46 to 0.80) |
| Trades to Parquet | 1.03 (0.55 to 1.17) | 0.50 (0.28 to 0.52) |
| Every message as columns, with every book | 1.06 (1.00 to 1.24) | 0.61 (0.60 to 0.62) |
| Order messages of every symbol to Parquet | 0.70 (0.68 to 0.74) | 0.58 (0.55 to 0.59) |

One round of the trades to Parquet has an itch-book run of twice its usual time, which gives the 0.55 and the 0.28. Without the changes 4 and 5 the first two jobs stay behind, at 1.30 for the first.

## What I would leave

| Idea | Why |
|---|---|
| Spreading the blocks on a second thread | It is above the line: 13% off every message with the books, 6% off every symbol's best level and 23% off five levels of every symbol, after change 1. It is also the one idea with a real risk, about 100 lines that must keep errors, Ctrl-C and full memory as they are now. I would take it only if five levels of the whole market matter to somebody |
| `-O3` in place of `-O2` for the module | 0 to 4% after change 1, below the line |
| Asking for the index slot of a message 8 messages ahead | 2% off every symbol's levels (`parts-row-levels_all.json`) |
| Neighbouring references side by side in the order index | no gain in the levels (the same file) |
| Reading the next batch of a table ahead of the caller | 4% off the Parquet file of every order |
| Two iterators in two threads of Python for best levels with trades | the time of one reading, for 1.7 times its CPU time (`parts-row-best_trades.json`) |
| A faster unpacking | It is the floor under every job, but needs another library or several threads in one gzip stream |

## Not checked

- One machine and one day. Times of the same program differ by a fifth and more between runs, so only ratios within a round count.
- Only Linux on x86-64, and rough builds by GCC 13.3, where CI builds with another version.
- `parts.json`, `parts-1-cpu.json`, `parts-2-cpus.json` and `parts-itch-book.json` are from the first builds, before the blocks. `parts.py` listed other jobs then, as its history shows.
- Broken files with the rough builds. They come with the changes themselves.
- The main market's day, where the order index is larger and the share of the books grows. **Update:** it was measured with the changes as built (BENCHMARKS.md section 20). Asking for the index slots ahead and placing neighbouring references side by side took nothing off there either (`parts-nasdaq.json`).
