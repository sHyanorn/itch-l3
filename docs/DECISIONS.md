# Technical Decision Log

Format: ID, date, decision, rationale, alternatives. Append new decisions at the end; change an old one only by an update line under it.

## D001 C++20, built with GCC 13.3 and checked with Clang 18
- Date: 2026-12-03
- Decision: The code is C++20 without modules. The laptop builds with GCC 13.3.0 in WSL2 Ubuntu 24.04; CI builds with GCC 13.3.0 and Clang 18.1.3, the versions on GitHub's `ubuntu-24.04` image 20261122.23.1
- Rationale: The features used here (`std::span`, `std::bit_cast`, concepts, designated initialisers) are all in C++20, and GCC 13.3.0 is the compiler the laptop has. Two compilers catch code that only one accepts, and Clang brings libFuzzer (D019)
- Alternatives: C++23 (it would add `std::byteswap` and `std::expected`; a compiler builtin swaps bytes as well, and errors here stop the run instead of being returned); C++17 (no `std::span`, no concepts)

## D002 One sample day: Nasdaq BX for development, Nasdaq for the result
- Date: 2026-12-03
- Decision: The input is 2019-12-30 from Nasdaq's public sample directory: `20191230.BX_ITCH_50.gz` (390,561,039 bytes) for development and `12302019.NASDAQ_ITCH50.gz` (3,524,013,057 bytes) for the result (DATA.md)
- Rationale: Both are exchange binary files with every displayed order of every symbol, need no account and cost nothing. The Nasdaq file is the smallest of the main market's ITCH 5.0 files in the directory, the dated `*NASDAQ_ITCH50.gz`, `S*-v50.txt.gz` and `itch50_*.gz` files (the directory also lists a `tvagg.gz` of undocumented content); the BX file of the same day uses the same message layout and is about a ninth of its size, so the code can be developed on real data without looking at the final file
- Alternatives: a normalised commercial feed (the exchange's binary format would not be decoded, and an account and licence would be needed); LOBSTER's rebuilt books (its trial and sample terms forbid publishing statistics derived from the data); synthetic messages only (no check against a real book)

## D003 Correctness is checked against references written elsewhere, by criteria fixed first
- Date: 2026-12-03
- Decision: Two checks, both defined in PROTOCOL.md and frozen before the final file is decoded. R-a: every execution message must name a live order with enough shares, and every Order Executed (`E`) message must hit the best price of its side, except in the classes K1 to K3 that PROTOCOL.md section 4 defines and reports. R-b: after every book message of up to ten symbols, the top five levels are compared with two open-source implementations run on the same file, martinobdl/ITCH (C++) and MeatPy (Python); no row may agree with neither, and a row that agrees with only one must fit a mechanism frozen in advance (PROTOCOL.md section 5)
- Rationale: R-a uses the exchange's own matching as the reference and needs nothing but the file. R-b uses two implementations written independently of this one and of each other; agreement of three is evidence that the specification was read the same way three times, and a disagreement is settled by the specification's text. Fixing the criteria first keeps results from shaping the test that judges them
- Alternatives: closing prices from a public source (they test the date and the price scale, not the book); a vendor's books for the same day (the vendor's terms or an account stand in the way); R-a alone (it says nothing about levels below the best price or about sizes)

## D004 Prices and sizes stay integers
- Date: 2026-12-03
- Decision: Prices keep the file's form, a 32-bit integer with four implied decimals; shares are 32-bit integers and level totals 64-bit. The C++ code uses no floating point, output included. The one exception in the repository is `tools/compare.py`, which formats this book's prices as martinobdl/ITCH prints its `double` prices, only to compare text with text (PROTOCOL.md section 5.5)
- Rationale: The specification defines Price (4) fields as fixed-point integers with at most 200,000.0000, which fits in 32 bits. Levels must compare equal exactly, and a total of 32-bit shares can exceed 32 bits. Reproducing a `double` printed to six significant digits needs the same double division, so the exception stays in the comparison script and never reaches the book
- Alternatives: `double` (inexact sums and comparisons); 64-bit prices (twice the bytes per order and level, for values that fit in 32 bits)
- Update 2026-12-03: besides that formatting, `tools/compare.py` reads martinobdl/ITCH's printed best bid and best ask as floating-point numbers to tell whether its book is crossed or locked (K3, PROTOCOL.md section 4.3), and `tools/meatpy_dump.py` and `scripts/martinobdl.sh` record wall times in seconds with fractions; no other check depends on floating point, and the benchmark summary and the prechecks compare integers (PROTOCOL.md sections 5.5, 6.5 and 6.6)

## D005 Fixed-offset decoding with a length table
- Date: 2026-12-03
- Decision: A 256-entry table gives each type's length; a frame whose length differs, or whose type has no entry, stops the run with its offset. Fields are read at the specification's offsets by `memcpy` into an integer and a byte swap. A second variant reads through a packed struct; the two are compared in `decode` mode on the development file and in microbenchmarks. The packed struct replaces `memcpy` only if it is faster by the rule of PROTOCOL.md section 6.8, which records the choice at the freeze
- Rationale: Every ITCH 5.0 message has a fixed length per type, so one table lookup validates the frame before any field is read, and a malformed frame cannot read into the next. `memcpy` is defined behaviour for unaligned reads; a packed struct relies on a compiler extension
- Alternatives: a decoder generated from a schema (the specification gives its layouts as tables in a PDF, so the schema would be written here by hand first, and generation adds a build step); virtual dispatch per message type (an indirect call per message)
- Update 2026-12-03: measured on the development file in the slot of 2026-12-03, `native` build (`bench-results/dev-slot-1/summary.json`): in `decode` mode, 10 valid rounds each, `memcpy` 120,705,320 (108,072,840 to 126,699,387) and the packed struct 129,163,596 (121,075,428 to 130,185,143) messages per second; the packed struct's median is higher, but the ranges overlap, so `memcpy` stays by the rule of PROTOCOL.md section 6.8

