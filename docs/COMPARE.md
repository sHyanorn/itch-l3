# Comparison with other implementations

Version 1, written on 2026-12-05 before any comparison run that counts. It fixes how this book's speed is compared, on the same machine and the same input, with four other open-source books for Nasdaq TotalView-ITCH 5.0: which programs run, how they are built and timed, when a run is valid, how the figures are formed, and what is published. It is frozen by the annotated tag `compare-v1` (section 12); until that tag exists it may change.

Terms:

- **Frame**: one record of a file: a two-byte big-endian length, then that many bytes. A **message** is a frame whose length is not zero.
- **Correctness run**: a run of `itchl3 check` over a whole file. Its report, committed in this repository, gives the file's message count, its decompressed size and its peak of live orders. Section 7 names the report of each file.
- **Entry**: one program of section 2. **Run**: one process of one entry on one file. **Round**: every entry run once. **Slot**: the runs of every entry on one file and one machine (section 6).
- **This book**: the book that `itchl3` builds, from this repository.

## 1. Purpose and limits

The comparison measures throughput: messages per second for decoding a whole file that is already decompressed in memory and building the order book of every symbol in it, with no output. Every entry runs on the same machine, from the same bytes and in the same rounds. Every entry but `itchl3-book` is timed by `CLOCK_MONOTONIC` around one call; `itchl3-book` is timed by its own time stamp counter, calibrated against `CLOCK_MONOTONIC` (section 4).

It does not claim:

- that the other books are correct: a run is checked by its message count only (section 5);
- per-message latency: measuring it would need code inside the other programs' loops;
- the other programs' best speed: each is built as its author publishes it and is not tuned here;
- equal work: the entries keep different state (section 10), and a figure is the time an entry takes for what it does;
- a ranking: two entries are called different only when their ranges share no value (section 6), and no threshold applies;
- anything about other machines: every figure comes from one rented container on a shared host (section 7);
- anything about the held-out main file `01302020.NASDAQ_ITCH50.gz`: its slot would take longer than the pod's time allows, and `12302019.NASDAQ_ITCH50.gz` already answers the question on a full-market day, so it is not in the comparison.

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

charles-cooper's `main.cpp` reads standard input through its own buffered reader. Its driver walks the frames of the buffer instead and applies each message as `main.cpp` does: the seven order messages call `order_book::add_order`, `execute_order`, `cancel_order`, `delete_order` and `replace_order`; the other fourteen types that its `itch_t` names change nothing; any other type stops `main.cpp` (`main.cpp:148-150`) and so is a capacity (section 4). Before the first message, the driver sizes the order map as `main.cpp:51` does, to 368,237,951 entries, twice the largest reference its author had seen; `add_order` grows the map past that size on its own (`order_book.h:163-169`), so a larger reference is no capacity. The licence's added clause concerns training programs; running the code is outside it, and none of its code is copied here.

martinobdl/ITCH builds one symbol per run and MeatPy is written in Python; neither enters.

## 3. Builds

- Compiler: GCC 13.3.0, the default of Ubuntu 24.04. No compiler is installed or changed for one implementation, and no source file of an implementation is changed. The packages an implementation's own build instructions require are installed with the others (section 7): CppTrader's `binutils-dev` and `uuid-dev`. CMake is Ubuntu 24.04's package.
- Each implementation is built with the commands its repository publishes, in its own directory, by `comparison/fetch_build.sh`:

| Implementation | Published build | Where it is published |
|---|---|---|
| CppTrader | the packages `binutils-dev` and `uuid-dev`; `gil update`, which clones the repositories its `.gitlinks` files name; `cd build && ./unix.sh` (CMake, Release, `make -j4`, its tests, install) | README.md:56-79 |
| charles-cooper | `./build.sh`: a `clang++` line, then `g++ -O3 -march=native -std=c++1y main.cpp bufferedreader.cpp` | README.md:7, build.sh |
| groovg | `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`, `cmake --build build`, `ctest --test-dir build` | README.md:271-273 |
| itchcpp | `cmake -S . -B build -DITCH_CXX_STANDARD=23 -DCMAKE_BUILD_TYPE=Release`, `cmake --build build --config Release`: the commands its benchmark figures come from, without `-DITCH_BUILD_BENCHMARKS=ON`, which only adds its benchmark programs | README.md:749-750 |
| this repository | `cmake --preset native`, `cmake --build --preset native` (`-O3 -march=native -DNDEBUG`) | CMakePresets.json |

