# itch-l3

itch-l3 is a C++20 library and program that rebuilds the order-by-order book of every symbol from a day of Nasdaq TotalView-ITCH 5.0, and checks it against the exchange's own executions and two open-source implementations. Its criteria were tagged before the held-out day, 2020-01-30, was decoded, apart from one recorded test on a 2,000,000-byte copy of the main file's start. On that day's main-market file, 423,285,709 messages, every criterion was met: the file was complete, all 8,415,610 Order Executed messages named a live order at the best price of its side, and for ten symbols the top five price levels agreed with both references after every order message. On a laptop under WSL2, one thread rebuilt that book at a median of 7,302,258 messages per second, decompression not counted, with a p99 of 564 ns per message. In a speed comparison with four other published implementations on a rented Linux container, no difference from groovg/itch-book was shown on the 2019-12-30 main file, and charles-cooper/itch-order-book, which keeps a total per price level and no queue of orders, ran 2.9 times as fast. The checks rest on agreement, so an error that all three implementations share stays invisible, and every timing comes from one laptop or from rented containers on shared hosts.

## Results

Correctness, by the criteria of [docs/PROTOCOL.md](docs/PROTOCOL.md):

| File (criteria version) | Messages | Completeness | R-a: Order Executed messages at the best price | R-b: symbols met; rows agreeing |
|---|---|---|---|---|
| 2020-01-30, Nasdaq, held out (2) | 423,285,709 | met | met, 8,415,610 of 8,415,610 | met, 10 of 10; 18,908,365 |
| 2020-01-30, Nasdaq BX, held out (2) | 53,268,643 | met | met, 831,687 of 831,687 | met, 10 of 10; 4,642,640 |
| 2019-12-30, Nasdaq (1) | 268,744,780 | met | met, 5,722,824 of 5,722,824 | met, 10 of 10; 10,152,737 |

