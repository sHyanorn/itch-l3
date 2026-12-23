# itch-l3

itch-l3 is a C++20 library and program, with a Python package, that rebuilds the order-by-order book of every symbol from a day of Nasdaq TotalView-ITCH 5.0 and checks it against the exchange's own executions and four open-source implementations.

Install the package, for CPython 3.10 or newer on Linux, macOS or Windows, and fetch the sample day. Both lines run in bash, cmd and PowerShell where `python` and `pip` are that Python's, as in a virtual environment:

```shell
pip install itchl3
python -c "import urllib.request as u; u.urlretrieve('https://raw.githubusercontent.com/sHyanorn/itch-l3/main/examples/sample.itch.gz', 'sample.itch.gz')"
```

```python
import itchl3
day = "sample.itch.gz"  # a synthetic day of this repository, fetched above
report = itchl3.check(day, market="Q")  # the report of `itchl3 check`; "B" for BX
print("completeness:", report["completeness"], "refused messages:", report["refused_messages"])
shares = sum(int(b["E"]["shares"].sum()) for b in itchl3.Reader(day) if "E" in b)
print("shares executed:", shares)  # Reader gives each message type's fields as numpy columns
```

```text
completeness: met refused messages: 0
shares executed: 49710
```

`examples/sample.itch.gz` is a synthetic day of 2,018 messages, written by `comparison/diff/synth_day.py --messages 2000`; to read a real day, give its path instead, such as that of Nasdaq BX's sample day [`20191230.BX_ITCH_50.gz`](https://emi.nasdaq.com/ITCH/Nasdaq%20BX%20ITCH/20191230.BX_ITCH_50.gz) (391 MB, `market="B"`), which the C++ examples take as their first argument.

```cpp
#include <cstdio>
#include "itchl3/check.hpp"  // target itchl3::study, installed as in Build and use

int main(int, char** argv) {  // DAY: the report of `itchl3 check` on a Nasdaq day
  const itchl3::CheckResult r = itchl3::run_check(argv[1], {});  // {.study = {.market = 'B'}} for BX
  std::puts(itchl3::check_report(r, argv[1]).c_str());
}
```

## Results

Each version of the criteria in [docs/PROTOCOL.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/PROTOCOL.md) was tagged and pushed before its held-out day was decoded, apart from one recorded test on the first 2,000,000 bytes of version 2's main file, and version 4, which added no day, was tagged before its two new references' books were compared; `itchl3` records a run on a held-out file only when built from a clean tree that contains its tag. [docs/RESULTS.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/RESULTS.md) gives the method, the exceptions and the reading of each result.

| File (criteria version) | Messages | Completeness | R-a: Order Executed messages at the best price | R-b: ten symbols; rows agreeing | R-c: every symbol; rows agreeing |
|---|---|---|---|---|---|
| 2025-11-28, Nasdaq, half day, held out (3; R-c 4) | 353,357,889 | met | not met: 8,342,278 of 8,342,301 | met; 20,424,596 | met, 12,056 symbols; 343,399,559 |
| 2020-01-30, Nasdaq, held out (2) | 423,285,709 | met | met, 8,415,610 of 8,415,610 | met; 18,908,365 | not compared |
| 2020-01-30, Nasdaq BX, held out (2) | 53,268,643 | met | met, 831,687 of 831,687 | met; 4,642,640 | not compared |
| 2019-12-30, Nasdaq (1; R-c 4) | 268,744,780 | met | met, 5,722,824 of 5,722,824 | met; 10,152,737 | met, 8,892 symbols; 263,241,937 |