- `gil` is not installed: `comparison/fetch_build.sh` makes the layout `gil update` makes, each repository named in a `.gitlinks` file cloned once at its first path and every later path a symbolic link to that clone, with every repository at its commit in `comparison/pins.txt` instead of its branch head.
- charles-cooper's `build.sh` does not stop at an error; its `clang++` line fails where clang is not installed, and its `g++` line is the build.
- Each driver is compiled with the compile options that its implementation's own build gives one of its targets, warning options left out, and linked with the libraries that build made: CppTrader, the target of the `performance/` program the entry runs; groovg, `book_throughput`; itchcpp, `itch`; this repository, `itchl3_book`; charles-cooper, the options of its `g++` line, which the script checks are still those written here. The harness (`comparison/harness.cpp`) links with this repository's `itchl3_book` and zlib-ng.
- On the test pod of section 8, with the packages of section 7, every implementation, CppTrader included, built as published, and every driver built.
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
- its peak resident memory was recorded;
- for every entry but `itchl3-book`: its timed part measured more than 0 ns;
- for `itchl3-book`, the checks of PROTOCOL.md version 2 section 6.7 that apply to a `book` run: its mode is `book` and its levels `sorted`; it was built from the slot's commit, the commit the pod's clone is at (`git rev-parse HEAD`, recorded in `slot.json`), and from a clean tree; its two counter calibrations differ by at most 0.1% of the smaller; it counted cycles; its state digests equal the correctness run's; it touched the arena section 4 gives it.

The count each entry reports: `itchl3-book`, its `messages`; CppTrader, `MyITCHHandler::messages()` of the program it runs, which counts every message its handler received except unknown ones; groovg, `ParseResult::messages`, which leaves out frames of an unknown type or a wrong length; itchcpp, the messages its parser passed to the callback; `charles-cooper` and `itchl3-harness`, the frames their driver passed to the implementation, since their loop is the driver's.

Recorded and not judged: the busy ticks of the other CPUs over the timed part (for `itchl3-book`, over its whole measurement), from the user, nice, system, irq and softirq ticks of `/proc/stat`, which in a container cover the whole shared host (PROTOCOL.md version 2, section 10.3).

A run stopped at a capacity is not valid; it says so with the capacity.

## 6. Rounds and figures

- An entry has a program when its implementation and its driver built (section 3); for `itchl3-book`, when this repository built. A slot runs the entries of section 2 that have a program, in that order; n is their number. First, one warm-up run of each, in the list's order, not counted; its validity decides nothing and it is not repeated: an entry whose warm-up run failed for any other reason runs its rounds. The exception: an entry whose warm-up run stopped at a capacity is not run in the rounds and is not run on that file, with the capacity named; it keeps its places in the schedule, n does not change, and its turns are skipped.
- Then 10 rounds. Round r runs the list once, starting from its entry number ((r - 1) mod n) + 1, where n is the number of entries, and wrapping round. The schedule is written to the slot's `schedule.txt` before the first run.
- An invalid run in rounds 1 to 10 is repeated at the end of its round, at most twice per entry in the whole slot, not per round; the repeats at the end of a round run in the order their entries ran in it; a valid repeat counts for its round, and every attempt is kept.
- Figures per entry: the median of the rate over its valid rounds (for an even number, the mean of the two middle values, rounded down), with the minimum and the maximum; and the same three of its peak resident memory. An entry gets figures only with at least 8 valid rounds of 10; otherwise it is not run on that file, with its number of valid rounds and the reasons of its invalid runs.
- Two entries with figures on the same file, `itchl3-book` and `itchl3-harness` included, are called different only if their ranges of rate, from minimum to maximum, share no value; otherwise no difference is shown. Memory figures are reported and not compared. No threshold applies.
- On each file and machine, the first slot started counts, whole or partial: rounds it did not run count as invalid. A later slot on the same file and machine is reported beside it and never replaces it.
- `comparison/slot.sh` runs a slot and `comparison/slot.py` forms its figures; `tools/bench_summary.py` gives the median, range and overlap rules, the ones PROTOCOL.md version 2 section 6.5 uses.

## 7. The machine and the files

Every slot runs on one Runpod CPU pod, memory-optimised, of type `cpu3m` if Runpod offers it that day, otherwise `cpu5m`, with 4 vCPUs, 32 GB of memory and a container disk of 30 GB, from the image `ubuntu:24.04` with the start command `sleep infinity`. Its type, cloud, data centre, hourly price and image digest are read from Runpod (`get-pod`) by whoever creates it, right after it is created, and committed in `bench-results/compare/pod/created.txt` before the comparison starts; `comparison/pod.sh` records the CPU model and the control group's limits itself. The three files run in the order of this table:

