# itch-l3

itch-l3 is a C++20 library and program that rebuilds the order-by-order book of every symbol from a day of Nasdaq TotalView-ITCH 5.0 and checks it against the exchange's own executions and two open-source implementations. Each version of its criteria was tagged and pushed before its held-out day was downloaded or decoded.

The latest held-out day is Nasdaq's half day of 2025-11-28, 353,357,889 messages, under version 3 of the criteria. The file was complete, and for ten symbols chosen by rank the top five price levels agreed with both references after all 20,424,596 order messages. R-a was not met: 23 of 8,342,301 Order Executed messages were not at the best price of their side. Each met a book that this book showed crossed or locked, on a symbol outside the ten compared, so no reference could confirm that book. On three rented 4-vCPU pods the optional paged order index gave more messages per second than the default index and a median time per message 55 to 61 ns lower, on every pod and as predicted before the run. In the p99 no difference was shown, as predicted: two pods gave the paged index 40 and 20 ns more, one 60 ns less. The checks rest on agreement, so an error that all three implementations share stays invisible, and every timing comes from a laptop or from containers on hosts shared with other tenants.

## Results

Correctness, by the criteria of [docs/PROTOCOL.md](docs/PROTOCOL.md):

| File (criteria version) | Messages | Completeness | R-a: Order Executed messages at the best price | R-b: symbols met; rows agreeing |
|---|---|---|---|---|
| 2025-11-28, Nasdaq, half day, held out (3) | 353,357,889 | met | not met: 8,342,278 of 8,342,301; 23 in K4 | met, 10 of 10; 20,424,596 |
| 2020-01-30, Nasdaq, held out (2) | 423,285,709 | met | met, 8,415,610 of 8,415,610 | met, 10 of 10; 18,908,365 |
| 2020-01-30, Nasdaq BX, held out (2) | 53,268,643 | met | met, 831,687 of 831,687 | met, 10 of 10; 4,642,640 |
| 2019-12-30, Nasdaq (1) | 268,744,780 | met | met, 5,722,824 of 5,722,824 | met, 10 of 10; 10,152,737 |