- Completeness: every message had its type's length, the gzip checksums held, the day opened with System Event `O` and closed with `C`, and every stock locate code was announced first.
- R-a rests on the exchange's own reports: every execution, cancel, delete and replace named a live order of its symbol, executions and cancels with enough shares, no add reused a live reference, and every Order Executed message was at the best price of its side.
- R-b: after every order message of ten symbols, chosen by rank in order messages, the top five levels on both sides agreed with [martinobdl/ITCH](https://github.com/martinobdl/ITCH) and [MeatPy](https://pypi.org/project/meatpy/0.5.0/) 0.5.0, both run unchanged at pinned versions.

Speed on the laptop (Intel Core Ultra 7 256V, WSL2, GCC 13.3.0, `native` build), held-out files, median of 10 rounds (`latency`: 5) with the minimum and maximum on the main file:

| Mode | What is timed | Main file, messages/s | BX file, messages/s |
|---|---|---|---|
| `inflate` | Decompression | 18,841,228 (18,281,981 to 18,940,824) | 18,780,091 |
| `decode` | Framing and decoding | 155,247,798 (149,860,001 to 158,145,156) | 149,648,341 |
| `handler` | Framing, decoding and the book | 7,302,258 (7,100,624 to 7,419,832) | 23,830,360 |
| `latency` | As `handler`, each message timed | 4,566,083 (4,447,538 to 4,599,223) | 11,011,607 |

Time per message on the main file: p50 163 ns, p99 564 ns, p99.9 1,225 ns, p99.99 14,573 ns. The timing's own cost, 13 ns at p50, is not subtracted.

Comparison on one Runpod container (AMD EPYC 7702P, 4 vCPUs, a host shared with other tenants), each program built as published, from the same input decompressed in memory; median messages per second of 10 rounds (ranges and memory: [docs/BENCHMARKS.md](docs/BENCHMARKS.md), section 13):

| Entry | A queue of orders in each level | `20191230.BX` | `20200130.BX` | `12302019.NASDAQ` |
|---|---|---|---|---|
| itch-l3 (`book` mode) | yes | 15,340,879 | 14,628,082 | 4,999,199 |
| itch-l3 (common harness) | yes | 15,523,167 | 15,250,772 | 5,065,245 |
| CppTrader, market manager | yes | 5,837,754 | 6,263,217 | 2,358,683 |
| CppTrader, optimized | no | 9,656,341 | 11,114,456 | not run |
| CppTrader, aggressive | no | 14,273,354 | 16,704,761 | not run |
| charles-cooper/itch-order-book | no | 22,404,521 | 25,703,969 | 14,504,606 |
| groovg/itch-book | yes | 12,048,777 | 12,485,639 | 5,066,985 |
| bbalouki/itchcpp | yes | 6,200,854 | 6,289,546 | 3,207,694 |

charles-cooper's range shares no value with any other entry's on any file. On the main file itch-l3 and groovg are not different (their ranges overlap). The two optimized CppTrader managers index an array of 300,000,000 orders by reference without a check, and the main file holds larger order references, so they were not run on it.

On a smaller container, also on an AMD EPYC 7702P host, version 2's slot on the held-out main file gave 5,307,482 messages per second in `handler`, a p99 of 729 ns and 19 to 24 minor page faults per run while reading the messages; it refused hardware counters. These figures are not compared with the laptop's.

## Method

- Criteria first. Each protocol was tagged and pushed before its files were decoded: `protocol-freeze` for the main file of 2019-12-30, `protocol-v2` (tag dated 2026-12-04T18:41:35Z, on commit c3a3189) for both files of 2020-01-30. `itchl3` refuses those files unless built from a clean tree that contains their tag, and logs every run on them. One deviation stands beside the held-out main file's results: before the tag, a test of that guard decoded a 2,000,000-byte copy of the file's start, and its outputs were deleted unread (PROTOCOL.md version 2, section 1.3).
- Timing: the time stamp counter, calibrated against `CLOCK_MONOTONIC`; one vCPU; a warm-up, then 10 rounds that alternate the configurations; median with minimum and maximum; two figures are called different only if their ranges do not overlap.
- The comparison follows [docs/COMPARE.md](docs/COMPARE.md), tagged before its pod started; a run counts only if it reports the file's message count.
- Version 1 named the project itch-book and the program `itchbook`; its records keep those names. Release 1.0.0 adds packaging after `protocol-v2` and leaves every compile and link command of the measured targets unchanged ([D024](docs/DECISIONS.md)).

## Build and use

Requirements: Linux, CMake 3.28 or newer, GCC 13.3 or Clang 18.

```bash
cmake --preset native && cmake --build --preset native && ctest --preset native
cmake --install build/native --prefix "$HOME/.local"
```

```cmake
find_package(itchl3 1.0 CONFIG REQUIRED)
target_link_libraries(app PRIVATE itchl3::book)  # itchl3::study adds the checks
```

```cpp
#include "itchl3/book.hpp"
#include "itchl3/frame_reader.hpp"
#include "itchl3/gzip_reader.hpp"

auto book = std::make_unique<itchl3::Book<itchl3::SortedLevels>>(itchl3::BookConfig{});
itchl3::GzipReader gz(path);
itchl3::FrameReader<itchl3::GzipReader> frames(gz);
while (frames.next_block([&](std::uint64_t offset, itchl3::Payload p) {
  if (!p.empty()) book->on_payload(offset, p);  // an empty payload is the end frame
})) {
}
std::optional<itchl3::LevelView> bid = book->best(locate, 'B');  // price, shares, orders
```

[docs/API.md](docs/API.md) describes the interface; `add_subdirectory` also works.

## Reproduce

```bash
export ITCH_DATA=$HOME/itch-data ITCH_HELD_OUT=$HOME/itch-held-out
scripts/fetch.sh development && scripts/fetch.sh held-out-bx
build/native/itchl3 check "$ITCH_HELD_OUT/20200130.BX_ITCH_50.gz" --out check.json
build/native/itchl3 bench "$ITCH_HELD_OUT/20200130.BX_ITCH_50.gz" --mode handler --levels sorted \
  --peak 69067 --arena-touch 8 --out run.json
```

`--peak` is `peak_live_orders` from `check.json`. A full slot runs `scripts/bench_slot.sh v2`, R-b's commands are in BENCHMARKS.md section 10 (with `itchl3` for `itchbook`), and the comparison runs `comparison/pod.sh` on a fresh pod (COMPARE.md section 7).

`--index open|paged` picks the order index of `check`, `dump` and `bench`; the decoder reads all 23 message types of the revision of April 28, 2023.

## Limits

- One laptop under WSL2 for the laptop's benchmarks, on one vCPU whose core Windows chose; work on the Windows side was not stopped during the slots.
- R-b cannot see an error that all three implementations share, and R-a checks only what each message reveals about the order it names. martinobdl/ITCH prints six significant digits, so for the 8,194 held-out rows with a price of 10,000.0000 or more in their five levels only MeatPy checks the cents.
- The comparison measures throughput of different work on one shared host, whose load average was 17.54 to 21.54 at the slots' starts, and checks the other programs by message count only. Runpod reported no image digest, which COMPARE.md asked to record.
- In `native`, the held-out BX file ran `handler` 3.3 times as fast as the held-out main file. Of the 3.55-times gap between the 2019-12-30 files with version 1's code, spreading the order index over 64 MiB explains about a fifth; the rest is not isolated. In v3 development a paged direct index (`--index paged`) took the 2019-12-30 main file's `handler` from 7.51 to 9.84 million messages per second and, in `latency`, its median time per message from 161 to 74 ns, but its p99 from 554 to 610 ns and its peak resident memory from 205 to 691 MiB, so open addressing stays the default (development results, `bench-results/v3-dev/RESULTS.md`). That p99 was measured on the laptop on 2026-12-07. On 2026-12-12 three rented pods of type `cpu3c` measured the same pair on that file and none showed the rise (p99 differences of 0, -30 and -30 ns), so it was not reproduced on that kind of CPU and was not explained on a second machine (`bench-results/v3-explain/RESULTS.md`).
- `check` and `dump` with `--index paged` map the default pool of 1 GiB and write it at start: on the 2019-12-30 main file `check` peaks at 1,423,352 KiB resident against 598,680 KiB with the open index (`bench-results/v3-dev/verify/v3.json`).

All limits, with their numbers: [docs/BENCHMARKS.md](docs/BENCHMARKS.md), sections 9 and 14.

## Documents

[SPEC.md](docs/SPEC.md), [PROTOCOL.md](docs/PROTOCOL.md), [COMPARE.md](docs/COMPARE.md), [BENCHMARKS.md](docs/BENCHMARKS.md) (every result and run), [API.md](docs/API.md), [DECISIONS.md](docs/DECISIONS.md), [DATA.md](docs/DATA.md), [CHANGELOG.md](CHANGELOG.md). The repository holds no market data.

## Licence

MIT.