| File | Correctness run (report) |
|---|---|
| `20191230.BX_ITCH_50.gz` | `bench-results/dev-slot-1/slot.check.json` |
| `20200130.BX_ITCH_50.gz` | `bench-results/held-out/bx/check.json` |
| `12302019.NASDAQ_ITCH50.gz` | `bench-results/final/check.json` |

`comparison/pod.sh`, run in the pod as root and detached from the connection that starts it, uses nothing from the image beyond its base system and takes no credential. In order:

1. It installs `build-essential`, `cmake`, `git`, `curl`, `ca-certificates`, `python3`, `gzip`, `util-linux`, `procps`, `binutils-dev` and `uuid-dev` from Ubuntu's archive, records their versions, and stops unless GCC is 13.3.0.
2. It clones this repository at the tag `compare-v1` and runs `comparison/fetch_build.sh`.
3. It fetches the three files from emi.nasdaq.com itself with `scripts/fetch.sh development`, `final` and `held-out-bx`, in that order, as that script requires, and requests no other data file; before each, `scripts/fetch.sh` also requests the `.md5sum` file the directory lists beside it. The slots therefore run in another order than the fetches; it runs `itchl3 check` on the development BX file before `final`, because `fetch.sh final` reads its report. A file whose SHA-256 differs from DATA.md's stops it.
4. It runs one slot on each file, in the order of the table, with `scripts/precheck_container.sh` in place of the preconditions: it records uptime, load, the control group's CPUs, CPU quota and memory limit and the processes, and checks nothing. Runs are pinned to CPU 2 if the container may run on it, otherwise to the second-lowest CPU it may run on, or the only one (PROTOCOL.md version 2, section 10.3).
5. It packs its records, after checking that none is named as a data file or a decompressed copy and none is larger than 16 MiB, deletes the data files, and prints `compare pod: done` with the pack's SHA-256.

The test pod of section 8 ran these steps, on the development BX file only, with this image and type. Each step leaves a marker, so a second call skips the steps that finished. In the fetch step a file that an earlier call fetched whole is not fetched again, and what an interrupted download left is removed before the file is fetched. A slot that started and did not end is summarised as it stands and not run again; one stopped before its first run ended is summarised as a slot with no run. The files and everything derived from them stay in the pod and are deleted with it; only the pack is copied out (DATA.md).

**Memory.** A run killed by a signal is not valid, and its reason names the signal. The kernel sends signal 9 to a run that exceeds the pod's memory; for signal 9 the reason also names the memory the pod gives the runs, its control group's limit of 32 GB, which each slot records in `slot.json`. An entry with fewer than 8 valid rounds is not run on that file, with those reasons.

## 8. Test runs before the tag

Test runs check that every entry builds, runs and reports the file's count. Their times are never reported as results, and their records are kept outside `bench-results/`.

**On the laptop**, 2026-12-05, with the commits of section 2: CppTrader's build stopped at `modules/CppCommon/source/system/uuid.cpp:21:10: fatal error: uuid/uuid.h: No such file or directory`, since `uuid-dev` is not installed there; its driver's three sources passed the compiler's syntax check against its headers with the options of each target. charles-cooper, groovg, itchcpp and this repository built, groovg's five tests passed, and the other four drivers built. On `20191230.BX_ITCH_50.gz`, a warm-up and one round (`comparison/slot.py run ... --rounds 1`), three times, from 00:20:40Z, 00:29:32Z and 00:36:03Z: the five entries with a program each reported 29,156,757 messages, the correctness run's count, in every run, and every run was valid. In these runs charles-cooper's order map was sized to the file's largest reference. A fourth test, from 00:48:32Z, ran the test mode of `comparison/pod.sh` below with a local copy of the file and without installation or download: the same five entries, the same counts, every run valid, and charles-cooper's map sized as section 2 says. Their peak memory is in the table below.

