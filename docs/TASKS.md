# Task List

Check off each item when it is done. All tests pass at the end of every milestone. M0 to M2 use synthetic messages only. A slot is a measurement period on an otherwise idle laptop (PROTOCOL.md section 6).

## M0 Project setup
- [x] CMake project (3.28 or newer): library `itchbook_core`, executable `itchbook`, tests, benchmarks; dependencies by FetchContent pinned by commit (D018)
- [x] Build presets `debug-asan`, `portable` and `native` with the flags of PROTOCOL.md section 6.2
- [x] `.clang-format` and the `clang-format` 23.1.5 check; `ruff` 0.17.6 for `tools/` (D019)
- [x] CI workflow on `ubuntu-24.04`, actions pinned by commit (D019)
- [x] Laptop check, written to `bench-results/machine/`: compiler and sanitizer runtimes, `python3 --version`, `lscpu`, `constant_tsc` and `nonstop_tsc`, the clock source, the cost of a counter read and of `clock_gettime(CLOCK_MONOTONIC)`, and whether `perf_event_open` gives any hardware counter (D013)
- [x] Allocation-counting test fixture (D012)

## M1 Framing and decoding
- [x] Message type table and golden messages for all 22 types (SPEC.md section 4)
- [x] Streaming inflate through zlib's API on zlib-ng, with frames carried across blocks and across gzip members; tests at every split position, with several members and with a damaged trailer (D006)
- [x] Decoder with `memcpy` reads; the packed-struct variant behind a build option (D005)
- [x] `itchbook check`: counts by type and checks C1 to C6; `itchbook inflate`
- [x] The guard and the run log of PROTOCOL.md sections 1.4 and 1.5, with their tests
- [x] libFuzzer target over framer and decoder
- [x] `scripts/fetch.sh`: the development file fetched whole into `ITCH_DATA`, its size checked, its MD5, SHA-256 and first-MiB SHA-256 recorded (the host answered 404 for its checksum file); C1 to C6 and counts on it; DATA.md filled in

## M2 Book
- [x] Order pool and open-addressing index, with their own tests (D007)
- [x] Level interface and the three structures: sorted array, `std::map`, price-indexed array (D009)
- [x] Book rules of SPEC.md section 7 and `check_invariants()`
- [x] Table-driven scenarios for every rule; a property test against a plain model, run on all three structures
- [x] Fuzz target extended through the handler
- [x] R-a counters (A1 in the order of its kinds, A2 with K1 to K4 by symbol, A3) and state digests at the system events
- [x] No allocation after start over a synthetic day

## M3 Development file: correctness
- [x] `itchbook check` on the development file: R-a counts, peak live orders, symbol ranking
- [x] Every K4 message and every A1 failure looked at; a mechanism found is added to PROTOCOL.md as a dated amendment with its evidence, or the code is fixed
- [x] `itchbook dump` for the ranked symbols
- [x] martinobdl/ITCH built at its pinned commit, build command recorded; `scripts/martinobdl.sh`; one symbol, then all ranked symbols (DATA.md)
- [x] MeatPy 0.5.0 in a virtual environment with hashes; `tools/meatpy_dump.py` with the rules of PROTOCOL.md section 5.2; one symbol, then all ranked symbols
- [x] `tools/compare.py`: alignment, classes Agree, R2 and R1, the `%g` formatting (checked against martinobdl/ITCH on a synthetic file of prices up to 200,000.0000), high-priced rows, mechanism rules
- [x] R-b on the development file; every disagreement fixed in the code or written as an R2 mechanism in PROTOCOL.md section 5.6
- [x] K3 classification from the references' rows; R-a classified after R-b
- [x] Reference outputs, the decompressed copy and MeatPy's intermediate file deleted