- Completeness: every message had its type's length, the gzip checksums held, the day opened and closed with its System Events, and every stock locate code was announced first.
- R-a rests on the exchange's own reports: every execution, cancel, delete and replace names a live order of its symbol, and every Order Executed message is at the best price of its side unless both references show the same crossed or locked book.
- R-b: after every order message of ten symbols chosen by rank, the top five levels of both sides agreed with [martinobdl/ITCH](https://github.com/martinobdl/ITCH) and [MeatPy](https://pypi.org/project/meatpy/0.5.0/) 0.5.0. R-c, in version 4: the same after every order message of every symbol, by hash, with [groovg/itch-book](https://github.com/groovg/itch-book) and [bbalouki/itchcpp](https://github.com/bbalouki/itchcpp) ([bench-results/v4/RESULTS.md](https://github.com/sHyanorn/itch-l3/blob/main/bench-results/v4/RESULTS.md)).
- The 23 misses of 2025-11-28 were all on SMX, outside R-b's ten symbols. Both of R-c's references showed SMX's book crossed or locked before each of them, so under version 4 all 23 are the exception K3; version 3's verdict stands, and this reading is published beside it.

Speed under version 3, on three Runpod `cpu3c` pods with 4 vCPUs, the held-out file and the `native` build, median of 10 rounds ([docs/BENCHMARKS.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/BENCHMARKS.md), section 16):

| Order index | `handler`, messages/s | `latency` p50, ns | `latency` p99, ns |
|---|---|---|---|
| default | 3,826,151 to 6,083,347 | 160 to 180 | 1,158 to 1,859 |
| paged | 4,988,814 to 6,742,865 | 99 to 120 | 1,188 to 1,807 |

The paged index was faster on every pod and had the lower p50 (an exact signed-rank test, p < 0.05 on each pod); no p99 difference was shown. Each time includes the timer's own cost, 20 ns at p50 and 30 ns at p99. In a comparison with four other published implementations on one rented container, charles-cooper/itch-order-book, which keeps a total per price level and no queue of orders, was the fastest on every file ([docs/COMPARE.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/COMPARE.md)).

The main limits: the checks rest on agreement, so an error that every implementation shares stays invisible; R-c compares five levels a side, by hash, for the symbol of each order message only; and every timing comes from a laptop or from containers on hosts shared with other tenants. All of them, with their numbers: [docs/RESULTS.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/RESULTS.md#limits).

## Build and use

Requirements: CMake 3.28 or newer and GCC 13.3, Clang 18, Apple clang or MSVC 19.52 (Visual Studio 2026). The two libraries and their package build on Linux, macOS and Windows; the `itchl3` program builds on Linux and Windows on x86-64, and its `bench` runs on Linux only (D046).

```bash
git clone https://github.com/sHyanorn/itch-l3 && cd itch-l3
cmake --preset native && cmake --build --preset native && ctest --preset native
cmake --install build/native --prefix "$HOME/.local"
```

On macOS or Linux aarch64, build and install the two libraries alone: `cmake --preset portable && cmake --build --preset portable --target itchl3_book itchl3_study && cmake --install build/portable --prefix "$HOME/.local"`. On Windows x86-64 the `portable` preset builds the libraries, the program and the tests with Visual Studio: `cmake --preset portable; cmake --build --preset portable; ctest --preset portable`.

```cmake
find_package(itchl3 3.0 CONFIG REQUIRED)
target_link_libraries(app PRIVATE itchl3::book)  # itchl3::study adds the checks
```

The book alone, fed frame by frame:

```cpp
#include <cstdio>
#include <cstdlib>
#include <memory>

#include "itchl3/book.hpp"
#include "itchl3/frame_reader.hpp"
#include "itchl3/gzip_reader.hpp"

int main(int, char** argv) {  // DAY LOCATE: that stock locate's best bid at the end of the day
  using Book = itchl3::Book<itchl3::SortedLevels, itchl3::RefusalCounts>;  // counts what it refused
  auto book = std::make_unique<Book>(itchl3::BookConfig{.prefault = false});  // memory as needed
  itchl3::GzipReader gz(argv[1]);
  itchl3::FrameReader<itchl3::GzipReader> frames(gz);
  while (frames.next_block([&](std::uint64_t offset, itchl3::Payload p) {
    if (!p.empty()) book->on_payload(offset, p);  // an empty payload is the end frame
  })) {
  }
  const auto locate = static_cast<std::uint16_t>(std::atoi(argv[2]));
  if (const auto bid = book->best(locate, 'B')) {  // price, shares, orders
    std::printf("%u x %llu\n", bid->price, static_cast<unsigned long long>(bid->shares));
  }
  const auto& refused = book->listener().counts;  // nonzero where the file has gaps
  for (std::size_t k = 0; k < refused.size(); ++k) {
    std::printf("%s %llu\n", itchl3::RefusalCounts::kNames[k],
                static_cast<unsigned long long>(refused[k]));
  }
  const auto& unknown = frames.unknown_types();  // frames of a type Nasdaq added since, skipped
  std::printf("unknown_types %llu\n", static_cast<unsigned long long>(unknown.frames));
}
```

[examples/best_quote.cpp](https://github.com/sHyanorn/itch-l3/blob/main/examples/best_quote.cpp) follows one symbol's best quote through the day and acts on each change. [docs/API.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/API.md) describes the interface; `add_subdirectory` also works.

## Python

The package reads a day into numpy arrays, one for each field of each message type, keeps the book of every symbol if asked (`Reader(path, book=True)`, then `best`, `depth`, `locate` and `symbol`), and gives the report of `itchl3 check` as a dict: [docs/API.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/API.md#python). Where messages are missing, `Reader` and the two functions below warn at the end of the file that the numbers may be wrong.

`itchl3.top_levels(path, symbols, depth=5, market="B")` gives the best levels of each chosen symbol after each of its order messages, or with `every=1_000_000_000` at each second, a table of numpy columns at a time, which `pandas.DataFrame` and `polars.DataFrame` take as it is. Prices are integers in units of $0.0001 and timestamps are nanoseconds since midnight in New York. This saves one symbol's two best levels at each half millisecond of the sample day, which lasts two, to Parquet in dollars, null where the level is missing; the file does not hold its date, so the example gives it (`pip install polars`):

```python
import itchl3, polars as pl
batches = itchl3.top_levels("sample.itch.gz", ["SYM1"], depth=2, market="Q", every=500_000)
table = pl.concat(pl.DataFrame(batch) for batch in batches)
midnight = pl.lit("2019-12-30").str.to_datetime(time_unit="ns", time_zone="America/New_York")
columns = [(midnight + pl.col("timestamp").cast(pl.Duration("ns"))).alias("time")]
for k in (1, 2):
    for side in ("bid", "ask"):
        dollars = (pl.col(f"{side}_price_{k}") / 10_000).round(4)
        columns += [pl.when(pl.col(f"{side}_levels") >= k).then(dollars), f"{side}_shares_{k}"]
table.select(columns).write_parquet("SYM1.parquet")
print(pl.read_parquet("SYM1.parquet").write_csv(), end="")
```

```text
time,bid_price_1,bid_shares_1,ask_price_1,ask_shares_1,bid_price_2,bid_shares_2,ask_price_2,ask_shares_2
2019-12-30T00:00:00.000500000-0500,9.98,76,10.01,637,9.97,2000,10.03,100
2019-12-30T00:00:00.001000000-0500,9.98,3520,10.01,1550,9.97,300,10.02,800
2019-12-30T00:00:00.001500000-0500,9.98,2003,10.01,4,9.97,2000,10.02,700
2019-12-30T00:00:00.002000000-0500,9.99,215,10.02,512,9.98,702,10.03,3600
```

`itchl3.trades(path, symbols)` gives such tables of the trades that count in the day's volume, each with the quote before it. This gives each symbol's share-weighted effective spread in basis points from the quote before each [sweep](https://github.com/sHyanorn/itch-l3/blob/main/docs/API.md#the-columns-of-trades):

```python
import itchl3, polars as pl
trades = itchl3.trades("sample.itch.gz", ["SYM1", "SYM2", "SYM3"])
table = pl.concat(pl.DataFrame(batch) for batch in trades)
table = table.with_columns(symbol=pl.col("locate").replace_strict(trades.symbols))
print(table.select("symbol", "price", "shares", "bid_price", "ask_price").head(3).write_csv())
quoted = table.filter(pl.col("type") != b"Q", pl.col("bid_shares") > 0, pl.col("ask_shares") > 0)
mid = pl.mean_horizontal(pl.col("bid_price", "ask_price").first().over("locate", "timestamp"))
quoted = quoted.with_columns(bps=20_000 * (pl.col("price") - mid).abs() / mid)
spread = (pl.col("bps") * pl.col("shares")).sum() / pl.col("shares").sum()
by_symbol = quoted.group_by("symbol").agg(trades=pl.len(), effective_spread=spread)
print(by_symbol.sort("symbol").write_csv(float_precision=2), end="")
```

```text
symbol,price,shares,bid_price,ask_price
SYM3,299900,157,299900,300200
SYM3,300200,204,299900,300200
SYM2,199900,142,199900,200100

symbol,trades,effective_spread
SYM1,43,29.07
SYM2,52,10.00
SYM3,48,8.12
```

## Reproduce

A build of `itchl3` from a clean tree of a full `git clone`, which has the protocol tags, appends each run on a held-out or evaluation day to that day's run log; any other build, such as one from a clone made with `--depth 1` or a source archive, reads these days, starts the report of `check`, `dump` or `bench` with `"of_record": false` and logs nothing; it refuses a pipe.

```bash
export ITCH_DATA=$HOME/itch-data ITCH_HELD_OUT=$HOME/itch-held-out
scripts/fetch.sh development && scripts/fetch.sh held-out-bx
build/native/itchl3 check "$ITCH_HELD_OUT/20200130.BX_ITCH_50.gz" --out check.json
build/native/itchl3 bench "$ITCH_HELD_OUT/20200130.BX_ITCH_50.gz" --mode handler --levels sorted \
  --peak 69067 --arena-touch 8 --out run.json
```

`--peak` is `peak_live_orders` from `check.json`. A full slot runs `scripts/bench_slot.sh v2` (`v3` for version 3's ten configurations), a version 3 pod runs `container/run_v3.sh`, R-b's commands are in BENCHMARKS.md section 10 (with `itchl3` for `itchbook`), and the comparison runs `comparison/pod.sh` on a fresh pod (COMPARE.md section 7). R-c builds its drivers with `comparison/diff/build.sh EXT build/native` and runs `comparison/diff/run.py run` and `comparison/diff/k3.py` on a day (`bench-results/v4/RESULTS.md`).

`--index open|paged` picks the order index of `check`, `dump` and `bench`; the decoder reads all 23 message types of the revision of April 28, 2023. A frame of any other type is skipped by its length and counted, and `check` reports it under C1, which is then not met (D048).

## Documents

[RESULTS.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/RESULTS.md), [SPEC.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/SPEC.md), [PROTOCOL.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/PROTOCOL.md), [COMPARE.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/COMPARE.md), [BENCHMARKS.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/BENCHMARKS.md) (every result and run), [API.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/API.md), [DECISIONS.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/DECISIONS.md), [DATA.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/DATA.md), [CHANGELOG.md](https://github.com/sHyanorn/itch-l3/blob/main/CHANGELOG.md). The repository holds no market data.

## Licence

MIT.
