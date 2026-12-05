# Comparison with other implementations

Version 1, written on 2026-12-05 before any comparison run that counts. It fixes how this book's speed is compared, on the same machine and the same input, with four other open-source books for Nasdaq TotalView-ITCH 5.0: which programs run, how they are built and timed, when a run is valid, how the figures are formed, and what is published. It is frozen by the annotated tag `compare-v1` (section 12); until that tag exists it may change.

Terms:

- **Frame**: one record of a file: a two-byte big-endian length, then that many bytes. A **message** is a frame whose length is not zero.
- **Correctness run**: a run of `itchl3 check` over a whole file. Its report, committed in this repository, gives the file's message count, its decompressed size and its peak of live orders. Section 7 names the report of each file.
- **Entry**: one program of section 2. **Run**: one process of one entry on one file. **Round**: every entry run once. **Slot**: the runs of every entry on one file and one machine (section 6).
- **This book**: the book that `itchl3` builds, from this repository.

## 1. Purpose and limits

The comparison measures throughput: messages per second for decoding a whole file that is already decompressed in memory and building the order book of every symbol in it, with no output. Every entry runs on the same machine, from the same bytes, under the same clock and the same rounds.

It does not claim:

- that the other books are correct: a run is checked by its message count only (section 5);
- per-message latency: measuring it would need code inside the other programs' loops;
- the other programs' best speed: each is built as its author publishes it and is not tuned here;
- equal work: the entries keep different state (section 10), and a figure is the time an entry takes for what it does;
- a ranking: two entries are called different only when their ranges share no value (section 6), and no threshold applies;
- anything about other machines: figures from the pod and from the laptop are not compared with each other.

## 2. Entries

Each outside implementation is pinned to the commit that `git ls-remote` gave for its default branch on 2026-12-04 at 23:58:18Z. `comparison/pins.txt` holds the four commits and the ten repositories that CppTrader's build fetches, read at 00:00:11Z on 2026-12-05. No outside code is in this repository: `comparison/fetch_build.sh` clones each repository at its commit.