**On a test pod**, before the tag: `COMPARE_POD_TEST=1 COMPARE_REF=COMMIT bash comparison/pod.sh WORK` clones this repository at COMMIT, installs, runs `comparison/fetch_build.sh`, fetches and checks the development BX file only, runs a warm-up and one round of every entry on it, packs its records into `compare-pod-test.tar.gz` and prints `compare pod test: done` with the pack's SHA-256. The test pod is of the same type as the pod of section 7, with 4 vCPUs and 32 GB of memory: `cpptrader-optimized` alone allocates 9.6 GB in its constructor (`market_manager_optimized.cpp:382`). With `COMPARE_POD_TEST_FINAL=1` as well, the test mode fetches the development and the final file, in that order, and runs the warm-up and the round on `12302019.NASDAQ_ITCH50.gz` only, packing into `compare-pod-test-final.tar.gz`: PROTOCOL.md version 2 section 9 asks for the drivers to be tested on the development files, and this is the second of them. A driver fixed after a test pod is tested again before the tag.

The test pod ran on 2026-12-05 at commit `479d9f23c8c7f5db6ecfb4fd1d36e4d65b1447cc`: a Runpod `cpu3m` pod in Secure Cloud, US-MD-1, with 4 vCPUs and a memory limit of 32,000,000,000 bytes, the image `ubuntu:24.04`, Ubuntu 24.04.5, kernel 6.8.0, an AMD EPYC 7702P host, GCC 13.3.0 and CMake 3.28.3. The container could run on CPUs 24, 31, 88 and 95, so the runs were pinned to CPU 31, the second-lowest. `comparison/pod.sh` in its test mode ran from 01:15:44Z: the five implementations and the seven drivers built (01:16:28Z to 01:29:18Z), the development BX file was fetched with its DATA.md SHA-256 and checked, and the slot ran from 01:29:37Z to 01:31:56Z. All eight entries, CppTrader's three included, exited with status 0 and reported 29,156,757 messages, the correctness run's count, in the warm-up and in the round, and every run was valid. The host's 1-minute load average was 32.50 at the slot's start, recorded by `scripts/precheck_container.sh` and not judged. The times of these runs are tests, not results.

The test on `12302019.NASDAQ_ITCH50.gz` ran on a second test pod on 2026-12-05 at commit `53723647f7e1bb49c203881f0d3cf885a9a857a0`, of the same type, cloud, data centre, image, system, compiler and CMake as the first, on an AMD EPYC 7702P host. The container could run on CPUs 5, 31, 69 and 95, so the runs were pinned to CPU 31. `comparison/pod.sh` with `COMPARE_POD_TEST=1` and `COMPARE_POD_TEST_FINAL=1` ran from 02:04:51Z: the five implementations and the seven drivers built, the development and the final file were fetched in that order, each with its DATA.md SHA-256, and the slot ran from 02:24:31Z to 02:47:04Z. Six entries exited with status 0 and reported 268,744,780 messages, the correctness run's count, in the warm-up and in the round, and every one of their runs was valid. `cpptrader-optimized` and `cpptrader-aggressive` stopped in the warm-up at their capacity of section 4, a new order reference not below 300,000,000, with exit status 4, and were not run in the round (section 6). The host's 1-minute load average was 38.90 at the slot's start, recorded and not judged. The times of these runs are tests, not results.

Peak resident memory on `12302019.NASDAQ_ITCH50.gz`, the larger of each entry's runs, with the decompressed input of 8,251,407,909 bytes included:

| Entry | The second test pod |
|---|---|
| `itchl3-book` | 8,801,685,504 bytes |
| `itchl3-harness` | 8,459,296,768 bytes |
| `cpptrader-market-manager` | 8,704,172,032 bytes |
| `cpptrader-optimized` | 8,256,491,520 bytes, stopped at its capacity before allocating |
| `cpptrader-aggressive` | 8,256,495,616 bytes, stopped at its capacity before allocating |
| `charles-cooper` | 12,698,267,648 bytes |
| `groovg` | 9,619,308,544 bytes |
| `itchcpp` | 8,563,748,864 bytes |

Peak resident memory on `20191230.BX_ITCH_50.gz`, the largest of each entry's runs, with the decompressed input of 862,946,629 bytes included:

| Entry | The laptop | The test pod |
|---|---|---|
| `itchl3-book` | 1,100,976,128 bytes | 1,100,959,744 bytes |
| `itchl3-harness` | 887,525,376 bytes | 886,288,384 bytes |
| `cpptrader-market-manager` | no program | 892,362,752 bytes |
| `cpptrader-optimized` | no program | 10,472,153,088 bytes |
| `cpptrader-aggressive` | no program | 5,670,707,200 bytes |
| `charles-cooper` | 5,288,689,664 bytes (the fourth test; 1,939,181,568 with the map sized to the file) | 5,287,981,056 bytes |
| `groovg` | 1,129,979,904 bytes | 1,129,324,544 bytes |
| `itchcpp` | 997,998,592 bytes | 997,199,872 bytes |