- Completeness: every message had its type's length, the gzip checksums held, the day opened and closed with its System Events, and every stock locate code was announced first.
- R-a rests on the exchange's own reports: each execution, cancel, delete and replace must name a live order of its symbol with enough shares, no add may reuse a live reference (A1; 0 failures on 2025-11-28), and each Order Executed message must be at the best price of its side. A crossed or locked book excuses a miss only if both references show it (K3); the 23 misses were all outside the ten compared symbols, so they count as failures (K4). Their symbols are only in the whole report, published as its SHA-256.
- R-b: after every order message of ten symbols chosen by rank, the top five levels on both sides agreed with [martinobdl/ITCH](https://github.com/martinobdl/ITCH) and [MeatPy](https://pypi.org/project/meatpy/0.5.0/) 0.5.0, run unchanged at pinned versions.
- I1, new in version 3: the paged index gave the same report as the default one, and every timing pod's reports had the checking pod's SHA-256.

Speed under version 3: three Runpod `cpu3c` pods with 4 vCPUs, the held-out file, `native` build, median of 10 rounds (ranges, `portable` and the load: [docs/BENCHMARKS.md](docs/BENCHMARKS.md), section 16):

| Figure | Place 1, US-MD-1, AMD EPYC 7702P | Place 2, US-GA-2, AMD EPYC 9354 | Place 3, US-GA-2, AMD EPYC 9354 |
|---|---|---|---|
| `handler`, default index, messages/s | 3,826,151 | 5,924,103 | 6,083,347 |
| `handler`, paged index, messages/s | 4,988,814 | 6,624,177 | 6,742,865 |
| `latency` p50 / p99, default index, ns | 180 / 1,859 | 160 / 1,158 | 160 / 1,168 |
| `latency` p50 / p99, paged index, ns | 120 / 1,807 | 99 / 1,188 | 99 / 1,193 |

Each pod compared the two indexes round by round by an exact signed-rank test, and a difference is shown only if all three pods give p < 0.05 in the same direction. `handler`: paged higher on all three (p = 2/1024 each), shown. p50: paged lower (p = 2/512, 2/1024 and 2/1024), shown. p99: no difference shown; places 2 and 3 each gave paged higher at p = 2/1024 (median differences +40 and +20 ns), place 1 paged lower at p = 104/1024 (-60 ns). All three registered predictions held. On the host of places 2 and 3, see Limits.

Earlier timings are not compared with the pods': version 2's on a laptop under WSL2 (BENCHMARKS.md, section 11), and a comparison with four other published implementations on one rented container under [docs/COMPARE.md](docs/COMPARE.md) (section 13). There charles-cooper/itch-order-book, which keeps a total per price level and no queue of orders, was the fastest on every file.

## Method

- Criteria first: `protocol-freeze` for the main file of 2019-12-30, `protocol-v2` for the files of 2020-01-30, and `protocol-v3`, dated 2026-12-14T02:49:50Z, before the file of 2025-11-28 was first requested at 03:11:15Z. `itchl3` refuses a held-out file unless built from a clean tree that contains its tag, and logs every run on it. Before `protocol-v2`, a guard test decoded the first 2,000,000 bytes of version 2's held-out main file; its outputs were deleted unread (PROTOCOL.md version 2, section 1.3).
- Version 3: one rented pod made the checks; three timing pods each fetched the file, required its SHA-256, repeated the checks and ran a slot. Records left each pod as checked lines of its log (`bench-results/held-out-v3/`).
- Timing: the time stamp counter on one pinned vCPU; a warm-up, then 10 rounds; median with minimum and maximum.
- Version 1 named the project itch-book and the program `itchbook`; its records keep those names. Release 1.0.0 adds packaging after `protocol-v2` and leaves the measured targets' build unchanged ([D024](docs/DECISIONS.md)).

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

`--peak` is `peak_live_orders` from `check.json`. A full slot runs `scripts/bench_slot.sh v2` (`v3` for version 3's ten configurations), a version 3 pod runs `container/run_v3.sh`, R-b's commands are in BENCHMARKS.md section 10 (with `itchl3` for `itchbook`), and the comparison runs `comparison/pod.sh` on a fresh pod (COMPARE.md section 7).

`--index open|paged` picks the order index of `check`, `dump` and `bench`; the decoder reads all 23 message types of the revision of April 28, 2023.


## Limits

- Agreement: R-b cannot see an error that all three implementations share, and R-a checks only what each message reveals about the order it names. On rows priced 10,000.0000 or more (8,194 on the 2020-01-30 main file, 27 on 2025-11-28) only MeatPy checks the cents.
- No published digest for 2025-11-28: Nasdaq's host answered 404 for its `.done` and `.md5sum` files, so the file rests on its size, its gzip checksums and four downloads with one SHA-256.
- Shared hosts: the pods' hosts had other tenants, and the 1-minute load average before a run reached 143.20 on place 1. Places 2 and 3 ran in one data centre on one CPU model with host boot times 0.21 s apart, so they most likely shared one host: the rule of three places rested on at most two hosts.
- The times of the tags and of the first requests are the author's own records.
- Versions 1 and 2 timed one laptop under WSL2, with work on the Windows side not stopped. The comparison measured throughput of different work on one shared host, and checked the other programs by message count only.
- `--index paged` maps a pool of 1 GiB and writes it at start: on the 2019-12-30 main file `check` peaks at 1,423,352 KiB resident against 598,680 KiB with the default index (`bench-results/v3-dev/verify/v3.json`).

All limits, with their numbers: [docs/BENCHMARKS.md](docs/BENCHMARKS.md), sections 9, 14 and 17.

## Documents

[SPEC.md](docs/SPEC.md), [PROTOCOL.md](docs/PROTOCOL.md), [COMPARE.md](docs/COMPARE.md), [BENCHMARKS.md](docs/BENCHMARKS.md) (every result and run), [API.md](docs/API.md), [DECISIONS.md](docs/DECISIONS.md), [DATA.md](docs/DATA.md), [CHANGELOG.md](CHANGELOG.md). The repository holds no market data.

## Licence

MIT.