## M4 Development file: performance and freeze
- [x] Distribution of each update's distance from the best price, in levels
- [x] `itchbook bench` with the modes, timer and histogram of PROTOCOL.md section 6
- [x] `scripts/precheck.sh` and `scripts/precheck.ps1` (PROTOCOL.md section 6.6)
- [x] Microbenchmarks of decoding, index and the three level structures
- [x] In one slot: the comparisons of D005, D006 and D009; choices written into PROTOCOL.md section 6.8 and DECISIONS.md
- [x] Fetch the final file into `ITCH_FINAL` (allowed before the freeze; only its compressed bytes are read); its size, MD5, SHA-256 and first-MiB SHA-256 recorded; the fingerprint committed for the guard
- [x] PROTOCOL.md read through once more; annotated tag `protocol-freeze` on the commit of `main` that holds the frozen set; tag pushed

## M5 Final file
- [x] Correctness run: C1 to C6, R-a, ranking, peak live orders; run log committed
- [x] R-b: `itchbook inflate`, dump, martinobdl/ITCH, MeatPy, comparison; R-a classified; run log committed
- [x] Benchmark slot: `inflate`, `decode`, `handler` and `latency` in both builds
- [x] Reference outputs, the decompressed copy and MeatPy's intermediate file deleted

## M6 Results
- [x] `docs/BENCHMARKS.md`: machine, method, results, every run of the run log, limits
- [x] README: summary, results with their machine, how to run, limits
- [x] DATA.md: hashes, message counts, uncompressed sizes

## Release v1.0.0
- [x] `cmake --install` of `itchl3::book`, `itchl3::study`, their headers and the package files; the measured targets built as at the tag `protocol-v2` (D024)
- [x] CI job that builds a project with `find_package(itchl3 CONFIG REQUIRED)` against a temporary prefix and runs it; clang-tidy already runs in CI (D019)
- [x] `docs/API.md`: the public interface, checked against `include/`
- [x] `CHANGELOG.md` from the tag `protocol-freeze` to 1.0.0

## v3 development
- [x] probe and page size
- [x] paged index
- [x] 23 types
- [x] slot
- [x] RESULTS.md and the default (open stays)

## v3 held-out day
- [x] pipeline for `S112825-v50.txt.gz`: name rule, guard, `fetch.sh held-out-v3`, the copy without `O`, `--index-pages`
- [x] slot of version 3 and the pod jobs
- [x] PROTOCOL.md version 3, draft
- [x] the speed step before a pod's downloads (D030)
- [x] pipeline on a pod (`bench-results/v3-pipeline/`)
- [x] explanation of the paged index's p99 on three pods (`bench-results/v3-explain/`): not reproduced there; predictions into PROTOCOL.md version 3 section 6.9
- [x] the pods' hard limits and read windows into PROTOCOL.md version 3 (section 10.1), from those pods; the format of the `.done` files stays unread (404 for three other days), and section 3's rule is widened
- [x] tag `protocol-v3`, then `bench-results/held-out-v3/tag.txt`
- [x] the held-out file: checks on pod H, slots on three timing pods
- [x] results in README.md and BENCHMARKS.md
- [x] release 2.0.0

## v4: every symbol against two more implementations
- [x] drivers for this book, groovg/itch-book and bbalouki/itchcpp, a comparator over pipes, `run.py` (`comparison/diff/`)
- [x] tests: comparator units, planted errors on a synthetic day and both BX development files, the K3 reading; CI job `diff`
- [x] guard: the drivers refuse both evaluation days before the tag `protocol-v4`
- [x] both development files: every row agrees; the mechanism list stays empty
- [x] PROTOCOL.md version 4, draft
- [x] tag `protocol-v4`, then `bench-results/v4/tag.txt`
- [x] R-c and the K3 reading on `12302019.NASDAQ_ITCH50.gz` and `S112825-v50.txt.gz`
- [x] results in README.md and BENCHMARKS.md

## Python package
- [x] the libraries on Linux aarch64 and macOS: `#ifdef MADV_HUGEPAGE`, CI job `other-platforms` (D033)
- [x] the package `itchl3`: `Reader`, `check`, the six exceptions; tests T1 to T5 (D034, D035)
- [x] four wheels tested under CPython 3.12 to 3.15 on every push; CI job `python`: the wheel from the sdist, its exports and contents, the tests with numpy 2.0.2 (D036)
- [x] release.yml attaches the wheels and the sdist after `scripts/check_assets.sh`, which CI runs on every push
- [x] README.md, API.md, CHANGELOG.md
- [x] `Reader.refused`; `read` returns the messages before an error, and a stopped book is not read (D037)

