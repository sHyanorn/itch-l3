# Why the books of the main market's day take longer than itch-book's: plan

Written on 2026-12-31, before any measurement of this directory.

The question: on Nasdaq's day of 2019-12-30 the package takes 1.32 times as long as itch-book for the best level of every symbol with all trades, and 1.23 times for all trades (docs/BENCHMARKS.md, section 20). On Nasdaq BX's day it is ahead. The thread that keeps the books sets the time there. What in it costs the time, and which changes take it away?

## What is measured

**1. The book thread alone.** `../code/book_cost.cpp` runs the package's own headers over an unpacked copy of a day, on one thread, and times the frames, the decoding, the book and the rows. The reading of the file is not timed. It has three jobs:

| Job | What runs |
|---|---|
| `decode` | The frames and the decoding alone |
| `trades` | The book of `trades`, with its rows |
| `best_trades` | The study of `top_levels` at depth 1 for every symbol, with the rows of the trades beside it |

A part is made perfect or switched off by a switch of `rough.patch`:

| Part | How it is taken away |
|---|---|
| Look-up in the order index | A copy of the day whose order references are the slots that the pool gives them, so that no index is needed |
| Search for a price level | A copy of the day that carries each level's distance from the best price in the tracking number, so that the search starts at its end |
| Pages of 4 KiB | `madvise` asks for pages of 2 MiB, for the index, the orders and the levels, each alone and together |
| The order's memory | The perfect slots, and the order of each message asked for some messages ahead |
| The rows and the study | The book with no listener and no rows |
| The branch by message type | The job `decode`, which has that branch and no book |

The state digest of the books at the end of market hours must be the same for every build. A build with another digest is not reported.

**2. itch-book.** From its source, and by timing its own programs if this machine lets them run.

**3. The two threads.** How long each waits for the other in the package's jobs.

**4. Rough versions of the changes,** in the package, on both days, with the jobs of `../code/jobs.py`.

## Lines

Set before the measurements. The first four come with the task.

- A change that brings less than 5% on `best_trades` or `trades` of the main market's day is not made, unless it removes code.
- No job of the BX day may get more than 3% slower, at the median of seven rounds.
- The peak memory of `best_trades` may grow to 800 MiB at most on the main market's day (388 now), and by a fifth at most on the BX day.
- If all changes together bring less than 10%, none is made, and the page says that the package trades that time for a fifth of the memory.
- A part is called a cause only if taking it away takes at least 5% off the book thread's time on the main market's day at the median, and every round is faster.
- A change's gain is measured twice: alone, and as what the full set loses without it. The second figure decides, since two changes may take away the same cost.

## Method

- Builds of one set run in turns, the first changing from round to round. A ratio is that of two runs of one round; the median and the range over the rounds are given.
- The book thread: at least three rounds on the main market's day and five on BX's. The package's jobs: at least three on the main market's day in this stage, and seven on BX's.
- The machine is a virtual one with 4 CPUs and no hardware counters, so no cache or TLB miss is counted. The causes rest on times alone.

## Interrupts

Added on 2027-01-01, after the first run of `../code/interrupts.py` with the wheels and before the runs below.

**In that run e01c9e4 lost 10 batches of 943 interrupts and 5261d69 3 of 978 (`interrupts.json`).** The line was: no more than 5261d69. That run is over it and stays the run of record.

- **Supposed cause.** The four changes do not touch the checks for a signal. A batch is lost when the signal comes after the last check of a call and before Python has the batch (D072). In `interrupts.py` another thread sends it, as soon as the system wakes that thread. A shorter call is nearer to its end by then.
- **The measurement.** `../code/interrupt_window.py` sends the signal by a timer, at a time drawn evenly from 50 µs after the start to 1.5 times the call's usual length. The share of lost batches times that range is the length of the gap in which a batch is lost. Seven rounds of 1,000 interrupts for each of the five calls, 5261d69 and e01c9e4 in turns.
- **The line.** With all rounds together, the gap of e01c9e4 is at most 1.2 times that of 5261d69, or at most 2 µs longer, in each of the five calls. If one is over it, the changes made the gap longer, and the cause is found and mended.
- `interrupts.py` itself runs ten more times with both builds in turns, 200 interrupts for each call. Every run is given, the first with them.