| Entry | Implementation, commit | Licence | Through |
|---|---|---|---|
| `itchl3-book` | this repository, the commit of the tag `compare-v1` | MIT | `itchl3 bench FILE --mode book --levels sorted --peak P --arena-touch T` (PROTOCOL.md version 2, section 6.3) |
| `itchl3-harness` | the same | MIT | `itchl3::Book<SortedLevels>` without a listener, every frame passed to `on_payload` (`comparison/drivers/itchl3.cpp`) |
| `cpptrader-market-manager` | [chronoxor/CppTrader](https://github.com/chronoxor/CppTrader) `d9625c83e4d592eff65281b00e3e79348d413eeb` | MIT | `performance/market_manager.cpp` (`comparison/drivers/cpptrader.cpp`) |
| `cpptrader-optimized` | the same | MIT | `performance/market_manager_optimized.cpp` |
| `cpptrader-aggressive` | the same | MIT | `performance/market_manager_optimized_aggressive.cpp` |
| `charles-cooper` | [charles-cooper/itch-order-book](https://github.com/charles-cooper/itch-order-book) `095ac97ef46c72411a62dd9148d96d2e3ace3305` | BSD-3-Clause, with a clause that withholds the licence from machine-learning training programs | the functions of `order_book.h` and the decoders of `itch.h` (`comparison/drivers/charles_cooper.cpp`) |
| `groovg` | [groovg/itch-book](https://github.com/groovg/itch-book) `b502b002abf650760b79c010b3ae3a8f82896ae8` | MIT | `itch::parse` into `itch::BookManager<>`, as its README shows for C++ (`comparison/drivers/groovg.cpp`) |
| `itchcpp` | [bbalouki/itchcpp](https://github.com/bbalouki/itchcpp) `c77aec5271df909855fe4010908e207aed0bc55e` | MIT | `itch::Parser::parse`, each message passed to `itch::book::BookManager::process`, as its README shows (`comparison/drivers/itchcpp.cpp`) |

This book enters twice. `itchl3-book` is the mode that PROTOCOL.md version 2 section 9 names for this comparison; it keeps its own loader and its own clock (section 4). `itchl3-harness` runs the same book on the harness of the other entries, so the two show whether the harness and the mode agree.

CppTrader enters three times, once for each market manager it publishes as a separate class with its own timed program. Its three programs in `performance/` define their handler classes and a `main()` in one source file; the driver compiles that file unchanged, with `main` renamed by a macro so that the driver's own `main()` can run, and builds the objects that `main()` builds.

charles-cooper's `main.cpp` reads standard input through its own buffered reader. Its driver walks the frames of the buffer instead and applies each message as `main.cpp` does: the seven order messages call `order_book::add_order`, `execute_order`, `cancel_order`, `delete_order` and `replace_order`; the other fourteen types that its `itch_t` names change nothing; any other type stops `main.cpp` (`main.cpp:148-150`) and so is a capacity (section 4). `main.cpp:51` sizes the order map before the first message, to the largest reference its author had seen, times two; the driver sizes it to the file's largest new reference, before the timed part. The licence's added clause concerns training programs; running the code is outside it, and none of its code is copied here.

martinobdl/ITCH builds one symbol per run and MeatPy is written in Python; neither enters.

## 3. Builds

- Compiler: GCC 13.3.0, the default of Ubuntu 24.04, on both machines. No compiler and no package is installed for one implementation, and no source file of an implementation is changed. CMake is the one the machine has: 4.5.1 on the laptop, Ubuntu 24.04's package on the pod.
- Each implementation is built with the commands its repository publishes, in its own directory, by `comparison/fetch_build.sh`:

| Implementation | Published build | Where it is published |
|---|---|---|
| CppTrader | the packages `binutils-dev` and `uuid-dev`; `gil update`, which clones the repositories its `.gitlinks` files name; `cd build && ./unix.sh` (CMake, Release, `make -j4`, its tests, install) | README.md:56-79 |
| charles-cooper | `./build.sh`: a `clang++` line, then `g++ -O3 -march=native -std=c++1y main.cpp bufferedreader.cpp` | README.md:7, build.sh |
| groovg | `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`, `cmake --build build`, `ctest --test-dir build` | README.md:271-273 |
| itchcpp | `cmake -S . -B build -DITCH_CXX_STANDARD=23 -DCMAKE_BUILD_TYPE=Release`, `cmake --build build --config Release`: the commands its benchmark figures come from, without `-DITCH_BUILD_BENCHMARKS=ON`, which only adds its benchmark programs | README.md:749-750 |
| this repository | `cmake --preset native`, `cmake --build --preset native` (`-O3 -march=native -DNDEBUG`) | CMakePresets.json |

- `gil` is not installed: `comparison/fetch_build.sh` makes the layout `gil update` makes, each repository named in a `.gitlinks` file cloned once at its first path and every later path a symbolic link to that clone, with every repository at its commit in `comparison/pins.txt` instead of its branch head. CppTrader's two packages are installed on neither machine: its build stops where it needs them, and its three entries are not run (section 8).
- charles-cooper's `build.sh` does not stop at an error; its `clang++` line fails where clang is not installed, and its `g++` line is the build.
- Each driver is compiled with the compile options that its implementation's own build gives one of its targets, warning options left out, and linked with the libraries that build made: CppTrader, the target of the `performance/` program the entry runs; groovg, `book_throughput`; itchcpp, `itch`; this repository, `itchl3_book`; charles-cooper, the options of its `g++` line, which the script checks are still those written here. The harness (`comparison/harness.cpp`) links with this repository's `itchl3_book` and zlib-ng.
- `comparison/fetch_build.sh EXT_DIR` writes `EXT_DIR/build.txt`, one line per implementation and driver: built, or failed with the first compiler, CMake or make error of its log. An entry whose implementation or driver did not build is not run, with that line.

## 4. Input and timing

Every entry but `itchl3-book` runs on the harness:

1. The loader inflates the gzip file with zlib-ng, through this repository's `GzipReader`, which checks every member's CRC-32 and length, into one buffer of exactly the decompressed size the correctness run reported; a stream of any other length stops the run.
2. The loader walks the frames once and records the message count, the types present, and the largest stock locate code, new order reference and price, which only the capacity checks below read. A frame cut by the end of the buffer stops the run.
3. Setup builds the implementation's structures: its constructors, and any sizing its own program does before the first message.
4. The timed part is one call that passes the whole buffer to the implementation and returns the message count it reports. Before and after it the harness reads `clock_gettime(CLOCK_MONOTONIC)`; the rate is the reported count times 10^9 divided by the nanoseconds between the two readings, rounded down to an integer.

None of steps 1 to 3 is timed. Each run is a new process, pinned with `taskset -c CPU` to the slot's CPU.

`itchl3-book` loads the file into memory with its own loader before timing, times framing, decoding and the book block by block with the time stamp counter calibrated against `CLOCK_MONOTONIC` over 1 s before and after the run, and computes the state digests outside the timed part (PROTOCOL.md version 2, sections 6.3 and 6.4). `--peak` is the correctness run's peak of live orders; `--arena-touch` is 64 on a file whose name holds `NASDAQ_ITCH` and 8 on one whose name holds `BX_ITCH`. `itchl3-harness` sizes its book the same way.

**Capacities.** Where an implementation's code has a fixed capacity that it does not check, or its program stops at a value, the driver checks the file against it in setup, from step 2, and a file over it stops the run before the timed part with exit status 4 and the capacity named:

| Entry | Capacity |
|---|---|
| `cpptrader-optimized`, `cpptrader-aggressive` | every new order reference below 300,000,000 and every stock locate code below 10,000, the sizes of the arrays that `MarketManagerOptimized` indexes unchecked (`market_manager_optimized.cpp:380-382`, `market_manager_optimized_aggressive.cpp:210-211`) |
| `charles-cooper` | every message type in `itch_t` (`itch.h:4-26`); stock locate codes below 16,384 (`order_book.h:199`); Add Order references below INT32_MAX (`main.cpp:83`); new references within 32 bits (`order_book.h:128`); prices below INT32_MAX (`order_book.h:63`, `main.cpp:28`) |

**Memory.** The runner records each run's peak resident memory, the `ru_maxrss` that `wait4` returns for the process; it includes the decompressed input. The harness also records the resident memory after loading and after setup, and the minor and major page faults of the timed part. None of these is judged.

## 5. Validity

A run is valid only if all of these hold:

- its exit status is 0;
- the message count it reports equals the correctness run's count of the file;
- the CPUs it may run on, as `sched_getaffinity` reports them, are the slot's CPU alone;
- on the laptop: the other CPUs were busy, summed over them, for at most 5% of the wall time of the timed part, by the user, nice, system, irq and softirq ticks of `/proc/stat` read just before and just after it (for `itchl3-book`, over its whole measurement, as PROTOCOL.md version 2 section 6.7 reads them); on the pod the ticks are recorded and not judged, since `/proc/stat` there covers a shared host;
- its peak resident memory was recorded;
- for `itchl3-book` also: its mode is `book` and its levels `sorted`; it was built from the slot's commit and a clean tree; its two counter calibrations differ by at most 0.1% of the smaller; it counted cycles (PROTOCOL.md version 2, section 6.7).

The count each entry reports: `itchl3-book`, its `messages`; CppTrader, `MyITCHHandler::messages()` of the program it runs, which counts every message its handler received except unknown ones; groovg, `ParseResult::messages`, which leaves out frames of an unknown type or a wrong length; itchcpp, the messages its parser passed to the callback; `charles-cooper` and `itchl3-harness`, the frames their driver passed to the implementation, since their loop is the driver's.

A run stopped at a capacity is not valid; it says so with the capacity.

## 6. Rounds and figures

- A slot runs the entries of section 2 that have a program, in that order. First, one warm-up run of each, in the list's order, not counted; its validity decides nothing and it is not repeated, except that an entry whose warm-up run stopped at a capacity is not run in the rounds and is not run on that file, with the capacity named.
- Then 10 rounds. Round r runs the list once, starting from its entry number ((r - 1) mod n) + 1, where n is the number of entries, and wrapping round. The schedule is written to the slot's `schedule.txt` before the first run.
- An invalid run in rounds 1 to 10 is repeated at the end of its round, at most twice per entry in a slot; a valid repeat counts for its round, and every attempt is kept.
- Figures per entry: the median of the rate over its valid rounds (for an even number, the mean of the two middle values, rounded down), with the minimum and the maximum; and the same three of its peak resident memory. An entry gets figures only with at least 8 valid rounds of 10; otherwise it is not run on that file, with its number of valid rounds and the reasons of its invalid runs.
- Two entries are called different only if their ranges, from minimum to maximum, share no value; otherwise no difference is shown. No threshold applies.
- On each file and machine, the first slot started counts, whole or partial: rounds it did not run count as invalid. A later slot on the same file and machine is reported beside it and never replaces it.
- `comparison/slot.sh` runs a slot and `comparison/slot.py` forms its figures; `tools/bench_summary.py` gives the median, range and overlap rules, the ones PROTOCOL.md version 2 section 6.5 uses.

## 7. Machines and files

| Machine | Files, in this order | Correctness run (report) |
|---|---|---|
| The laptop | `20191230.BX_ITCH_50.gz`, `20200130.BX_ITCH_50.gz` | `bench-results/dev-slot-1/slot.check.json`, `bench-results/held-out/bx/check.json` |
| The pod | `12302019.NASDAQ_ITCH50.gz`, `01302020.NASDAQ_ITCH50.gz` | `bench-results/final/check.json`, `bench-results/held-out/main/check.json` |

**The laptop.** Intel Core Ultra 7 256V, 8 threads, AVX2 without AVX-512, 16 GB; Windows 11; WSL2 with Ubuntu 24.04, 8 CPUs and about 11 GiB of memory; GCC 13.3.0. Each slot runs in a period when nothing else runs on it. Its preconditions are those of PROTOCOL.md version 2 section 6.6, checked once at the slot's start by `scripts/precheck.sh` in WSL and `scripts/precheck.ps1` on Windows: WSL up for at least 300 s, WSL's 1-minute load average below 0.50, Windows' total CPU use below 10.00% over at least 59 one-second samples, mains power, and the Windows check written at most 3 minutes before the WSL check and not after it. A failed check runs nothing; the check is repeated after 5 minutes, and after three failures no slot starts that day. Runs are pinned to CPU 2. The main-market files take 8.3 and 13.0 GB decompressed, too much of WSL's memory with a book beside them, so the laptop runs the two BX files only.

**The pod.** One Runpod CPU pod, memory-optimised, of type `cpu3m` if Runpod offers it that day, otherwise `cpu5m`, with 4 vCPUs, 32 GB of memory and a container disk of 30 GB, from the image `ubuntu:24.04`; its type, CPU model, hourly price and image digest are recorded when it is created. `comparison/pod.sh`, run in it as root and detached from the connection that starts it, installs `build-essential`, `cmake`, `git`, `curl`, `ca-certificates`, `python3`, `gzip` and `util-linux` from Ubuntu's archive and records their versions, and stops unless GCC is 13.3.0; clones this repository at the tag `compare-v1`; runs `comparison/fetch_build.sh`; fetches the four files from emi.nasdaq.com itself with `scripts/fetch.sh development`, `final`, `held-out-bx` and `held-out-main`, in that order, as that script requires, running `itchl3 check` on the development BX file before `final` because `fetch.sh final` reads its report, and stops if a file's SHA-256 differs from DATA.md's; deletes the two BX files; runs one slot on each main-market file with `scripts/precheck_container.sh` in place of the preconditions (it records uptime, load, the control group's CPUs, CPU quota and memory limit and the processes, and checks nothing) and without the busy check; packs its records after checking that none is named as a data file or a decompressed copy and none is larger than 16 MiB; deletes the data files; and prints `compare pod: done` with the pack's SHA-256. Each step leaves a marker, so a second call resumes after the last finished step; a slot that started and did not end is summarised as it stands and not run again. Runs are pinned to CPU 2 if the container may run on it, otherwise to the second-lowest CPU it may run on, or the only one (PROTOCOL.md version 2, section 10.3). The files and everything derived from them stay in the pod and are deleted with it; only the pack is copied out (DATA.md).

**Memory.** A run that exceeds the machine's memory is killed by the kernel (signal 9) and is not valid; an entry with fewer than 8 valid rounds for that reason is not run on that file, and its reason names the machine's memory (32 GB on the pod, about 11 GiB in WSL on the laptop).

## 8. Test runs before the tag

Before the tag, the drivers are tested on `20191230.BX_ITCH_50.gz` on the laptop: every entry with a program, a warm-up and one round (`comparison/slot.py run ... --rounds 1`), each count checked. These runs are tests: their times are never reported as results, and their records are kept outside `bench-results/`.

The test build on the laptop, 2026-12-05 (`comparison/fetch_build.sh`, the commits of section 2):

- CppTrader failed: `modules/CppCommon/source/system/uuid.cpp:21:10: fatal error: uuid/uuid.h: No such file or directory`, the header of `uuid-dev`. Its three entries have no program and are not run on the laptop. Each of its driver's three sources passed the compiler's syntax check against CppTrader's headers with the options of its target; none could be linked or run.
- charles-cooper, groovg, itchcpp and this repository built, groovg's five tests passed, and the five other drivers built.

The test runs, three times the same day, from 00:20:40Z, 00:29:32Z and 00:36:03Z: the five entries with a program each reported 29,156,757 messages, the correctness run's count, in each warm-up and each round, and every run was valid; the busy check was not applied, since other work ran on the laptop. Peak resident memory, the largest of each entry's six runs, with the decompressed input of 862,946,629 bytes included:

| Entry | Peak resident memory on `20191230.BX_ITCH_50.gz` |
|---|---|
| `itchl3-book` | 1,100,976,128 bytes |
| `itchl3-harness` | 887,525,376 bytes |
| `charles-cooper` | 1,939,181,568 bytes |
| `groovg` | 1,129,979,904 bytes |
| `itchcpp` | 997,998,592 bytes |

Estimated peaks on the pod's files, to check that each entry fits in 32 GB: the decompressed input, plus the entry's structures measured above (its peak less the input), each grown by the quantity it scales with. `itchl3-harness`: pool and index sized from `--peak` (64 MiB each on either main-market file), 64 MiB of arena touched, and the levels. `itchl3-book`: the same, but its loader grows one vector by doubling, so its peak is the moment it holds the old and the new block, twice 4 GiB and twice 8 GiB. `charles-cooper`: 12 bytes per order reference up to the file's largest new reference; the largest on `01302020.NASDAQ_ITCH50.gz` was not read and is taken as 2.2 times its number of new references, the ratio on `12302019.NASDAQ_ITCH50.gz`. `groovg`: its README's 1.4 GB of structures on `12302019.NASDAQ_ITCH50` (README.md:489), scaled for the other file by its number of new references. `itchcpp`: its structures times the ratio of peaks of live orders, 1,924,078 to 76,126. CppTrader's entries are left out (above); on `12302019.NASDAQ_ITCH50.gz` its two optimized managers would stop at their capacity of section 4, which new references above 300,000,000 exceed.

| Entry | `12302019.NASDAQ_ITCH50.gz` (8.3 GB decompressed) | `01302020.NASDAQ_ITCH50.gz` (13.0 GB) |
|---|---|---|
| `itchl3-book` | about 8.6 GB | about 17.2 GB |
| `itchl3-harness` | about 8.5 GB | about 13.2 GB |
| `charles-cooper` | about 12 GB | about 19 GB |
| `groovg` | about 9.7 GB | about 15 GB |
| `itchcpp` | about 12 GB | about 16 GB |

## 9. What is recorded and published

Under `bench-results/compare/`, committed after each slot:

- `tag.txt`: the output of `git ls-remote origin refs/tags/compare-v1` and the time from `date -u`, written right after the tag is pushed and committed before the first slot;
- `laptop/build.txt` and `pod/build.txt`, and from the pod `pod.txt` (system, CPUs, memory, control group limits), `packages.txt`, `commit.txt` and the four files' `.fetch.txt` records;
- one directory per slot, `laptop/20191230.BX`, `laptop/20200130.BX`, `pod/12302019.NASDAQ` and `pod/01302020.NASDAQ`, with what the slot wrote: `slot.json` (file, counts, CPU, commit, entries and the reasons of those without a program), `schedule.txt`, `machine.txt`, `precheck.txt`, `runs/` with each run's JSON and standard error, `runs.jsonl` with every attempt, its peak memory and its validity, `summary.json` with the figures, and `itchl3-runlog.jsonl` with the lines `itchl3` appended to this tree's run logs during the slot. On the laptop the Windows precheck is kept beside them. Before publishing, the WSL user's home path in these files is written `/home/user`, by script; nothing else is changed.

Published: per file and machine, each entry's median, minimum and maximum rate and peak memory, or "not run" with its reason; the pairs called different; the feature table of section 10 and the authors' own figures beside it. Not published: messages, prices, order references or rows of any book; no decompressed copy is written.

## 10. What each entry does

From each implementation's code at its commit. Line numbers are those of that commit.

| Entry | Orders one by one in each level | Message types recognised | A book for every symbol | Checked against another implementation |
|---|---|---|---|---|
| `itchl3-book`, `itchl3-harness` | yes, a queue per level (`include/itchl3/orders.hpp:17-22`) | the 22 of TotalView-ITCH 5.0 as of 2019 (`include/itchl3/messages.hpp:424`) | yes | yes: R-b against martinobdl/ITCH and MeatPy, and R-a against the exchange's executions, on four files (PROTOCOL.md sections 4 and 5, BENCHMARKS.md) |
| `cpptrader-market-manager` | yes, an order list per level (`include/trader/matching/level.h:78-81`) | 21, no Operational Halt, which goes to its unknown-message handler (`source/trader/providers/nasdaq/itch_handler.cpp:110-152`) | yes, one per Stock Directory message (`performance/market_manager.cpp:93`) | none found: unit tests on its own messages (`tests/test_itch_handler.cpp:58`, `tests/test_market_manager.cpp:124`) |
| `cpptrader-optimized` | no: per level, shares and an order count (`performance/market_manager_optimized.cpp:38-44`) | 21, as above | yes, in an array of 10,000 by stock locate (`performance/market_manager_optimized.cpp:381`) | none found |
| `cpptrader-aggressive` | no: per level, price and shares (`performance/market_manager_optimized_aggressive.cpp:20-24`); prices are cast to `int32_t` (`:384-385`) | 21, as above | yes, as above (`:210`) | none found |
| `charles-cooper` | no: per level, price and quantity (`order_book.h:117-124`) | 21, no Operational Halt (`itch.h:4-26`); fields decoded for the seven order messages only (`itch.h:119-224`) | yes, 16,384 books by stock locate (`order_book.h:199`, `:336`) | none found; no tests in the repository |
| `groovg` | yes, a queue per level (`include/itch/book.hpp:14-18`, `:46-52`) | 23, with Direct Listing with Capital Raise (`include/itch/messages.hpp:18-42`) | yes (`include/itch/book_manager.hpp:82-96`) | against its own second book on synthetic feeds (`test/differential_test.cpp`, `test/reference.hpp:29`); its README reports agreement with Databento's XNAS.ITCH feed (README.md:19), not checked here |
| `itchcpp` | yes, a queue per level (`include/itch/book/l3_book.hpp:185-201`) | 23, with Direct Listing with Capital Raise (`include/itch/messages.hpp:33-424`) | yes, unless restricted to chosen symbols (`src/book/book_manager.cpp:28-44`) | none found: unit tests on hand-made messages (`tests/book/test_book.cpp`) |

The authors' own figures, each from a different machine, file and harness, and not comparable with the figures of this comparison or with each other:

- CppTrader, README.md:111-255: on `01302017.NASDAQ_ITCH50`, 283,238,832 messages, Intel Core i7-4790K at 4.0 GHz, Windows 8: market manager 3,232,727, optimized 8,293,747 and aggressive 9,751,044 messages per second; no date of measurement.
- charles-cooper, README.md:1: about 61 ns per message, 16 million per second, on a 2012 Intel Core i7-3820; no file and no date.
- groovg, README.md:401-489: on `12302019.NASDAQ_ITCH50` in memory, its default book: 16.4 million messages per second on a Ryzen 7 9700X with gcc 13.3 on an isolated core, 17.3 million on a Ryzen 9 9950X3D desktop; no date beyond the README's.
- itchcpp, README.md:724-740: `BookManager::process` at about 150 MiB/s on a synthetic stream of 100 symbols, x86-64 at 1.70 GHz, Clang 22; no date beyond the README's.

## 11. Not run

An entry is not run on a file, with the reason published, when: its implementation or its driver did not build (the first error); it could not be driven through its public interface without changing its source; a capacity of section 4 stopped it; it had fewer than 8 valid rounds of 10, a run killed by the kernel for memory included; or the file's SHA-256 differed from DATA.md's, in which case no entry runs on it. Not run is never counted as a figure.

## 12. Freeze and changes

- The annotated tag `compare-v1` is made on a commit of `main` that holds this document and `comparison/`, and is pushed before the first slot that counts; `tag.txt` (section 9) is committed before that slot. The comparison runs this repository at that commit.
- Frozen by the tag: sections 1 to 12 of this document, `comparison/` with its pins, and what they use from PROTOCOL.md version 2's frozen set (`tools/bench_summary.py`, `scripts/fetch.sh`, `scripts/precheck.sh`, `scripts/precheck.ps1`, `scripts/precheck_container.sh`, and this repository's sources and build files).
- After the tag they change only to fix a defect: code that does not do what this text states. Each fix is a dated entry below that names the defect, the text the code broke and a test on synthetic input or the development BX file that fails without the fix and passes with it. A slot run after a fix is reported beside the slot that counts and never replaces it.
- These are not defects and are reported as found: a slower figure, an invalid run, an entry not run, a build that fails, a capacity reached.
- No entry, pin, build command, validity rule, round rule or figure rule is added or changed after the tag.

| Date | Section | Change | Evidence |
|---|---|---|---|
| | | | |

None at the time of writing.
