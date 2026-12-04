# itch-l3

itch-l3 is a C++20 handler for Nasdaq TotalView-ITCH 5.0. It decodes a full trading day of the exchange's binary messages, rebuilds the order-level book of every symbol, checks that book against the exchange's own executions and two open-source implementations, and measures it. On Nasdaq's sample file of 2019-12-30, 268,744,780 messages, the project's own criteria, fixed and tagged before the file was decoded, were all met. The file was complete, and all 5,722,824 Order Executed messages named a live order at the best price of its side. For ten symbols, QQQ, SPY, IWM, AAPL, XLK, VNQ, EFA, URBN, GPRO and SPTI, the top five levels agreed with both reference implementations after every book message; on rows priced at 10,000.0000 or more, the comparison with martinobdl/ITCH cannot see the cents. In the `native` build, one thread on one vCPU rebuilt the book at a median of 6,752,563 messages per second, decompression not counted. The median p99 time per message, 595 ns, comes from `latency` mode, which times each message on its own, runs at 4,346,342 messages per second, and does not subtract the cost of the timing itself. These figures come from one laptop under WSL2, and the comparison cannot see an error that all three implementations share.

## Results

Machine: a laptop with an Intel Core Ultra 7 256V (4 performance and 4 low-power cores, 16 GB LPDDR5X), Windows 11, WSL2 with Ubuntu 24.04, GCC 13.3.0.

Input: `12302019.NASDAQ_ITCH50.gz`, the main Nasdaq market on 2019-12-30: 3,524,013,057 bytes compressed, 8,251,407,909 decompressed, 268,744,780 messages, 8,892 symbols with book messages, 1,924,078 live orders at the peak.

| Check | Status | What it means |
|---|---|---|
| Completeness | met | Every message had its type's length; the gzip checksums held; the day opened with System Event `O` and closed with `C`; every stock locate code was announced first |
| R-a | met | Every execution, cancel, delete and replace named a live order of its symbol, executions and cancels with enough shares, and no add reused a live reference; every one of the 5,722,824 `E` messages executed at the best price of its side |
| R-b | met, 10 of 10 symbols | After every book message of the ten symbols above (ranks 1, 2, 3, 5, 10, 30, 100, 300, 1000 and 3000 by number of book messages), the top five levels on both sides agreed with martinobdl/ITCH and MeatPy |

Throughput in messages per second, median of 10 rounds (`latency`: 5) with the minimum and maximum:

| Mode | What is timed | `portable` (`-O2`) | `native` (`-O3 -march=native`) |
|---|---|---|---|
| `inflate` | Decompression | 19,341,970 (19,074,176 to 19,387,341) | 19,298,518 (19,217,462 to 19,349,194) |
| `decode` | Framing and decoding | 158,133,568 (156,453,649 to 158,789,997) | 134,951,774 (134,552,484 to 135,462,700) |
| `handler` | Framing, decoding and the book | 6,636,590 (6,547,774 to 6,654,418) | 6,752,563 (6,683,455 to 6,793,663) |
| `latency` | As `handler`, every message timed | 4,335,399 (4,323,357 to 4,346,644) | 4,346,342 (4,317,751 to 4,353,976) |

Time per message over all messages, `native`, median of 5 rounds: p50 171 ns, p90 363 ns, p99 595 ns, p99.9 1,337 ns, p99.99 15,038 ns. The maximum, 93,374,827 ns, is a System Event message, whose time includes its state digest. Percentiles by type for both builds, every run and the development file's results are in [docs/BENCHMARKS.md](docs/BENCHMARKS.md).

## Freeze and checks

[docs/PROTOCOL.md](docs/PROTOCOL.md) fixes what completeness, R-a and R-b require, which exceptions are allowed, and how a benchmark runs and when a run is invalid. The code and the protocol were developed on a second file, Nasdaq BX of the same day, about a ninth of the size. Then the annotated tag `protocol-freeze` was made on commit 416edac, with the tagger date 2026-12-03T18:22:42Z; the first run on the final file started at 2026-12-04T01:09:25Z ([docs/BENCHMARKS.md](docs/BENCHMARKS.md), section 2). `itchl3` refuses that file unless it was built from a clean tree that contains the tag, and every run on it is appended to `bench-results/final/runs.jsonl` and committed. Every run in that log ended with exit status 0, and every benchmark run was valid.