## D006 Streaming decompression through zlib's API, linked against zlib-ng
- Date: 2026-12-03
- Decision: The `.gz` file is read with zlib's streaming API into 1 MiB blocks; frames cut by a block boundary are carried into the next block. A gzip file may consist of several members (RFC 1952, section 2.2), so the reader starts a new member whenever input remains after one ends. The default library is zlib-ng 2.3.3 built in zlib-compatible mode. Before the freeze the same code linked against zlib 1.4 is measured on the development file in `inflate` mode; zlib replaces zlib-ng only if it is faster and the ranges over rounds do not overlap (PROTOCOL.md section 6.8), and the choice is written into PROTOCOL.md at the freeze
- Rationale: The final file is 3.5 GB compressed and larger decompressed; read as a stream, it needs a few megabytes of buffers instead. zlib-ng's inflate copies with SSE2, SSSE3 and AVX2 (its README). One API keeps the comparison a link-time switch
- Alternatives: libdeflate ("There is currently no support for streaming", its README, so the whole output would have to fit in memory); decompressing to disk first (the uncompressed size again on disk, and the end-to-end time would leave out decompression); a `gzip -dc` pipe (a second process and a copy through the kernel)
- Update 2026-12-03: measured on the development file in the slot of 2026-12-03, `native` build (`bench-results/dev-slot-1/summary.json`): in `inflate` mode, 10 valid rounds each, zlib-ng 19,258,157 (16,918,758 to 19,388,388) and zlib 12,269,012 (11,448,897 to 12,372,178) messages per second; zlib is slower and the ranges do not overlap, so zlib-ng stays by the rule of PROTOCOL.md section 6.8

## D007 Orders in a pool, found through an open-addressing index
- Date: 2026-12-03
- Decision: Orders live in a preallocated array with a free list; slots never move, so queues link them by slot number. An open-addressing index with linear probing, Fibonacci hashing and backward-shift deletion maps the 64-bit order reference to its slot. Both have a fixed capacity per run. The correctness run uses a pool of 8,388,608 orders and an index of 16,777,216 slots (512 MiB together) and records the peak of live orders; timed runs size both from that peak. Exceeding a capacity stops the run
- Rationale: The specification makes order references day-unique, and every modify message carries one, so a lookup by reference is on the path of most messages. CppTrader's README reports a peak of 1,647,972 live orders on the Nasdaq file of 2017-01-30; for a peak of that size, a pool of 2,097,152 orders of 32 bytes and an index of 4,194,304 slots of 16 bytes take 128 MiB, with the index under 40% full. A fixed capacity keeps growth pauses out of the latency tail
- Alternatives: `std::unordered_map` (one allocation per order and a pointer chase per lookup); an array indexed by the reference itself, as CppTrader's optimised market manager does with 300,000,000 entries (9.6 GB at 32 bytes per order, close to all the memory WSL has on this laptop); an index that grows at run time (pauses whenever it doubles)
- Update 2026-12-07: measured in v3 development (`bench-results/v3-dev/v3/summary.json`), `native`, main file: the paged index of D026 gives 9,841,249 messages per second in `handler` against 7,509,577 for this index, p50 74 against 161 ns, p99 610 against 554 ns, peak resident 708,048 against 210,384 KiB. By the rule set before the slot this index stays the default

## D008 Books indexed by stock locate code
- Date: 2026-12-03
- Decision: Books sit in an array of 65,536 entries indexed by the two-byte stock locate code of each message
- Rationale: The specification calls the code a low integer for array lookup, assigned from 1 each day and fixed for the day, and puts it at the same offset in every message. One indexed load replaces a symbol lookup
- Alternatives: a map from symbol to book (a lookup per message, and the symbol is not in most messages)

## D009 Price levels: three structures, chosen on the development file
- Date: 2026-12-03
- Decision: Three level structures share one interface and one test suite: `std::map` as a baseline; a sorted array with the best price at the end; an array indexed by price ticks from a base that moves when prices leave its range. Before choosing, the development file gives the distribution of each update's distance from the best price in levels. The default is the structure with the highest median handler throughput on the development file; if its range overlaps another's, the one of those two with the lower median p99 per message (PROTOCOL.md section 6.8). The choice is written into PROTOCOL.md section 6.8 and recorded here before the freeze
- Rationale: Which structure wins depends on where updates land and how deep books grow, which only real flow shows. Published figures do not settle the depth: on the same file of 2017-01-30, CppTrader's README gives 2,422 as the most levels in one book for its plain market manager and 38 for its optimised one, which counts them in a different place. The distance distribution measured in M4 decides instead
- Alternatives: choosing by microbenchmarks on synthetic flow only (the flow decides the answer); a hand-written balanced tree (the baseline `std::map` already is one)
- Update 2026-12-03: when more than two structures' ranges overlap, when medians or p99 tie, or when a structure lacks figures, the choice follows the rule entered in PROTOCOL.md section 6.8 before the slot
- Update 2026-12-03: measured on the development file in the slot of 2026-12-03, `native` build (`bench-results/dev-slot-1/summary.json`): in `handler` mode, 10 valid rounds each, the sorted array 23,959,585 (20,635,919 to 24,187,349), the price-indexed array 18,067,210 (13,847,817 to 18,254,541) and the map 16,369,453 (13,578,493 to 16,619,007) messages per second; the sorted array's range overlaps neither other range, so it is the only candidate and stays the default by the rule of PROTOCOL.md section 6.8. Its median p99 per message over all messages in `latency` mode, 5 valid rounds, is 188 ns (price-indexed array 291 ns, map 237 ns). 82.5% of updates land at the best price and 97.5% within 4 levels of it (`bench-results/dev/distance.json`)
- Update 2026-12-04: the comparison of 2026-12-03 measured a price-indexed array whose window was placed when empty and moved only after it emptied again, so the sorted array behind it served 580 per mille of its lookups on BX (`bench-results/v2-dev/probe/huge.json`). From `58bab7f` the window recentres on the best price when the best leaves the middle half of the window, and the sorted array serves 3 per mille (`bench-results/v2-dev/probe/window.json`). Measured again on BX (`20191230.BX_ITCH_50.gz`) with that code in the slot of 2026-12-04, `native` build (`bench-results/v2-dev/slot4/summary.json`): in `handler` mode, 10 valid rounds each, the sorted array 24,375,431 (23,954,883 to 24,720,623), the price-indexed array 20,699,911 (19,667,777 to 20,971,968) and the map 16,659,048 (16,521,991 to 16,866,027) messages per second; the sorted array's range overlaps neither other range, so it is the only candidate and stays the default by the rule of PROTOCOL.md section 6.8. Median p99 per message over all messages in `latency` mode, 5 valid rounds: sorted array 210 ns, price-indexed array 308 ns, map 291 ns