**Estimated peaks** on the pod's files, to check that every entry fits in 32 GB: the decompressed input plus the entry's structures, measured on `20191230.BX_ITCH_50.gz` (its peak less the input) and grown by the quantity they scale with. `itchl3-harness`: pool and index sized from `--peak`, 64 MiB each on `12302019.NASDAQ_ITCH50.gz`, 64 MiB of arena touched, and the levels. `itchl3-book`: the same, but its loader grows one vector by doubling, so its peak is the moment it holds the old and the new block. `charles-cooper`: 12 bytes per entry of its order map, 368,237,951 entries, which covers the largest new reference of each file. `groovg`: its README's 1.4 GB of structures on `12302019.NASDAQ_ITCH50` (README.md:489), and for `20200130.BX_ITCH_50.gz` its structures on the other BX file scaled by the numbers of new references. `itchcpp`: its structures times the ratio of peaks of live orders. CppTrader's two optimized managers: 9.6 GB and 4.8 GB of order arrays, allocated only on a file within their capacity of section 4; `12302019.NASDAQ_ITCH50.gz` holds new references above 300,000,000, so there they stop before allocating. `cpptrader-market-manager`: its structures, 29 MB on the development BX file, times the ratio of peaks of live orders.

| Entry | `20191230.BX` | `20200130.BX` | `12302019.NASDAQ` |
|---|---|---|---|
| decompressed input | 0.86 GB | 1.6 GB | 8.3 GB |
| `itchl3-book` | 1.1 GB | about 2.2 GB | about 8.6 GB |
| `itchl3-harness` | 0.9 GB | about 1.6 GB | about 8.5 GB |
| `charles-cooper` | 5.3 GB | about 6.0 GB | about 13 GB |
| `groovg` | 1.1 GB | about 2.1 GB | about 9.7 GB |
| `itchcpp` | 1.0 GB | about 1.7 GB | about 12 GB |
| `cpptrader-market-manager` | 0.9 GB | about 1.6 GB | about 9.0 GB |
| `cpptrader-optimized` | 10.5 GB | about 11.2 GB | 8.3 GB, stopped at capacity |
| `cpptrader-aggressive` | 5.7 GB | about 6.4 GB | 8.3 GB, stopped at capacity |

## 9. What is recorded and published

Under `bench-results/compare/`, committed after the pod's records are copied out:

- `tag.txt`: the output of `git ls-remote origin refs/tags/compare-v1` and the time from `date -u`, written right after the tag is pushed and committed before the pod starts;
- `pod/created.txt` (section 7);
- `pod/`: from the pack, `pod.txt` (system, CPUs, memory, control group limits), `packages.txt`, `commit.txt`, `build.txt`, `pod.log` and the three files' `.fetch.txt` records;
- one directory per slot, `pod/20191230.BX`, `pod/20200130.BX` and `pod/12302019.NASDAQ`, with what the slot wrote: `slot.json` (file, counts, CPU, commit, entries and the reasons of those without a program), `schedule.txt`, `machine.txt`, `precheck.txt`, `runs/` with each run's JSON and standard error, `runs.jsonl` with every attempt, its peak memory and its validity, `summary.json` with the figures, and `itchl3-runlog.jsonl` with the lines `itchl3` appended to this tree's run logs during the slot. Nothing in them is changed.

Published: per file, each entry's median, minimum and maximum rate and peak memory, or "not run" with its reason; the pairs called different; the feature table of section 10 and the authors' own figures beside it. Not published: messages, prices, order references or rows of any book; no decompressed copy is written.

## 10. What each entry does

From each implementation's code at its commit. Line numbers are those of that commit.