At the tag the project was named itch-book and the program `itchbook`; v1's commands, its run log, the files in `bench-results/`, PROTOCOL.md version 1 and BENCHMARKS.md keep those names.

R-a rests on the exchange's own reports: the exchange reports each execution by naming the order, so a correct book must hold that order with the shares and, for an `E` message, at the best price of its side. R-b runs [martinobdl/ITCH](https://github.com/martinobdl/ITCH) at a pinned commit and [MeatPy](https://pypi.org/project/meatpy/0.5.0/) 0.5.0 on the same file, unchanged, and compares the top five levels after every book message.

## How to run

Requirements: Linux (the results used WSL2 with Ubuntu 24.04), CMake 3.28 or newer, GCC 13.3.0, Python 3, and `uv` for the reference implementations.

Build and test:

```bash
cmake --preset native && cmake --build --preset native && ctest --preset native
cmake --preset debug-asan && cmake --build --preset debug-asan && ctest --preset debug-asan
scripts/lint.sh  # ruff, clang-format and, with clang-tidy-18, clang-tidy, as CI runs them
```

Fetch the development file and check it (fetched whole, once; its size is checked against [docs/DATA.md](docs/DATA.md) and its hashes recorded):

```bash
export ITCH_DATA=$HOME/itch-data
scripts/fetch.sh development
build/native/itchl3 check "$ITCH_DATA/20191230.BX_ITCH_50.gz" --out check.json
```

`check.json` holds C1 to C6, the counts of R-a, the peak of live orders and the symbols that R-b compares (`ranking.compared`).

The commands of R-b are in [docs/BENCHMARKS.md](docs/BENCHMARKS.md), section 10.

One benchmark run, with `--peak` set to `peak_live_orders` from `check.json`:

```bash
build/native/itchl3 bench "$ITCH_DATA/20191230.BX_ITCH_50.gz" --mode handler --levels sorted --peak 76126 --out run.json
```

A full slot runs `scripts/precheck.ps1` on Windows, then `scripts/bench_slot.sh` in WSL, which checks the preconditions, runs the warm-up and 10 rounds and writes `summary.json`; the usage is at the top of each script.

## Limits

- One laptop. Each figure holds for the machine above, under WSL2, on one vCPU whose physical core, performance or low-power, Windows chose. Other WSL jobs were held off during the slot; work on the Windows side was not stopped and not measured, although PROTOCOL.md section 6.7 asks the slot to exclude it by arrangement.
- Shared errors. R-b counts a row as agreeing when all three implementations agree, so an error they share is invisible to it. R-a checks only what an execution, cancel, delete or replace message reveals about the order it names.
- Six significant digits. martinobdl/ITCH prints prices with six significant digits. On the rows with a price of 10,000.0000 or more, 781 of XLK, 9 of URBN and 353 of SPTI, the comparison with it cannot see the cents; MeatPy's comparison covers them in full.
- One day. The results cover one sample day of one market. On the development file the same configuration processed 23,959,585 messages per second in `handler` mode and had a p99 of 188 ns in `latency` mode, against 6,752,563 and 595 ns on the final file; no run isolates the cause.
- Builds. `portable` decoded faster than `native`, and `native` ran the book faster; no file shows why.

The complete list is in [docs/BENCHMARKS.md](docs/BENCHMARKS.md), section 9.

## Documents

- [docs/SPEC.md](docs/SPEC.md): scope, input format, architecture, book rules.
- [docs/PROTOCOL.md](docs/PROTOCOL.md): the frozen criteria and the benchmark method.
- [docs/BENCHMARKS.md](docs/BENCHMARKS.md): every result and every run.
- [docs/DECISIONS.md](docs/DECISIONS.md): design decisions and their reasons.
- [docs/DATA.md](docs/DATA.md): the input files, their hashes, and what is published.

The repository holds no market data: only code, synthetic test messages, counts, timings, agreement rates and hashes ([docs/DATA.md](docs/DATA.md)).

## Licence

MIT.
