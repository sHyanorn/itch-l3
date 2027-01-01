# itch-l3

itch-l3 rebuilds the order book of every symbol, order by order, from a day of Nasdaq TotalView-ITCH 5.0. It is a Python package, a C++20 library and a program, for anyone who studies or tests trading on Nasdaq's daily files.

**In 1.1 billion messages from four day files, all but 23 of 23.3 million executions fall at the best price of its book.** Its top five levels agree with those of [four other implementations](#results). In Python, reading every message of a day of 29 million as numpy columns, with the book of every symbol, takes [4.7 s and 174 MiB](https://github.com/sHyanorn/itch-l3/blob/main/CHANGELOG.md) on a 4-vCPU cloud machine.

Install the package, for CPython 3.10 or newer on Linux, macOS or Windows, and fetch a sample day. Run both lines in a virtual environment, so that `python` and `pip` are that Python's, in bash, cmd or PowerShell:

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
print("shares of E messages:", shares)  # Reader gives each message type's fields as numpy columns
```

```text
completeness: met refused messages: 0
shares of E messages: 49710
```

`met` says that every frame reads as a message, a gzip file is undamaged and the day has its beginning and its end. A gap in the middle leaves it `met` and shows in `refused_messages`, the messages that did not fit the book. `E` is one of four types that execute shares, and [`trades`](#trades-and-their-quotes) gives a day's volume.

The sample is a synthetic day of 2,018 messages. For a real one, download [Nasdaq BX's sample day](https://emi.nasdaq.com/ITCH/Nasdaq%20BX%20ITCH/20191230.BX_ITCH_50.gz) (391 MB) and pass its path with `market="B"`.

## Python

`Reader` gives a day as numpy arrays, one for each field of each message type. With `book=True` it also keeps the book of every symbol, which `best`, `depth`, `locate` and `symbol` read. `check` gives the report as a dict. If messages are missing from a file, `top_levels`, `trades`, `orders` and a `Reader` with its book warn at its end that the numbers may be wrong. A `Reader` without a book warns only of a missing end and is silent on a gap in the middle. [docs/API.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/API.md#python) has every function and column.

### The best levels

`itchl3.top_levels(path, symbols, depth=5, market="B")` gives the best levels of each symbol you name, after each of its order messages. With `every=1_000_000_000` it gives them at each second. The tables are numpy columns, which `pandas.DataFrame` and `polars.DataFrame` take as they are. Prices are integers in units of $0.0001, and timestamps are nanoseconds since midnight in New York.

This saves one symbol's two best levels to Parquet, in dollars, every half millisecond (`pip install polars`). The sample day lasts two milliseconds. The file does not hold its date, so the example gives it:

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

### Trades and their quotes

`itchl3.trades(path, symbols)` gives the trades that count in the day's volume, each with the quote just before it. This computes each symbol's effective spread in basis points, weighted by shares, from the quote before each [sweep](https://github.com/sHyanorn/itch-l3/blob/main/docs/API.md#the-columns-of-trades). Nasdaq numbers the stocks anew each day, so map a `locate` with the `symbols` of the same day: another day's give wrong names without an error.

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

Without symbols, `trades` gives those of the whole market. This makes the daily bar of every symbol, in dollars, from the trades between 9:30 and 16:00, without those that Nasdaq [broke later](https://github.com/sHyanorn/itch-l3/blob/main/docs/API.md#the-columns-of-trades). The open and the close are the prices of Nasdaq's opening and closing crosses where a stock has them. Nasdaq also holds crosses in some stocks listed elsewhere, such as Ford, whose official prices are those of their own exchange. The file holds the trades of one exchange, so the volume is a part of the whole market's. Nasdaq's test symbols, such as ZVZZT, get bars too; `authenticity` is `T` in their `R` messages. The example reads the file twice, first for the messages that open and close the market:

```python
import itchl3, polars as pl
events = pl.concat(pl.DataFrame(b["S"]) for b in itchl3.Reader("sample.itch.gz") if "S" in b)
start, end = events.filter(pl.col("event_code").is_in([b"Q", b"M"]))["index"]  # 9:30 and 16:00
trades = itchl3.trades("sample.itch.gz")  # every symbol; broken is complete after the last batch
table = pl.concat(pl.DataFrame(batch) for batch in trades).filter(~pl.col("match").is_in(trades.broken))
price, cross = (pl.col("price") / 10_000).round(4), pl.col("cross_type")
table = table.filter(pl.col("index").is_between(start, end) | cross.is_in([b"O", b"C"]))
first = pl.coalesce(price.filter(cross == b"O").first(), price.first())
ohlc = {"open": first, "high": price.max(), "low": price.min(), "close": price.last()}
symbol = pl.col("locate").replace_strict(trades.symbols)
bars = table.group_by(symbol=symbol).agg(**ohlc, volume=pl.col("shares").sum())
print(bars.sort("symbol").head(3).write_csv(), end="")
```

```text
symbol,open,high,low,close,volume
SYM1,9.98,10.02,9.98,10.02,8509
SYM2,19.99,20.01,19.99,19.99,8576
SYM3,29.99,30.02,29.98,29.99,10204
```

### Every order message

`itchl3.orders(path, symbols)` gives each order message with the side, the price and the shares of its order and what remains of it, for the symbols you name or for all. The rows of every symbol on a day of the main market take about 17 GB together: read them a batch at a time, or let `convert` write them. This follows one order from the message that made it out of an older one to its last share:

```python
import itchl3, polars as pl
orders = itchl3.orders("sample.itch.gz", ["SYM1"])
table = pl.concat(pl.DataFrame(b) for b in orders).with_columns(pl.col("type", "side").cast(pl.String))
print(table.filter(ref=902).drop("locate", "timestamp").write_csv(), end="")
```

```text
index,type,ref,old_ref,side,price,shares,remaining
716,U,902,879,B,99900,200,200
752,E,902,0,B,99900,56,144
783,E,902,0,B,99900,102,42
838,C,902,0,B,99900,42,0
```

### Files for other tools

This writes the trades of a whole day as Parquet, with symbols, times in UTC and prices in dollars (`pip install polars`). `--table` takes `orders`, `levels` or [LOBSTER's format](https://github.com/sHyanorn/itch-l3/blob/main/docs/API.md#files-for-other-tools) in its place:

```shell
python -m itchl3 convert 20191230.BX_ITCH_50.gz trades.parquet
```

## Build and use

The C++ libraries build with CMake 3.28 or newer and GCC 13.3, Clang 18, Apple clang or MSVC 19.52 (Visual Studio 2026):

```bash
git clone https://github.com/sHyanorn/itch-l3 && cd itch-l3
cmake --preset native && cmake --build --preset native && ctest --preset native
cmake --install build/native --prefix "$HOME/.local"
```

- **Linux and Windows on x86-64** build the libraries and the `itchl3` program. Its `bench` runs on Linux only.
- **On Windows** use the `portable` preset: `cmake --preset portable; cmake --build --preset portable; ctest --preset portable`.
- **On macOS or Linux aarch64** build the two libraries alone: `cmake --preset portable && cmake --build --preset portable --target itchl3_book itchl3_study && cmake --install build/portable --prefix "$HOME/.local"`.

```cmake
find_package(itchl3 3.0 CONFIG REQUIRED)
target_link_libraries(app PRIVATE itchl3::book)  # itchl3::study adds the checks
```

This prints the report of `itchl3 check` on a day, the one that the Python example reads:

```cpp
#include <cstdio>
#include "itchl3/check.hpp"  // target itchl3::study, installed as in Build and use

int main(int, char** argv) {  // DAY: the report of `itchl3 check` on a Nasdaq day
  const itchl3::CheckResult r = itchl3::run_check(argv[1], {});  // {.study = {.market = 'B'}} for BX
  std::puts(itchl3::check_report(r, argv[1]).c_str());
}
```

This feeds the book alone, frame by frame:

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

## Results

The rebuilt book fits the exchange's own messages and agrees with the other implementations wherever they were compared. All four files are `met`, and every cancel, delete, replace and execution names an order in the book, so no gap shows. A row holds the top five levels of both sides after one order message:

| Day file | Messages | Executions at the best price | Rows that agree, ten symbols | Rows that agree, every symbol |
|---|---|---|---|---|
| Nasdaq, 2025-11-28, half day | 353,357,889 | 8,342,278 of 8,342,301 | all 20,424,596 | all 343,399,559 |
| Nasdaq, 2020-01-30 | 423,285,709 | all 8,415,610 | all 18,908,365 | not compared |
| Nasdaq BX, 2020-01-30 | 53,268,643 | all 831,687 | all 4,642,640 | not compared |
| Nasdaq, 2019-12-30 | 268,744,780 | all 5,722,824 | all 10,152,737 | all 263,241,937 |

**The 23 misses are all in one symbol, SMX.** By the criteria fixed before that day was read, the day fails this check. A later reading, under [version 4 of the criteria](https://github.com/sHyanorn/itch-l3/blob/main/bench-results/v4/RESULTS.md), found that two other implementations also show SMX's book crossed or locked before each of the 23.

**The other implementations:** [martinobdl/ITCH](https://github.com/martinobdl/ITCH) and [MeatPy](https://pypi.org/project/meatpy/0.5.0/) for ten symbols a day, [groovg/itch-book](https://github.com/groovg/itch-book) and [bbalouki/itchcpp](https://github.com/bbalouki/itchcpp) for every symbol.

**Speed:** decoding and the book run at 3.8 to 6.7 million messages a second on one vCPU of a rented machine, on the day of 2025-11-28. Unpacking the file comes on top. If a total per price level is enough for you, [charles-cooper/itch-order-book](https://github.com/charles-cooper/itch-order-book) keeps no queue of orders and was [the fastest of five](https://github.com/sHyanorn/itch-l3/blob/main/docs/BENCHMARKS.md#13-comparison-with-other-implementations) on every file.

[docs/RESULTS.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/RESULTS.md) has the method, every limit and [the commands to repeat the checks](https://github.com/sHyanorn/itch-l3/blob/main/docs/RESULTS.md#reproduce).

## Limits

- An error that all the implementations share stays invisible, since the checks rest on their agreement.
- Levels below the fifth and the order of the queues were not compared with the others.

## Documents

[API.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/API.md), [RESULTS.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/RESULTS.md), [BENCHMARKS.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/BENCHMARKS.md) (every result and run), [PROTOCOL.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/PROTOCOL.md) (the criteria), [COMPARE.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/COMPARE.md), [SPEC.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/SPEC.md), [DECISIONS.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/DECISIONS.md), [DATA.md](https://github.com/sHyanorn/itch-l3/blob/main/docs/DATA.md), [CHANGELOG.md](https://github.com/sHyanorn/itch-l3/blob/main/CHANGELOG.md). The repository holds no market data.

## Licence

MIT.