## D010 Each level keeps its orders in arrival order
- Date: 2026-12-03
- Decision: A level holds a queue of its orders, linked through the pool, in the order they were added. A replaced order goes to the tail under its new reference
- Rationale: An order-level book has each order's place in its queue. The queue gives A3 of PROTOCOL.md and makes time priority readable; it costs two 4-byte links per order
- Alternatives: counts per level only, as CppTrader's optimised manager keeps (faster, but it no longer knows the order of the queue)

## D011 One thread
- Date: 2026-12-03
- Decision: Decompression, decoding and the books run on one thread, without locks
- Rationale: The file is one ordered stream, and messages of one symbol must be applied in order. A second thread would split the stream by stock locate code and pass messages through a queue; whether that lowers latency is a measurement for later, after the single thread is measured
- Alternatives: sharding by stock locate code over two threads (listed in TASKS.md as optional); a decompression thread feeding the handler (the handler's own time is already measured apart from decompression, PROTOCOL.md section 6.3)

## D012 No allocation after start
- Date: 2026-12-03
- Decision: Pools, index, books and buffers are allocated at start. A test counts calls to the global allocation functions during a synthetic day and requires zero after the start
- Rationale: An allocation on the path of a message shows up in the latency tail and makes runs depend on the allocator's state
- Alternatives: allocate on demand and pool later (the tail would be measured before the fix)
- Update 2026-12-07: Both order indexes take all their memory at start; the paged index's pages come from its fixed pool

## D013 How time is measured
- Date: 2026-12-03
- Decision: Google Benchmark v1.10.0 for microbenchmarks; whole-day runs for throughput; the time stamp counter around each message for latency, with its own cost reported; rounds, alternation and validity as in PROTOCOL.md section 6. Hardware counters are reported only if M0 finds that the WSL2 virtual machine gives this process any
- Rationale: A microbenchmark isolates one operation; a whole day includes cache misses on real flow. Hardware counters are read through the `perf_event_open` system call; whether a WSL2 virtual machine exposes the processor's counters to it is not known here, so M0 tries one counter and records the answer
- Alternatives: `clock_gettime(CLOCK_MONOTONIC)` per message (kept as the fallback of PROTOCOL.md section 6.4; its cost per read is measured beside the counter's in M0); sampling every Nth message (the tail would come from fewer samples)

## D014 A complete file; no gap recovery
- Date: 2026-12-03
- Decision: The handler assumes the file holds the whole session from its first message. PROTOCOL.md C3 checks that the file starts and ends as a whole session does; a message missing in the middle cannot be detected, since BinaryFILE carries no sequence numbers. There is no snapshot synchronisation and no MoldUDP64 layer
- Rationale: A file has no sequence gaps to recover. A gap layer would be tested only on gaps injected here, which shows the recovery logic and nothing about the file
- Alternatives: a MoldUDP64 layer with injected loss, reordering and duplicates and a simulated retransmission server (a later option, listed in TASKS.md)

## D015 The book holds displayed orders only
- Date: 2026-12-03
- Decision: Only orders added by `A`, `F` and `U` are on the book. Trade (`P`), Cross Trade (`Q`) and Broken Trade (`B`) messages are counted and change nothing
- Rationale: The specification sends no Add Order for non-displayed orders and reports their matches with Trade messages, which "do not affect the book"; Broken Trade messages have no impact on it either
- Alternatives: estimating hidden liquidity from Trade messages (a model, not the exchange's book)

## D016 Development file first; the final file after the freeze
- Date: 2026-12-03
- Decision: Everything is developed on the BX file. Before the final file is decompressed or decoded, an annotated tag `protocol-freeze` is pushed on a commit of `main` that holds the frozen set: PROTOCOL.md, SPEC.md sections 4 and 7, the code that produces the checks, and the choices of D005, D006 and D009. `itchbook` refuses the final file unless it was built from a clean tree whose commit contains the tag. Every run on the final file goes into a committed run log and is published; the verdict is the first complete run after the freeze. Afterwards the frozen set changes only to fix a defect, as a dated amendment, and a rerun is reported beside the first run (PROTOCOL.md section 1)
- Rationale: Criteria, exception classes and mechanisms chosen after seeing the final file's results could be fitted to them. A rule in a document does not stop an accidental decode; the guard does. Taking the first complete run, and publishing every run, leaves no room to rerun until a criterion is met
- Alternatives: developing on the final file (no result on it could then be called a test); a tag that is not pushed (it can be moved without anyone seeing it); the last valid run as the verdict (reruns could be repeated until the criteria pass)
- Update 2026-12-11: version 3 holds out a third day, 2025-11-28, by the same rule with the tag `protocol-v3`; this time the tag also comes before the download (D027)

## D017 No data in the repository
- Date: 2026-12-03
- Decision: The repository holds code, synthetic messages, counts, timings, agreement rates and input hashes, never messages or rows derived from them; reference outputs are deleted after comparison (DATA.md)
- Rationale: The sample directory states no terms of use
- Alternatives: publishing per-symbol samples or plots of rebuilt books (row-level derived data)

## D018 CMake with dependencies pinned by commit
- Date: 2026-12-03
- Decision: CMake 3.28 or newer: the laptop uses the official CMake 4.5.1 binary, checked against its published SHA-256, in a user directory; CI uses the image's CMake 3.31.6. FetchContent pins every dependency by full commit hash: GoogleTest v1.18.0 (`063de7e9578f82b369302001269680b4b1553359`), Google Benchmark v1.10.0 (`a6b4a9f00b36c19af9997d68a1cf6e0b5b3d032c`), zlib-ng 2.3.3 (`12731092979c6d07f42da27da673a9f6c7b13586`) and, for the comparison of D006, zlib 1.4 (`99623ef7097352da7993ba614161fd6a311e046e`). Each tool and library is the newest release on 2026-12-03
- Rationale: A commit hash names the content; a tag can be moved. The laptop has no CMake and no root access, and the official binary needs neither. One rule for versions, the newest release on one date, leaves no version to justify case by case
- Alternatives: system packages (need root on the laptop, and versions differ between machines); git submodules (the same pins with more steps); a package manager such as vcpkg or Conan (another tool to pin for four dependencies)

## D019 CI on synthetic messages
- Date: 2026-12-03
- Decision: GitHub Actions on `ubuntu-24.04`, named explicitly because GitHub has announced that `ubuntu-latest` will use Ubuntu 26.04 from November 2026. Jobs: GCC 13 and Clang 18, each in Debug with AddressSanitizer and UndefinedBehaviorSanitizer and in Release; the libFuzzer target for 60 s on Clang; `clang-format` 23.1.5 and `ruff` 0.17.6 from PyPI, run through `pipx` in CI and through `uvx` on the laptop, the same versions on both. Actions are pinned by full commit hash. CI never sees the data files
- Rationale: The data cannot be given to a third party (D017), so CI tests what can be built from the specification. One version of each checker on both sides keeps their results from disagreeing
- Alternatives: `ubuntu-latest` (the compilers would change under the project); the image's `clang-format` 18.1.3 (the laptop has no Clang)
- Update 2026-12-04: CI also builds `native`, the configuration of the published figures; runs clang-tidy 18 over `compile_commands.json` with the checks `.clang-tidy` names; builds a project that adds this one with `add_subdirectory` (a test); and runs two libFuzzer targets for 60 s each from seeds that `fuzz_corpus` writes, the stream target with a dictionary of the 22 types, and each for an hour every week (`fuzz-long.yml`). The warning set adds `-Wsign-conversion`, `-Wold-style-cast` and `-Wnull-dereference`
- Update 2026-12-07: The dictionary holds all 23 types; the fuzz targets run both indexes

## D020 The reference implementations run as published
- Date: 2026-12-03
- Decision: martinobdl/ITCH at commit `2c3ab0305ab51788ce3283d176e13d6b2910e62b`, built with its Makefile, its binary run by `scripts/martinobdl.sh` on the decompressed copy that `itchbook inflate` writes; MeatPy 0.5.0 from PyPI with hashes, driven by `tools/meatpy_dump.py` through its public classes, writing a row for every book message even when MeatPy raised on it (PROTOCOL.md section 5.2). Their source is not changed. martinobdl's wrapper script is not used, because it requests the stock locate list from the data host
- Rationale: A reference changed here would no longer be independent. The scripts only feed the files in and write rows out
- Alternatives: porting them into this repository (their code would become this project's code); CppTrader as a third reference (its README publishes throughput, not book states, and its optimised manager's 300,000,000-entry order array is D007's rejected alternative)
- Update 2026-12-11: on a file that may hold the message `O`, both references read a derived copy without those frames (D028); their source and their builds are unchanged

## D021 MIT licence
- Date: 2026-12-03
- Decision: The code is released under the MIT licence
- Rationale: Permissive, and compatible with the licences of the dependencies: BSD-3-Clause (GoogleTest), Apache-2.0 (Google Benchmark) and zlib (zlib-ng)
- Alternatives: Apache-2.0 (adds a patent grant and a NOTICE convention the project does not need)

## D022 SHA-256 through the system's coreutils
- Date: 2026-12-03
- Decision: The SHA-256 digests of PROTOCOL.md sections 1.4 and 1.5 (the final file's first MiB, every output of a logged run) are computed by running coreutils `/usr/bin/sha256sum`, with `/usr/bin/head -c` for a prefix, through `posix_spawn` without a shell; the absolute paths keep anything earlier on `PATH` from standing in for them. A tool that cannot start, a nonzero exit status or output that is not a digest line stops the run with an error. Tests check the FIPS 180-4 examples and a failing tool
- Rationale: Hashing code is taken from a mature implementation rather than written here, and none of the pinned dependencies provides SHA-256. coreutils is installed in WSL on the laptop and on CI's `ubuntu-24.04` image, so nothing is added; the version is recorded by the machine check
- Alternatives: an implementation written here (hashing code to maintain and trust); a library such as OpenSSL's libcrypto (a new dependency, and the system package needs root on the laptop)

## D023 The name itch-l3
- Date: 2026-12-04
- Decision: The repository is itch-l3; the CMake project and package, the C++ namespace, the include directory and the executable are `itchl3`. At the tag `protocol-freeze` they were itch-book and `itchbook`; v1's records keep those names
- Rationale: The name says what the project is, Nasdaq ITCH and a level-3 (order-by-order) book, and differs from groovg/itch-book and charles-cooper/itch-order-book; on 2026-12-04 no GitHub repository and no PyPI project had the name itch-l3
- Alternatives: keeping itch-book (another public repository already has that name)

## D024 Packaging after the tag protocol-v2
- Date: 2026-12-05
- Decision: Release 1.0.0 adds packaging after the tag `protocol-v2`. `cmake --install` puts under its prefix the static libraries `itchl3_book` and `itchl3_study`, the 15 headers they need, the static zlib-ng library the book links (in `lib/itchl3/`, so that it replaces no `libz.a` already there) and the files that `find_package(itchl3 CONFIG)` reads, with the targets `itchl3::book` and `itchl3::study` and version 1.0.0; nothing else is installed. Install rules apply when itchl3 is the top-level project, or when another project sets `ITCHL3_INSTALL`. To export the targets, the CMake files change: the project gets its version, the two libraries take their include directory and warning flags only inside the build tree (`$<BUILD_INTERFACE:...>`), and `cmake/Install.cmake` holds the rules. The measured targets keep their sources, compile options and link options: configured with `debug-asan`, `portable` and `native`, the tag and this change give the same compile commands and the same `flags.make` and `link.txt` for every target, dependencies included. The results of version 2 refer to the tag `protocol-v2`, not to the release: every run of version 2, and every run of the comparison of COMPARE.md, came from a commit before this change, whose frozen set equals the tag's. Section 1.7 of PROTOCOL.md version 2 is read as binding the runs it counts: all of them ran on commits whose frozen set equals the tag's, and this change came after the last of them and changes no compile or link command, so no result of version 2 is marked "freeze broken"
- Rationale: Another project can then use the book without copying its source. PROTOCOL.md version 2, section 1.7 lets the frozen set change after the tag only to fix a defect; packaging is not one, so it is recorded here, the build of every measured target is shown unchanged, and the results stay with the tag they were run from
- Alternatives: `add_subdirectory` only, which already works and is tested (no installed package); depending on the system's zlib through `find_dependency(ZLIB)` (the book would link another inflate library than the one D006 chose and the results measured)

## D025 23 message types
- Date: 2026-12-07
- Decision: Decode the Direct Listing with Capital Raise Price Discovery message `O` (48 bytes) by the revision of April 28, 2023, count it, and give it no effect on the book; the new NOII values pass as bytes; a type outside the 23 still stops the run (C1)
- Rationale: It is the only type added since the revision of May 3, 2018, and no length changed; a decoder that stops at it cannot read a file that holds one
- Alternatives: skip unknown frames by their length, as groovg/itch-book does (a damaged frame would pass silently); count `O` undecoded (no golden test of its offsets)

## D026 A paged direct index beside open addressing
- Date: 2026-12-07
- Decision: `PagedOrderIndex`, a page table up to a reference cap (2^32 by default) over pages of 512 references from a pool fixed at start (524,288 pages, 1 GiB, by default; `bench` sizes it from `check`'s `peak_index_pages`), with a live count per page; a page is freed when its count reaches 0. Chosen per run with `--index`; the default stays `open` by the rule of `bench-results/v3-dev/PLAN.md`: on the main file `paged` was faster in `handler` and lower at p50 but higher at p99 (step 8 of `bench-results/v3-dev/RESULTS.md`)
- Rationale: The explanation experiments put about a fifth of the gap between BX and the main file on the open index's spread over 64 MiB (E1). Page size: 512 references took the fewest peak bytes on the main file of the sizes 2^9 to 2^14, 545.0 MiB with the page table (probe, `bench-results/v3-dev/RESULTS.md`). The default pool of 524,288 pages (1 GiB) is about twice that file's peak of 262,674. Limit: a replace (`U`) whose new reference is at or above the cap, or needs a page when none is free, stops the run after the original order is removed
- Alternatives: a flat array to 300,000,000 references (CppTrader; 9.6 GB, D007); groovg's inline paged records (9.8 GB); dropping open addressing (no bound on reference values from other feeds); prefetching (reverted in v2)
- Update 2026-12-11: `check` and `dump` take `--index-pages N`, the pages the paged index may hold (the default stays 524,288). PROTOCOL.md version 3 runs `check --index paged --index-pages 1048576` on its held-out file and requires the report to equal the open index's (I1, section 5.4). Why the p99 rose is the subject of `bench-results/v3-explain/PLAN.md`

## D027 The file of 2025-11-28 as version 3's held-out day, tagged before its download
- Date: 2026-12-11
- Decision: Version 3 holds out `S112825-v50.txt.gz` alone. The tag `protocol-v3` is pushed before the file is downloaded, so the guard knows it by its name and by its size (4,735,308,661 bytes, as the directory lists it) and has no hash of its first MiB. `scripts/fetch.sh held-out-v3` refuses to run from a tree without the tag, requests the `.done` file the directory lists beside the data file, records what it holds before comparing anything with it, and requires every digest that file states to be the one computed from the download. The four files of versions 1 and 2 are development files
- Rationale: A file that is on no machine cannot be decoded by accident, and the criteria are public before anyone here holds it. The day falls under the revision of April 28, 2023, so it is the first here that may hold the message `O` (D025), and at 4.4 GiB it fits a rented pod's disk with its decompressed copy and the references' rows. The day was chosen after the README of another project had been read, which names that file and gives a message count for it (PROTOCOL.md version 3, section 1.3); no count, digest or row of the file was noted, and the README is not read again before the tag
- Update 2026-12-12: what a `.done` file holds was not known when the rule was written. Job `p1` reads the `.done` files of other days before the tag, never the held-out day's, and the rule is confirmed or replaced then (PROTOCOL.md version 3, sections 3 and 10.5)
- Update 2026-12-12, after `p1`: the `.done` files of three other days were each answered 404, so the format is still unread. The rule is widened so that neither unknown stops a pod that has already paid for its start: an answer of 404 for the held-out file's `.done` file is recorded and the download goes on, as for the `.md5sum` name, and a stated digest may also be that of the decompressed stream, because the file carries the name of the `.txt`. Any other answer still stops the script, and a digest that matches neither the download nor its stream still deletes the download (PROTOCOL.md version 3, sections 3 and 8)
- Update 2026-12-13: a stated digest that equals none of the four no longer deletes a download that decompresses whole. It is recorded as differing (`done: differs`), the download is kept and the job goes on; only a download that gzip does not decompress whole, checking every member's CRC-32 and length, is deleted, and the script stops. Both pods H would read the same `.done` file, so a digest of some other kind would have stopped both and left every check on the file "not run"; a damaged download still fails gzip, or the size, or `itchl3 check` (C2). The record gives each stated digest its own line saying which of the four it equals (PROTOCOL.md version 3, sections 3 and 8)
- Alternatives: downloading and hashing first, as version 2 did (the guard gains a first-MiB hash, but the file is on a machine before the criteria are public); a day of December 2025 (the directory lists those files at 8 to 13 GB, more disk and time for the same checks)

## D028 The references read a copy without the frames of type `O`
- Date: 2026-12-11
- Decision: On a file that may hold the message `O`, martinobdl/ITCH and MeatPy 0.5.0 read a decompressed copy that `itchl3 inflate --drop O` writes without those frames; this book reads the file itself. The count of frames left out is reported and must be the correctness run's count of type `O`, and each reference's message count must be the correctness run's less that count (PROTOCOL.md version 3, section 5.1)
- Rationale: Both references stop at a type they do not know (`tools/test_drop_o.py` shows it on a synthetic day). `O` names no order and changes no book (D025), so leaving it out changes no row that R-b compares, and the count rule shows that nothing else was left out: `tools/test_drop_o.py` runs both references on synthetic days with `O`, with and without an end frame. The references stay as published (D020)
- Alternatives: comparing rows up to the first `O` only (the rest of the day unchecked); R-b "not run" on any file with `O`; patching the references to skip the type (they would no longer be as published)

## D029 Version 3 runs on rented pods: the checks on one, the timing on three
- Date: 2026-12-11
- Decision: No run of version 3 is on the laptop. One Runpod CPU pod runs the checks of the held-out file, and a second only if the first one's job stopped early or its records were not taken. Three pods of one type, each in another data centre, each run the slot: 10 rounds of every configuration in a seeded order per round, and a run is invalid if the pod's control group counted a throttled period during it. The two order indexes are compared within rounds by an exact signed-rank test per pod, and a difference is called shown only if all three pods give p < 0.05 in the same direction (PROTOCOL.md version 3, sections 6 and 10). Records leave a pod as checked lines of its log (`container/logpack.py`). Figures are reported per pod and are not compared with the laptop's
- Rationale: The laptop is no longer used for measurements. A pod shares its host, so one pod's figures carry that host's load; three hosts and a paired test within rounds allow a statement about the two indexes relative to each other without one about absolute speed. A stopped pod keeps neither its files nor its log, and the data is never passed between machines (D017), so only small records leave, each checked by its SHA-256
- Alternatives: one pod, as version 2's container (one host's state decides the result); a bare-metal server (none rented here); copying records out over SSH or a network volume (keys or a volume that the pods do not have)

## D030 A pod measures its download speed first, and pods are in North America
- Date: 2026-12-12
- Decision: Before its first download, every job of `container/run_v3.sh` requests the first 32 MiB of the development file for 30 s at most (`scripts/fetch.sh speed`) and downloads nothing if its files would not arrive, at the rate measured, before the pod's hard limit, or if no rate was measured. Only a request that ended whole, with at least the 32 MiB, or at its 30 s measures one. Pods created after the second pod of `p1` are in data centres in North America; pod H is elsewhere only if no data centre there offers its type (PROTOCOL.md version 3, sections 3 and 10.1).
- Rationale: On 2026-12-12 the second pod of `p1`, in EU-RO-1, took 3,869 s for the 390,561,039 bytes of the development file. On 2026-12-05 a pod in US-MD-1 took 190 s for three files of 4,636,480,714 bytes together (`bench-results/compare/pod/pod.log`). At the slower rate the held-out file would take about 13 hours, past every hard limit, and the pod would be paid for until then. The cause is not known and there are only these two observations, so the data centre is a guess and the measurement is what protects a pod. The step stands before any download and any timing, so a pod it stops has read nothing of its file.
- Alternatives: no measurement (a slow pod runs to its hard limit and gives nothing); a longer hard limit (13 hours of a pod per file); a time limit on the download itself (stops a slow download only after its limit has been paid for); measuring on the job's own file (a second request for the held-out file, which section 3 requests once); taking a rate from any answer with status 200 or 206 (a connection that broke after 1 MiB, or a page of a few thousand bytes, then gives a rate that says nothing of the files, and the job would go on to its download)

## D031 `itchl3 check` exits with status 4 when completeness is not met
- Date: 2026-12-16
- Decision: `itchl3 check` exits with status 4 when it read the whole file and completeness is not met (C3 or C5); C4 and C6 stay in the report only, and statuses 0 to 3 keep their meaning. `container/run_v3.sh` takes status 4 from the correctness run as a complete run, so job `h` still goes on to its other runs as PROTOCOL.md version 3 section 1.6 says.
- Rationale: Before this change a day without System Event `Q` gave completeness not met and exit status 0, so a scheduler that reads only the exit status took an incomplete day as good. Every run of version 3 came from a commit before this change; section 1.7 of PROTOCOL.md version 3 is read as in D024, as binding the runs it counts, so no result of version 3 is marked "freeze broken".
- Alternatives: the report alone (every caller must parse the JSON to tell a good day from a bad one); a flag that turns the status on (a caller that does not set it still gets 0)

## D032 Version 4 compares every symbol with groovg/itch-book and bbalouki/itchcpp
- Date: 2026-12-18
- Decision: A new check, R-c, compares the best five levels a side of every symbol after every order message with groovg/itch-book and bbalouki/itchcpp at the commits of `comparison/pins.txt`. Three drivers stream the gzip file in parallel, each writes a 64-bit hash of the book per order message into a pipe, and a comparator reads the three in step; a run is valid only if every stream and every symbol has as many rows as `itchl3 check` counts order messages. PROTOCOL.md version 4 fixes the rules, and the tag `protocol-v4` comes before the drivers read either evaluation day, `12302019.NASDAQ_ITCH50.gz` and `S112825-v50.txt.gz`; the drivers refuse both before it. The mechanism list is written from the two BX development files only and is empty, since every row agreed on both. The 23 executions of 2025-11-28 are read again under version 1's K3 rule with R-c's references, beside version 3's result, which stands. Both evaluation days are read in the container of the cloud session that runs version 4, which fetches each itself, the file of 2025-11-28 with `scripts/fetch.sh held-out-v4` only after the tag and from a clean clone, deletes each after its runs, and appends every driver run to `bench-results/v4/runs.jsonl`
- Rationale: R-b compared ten symbols; the 23 executions at a book this book showed crossed were all outside them, and no other symbol had independent evidence. On the two development files the depth reads made each driver 1.11 to 1.61 times slower than the same driver without them, the three drivers and the comparator held under 1.1 GB together, and every row agreed (26,748,132 and 48,681,898), so the three conditions set before the work (at most ten times slower, memory that fits, under 1% of symbols disagreeing) held. A one-share change and a dropped message are each reported from exactly their first row, on their symbol only (`bench-results/v4-dev/RESULTS.md`)
- Alternatives: a rented pod for the file of 2025-11-28, as version 3 used (version 3 chose pods for its timing runs, which version 4 does not have, and the tag, the guard and the run log protect the result the same way in a container); R-b's references on every symbol (martinobdl/ITCH runs once per symbol, about 8,900 passes over a day, and MeatPy is a Python processor per symbol); writing each implementation's rows to disk and comparing them afterwards (several GB of book rows a day, which DATA.md keeps from leaving the machine and which a hash makes unnecessary); a serial run with a checkpoint hash every 4,096 rows of a symbol (not needed, since the three processes fit in memory together)

## D033 The book and the study build on macOS
- Date: 2026-12-18
- Decision: `HugeMemory` in arena.hpp asks for transparent huge pages only where `MADV_HUGEPAGE` is defined, and the CI job `other-platforms` runs the steps of the job `package` on Linux aarch64 and on macOS arm64 and x86-64: it builds and installs the two libraries, checks what is installed and builds and runs the installed consumer. On Linux x86-64 the object files of every target built with `portable` and `native`, with GCC 13.3 and with Clang 18, are byte for byte those of fba89c5, `build_info` aside, so no measured target changes and every run of versions 1 to 4 came from an earlier commit.
- Rationale: The madvise call was the only Linux-only code in the two libraries; macOS has `mmap`, `MAP_ANONYMOUS` and `madvise` but not this flag. Building and running the installed package on each platform shows a compile error or a wrong result there before anything else depends on it.
- Alternatives: `#ifdef __linux__` (names the system instead of the flag the call needs); a separate allocator for macOS.

## D034 A Python package over the book and the study
- Date: 2026-12-18
- Decision: The package `itchl3` binds `itchl3::study` with nanobind 3.1.0, fetched at commit 68480a9e, and is built by scikit-build-core 1.2.0 from `python/CMakeLists.txt`, which adds the repository with `add_subdirectory(.. EXCLUDE_FROM_ALL)`; its module exports `PyInit__core` alone. It offers `Reader` and `check`, and decodes, applies and checks nothing itself: decoding is `dispatch`, the book is `Book<SortedLevels>` with `BookConfig{}`, and `check` is `read_file` followed by `check_report`. `check` requires the market, the six exceptions keep their C++ names as subclasses of `RuntimeError`, and a file that cannot be opened raises the `OSError` of `open()`. Like the installed package (D024) it has no guard and writes no run log.
- Rationale: nanobind's stable ABI gives one wheel per platform for CPython 3.12 and later, where pybind11 3.1.0 needs one per Python version. The root CMakeLists.txt is unchanged, and the tool library, which is Linux and x86-64 only, is never built. The library's market defaults to `'Q'`, which on a BX file would leave BX's own Operational Halts out of K1 and K2 with nothing in the report to show it, and the program's guess from the file name has no place in a library. The single export keeps the zlib-named symbols of the static zlib-ng inside the module, apart from the interpreter's zlib.
- Alternatives: pybind11 (structured dtypes, no stable ABI); meson-python (a second build system); ctypes over a C layer

## D035 Messages cross into Python as numpy columns, a batch at a time
- Date: 2026-12-18
- Decision: `Reader.read(n)` decodes up to n messages with `dispatch` and returns, for each type present, 1-D arrays of `index`, `locate`, `tracking`, `timestamp` and the struct's fields, handed over without a copy; text fields are bytes of their width. With `book=True` each message is also applied to a `Book<SortedLevels>`, which `best`, `depth`, `locate` and `symbol` read; `advance(n)` applies messages without returning them. A read stops exactly after n messages and keeps the rest of its block for the next one, and it releases the GIL while it decodes.
- Rationale: On 12302019.NASDAQ_ITCH50.gz decoding took 6.3 to 7.4 ns a message and decompression 51.7 ns (BENCHMARKS.md section 6), while one Python tuple per Add Order from `struct.iter_unpack` alone took 106 ns on CPython 3.13, so an object per message would make the binding the slowest step. nanobind passes only numeric arrays, and pandas and polars take columns.
- Alternatives: an object per message; a structured array per type; one wide table of all types

## D036 Wheels for Linux and macOS on the GitHub release
- Date: 2026-12-18
- Decision: cibuildwheel 4.4.0 builds one `cp312-abi3` wheel each for Linux x86_64 and aarch64 in the manylinux_2_28 image and for macOS 11.0 arm64 and x86_64, compiled as `portable`, checks each with abi3audit and tests it under CPython 3.12 to 3.15 on every push. auditwheel tags the Linux wheels `manylinux_2_27_x86_64.manylinux_2_28_x86_64` and `manylinux_2_26_aarch64.manylinux_2_28_aarch64`. On a tag, release.yml builds the four wheels and the sdist again and attaches them to the tag's release once `scripts/check_assets.sh` finds exactly these five files, each of the version of `project(itchl3 VERSION ...)`, which is also the package's; ci.yml runs the same check on every push. The release is the only place they are published.
- Rationale: These are the systems the libraries build on (D033), and the release of a tag already carries its notes, so its files need no other service. With the stable ABI one wheel serves every CPython from 3.12 on, so four builds cover the four versions tested. Checking the files on every push shows a missing wheel or a version that differs before a tag is pushed. Windows, musllinux, free-threaded builds and PyPI are later decisions.
- Alternatives: one wheel per Python version (16 builds); the macOS x86_64 wheel cross-built on arm64 and tested under Rosetta; installing from the git tag only (every user compiles, with network access for the dependencies)
- Update 2026-12-19: PyPI carries the same files (D038)

## D037 The Python Reader counts refused messages and returns the rows before an error
- Date: 2026-12-19
- Decision: With `book=True` the `Reader`'s book has a listener that counts the messages it leaves unapplied by reason, which `refused` gives as a dict under the names of `a1_failures` in the report of `check`; the libraries' default `NoListener` stays. A `read` that meets one of the six errors returns the messages decoded before it, keeps the error and raises it on the next call, and at once if it decoded none; `advance` and an interrupt raise it at once. After an error, `best`, `depth`, `locate`, `symbol` and `refused` raise it as every later read does.
- Rationale: `check` counted a delete of an order the book did not hold in `a1_failures_total`, while a `Reader` applied the same file with no sign of it, so a book built from a file with gaps was wrong without notice. A read that met an error dropped its whole batch: on the test's gzip member cut halfway, 1,499,790 messages decode and iterating returned 1,048,576, and on its file cut inside a frame `read` returned none of 333,001. Returning the rows first loses nothing, and an empty batch still means only the end of the file; `advance` returns no rows, so it keeps nothing and its count below `n` means only the end of the file. A message that stopped with an error may leave the book halfway, such as an Order Replace whose new order met a full arena after its original was removed, so the book is not read after an error.
- Alternatives: raising at the first refused message, which would stop on files that `check` reads whole; a listener in `include/`, which is in the frozen set of PROTOCOL.md version 4 section 1.1; returning the rows and the error together

## D038 The release's files on PyPI through Trusted Publishing
- Date: 2026-12-19
- Decision: After release.yml creates the release page, its job `pypi`, in the environment `pypi` with only `contents: read` and `id-token: write`, downloads the same artifacts, runs `scripts/check_assets.sh` on them again and uploads them with pypa/gh-action-pypi-publish 1.14.3. PyPI trusts this workflow and environment as the project's publisher, so no token is stored in the repository. The release page and PyPI carry the same five files.
- Rationale: A release URL ties the install line to one version and one system, so `pip install itchl3` could not pick the wheel or a later version. With Trusted Publishing each upload uses a token that lives for the job alone, and a job that never sees `contents: write` cannot change the release.
- Alternatives: a PyPI API token stored as a secret; uploading from the job `release`, which holds `contents: write`; a separate workflow run on the release's publication

## D039 Version 4 is closed
- Date: 2026-12-19
- Decision: Version 4 of PROTOCOL.md is closed as versions 1 to 3 were, by a status paragraph at its head and a line in CLAUDE.md. Its twelve driver runs, all from a build of 1e83b24 and each with an end line of exit status 0, its records and its results stay as written in `bench-results/v4/`. No version 5 is opened, so `src/`, `include/`, `tests/`, `tools/`, `scripts/`, `cmake/` and `comparison/diff/` may change again; the guards and run logs of versions 1 to 4 stay.
- Rationale: Every run that version 4 defines has been made, logged and published, and its section 5 holds no entry, so its frozen set protects no run still to come. Changes that users need, such as reading a file that is not gzip, touch the decoder and the check, which the frozen set held; D037 had to place the Reader's listener outside `include/` for that reason.
- Alternatives: keeping version 4 open and building every change outside its frozen set (the reader and the check cannot be changed that way); opening a version 5 with no criterion to freeze
