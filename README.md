# itch-l3

itch-l3 is a C++20 library and program that rebuilds the order-by-order book of every symbol from a day of Nasdaq TotalView-ITCH 5.0 and checks it against the exchange's own executions and four open-source implementations. Each version of its criteria was tagged and pushed before its held-out day was decoded, apart from one recorded test on the first 2,000,000 bytes of version 2's main file, and version 3's tag came before its day was downloaded. Version 4 adds no new day: its tag came before its two new references' books were compared with this book's on the days of versions 1 and 3.

The latest held-out day is Nasdaq's half day of 2025-11-28, 353,357,889 messages, under version 3 of the criteria. The file passed every completeness check, and for ten symbols chosen by rank the top five price levels agreed with both references after all 20,424,596 order messages. R-a was not met: 23 of 8,342,301 Order Executed messages were not at the best price of their side. At each of them this book showed that symbol's best bid at or above its best ask, and all 23 were on symbols outside the ten compared, so no reference could say whether that crossed book was the exchange's or an error of this book. On three rented 4-vCPU pods, two of them most likely on one host, the optional paged order index gave more messages per second than the default index on every pod, and a p50 time per message lower by a median of 55 to 61 ns, as predicted before the run. In the p99 no difference was shown, as predicted: two pods gave the paged index 40 and 20 ns more, each at p = 2/1024, and the third 60 ns less at p = 104/1024. The checks rest on agreement, so an error that all three implementations share stays invisible, and every timing comes from a laptop or from containers on hosts shared with other tenants.