## 3.0.0
- [x] README examples on the synthetic `examples/sample.itch.gz`, run by a test and by CI's package job (D043)
- [x] `RefusalCounts` in `book.hpp`, printed by the README book example (D044)
- [x] `itchl3` reads the guarded days from any build, off the record (D045)
- [x] Windows x86-64 with MSVC: the libraries, the program and its tests, CI job `windows`, and a fifth wheel (D046)
- [x] README's download line in Python, run with the Python example by a test in each shell (D043)
- [x] `prefault` in `BookConfig` and `StudyConfig`, false in the Python package and `itchl3 check` (D047)
- [x] `cp310` and `cp311` wheels for each system, tested under their own versions; `check_assets.sh` requires fifteen wheels (D036)
- [x] a frame of a type outside SPEC.md section 4 skipped by its length and counted, with C1 not met (D048)
- [x] `top_levels` as one table a batch with `index` and `locate`, `refused`, `unknown_types` and `symbols` (D049), and a README example of it, run by a test
- [x] `examples/best_quote.cpp`, a symbol's best quote followed through a day, built and run by CI
- [x] `trades`: each execution that counts in the day's volume with the quote before it (D050), and a README example of the effective spread
- [x] the open index starts small and doubles in the Python package and `itchl3 check` (D051)
- [x] release.yml by hand on GitHub's Actions page, which makes the tag on main and publishes nothing on another branch, and PyPI before the release page (D052)
- [x] a gzip file unpacked on a thread of its own in the Python package, `itchl3 check` and `itchl3 dump`, with a CI job under ThreadSanitizer (D053)
- [x] a file that lacks messages: a warning of the Python package at its end (D054), and status 4 of `check` and `dump` with `refused_messages` in their reports (D055)
- [x] prices and shares as `int64` in every column of the Python package (D056)
- [x] a README whose links and first command work on PyPI
- [x] `top_levels` at regular times with `every` (D057)
- [x] API.md: the columns of each message type, a file that is still being written, and a build of the libraries alone
- [ ] tag `v3.0.0`; a wheel installed from the release and run

## 3.1.0
- [x] `orders`: each order message with its order's side, price and shares and what remains (D058), and a README example
- [x] `trades` for the whole market, with the cross type and the broken trades (D059), and a README example of the daily bars
- [x] both compared with itch-book on the BX day, and their speed beside 3.0.0
- [x] `python -m itchl3 convert`: Parquet and LOBSTER's files (D060)
- [x] API.md: the codes of the specification of June 11, 2026, and how long a halt lasted
- [x] LOBSTER's files in four passes for all symbols (D064), clearer errors (D065), and how nearly `orders` gives the queues (D066)
- [x] uses that went wrong without a word: two days in one file (D073), an OUT that is no Parquet file (D081), one text as `symbols` (D082), another date and unknown types in `convert` (D083), and bytes compared with text (D084)

## 3.2.0
- [x] where the time of users' jobs goes, beside itch-book (`bench-results/python/r7/REPORT.md`)
- [x] rows in blocks before they go to the numpy columns (D067), one row object of `TopRows` (D068), the trades of `convert` in one reading (D069)
- [x] `events` of `trades`, and the daily bars in one reading (D070)
- [x] `top_levels` for the whole market, and with its trades (D071)
- [x] why the books were slower than itch-book's on the main market's day (`bench-results/python/r8/REPORT.md`)
- [x] an order index of pages for the package (D074), pages of 2 MiB (D075), the level counted three at a time (D076), `-O3` for the module (D077), and `reset()` without memory (D085)
- [x] every column as in 3.1.0 on two days, damaged files as before, and the times beside itch-book on two machines (BENCHMARKS.md section 20)

## Later, optional
- Two handler threads sharded by stock locate code, kept only if the latency distribution improves (D011)
- A MoldUDP64 layer with injected loss, reordering and duplicates, and a simulated retransmission server (D014)
