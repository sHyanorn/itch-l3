# Changelog

All notable changes to this project are listed here, in the form of [Keep a Changelog](https://keepachangelog.com/en/1.1.0/); versions follow [Semantic Versioning](https://semver.org/). Each line names its commits or its decision.

## [3.2.0] - 2027-01-15

Jobs that read a day twice now read it once. They take about half as long as with 3.1.0 on Nasdaq BX's day of 2019-12-30 and about a third on the main market's. The tables and the files hold what they held.

A D-number names an entry of [docs/DECISIONS.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/DECISIONS.md).

### What you can do now

- **Get the levels and the trades from one reading.** `top_levels(..., trades=True)` gives in each step a pair of tables, the levels and the trades of the same messages. Without `symbols` it gives those of the whole market, as `trades` and `orders` do (D071).
- **Find the market's hours among the trades.** The iterator of `trades` has `events`, the `index` of each System Event message, and README.md's daily bars now read the file once (D070).

### Faster

Medians of seven rounds in turns with 3.1.0 on two days of 2019-12-30, Nasdaq BX's with 29,156,757 messages and the main market's with 268,744,780, on 4 vCPUs of a 2.10 GHz Xeon under Linux (`bench-results/python/r8/wheel-bx.json` and `wheel-nasdaq.json`). docs/BENCHMARKS.md, section 20, has them beside itch-book, on a third day and on a second machine.

- **The jobs that read the day twice now read it once.** On BX's day the best level of every symbol with all trades takes 4.9 s where it took 9.5 (D071), the daily bars of README.md 3.3 s where they took 6.0 (D070), and `convert` for the trades 3.4 s where it took 6.7 (D069).
- **Tables of the whole market with a row for every order message, and a `Reader` with its book, are written faster** (D067, D068). On BX's day every message as numpy columns with every book takes 3.8 s where it took 6.1, and `convert` for every order 7.7 s where it took 9.1. Without the start of Python the first of them takes 3.7 s at a peak of 174 MiB, the median of nine rounds (`bench-results/python/r8/reader_loop.json`).
- **The main market's day takes 0.32 to 0.60 times as long in the four jobs measured:** the best level of every symbol with all trades 77 s where it took 225, the trades as Parquet 53 s where they took 164, every message with every book 60 s where it took 116, and all trades 50 s where they took 88. Besides the lines above, four changes do it:
  - An order is found at once, however many are open (D074).
  - The book asks Linux for pages of 2 MiB. Where the system's setting is `never` it gets none, and the two jobs measured there take 11 and 16% longer (D075).
  - A price level far from the best one is found sooner, in the C++ library too (D076).
  - The module is compiled with `-O3`, except on Windows (D077).
- A `Reader` without a book takes as long as before. A `read` of fewer than about 1,000 messages takes about a tenth longer.

### Changed

- **Most jobs that keep books hold more memory for their orders** (D074). On BX's day the books alone, the order messages of one symbol and all trades hold 15 to 16 MiB more than the 54 to 66 they held. On the main market's day all trades hold 312 MiB where they held 226, every message with every book 460 where it held 377, and the trades as Parquet 412 where they held 330. The best level of every symbol with all trades holds less than it did, 479 where it held 568 (`bench-results/python/r8/peaks-bx.json` and `peaks-nasdaq.json`).
- On a day with broken trades `convert` needs room on the disk for its file twice, and more memory: 596 MiB where it held 334 on Nasdaq's day of 2019-10-30 (D069, `bench-results/python/r8/wheel-nasdaq-october.json`).

### Fixed

- A Ctrl-C that came late in a call of `read`, `advance` or an iterator lost the batch of that call, and the next call went on behind it without an error. The next call now raises `KeyboardInterrupt` again, but for a Ctrl-C that comes while Python already has the batch, so start from a new iterator after one (D072).

## [3.1.0] - 2027-01-08

itchl3 gives every order message with its order, and one command writes a day as Parquet or in LOBSTER's format. The tables of 3.0.0 keep their columns, and `trades` has one more, the last.

A D-number names an entry of [docs/DECISIONS.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/DECISIONS.md).

### What you can do now

- **Get every order message with its order.** `orders` gives each Add, Execute, Cancel, Delete and Replace message of the symbols you name, or of all, with the order's side, price and shares and what remains of it. On Nasdaq BX's day of 2019-12-30 all 26,748,132 rows equal those of itch-book 0.2.1 (`bench-results/python/against_itch_book.json`, D058).
- **Get the trades of the whole market.** `trades` takes every symbol when you name none. Its new last column `cross_type` tells the opening, closing and halt crosses apart, and the iterator's `broken` holds the match numbers of the trades that Nasdaq broke later. README.md makes the daily bar of every symbol from them (D059).
- **Write a day for other tools.** `python -m itchl3 convert DAY OUT` writes trades, levels or orders as Parquet, with symbols, times in UTC and dollars, or the two files of each symbol you name in LOBSTER's format. From a file that is cut or lacks messages it writes nothing and says so in one line, with status 1 (D060).
- **Be told of a file that holds more than one day.** The warning at the end of a file also names a System Event that came twice, and `convert` stops there (D073).

### Corrected

- **The time of a `Reader` in 3.0.0's section is that of `advance`,** which returns no data. On the same day of 29,156,757 messages the loop `for batch in itchl3.Reader(day, book=True)`, which gives every message as numpy columns, takes 4.7 s at a peak of 174 MiB, and `advance` beside it 2.7 s at 62 MiB: medians of nine rounds on 4 vCPUs under Linux, the loop 1.58 to 1.86 times as long (`bench-results/python/reader_loop.json`).
- README.md said that `met` means a whole file. A gap in the middle leaves `completeness` `met` and shows in `refused_messages`, and a `Reader` without a book is silent on it.
- **One numpy text as `symbols` was read as its letters in 3.0.0.** `top_levels(day, np.array(["MSFT"])[0], ...)`, and `trades` too, gave the rows of M, S, F and T, without an error where each letter is a symbol. If you passed an element of an array, pass `["MSFT"]` and compute again. One `str` or `bytes` now raises a `TypeError` that says to give a list (D082).
- **The columns `type` and `side` of `top_levels` and `trades` hold bytes, which 3.0.0 said for `Reader` alone.** In pandas and numpy `df["side"] == "B"` is false in every row, without an error, so `df[df["type"] != "Q"]` keeps the crosses and `np.where(side == "B", -1, 1)` gives every trade the same direction. If you compared with text, compare with `b"B"` and compute again. docs/API.md and the docstrings now say so at each table (D084).
- README.md's first example called the shares of the `E` messages the shares executed. `C`, `P` and `Q` execute shares too, and `trades` gives a day's volume. If you took it for a day's volume, compute it again from `trades`.
- **Two days in one file: 3.0.0 mixed the days without a word.** If you joined files, read yours again: it warns now (D073).

### Added

- `OrderRows`, and `TradeRows` and `ChosenSymbols` without a list for every symbol (D058, D059).
- LOBSTER's files of any number of symbols take four passes over the day together. docs/API.md says what they hold of hidden trades, whose direction the feed no longer gives, and of the closing cross, which is in them on a half day alone (D064).
- The error for a symbol the file never announces says how Nasdaq writes symbols, and `convert` says where a file is not ITCH (D065).
- `convert` stops before it reads the day where OUT is there and is no Parquet file, such as the second day that `convert *.gz` names (D081). A line on standard error tells of messages of types that it does not know, and of a name that tells another date than `--date` (D083).
- docs/API.md says that stock locates change from day to day, and how nearly the order of the messages gives an order's place in its queue (D066).
- docs/API.md says that the rows of `top_levels` cover the whole file, that a replaced order keeps its MPID, and how a file of Nasdaq PSX reads.
- docs/API.md lists the codes that Nasdaq added since 2023: the market categories `M` and `F` and the IPO flag `Z`.

## [3.0.0] - 2026-12-23

itchl3 is now also a Python package, and its C++ libraries also build on macOS and Windows. The major version changes because a message type the library does not know no longer stops a run: its frames are skipped and counted, so a script that relied on the exit status has to read the count (D048).

A D-number names an entry of [docs/DECISIONS.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/DECISIONS.md).

### What you can do now

- **Read a day from Python.** `Reader` gives each message type's fields as numpy columns, a batch at a time, and with `book=True` the book of every symbol. `check` gives the report of `itchl3 check` as a dict (D034, D035). An error names the byte offset of its frame, whatever the size of the batches.
- **Get the levels after each order message.** `top_levels` gives the best levels of the symbols you name as one table a batch, which pandas and polars take as it is. `index` numbers the message as the `Reader` does, so the two join on it, and `locate` tells the symbol (D049).
- **Get the levels at regular times.** `top_levels(..., every=1_000_000_000)` gives each symbol's levels at each second. For five symbols on Nasdaq BX's day of 2019-12-30 that is 217,466 rows in 3.0 s and 104 MiB, where the 1,625,080 rows after each message, kept, took 418 MiB (D057).
- **Get each trade with the quote before it.** `trades` gives the executions that count in the day's volume, each with the best bid and ask just before it (D050).
- **Be told when a file lacks messages.** `Reader`, `top_levels` and `trades` give a `MissingMessagesWarning` at the end of a file whose book refused messages or whose day does not end, before the error for a symbol the file never announces, and `itchl3 check` and `itchl3 dump` exit with 4 where the book refused messages; where only the end of the day is missing, `dump` says so on standard error and exits with 0 (D054, D055).
- **Compute with prices and shares as they come.** Every price and number of shares in the columns is `int64`, so a product or a difference does not wrap (D056).
- **Read a whole day in little memory.** On Nasdaq BX's day of 2019-12-30, 29,156,757 messages, a `Reader` with its book took 2.6 s at a peak of 61 MiB. `top_levels` with five levels took 3.3 s at 108 MiB for ten symbols and 7.5 s at 409 MiB for all 8,906, and `trades` for all took 2.8 s at 71 MiB. A second thread unpacks the gzip file, which took 2.2 s off each of these for 2% more CPU time. These are medians of three rounds at commit d561f0c on 4 vCPUs of a 2.10 GHz Xeon under Linux, with a 1-minute load average of 1.2 to 1.5 (`bench-results/python/packages-d053.json`, D051, D053); with prices as `int64` since then, `top_levels` takes about 15 MiB more for ten symbols and 80 MiB and a tenth more time for all (D056).
- **Check a file in the memory it needs.** `itchl3 check` peaked at 30 MiB in place of 536 on the sample day. On a synthetic day of 6,002,006 messages it peaked at 292 MiB in place of 536 and took 2.24 s in place of 1.94 s (`bench-results/python/memory.json`, measured before D051 and D053). `BookConfig{.prefault = false}` does the same in your program (D047).
- **Read a decompressed file.** The libraries, `check`, `dump` and `bench` read a file that is not gzip as the plain stream (D040).

### Upgrade from 2.0.0

1. Ask CMake for `find_package(itchl3 3.0 CONFIG REQUIRED)`; a request for 2.0 does not find 3.0.0.
2. Read `unknown_type_frames` in the reports if a script relied on the exit status to notice a new message type. `dump` and `bench` now exit with 0 on such a file and `check` with 4, C1 not met, where all three exited with 1 (D048).
3. Accept status 4 from `check` and `dump` for a file whose book refused messages, on which both exited with 0; `refused_messages`, new in both reports beside `completeness`, gives their number. No complete day of Nasdaq read so far has any (D055).
4. In C++, read `unknown_types()` of `FrameReader` or `FrameParser`, or `CheckResult::unknown_types`. The readers no longer pass such a frame to `on_frame`, so `dispatch` does not throw for it, and a handler of your own for it is no longer called (D048).
5. Call `expect_gzip()` before the first read if your program needs `GzipReader` to refuse a file that is not gzip; it threw `GzipError` before. The report of `check` calls C2 "not applicable" for a plain file, and a `switch` over `Status` needs the new `kNotApplicable` (D040).
6. If you call `ensure_room` of an order index yourself, call `insert(ref, slot)` in its place, or pass `ensure_room` the answer of `find_slot` and `insert_at` the position that it returns (D051).
7. Include `<sys/mman.h>` where you use it; `arena.hpp` no longer does (D046).
8. Link the system's threads if you link the libraries without their CMake package; the package finds them by itself (D053).

A file that 2.0.0 read to its end gives the same report of `check` but for the new `refused_messages`, and the same rows of `dump` but for the fix below.

### Fixed

- `itchl3 dump` and `run_dump` could write `a2_crossed`, the mark of an execution away from the best price on a crossed or locked book, as 1 for the first row after a symbol's Stock Directory message, though that execution came before the message. Only an Order Executed row could be wrong, and only in this column; a file whose directory messages all come before its first order is not affected. If a CSV starts with an `E` whose `a2_crossed` is 1, dump that file again and repeat what you computed from the column, such as a comparison with `tools/compare.py`. No published result changes, since no symbol of R-b had such an execution (e385275).
- A pipe is refused with the reason and what to do, in place of "Operation not supported"; a clean build with every protocol tag reads it (D041).

### Added

- Builds with MSVC on Windows x86-64, where the program runs all but `bench` (D046), and of the two libraries on macOS (D033).
- Fifteen wheels, for CPython 3.10 and newer on five systems, and the sdist with each release, on its page and on PyPI as `itchl3` (D036, D038).
- `ThreadedGzipReader`, a `GzipReader` that unpacks on a thread of its own; `run_check` and `run_dump` read through it, and `bench` and `inflate` do not (D053).
- `RefusalCounts`, a listener that counts the messages a `Book` leaves unapplied (D044), and `TopRows` and `TradeRows`, which make the rows of `top_levels` and `trades` (D042, D050).
- `examples/sample.itch.gz`, a synthetic day for the examples (D043), and `examples/best_quote.cpp`.
- Version 4 of the protocol: the top five levels of every symbol agreed with two other implementations on both evaluation days (D032, `bench-results/v4/RESULTS.md`).

### Changed

- A build from a source archive, a shallow clone or a changed tree reads the four days that PROTOCOL.md guards, where it exited with 3. Its report starts with `"of_record": false`, and no run log holds the run (D045).
- `itchl3 inflate` refuses an empty file with status 1, where it wrote an empty one (D040).

## [2.0.0] - 2026-12-18

Changes since 1.0.0. The results of version 3 were measured at the tag `protocol-v3` (PROTOCOL.md version 3); 2.0.0 adds after it the exit status of D031 and the version number, which changes no compile or link command.

### Changed

- Breaking: `itchl3 check` exits with status 4, where 1.0.0 exited with 0, when it read the whole file and completeness is not met (C3 or C5); it writes its report as before and prints `itchl3: completeness not met` on standard error. A script that reads the report of an incomplete day must accept status 4. `container/run_v3.sh` goes on after it (ee0ae63; D031)
- Breaking: a visitor given to `dispatch` must also accept `DirectListingCapitalRaise`; one that overloads the 22 types of 1.0.0 by name does not compile. `kMessageTypes`, `Completeness::by_type`, each entry of `Completeness::by_locate` and `BookResult::a1` have 23 entries, and `kTypeIndex` gives 23 for a type outside the table (024fd7b; D025)
- Breaking: the report of `itchl3 check` adds `r_a.index` and the count of `O` in `messages_by_type`, and `peak_index_pages` with `--index paged`; the report of `itchl3 bench` adds `index` in the modes with a book and the count of `O` in `messages_by_type` in the mode `decode`. A reader that requires the keys of 1.0.0 exactly must accept these (024fd7b)
- Breaking: the package's version is 2.0.0 and its version file accepts a request for 2.x only, so `find_package(itchl3 1.0 CONFIG)` no longer finds it; ask for `find_package(itchl3 2.0 CONFIG REQUIRED)` (this release; D024)

### Added

- The Direct Listing with Capital Raise Price Discovery message `O` of the revision of April 28, 2023, decoded and counted, with no effect on the book (024fd7b, 422154b; D025)
- `PagedOrderIndex` beside `OrderIndex`, chosen by the template parameter `Index` of `Book` and `Study` (`OrderIndex` by default) or by `--index open|paged` of `check`, `dump` and `bench`; `--peak-pages` for `bench` (024fd7b, 76668e3, 422154b; D026)
- `itchl3_ref_probe`, the reference-number probe (106089e, 3a08879)
- PROTOCOL.md version 3, frozen by the tag `protocol-v3` on 2026-12-14: one held-out file, `S112825-v50.txt.gz` of 2025-11-28, tagged before its download (D027); the index agreement check I1; the slot of version 3 on three rented pods with paired comparisons of the two order indexes (D029); version 2 closed with its results as written (decf2cc, e1e3c7c, 7696b96, 0c9332d, 71e4192, ded87b3, 1390911, bad0757, ba04b3b, 563b357)
- `--index-pages N` for `check` and `dump`; `itchl3 inflate --drop O`, and the references reading that copy (`scripts/martinobdl.sh --drop-o`, `tools/meatpy_dump.py --copy`, `tools/compare.py --drop-report`, which requires as many frames left out as `check` counts of type `O`) (8ded23e, 720cac2; D028)
- The guard of version 3: `itchl3`, `tools/meatpy_dump.py` and `scripts/martinobdl.sh` refuse `S112825-v50.txt.gz`, by name or size, from a build without the tag `protocol-v3` or from a dirty tree, and log every run on it in `bench-results/held-out-v3/runs.jsonl`; `scripts/fetch.sh held-out-v3` fetches it; a file named `S`, six digits, `-v50.txt.gz` is a main-market file (8ded23e, 06e6b5a, 5a86f3a, 6df086a; D027)
- `scripts/fetch.sh speed`, which measures the download rate before a pod's first download (96421f3, 29d72e9, 84248f5, d3b1875; D030)
- `scripts/bench_slot.sh v3` and the `v3` slot of `tools/bench_summary.py` (cdca415, e9041ed)
- `container/run_v3.sh`, `container/pod_start.sh` and `container/logpack.py` for the pods (56aeea1, 19b7e02, 4d9572e, daac1fd)
- `scripts/fetch.sh done-format NAME`, which records what the `.done` file of another day holds (bad42e4); `container/proc_scan.py`, the process scan before a timed step (19b7e02)
- `bench-results/v3-dev/`: the plan, the probe's records, the slot's scripts and records, and the checks of the 23 types and the paged index on the development files (7cf6123, 75fc4a4, 5b513bd, 13572e3, 0b83023, 1f39208, f22a559, 1e41de9, 9d7ff9b, 36bc2cd, 49ffb20)
- `bench-results/v3-pipeline/`: the trial of the held-out pipeline on a pod with a development file (0d1e815)
- `bench-results/v3-explain/`: the plan, probe and records of the experiments on the paged index's higher p99, which three pods did not reproduce (f64e132, d39f733, 0b05c7a)
- `bench-results/held-out-v3/`: the records of version 3's pods on the held-out file and their bills, with the file's hashes in DATA.md (9bb81a2, c32b9eb to 5e48557, de781e5), and its results in README.md and BENCHMARKS.md sections 16 and 17 (3101dc0, 989c51d)
- `docs/commit-map.txt`, which maps the identifiers cited before the history rewrite of 2026-12-06 to the current ones (e0824bd)

### Fixed

- `container/run.sh`, `container/pack.sh` and `scripts/precheck.sh` search text collected first where a writer was piped into `grep -q` under `pipefail`: a writer still writing when `grep` left could fail a check that should pass, or in `pack.sh` pass one that should fail (de6d446)
- `scripts/bench_slot.sh` reads the compiler's first line without a pipe, which could fail the slot's machine record (857c76f)
- The scripts of `bench-results/explain/` and `bench-results/v2-dev/` name the commits as they are on `main` (84b2228)
- README.md and BENCHMARKS.md state five results no more strongly than their evidence (33bec41); BENCHMARKS.md and PROTOCOL.md give the slots' start times, place 1's speed step and how C5 counts a Stock Directory message (e0824bd)

## [1.0.0] - 2026-12-05

Changes since the tag `protocol-freeze`. The results of version 2 were measured at the tag `protocol-v2` (PROTOCOL.md version 2); 1.0.0 adds packaging after it (D024).

### Added

- `cmake --install` and `find_package(itchl3 CONFIG)`, with the targets `itchl3::book` and `itchl3::study`; CI builds a project against the installed package and checks the installed files (de686b4, 635257a; D024)
- The library split into `itchl3::book` (messages, framing, gzip input, pool, index, levels, `Book`) and `itchl3::study` (checks, R-a, digests, `check`, `dump`); the project can be added with `add_subdirectory` (0b9597b, af3c7fc, bdcc61d)
- `Book` takes a listener called inline, and answers `best`, `depth`, `symbol` and `locate_of`; `FrameParser` splits bytes that arrive in pieces into frames (af3c7fc, 22e3c40, 15cea2a)
- The level structures meet a C++20 concept, `PriceLevels` (3ff06d4)
- `itchl3 bench`: the mode `book`, the book alone over the file in memory; the state digests timed apart from the messages; `--arena-touch`; memory figures in every result of a run with a book (9a12459, 6c8d924, 3d1cc29, 05c0155)
- The guard refuses the files of 2020-01-30 before the tag `protocol-v2`, knows them by name, size or first-MiB hash, and logs every run on them (91e7ab0, 1d2b447, c73d5dc)
- PROTOCOL.md version 2, frozen by the tag `protocol-v2`, the scripts that fetch the held-out files and run its slots, and its results on the held-out files of 2020-01-30 (f89ae4e, aee61d2, 40fe7b4, e9a1a29, 75ce5d4, c3a3189, b1f1d14 to f54c249)
- COMPARE.md version 1, frozen by the tag `compare-v1`, its drivers and its run on a Runpod pod (a26d875 to 5372364, a6972f7 to 1fea34c, 2610b8e, 9b169b5)
- The scripts and record of the run on a Linux container (0d6bec5, e9a1a29, 0e1a0fe)
- The experiments on three results of version 1 that it left unexplained (fed9e17 to 3978214), and the development slots that measured the changes for speed below (e82f36d to 1647728)
- CI: the `native` build, clang-tidy, three more warnings, a structure-aware fuzz target with seeds and a dictionary, an hour of fuzzing per target every week; `scripts/lint.sh` runs the static checks before a push (7b3665e, f78e0c4, 801025c, 9c61b33)

### Changed

- Renamed from itch-book (`itchbook`) to itch-l3 (`itchl3`); version 1's records keep the old name (f1d81c2; D023)
- Payloads are passed as spans; `check` and `dump` decode each frame once (48369e7, 2cead18)
- The dispatch and the message decoders are always inlined (7ac9d2d; measured out of line in 7661bd7, reverted in caa8d28)
- The order index is searched once per message (4fb133e)
- The order pool, the order index and the level arena are mapped in 2 MiB pages with transparent huge pages asked for (05c0155); a prefetch of index slots was measured and reverted (9d9a4be, 998d800)
- `ArrayLevels` recentres its window on the best price (58bab7f)
- Every command exits with one status per stop reason: 1 for C1 and C2, 3 for the others (202d409)

### Fixed

- An empty payload is rejected before its type is read (6051f83)
- Objects in the arena, the pool and the index start their lifetimes before use (9c1f847, 9d2bfc0)
- A book can no longer be moved away from its arena (823ef08, 5a58a1b)
- A listener is told of a change only once the book is whole again (15cea2a)
- Fixes to the scripts of the container and the comparison (6004fb8, 4cf376d, 2b9bf30, bb5852c, 56d652c, 5372364)

## Before 1.0.0

Version 1 of the protocol, frozen by the tag `protocol-freeze` on 2026-12-03, and its results on the files of 2019-12-30 (BENCHMARKS.md); no release.
