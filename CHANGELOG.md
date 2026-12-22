# Changelog

All notable changes to this project are listed here, in the form of [Keep a Changelog](https://keepachangelog.com/en/1.1.0/); versions follow [Semantic Versioning](https://semver.org/). Each line names its commits.

## [2.2.0] - Unreleased

Changes since 2.0.0. The results of version 4 were read with a build of 1e83b24, which contains the tag `protocol-v4` (PROTOCOL.md version 4); 2.2.0 adds after it the builds on macOS, Linux aarch64 and Windows, the Python package and the other changes below.

### Added

- The Python package `itchl3`, of the same version: `Reader` gives each message type's fields as numpy columns, a batch at a time, and with `book=True` the book of every symbol through `best`, `depth`, `locate` and `symbol`; `check` gives the report of `itchl3 check` as a dict; the library's six exceptions keep their names, and a file that cannot be opened raises the `OSError` of `open()`. README.md and API.md describe it (8c6c7be, 62e7558, b5a8940; D034, D035)
- The package's licence expression `MIT AND BSD-3-Clause AND Zlib`: this repository's code and robin-map, nanobind and zlib-ng, which the module compiles in; each wheel carries their four licences, listed in its metadata (this release)
- `Reader.refused` in the Python package: with `book=True`, the messages the book left unapplied, as a dict of counts by reason under the names of `a1_failures` in the report of `check`, so a book built from a file with gaps shows them (this release; D037)
- `cp312-abi3` wheels for CPython 3.12 and newer on Linux x86-64 and aarch64 and on macOS arm64 and x86-64, each tested under CPython 3.12 to 3.15 on every push, and the sdist. A release carries the wheels and the sdist once `scripts/check_assets.sh` finds exactly those files, of the release's version; CI runs the same check on every push. The release page takes its notes from the version's section of this file (1e83b24, aa8788c, 006abc6; D036)
- The package on PyPI: a release uploads the wheels and the sdist its page carries, after the same check, through Trusted Publishing, so `pip install itchl3` installs it (this release; D038)
- The book and study libraries and their package build on macOS: `HugeMemory` asks for transparent huge pages only where `MADV_HUGEPAGE` is defined, and CI builds, installs and runs the installed consumer on Linux aarch64 and macOS arm64 and x86-64 (b510de2, 96fb4e5; D033)
- R-c of PROTOCOL.md version 4: drivers for this book, groovg/itch-book and bbalouki/itchcpp, at the commits of `comparison/pins.txt`, hash the top five levels a side after every order message for a comparator that reads them over pipes; `comparison/diff/run.py` runs them on a day and `comparison/diff/k3.py` reads again the Order Executed messages waiting on K3; the CI job `diff` runs the comparator's tests, planted errors and the K3 reading on synthetic days (ccd265d, cd6ad86, 956c1a1, 3590a5f; D032)
- The guard of version 4: the drivers refuse `12302019.NASDAQ_ITCH50.gz` and `S112825-v50.txt.gz` from a build without the tag `protocol-v4` or from a dirty tree (`enforce_v4_guard`), apply the guards of `itchl3`, and append every run on an evaluation day to `bench-results/v4/runs.jsonl` and to the day's own run log; `scripts/fetch.sh held-out-v4` fetches the file of 2025-11-28 only from a clean tree with that tag, and `held-out-v3` refuses until it (d16e030, 62a5de5, 86d2413, 17729f8, 7bca668; D032)
- PROTOCOL.md version 4, frozen by the tag `protocol-v4` on 2026-12-18: R-c on every symbol of both evaluation days, the K3 reading, and both days read in the container of a cloud session (cc99dcf, 681f063, 7bca668, 956c1a1; D032)
- `bench-results/v4-dev/`: R-c on the two BX development files (a950315, 5c284f1, 21d3543)
- `bench-results/v4/`: the tag's record, then the runs, records and results of R-c and the K3 reading on both evaluation days, with the build's and tests' records, and the results in README.md and BENCHMARKS.md (4ec838d, 734a27f to fba89c5)
- Wheels for CPython 3.10 and 3.11: a `cp310` and a `cp311` wheel for each of the five systems beside its `cp312-abi3` wheel, each tested under its own version on every push, so the package needs CPython 3.10 or newer and a release carries fifteen wheels and the sdist (this release; D034, D036)
- Windows x86-64: a `cp312-abi3-win_amd64` wheel, built and tested under CPython 3.12 to 3.15 with the four others on every push and carried by each release; the libraries, the `itchl3` program and the tests build with MSVC, and CI runs ctest and the Python tests against the program there. On Windows the program hashes with the system's CNG, and `bench`, which times with Linux's counters, exits with status 3; there the library takes paths in UTF-8, and the wheel carries its own C++ runtime (this release; D046)
- `RefusalCounts` in `book.hpp`: a listener that counts the messages a `Book` leaves unapplied, by reason, under the names of `a1_failures` in the report of `check`; the Python `Reader` uses it for `refused`, and README.md's C++ book example prints its counts. This adds to the public C++ API. 2.1.0 was dated but never published; its changes are listed here (this release; D044)
- `examples/sample.itch.gz`, a synthetic day of 2,018 messages that README.md's Python and C++ examples read, so they run without a download; a test runs the Python examples and CI builds and runs the C++ ones against the installed package (this release; D043)
- `top_levels` in the Python package: the best levels of chosen symbols after each of their order messages, the rows of `itchl3 dump`, as one table of numpy columns for each batch of messages, which pandas and polars take as it is. Each row has the `index` of its message, by which it joins to the `Reader`'s columns, and the iterator tells the messages the book refused, the frames skipped and each symbol's locate. Over the whole BX development day it takes 4.9 s for ten symbols and 9.5 s for all of them, 415,000 and 2,813,000 rows per second (`bench-results/python/packages-d051.json`), where a stepped `Reader` gave 6,612 on the day's first 1,048,576 messages (`bench-results/python/top_levels-d049.json`). `TopRows` in `dump.hpp` makes these rows for `run_dump` and for it (this release; D042, D049)
- `trades` in the Python package: the executions of chosen symbols that count in the day's volume, each with its price, side and match number and the best bid and ask of the book just before it, as tables like those of `top_levels`; README.md computes the effective spread from it. `TradeRows` in `dump.hpp` makes these rows (this release; D050)
- `examples/best_quote.cpp`, which follows one symbol's best quote through a day; CI builds it against the installed package and compares its output on the sample day with that of a brute-force book (this release)
- The counts of skipped frames: `unknown_types()` of `FrameReader` and `FrameParser` (`UnknownTypes`: counts by type byte, their number and the offset of the first), `unknown_types` of `CheckResult` and `BenchResult` and of the Python `Reader`, and `unknown_type_frames`, `first_unknown_type_offset` and `unknown_types` in the reports of `check`, `dump` and `bench` when a frame was skipped; README.md's C++ book example prints their number (this release; D048)
- Plain input: a file that does not start with the gzip magic bytes `1f 8b` is read as the BinaryFILE stream it holds, by every command but those that decompress, the drivers and the Python package; its report gives C2 as "not applicable" and `gzip_members` 0. The guards refuse a decompressed copy of every guarded day by its size, the SHA-256 of its first MiB or its name without `.gz` (this release; D040)

### Changed

- A frame whose type is outside SPEC.md section 4 is skipped by its length and counted, where it stopped the run: `check`, `dump`, `bench`, the drivers, the Python `Reader` and `top_levels` read the rest of the file, and `check` reports C1 as not met with the counts, runs C2 to C6 and exits with status 4. A known type of a wrong length still stops the run (this release; D048)
- CI runs on a push to any branch, so a branch is checked before it lands on main (2eda7df)
- README.md and API.md give the requirements: the two libraries and their package build on Linux, macOS and Windows, the `itchl3` program builds on Linux and Windows on x86-64 and its `bench` runs on Linux only, and the Python package needs CPython 3.10 and numpy 2.0 or newer (96fb4e5, b5a8940, 8912fab; D046)
- A `read` of the Python package that meets an error returns the messages decoded before it and the next call raises the error; before, the error was raised at once and the batch was lost. After an error, the book's queries and `refused` raise it too (this release; D037)
- The package's version is 2.2.0; `find_package(itchl3 2.0 CONFIG REQUIRED)` still finds it (this release)
- The Python package and `itchl3 check` take the book's memory as the file needs it: `BookConfig` and `StudyConfig` gain `prefault`, true by default and in `dump` and `bench`, and false there, so nothing is written ahead and the kernel is asked for no huge pages, even where it gives them to every mapping. `check` on the sample day peaks at 55 MiB from Python and 30 MiB from the program, where it took 564 and 536 MiB (`bench-results/python/memory.json`). The open index starts at 4,096 slots there and doubles when half full, up to `index_slots`: a `Reader` with its book reads the whole BX development day in 4.7 s at a peak of 59 MiB, where the index of 16,777,216 slots took 6.4 s and 309 MiB (`bench-results/python/packages-d051.json`, D051). `ensure_room` of `OrderIndex` and `PagedOrderIndex` takes `find_slot`'s answer and returns where the reference goes. On Windows, where the memory now comes from `VirtualAlloc`, the working set follows the file too, while the order pool and the level arena, 768 MiB a book, are still committed at construction (this release; D047)
- The Python package, `itchl3 check` and `itchl3 dump` unpack a gzip file on a second thread, through the new `ThreadedGzipReader` in `gzip_reader.hpp`: on the whole BX development day the package takes 4.5 s for the five best levels of ten symbols where the same machine took 7.0 s, and 3.6 s for `trades` where it took 5.8 s (`bench-results/python/packages-d052.json`). Rows, reports and errors do not change. `run_check` and `run_dump` do the same, so the libraries now link the system's threads, which the CMake package finds by itself; `bench` stays on one thread (this release; D052)
- `itchl3` built without a guarded day's tag or from a dirty tree, such as from a clone made with `--depth 1` or a source archive, reads the four guarded days, each already read of record, where it exited with status 3: its report of `check`, `dump` or `bench` starts with `"of_record": false`, it needs no `--out` and appends to no run log. `bench --mode handler-memory` stays refused on these days, a pipe is refused whatever its name, a clean build with the day's tag records the run as before, and a file that also matches a day not yet read of record is still refused (this release; D045)
- PROTOCOL.md version 4 is closed; its results, run logs and records stay as written (this release; D039)
- An empty input fails C2 with "the input is empty" in place of "no gzip member in the input" (this release; D040)
- README.md opens with what the project is, its install line, a Python example and a C++ example; the results follow in one table, and their method, readings and limits moved to the new docs/RESULTS.md (this release)
- `itchl3 inflate` and `bench --mode inflate`, which decompress, refuse a file that is not gzip with exit status 1 and "the input is not gzip: it starts with" its first two bytes, before writing any output (this release; D040)

### Fixed

- `itchl3 dump` wrote `a2_crossed` as 1 for the first row of a symbol, if an Order Executed message, where an execution of its stock locate had failed A2 on a crossed or locked book before the symbol's Stock Directory message (this release)
- The installed headers compile after a user's own `windows.h` included without `NOMINMAX`, where `std::min` and `std::max` met its `min` and `max` macros; a test builds such a program on Windows (this release; D046)
- README.md's download line used `curl -L`, which fails in Windows PowerShell 5.1, where `curl` is `Invoke-WebRequest`; a line of Python fetches the sample day in bash, cmd and PowerShell, and a test runs it with the Python example and compares the example's output with README.md (this release; D043)
- A pipe, or `/dev/stdin` fed by one, was refused by every build with "Operation not supported"; a clean build that contains every protocol tag now reads it, and any other build refuses it, saying that a pipe cannot be checked against the guarded days and to pass the file itself (this release; D041)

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