| Entry | Orders one by one in each level | Message types recognised | A book for every symbol | Checked against another implementation |
|---|---|---|---|---|
| `itchl3-book`, `itchl3-harness` | yes, a queue per level (`include/itchl3/orders.hpp:17-22`) | the 22 of TotalView-ITCH 5.0 as of 2019 (`include/itchl3/messages.hpp:424`) | yes | yes: R-b against martinobdl/ITCH and MeatPy, and R-a against the exchange's executions, on four files (PROTOCOL.md sections 4 and 5, BENCHMARKS.md) |
| `cpptrader-market-manager` | yes, an order list per level (`include/trader/matching/level.h:78-81`) | 21, no Operational Halt, which goes to its unknown-message handler (`source/trader/providers/nasdaq/itch_handler.cpp:110-156`) | yes, one per Stock Directory message (`performance/market_manager.cpp:93`) | none found: tests that compare its counts on its 73 MB sample file `tools/itch/sample.itch` with fixed numbers (`tests/test_itch_handler.cpp:58-80`, `tests/test_market_manager.cpp:124-160`) |
| `cpptrader-optimized` | no: per level, shares and an order count (`performance/market_manager_optimized.cpp:38-44`) | 21, as above | yes, in an array of 10,000 by stock locate (`performance/market_manager_optimized.cpp:381`) | none found |
| `cpptrader-aggressive` | no: per level, price and shares (`performance/market_manager_optimized_aggressive.cpp:20-24`); prices are cast to `int32_t` (`:384-385`) | 21, as above | yes, as above (`:210`) | none found |
| `charles-cooper` | no: per level, price and quantity (`order_book.h:117-124`) | 21, no Operational Halt (`itch.h:4-26`); fields decoded for the seven order messages only (`itch.h:119-224`) | yes, 16,384 books by stock locate (`order_book.h:199`, `:336`) | none found; no tests in the repository |
| `groovg` | yes, a queue per level (`include/itch/book.hpp:14-18`, `:46-52`) | 23, with Direct Listing with Capital Raise (`include/itch/messages.hpp:18-42`) | yes (`include/itch/book_manager.hpp:82-96`) | against its own second book on synthetic feeds (`test/differential_test.cpp`, `test/reference.hpp:29`); its README reports that its book agrees with Databento's XNAS.ITCH feed on 99.7 to 99.9% of nanoseconds (README.md:18-19), not checked here |
| `itchcpp` | yes, a queue per level (`include/itch/book/l3_book.hpp:185-201`) | 23, with Direct Listing with Capital Raise (`include/itch/messages.hpp:33-424`) | yes, unless restricted to chosen symbols (`src/book/book_manager.cpp:28-44`) | none found: unit tests on hand-made messages (`tests/book/test_book.cpp`) |

The authors' own figures, each from a different machine, file and harness, and not comparable with the figures of this comparison or with each other:

- CppTrader, README.md:111-255: on `01302017.NASDAQ_ITCH50`, 283,238,832 messages, Intel Core i7-4790K at 4.0 GHz, Windows 8: market manager 3,232,727, optimized 8,293,747 and aggressive 9,751,044 messages per second; no date of measurement.
- charles-cooper, README.md:1: about 61 ns per message, 16 million per second, on a 2012 Intel Core i7-3820; no file and no date.
- groovg, README.md:401-489: on `12302019.NASDAQ_ITCH50` in memory, its default book: 16.4 million messages per second on a Ryzen 7 9700X with gcc 13.3 on an isolated core, 17.3 million on a Ryzen 9 9950X3D desktop; no date beyond the README's.
- itchcpp, README.md:718-740: `BookManager::process` at about 150 MiB/s on a synthetic stream of 100 symbols, x86-64 at 1.70 GHz, Clang 22; no date beyond the README's.

## 11. Not run

An entry is not run on a file, with the reason published, when: its implementation or its driver did not build (the first error); it could not be driven through its public interface without changing its source; a capacity of section 4 stopped it; it had fewer than 8 valid rounds of 10, a run killed by the kernel for memory included; or the file's SHA-256 differed from DATA.md's, in which case no entry runs on it. Not run is never counted as a figure.

## 12. Freeze and changes

- The annotated tag `compare-v1` is made on a commit of `main` that holds this document and `comparison/`, after the test pods of section 8 have run every driver on both development files, and is pushed before the pod of section 7 starts; `tag.txt` (section 9) is committed before it starts. The comparison runs this repository at that commit.
- Frozen by the tag: sections 1 to 12 of this document, `comparison/` with its pins, and what they use from PROTOCOL.md version 2's frozen set (`tools/bench_summary.py`, `scripts/fetch.sh`, `scripts/precheck_container.sh`, and this repository's sources and build files).
- After the tag they change only to fix a defect: code that does not do what this text states. Each fix is a dated entry below that names the defect, the text the code broke and a test on synthetic input or the development BX file that fails without the fix and passes with it. A slot run after a fix is reported beside the slot that counts and never replaces it.
- These are not defects and are reported as found: a slower figure, an invalid run, an entry not run, a build that fails, a capacity reached.
- No entry, pin, build command, validity rule, round rule or figure rule is added or changed after the tag.

| Date | Section | Change | Evidence |
|---|---|---|---|
| | | | |

None at the time of writing.