Version 4 of the criteria compared every symbol of 2025-11-28 and of 2019-12-30 with two more open-source implementations, [groovg/itch-book](https://github.com/groovg/itch-book) and [bbalouki/itchcpp](https://github.com/bbalouki/itchcpp): after every order message, the top five levels of each side of that message's symbol, by hash. Every row agreed on both days, 343,399,559 rows on 12,056 symbols and 263,241,937 rows on 8,892 symbols, so R-c is met on each. Version 4 also read the 23 Order Executed messages of 2025-11-28 again under version 1's K3 rule with these two references. All 23 were on one symbol, SMX, and both references showed its book crossed or locked before each of them, so under version 4 all 23 are K3. Version 3's verdict above stands, and this reading is published beside it.

## Results

Correctness, by the criteria of [docs/PROTOCOL.md](docs/PROTOCOL.md):

| File (criteria version) | Messages | Completeness | R-a: Order Executed messages at the best price | R-b: symbols met; rows agreeing |
|---|---|---|---|---|
| 2025-11-28, Nasdaq, half day, held out (3) | 353,357,889 | met | not met: 8,342,278 of 8,342,301 | met, 10 of 10; 20,424,596 |
| 2020-01-30, Nasdaq, held out (2) | 423,285,709 | met | met, 8,415,610 of 8,415,610 | met, 10 of 10; 18,908,365 |
| 2020-01-30, Nasdaq BX, held out (2) | 53,268,643 | met | met, 831,687 of 831,687 | met, 10 of 10; 4,642,640 |
| 2019-12-30, Nasdaq (1) | 268,744,780 | met | met, 5,722,824 of 5,722,824 | met, 10 of 10; 10,152,737 |

- Completeness: every message had its type's length, the gzip checksums held, the day opened and closed with its System Events, and every stock locate code was announced first.
- R-a rests on the exchange's own reports: every execution, cancel, delete and replace must name a live order of its symbol, executions and cancels with enough shares, no add may reuse a live reference (A1; 0 failures on 2025-11-28), and every Order Executed message must be at the best price of its side, unless both references show the same crossed or locked book (K3); the 23 misses were outside R-b's ten symbols, so they count as failures (K4).
- R-b: after every order message of ten symbols chosen by rank, the top five levels on both sides agreed with [martinobdl/ITCH](https://github.com/martinobdl/ITCH) and [MeatPy](https://pypi.org/project/meatpy/0.5.0/) 0.5.0, run unchanged at pinned versions.
- I1, new in version 3: the paged index gave the same report as the default one in every field but the index's name and peak of pages, and every timing pod's two reports had the checking pod's SHA-256.

Under version 4 ([bench-results/v4/RESULTS.md](bench-results/v4/RESULTS.md)):

| File | R-c: rows agreeing; symbols | Order Executed messages waiting on K3: K3; K4 |
|---|---|---|
| 2025-11-28, Nasdaq, half day | met, 343,399,559 of 343,399,559; 12,056 | 23: 23; 0 |
| 2019-12-30, Nasdaq | met, 263,241,937 of 263,241,937; 8,892 | 0 |

- R-c, new in version 4: after every order message of every symbol, the top five levels on both sides agreed with groovg/itch-book and bbalouki/itchcpp, run unchanged at pinned commits. A disagreeing row fails the day unless a mechanism written before the tag explains it; the list of mechanisms was empty, and no row disagreed.
- The K3 reading: the Order Executed messages that R-a left waiting on K3, read under version 1's rule with R-c's references in place of R-b's. It is published beside version 3's result and does not replace it.

Speed under version 3: three Runpod `cpu3c` pods with 4 vCPUs, the held-out file, `native` build, median of 10 rounds (ranges, `portable` and the load: [docs/BENCHMARKS.md](docs/BENCHMARKS.md), section 16):

| Figure | Place 1, US-MD-1, AMD EPYC 7702P | Place 2, US-GA-2, AMD EPYC 9354 | Place 3, US-GA-2, AMD EPYC 9354 |
|---|---|---|---|
| `handler`, default index, messages/s | 3,826,151 | 5,924,103 | 6,083,347 |
| `handler`, paged index, messages/s | 4,988,814 | 6,624,177 | 6,742,865 |
| `latency` p50 / p99, default index, ns | 180 / 1,859 | 160 / 1,158 | 160 / 1,168 |
| `latency` p50 / p99, paged index, ns | 120 / 1,807 | 99 / 1,188 | 99 / 1,193 |

Each pod compared the two indexes round by round by an exact signed-rank test, and a difference is shown only if all three pods give p < 0.05 in the same direction. `handler`: paged higher on all three (p = 2/1024 each), shown. p50: paged lower (p = 2/512, 2/1024 and 2/1024), shown. p99: no difference shown; places 2 and 3 each gave paged higher at p = 2/1024 (median differences +40 and +20 ns), place 1 paged lower at p = 104/1024 (-60 ns). All three registered predictions held. On the host of places 2 and 3, see Limits. Each time per message includes the timing's own cost, 20 ns at p50 and 30 ns at p99, which is not subtracted.

Earlier timings are not compared with the pods': version 2's on a laptop under WSL2 and on a rented container (BENCHMARKS.md, sections 11 and 12), and a comparison with four other published implementations on one rented container under [docs/COMPARE.md](docs/COMPARE.md) (section 13). There charles-cooper/itch-order-book, which keeps a total per price level and no queue of orders, was the fastest on every file.

## Method

- Criteria first: `protocol-freeze` for the main file of 2019-12-30, `protocol-v2` for the files of 2020-01-30, and `protocol-v3`, dated 2026-12-14T02:49:50Z, before the file of 2025-11-28 was first requested at 03:11:15Z. `itchl3` refuses a held-out file unless built from a clean tree that contains its tag, and logs every run on it. The one deviation, version 2's guard test, is in PROTOCOL.md version 2, section 1.3; its outputs were deleted unread.
- Version 3: one rented pod made the checks; three timing pods each fetched the file, required its SHA-256, repeated the checks and ran a slot. Records left each pod as checked lines of its log (`bench-results/held-out-v3/`).
- Version 4: the tag `protocol-v4` was on the public repository at 07:56:28Z on 2026-12-18, before the drivers read either day. One cloud session's container fetched each day itself, required the SHA-256 of DATA.md, ran `itchl3 check`, the three drivers and the K3 reading, logged every driver run in `bench-results/v4/runs.jsonl`, and deleted the day after its runs.
- Timing: the time stamp counter on one pinned vCPU; a warm-up, then 10 rounds; median with minimum and maximum.
- Version 1's records keep the old names itch-book and `itchbook`. Release 1.0.0 added packaging after `protocol-v2` and changed no measured target ([D024](docs/DECISIONS.md)). Release 2.0.0 adds the exit status of [D031](docs/DECISIONS.md) after `protocol-v3`; every run of version 3 came from a commit before it.

## Build and use

Requirements: CMake 3.28 or newer and GCC 13.3, Clang 18 or Apple clang. The two libraries and their package build on Linux and macOS; the `itchl3` program needs Linux on x86-64.

```bash
cmake --preset native && cmake --build --preset native && ctest --preset native
cmake --install build/native --prefix "$HOME/.local"
```

```cmake
find_package(itchl3 2.0 CONFIG REQUIRED)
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

## Python

The package `itchl3` reads a day into numpy arrays, one for each field of each message type, keeps the book of every symbol if asked, and gives the report of `itchl3 check` as a dict. Its wheels serve CPython 3.12 and newer on Linux x86-64 and aarch64 and on macOS:

```bash
pip install itchl3
```

A build from main is `pip install "itchl3 @ git+https://github.com/sHyanorn/itch-l3"`, which needs the compiler, git and network access that [docs/API.md](docs/API.md#python) names.

```python
import itchl3

path = "20191230.BX_ITCH_50.gz"  # the development file: scripts/fetch.sh development
report = itchl3.check(path, market="B")  # the report of `itchl3 check`; "B" for BX, "Q" for Nasdaq
print(report["messages"], report["completeness"], report["r_a"]["status"])

shares = 0
for batch in itchl3.Reader(path):  # {type: {column: numpy array}}, 1,048,576 messages at a time
    if "E" in batch:  # Order Executed
        shares += int(batch["E"]["shares"].sum())
print("shares executed:", shares)
```

[docs/API.md](docs/API.md#python) names the files for the other systems and the sdist, and describes the whole interface, the book's queries included.

## Reproduce

```bash
export ITCH_DATA=$HOME/itch-data ITCH_HELD_OUT=$HOME/itch-held-out
scripts/fetch.sh development && scripts/fetch.sh held-out-bx
build/native/itchl3 check "$ITCH_HELD_OUT/20200130.BX_ITCH_50.gz" --out check.json
build/native/itchl3 bench "$ITCH_HELD_OUT/20200130.BX_ITCH_50.gz" --mode handler --levels sorted \
  --peak 69067 --arena-touch 8 --out run.json
```

`--peak` is `peak_live_orders` from `check.json`. A full slot runs `scripts/bench_slot.sh v2` (`v3` for version 3's ten configurations), a version 3 pod runs `container/run_v3.sh`, R-b's commands are in BENCHMARKS.md section 10 (with `itchl3` for `itchbook`), and the comparison runs `comparison/pod.sh` on a fresh pod (COMPARE.md section 7).

R-c builds its drivers with `comparison/diff/build.sh EXT build/native` and runs `comparison/diff/run.py run` and `comparison/diff/k3.py` on a day (`bench-results/v4/RESULTS.md`).

`--index open|paged` picks the order index of `check`, `dump` and `bench`; the decoder reads all 23 message types of the revision of April 28, 2023.

## Limits

- Agreement: R-b cannot see an error that all three implementations share, and R-a checks only what each message reveals about the order it names. On rows priced 10,000.0000 or more (8,194 on the 2020-01-30 main file, 27 on 2025-11-28) only MeatPy checks the cents.
- Version 3 kept no record naming the symbols of R-a's 23 misses: the report that did was deleted with the pods, which kept only its SHA-256. Version 4's check report, committed, puts all 23 on SMX.
- R-c compares the top five levels of each side by hash after each order message, for that message's symbol only: levels below the fifth, order counts and queues are not compared, an error that all three implementations share stays invisible, and a change to another symbol's book shows only at that symbol's next order message, and not at all if it has none.
- No published digest for 2025-11-28: Nasdaq's host answered 404 for its `.done` and `.md5sum` files, so the file rests on its size, its gzip checksums and five downloads with one SHA-256.
- Shared hosts: the pods' hosts had other tenants (load average up to 143.20 on place 1). Place 3's first pod stopped before its slot and its replacement went to place 2's data centre, as the protocol allowed; by their boot times and idle counters the two most likely shared one host, so the rule of three places rested on at most two hosts.
- The times of the tags and of the first requests are the author's own records.
- Versions 1 and 2 timed one laptop under WSL2, with work on the Windows side not stopped. The comparison measured throughput of different work on one shared host, checking the other programs by message count only.
- The paged index uses more memory: 1,140,130,812 bytes against 268,435,456 for the default index on 2025-11-28, and `check` or `dump` with it writes a pool of 1 GiB at start.

All limits, with their numbers: [docs/BENCHMARKS.md](docs/BENCHMARKS.md), sections 9, 14, 17 and 19.

## Documents

[SPEC.md](docs/SPEC.md), [PROTOCOL.md](docs/PROTOCOL.md), [COMPARE.md](docs/COMPARE.md), [BENCHMARKS.md](docs/BENCHMARKS.md) (every result and run), [API.md](docs/API.md), [DECISIONS.md](docs/DECISIONS.md), [DATA.md](docs/DATA.md), [CHANGELOG.md](CHANGELOG.md). The repository holds no market data.

## Licence

MIT.
