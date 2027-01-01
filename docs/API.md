# API

The public interface of itchl3 3.2.0: the two installed libraries and their headers, and the [Python package](#python). Everything is in namespace `itchl3`. Prices are `std::uint32_t` with four implied decimals, shares are integers, timestamps are nanoseconds since midnight; nothing uses floating point (D004). It needs C++20, GCC, Clang or MSVC, a little-endian host and Linux or macOS (`mmap`; transparent huge pages where `MADV_HUGEPAGE` is defined) or Windows (`VirtualAlloc`). On Windows a path the library takes as `std::string` is UTF-8 (D046).

## Package

```cmake
find_package(itchl3 3.0 CONFIG REQUIRED)
target_link_libraries(app PRIVATE itchl3::book)  # or itchl3::study
```

- `itchl3::book`: messages, framing, gzip and plain input, the order pool and index, the level structures and `Book`. A static library that links zlib-ng statically, installed with it as `itchl3::ZLIB` (`itchl3::ZLIBSTATIC` when built with zlib through `ITCHL3_INFLATE_LIB=zlib`) (D006, D024), and the system's threads through CMake's `Threads::Threads`.
- `itchl3::study`: `itchl3::book` plus `Study`, `run_check`, `run_dump`, `TopRows`, `TradeRows`, `OrderRows`, `Completeness` and `Json`.
- `cmake --install` puts the two libraries, their 15 headers under `include/itchl3/`, zlib-ng under `lib/itchl3/` and the package files under `lib/cmake/itchl3/`; nothing else. `lib` is CMake's `CMAKE_INSTALL_LIBDIR`, which is `lib/x86_64-linux-gnu` for the prefix `/usr` on Debian and Ubuntu. The executable `itchl3` and its tool library (benchmark, guard, run log) are not installed. The version file accepts a request for any version 3.x up to the one installed, and no other major version.
- The two libraries alone, without the program and the tests that `cmake --build --preset native` also builds:

  ```bash
  cmake --preset native && cmake --build --preset native --target itchl3_book itchl3_study
  cmake --install build/native --prefix "$HOME/.local"
  ```

- A project may instead add the source tree with `add_subdirectory` and link the same targets.

## Messages (`messages.hpp`, `endian.hpp`)

- `Payload`: `std::span<const std::uint8_t>`, one frame's bytes after its length field; the first byte is the type.
- One struct per type of SPEC.md section 4, 23 in all, from `SystemEvent` to `DirectListingCapitalRaise`. Each has `kType`, `kLength`, a `Header h` (`type`, `locate`, `tracking`, `timestamp`), its fields in the specification's order, and `static decode(MessageBytes<kLength>) noexcept`. `Symbol` is `std::array<char, 8>`, padded with spaces as in the feed.
- `dispatch(Payload p, std::uint64_t offset, Visitor&& v)` checks the payload's length against `kMessageLength`, decodes it and calls `v` with the message; `v` must accept all 23 types, for example a generic lambda. A visitor that overloads the 22 types of 1.0.0 by name does not compile against this version. It throws `FrameError` for an empty payload, a type outside the table or a wrong length; the frame readers below skip a type outside the table before it.
- Tables: `kMessageTypes`, `kMessageLength` (0 for an unknown type), `kTypeIndex`, `is_book_message(char)`, `kLocates` (65,536).

## Input and framing (`gzip_reader.hpp`, `frame_reader.hpp`)

- `GzipReader(path)` streams the decompressed bytes of a gzip file through zlib's API; a file of several members is read whole, and each member's CRC-32 and length are checked. A file that does not start with the gzip magic bytes `1f 8b` is plain, and its bytes are the stream; `gzip()` tells which, and `members()` is 0 for a plain file (D040); `expect_gzip()`, called before the first read, throws `GzipError` naming the first bytes unless the file is gzip. `read(out, cap)` returns fewer than `cap` bytes only at the end, or before damaged input, which the next call reports as `GzipError`; an empty file is a `GzipError` at the first call. Neither copied nor moved.
- `ThreadedGzipReader(path)` gives the bytes, the errors and the counts of `GzipReader` and unpacks on a thread of its own, up to 4 blocks ahead (D053); every `read` takes the same `cap`, the size of a block, and `members()` and `compressed_bytes()` are as of the last `read`. The thread starts once 4 full blocks have been read and ends with the input or at an error; the destructor stops it within a block. Plain input and a path that is not a regular file, such as a pipe, are read in the caller's thread, and so is every file where the process may use one CPU only or can start no thread. After a `fork`, open the file in each process that reads it: only a reader whose thread ran at the fork opens the file again by itself, and any other shares its place in the file with the parent's.
- `FrameReader<Source>(source, block = 1 MiB)` splits a source with `std::size_t read(std::uint8_t*, std::size_t)` into BinaryFILE frames. `next_block(on_frame)` reads one block and calls `on_frame(offset, payload)` for each complete frame, the end frame as an empty payload; it returns false once the source is exhausted. `fill()` and `parse(on_frame)` do the same in two steps.
- A frame whose type byte is outside SPEC.md section 4 is skipped by its length and never passed to `on_frame`; `unknown_types()` counts these frames in an `UnknownTypes`: `counts`, indexed by type byte, `frames`, their number, and `first_offset`, that of the first (D048). A known type of a wrong length is passed on, and `dispatch` stops at it.
- `FrameParser` takes bytes in pieces of any size, as from a network: `feed(bytes, on_frame)` gives the frames those bytes complete, skipping and counting in `unknown_types()` as `FrameReader` does, and `finish()` checks that no frame is left open.
- To follow a file that is still being written, read its new bytes yourself and feed them to a `FrameParser`. `GzipReader` with a `FrameReader`, and so the Python `Reader`, end at the first end of the file that they meet and stay there without an error, whatever is written after it.
- `MemorySource(data, size)` is a source over bytes in memory.

## Book (`book.hpp`, `levels.hpp`, `orders.hpp`, `arena.hpp`)

- `Book<L, Listener = NoListener, Index = OrderIndex>` holds the books of every stock locate. `Index` is `OrderIndex` (open addressing, D007), `PagedOrderIndex` (D026) or `GrowingPagedOrderIndex`, whose pages of 64 references come as orders need them, whatever `prefault` says (D074). The Python package takes the last. `L` is one of the three level structures of D009: `SortedLevels` (the one measured), `MapLevels` or `ArrayLevels`; any family that meets the concept `PriceLevelsFamily` works.
- `BookConfig`: `orders` (pool capacity, 8,388,608), `index_slots` (a power of two of at least 8, 16,777,216; the most slots of the open index, which holds orders in at most 7/8 of them), `arena_bytes` for the levels (512 MiB), `levels.window` (ticks of `ArrayLevels`' window, 256), `arena_touch_bytes` (the arena's first bytes touched in the constructor, 0) and, for `PagedOrderIndex`, `max_ref` (references from 0 to `max_ref` − 1, 2^32) and `index_pages` (pages of 512 references, 524,288; 1 GiB of pages), and `prefault` (whether the pool and index are written whole in the constructor and every block asks for transparent huge pages, so that no message takes a page fault there; false writes nothing ahead and asks for none in the first 2 MiB of each block, even where transparent huge pages are set to `always`, so each page is taken at its first use and memory follows the file (D075), on Windows the working set while the whole size of the pool and the arena is committed at construction, D047; false also starts the open index at 4,096 slots and doubles it whenever half of them are in use, up to `index_slots`, D051; true). Defaults in brackets.
- Input: `on_payload(offset, payload)` dispatches one payload; `apply(offset, message)` and `operator()(message)` take one decoded message. Add Order, Add Order with MPID, Order Executed, Order Executed with Price, Order Cancel, Order Delete and Order Replace change the book; Stock Directory names a symbol; every other type changes nothing (D015).
- A message that names an unknown reference, an order under another locate, more shares than the order has, or that adds a reference already live is left unapplied, and the listener's `refused` is told why (`Refusal`). The listener `RefusalCounts` counts these messages by reason in `counts`, indexed by `Refusal` and named in `RefusalCounts::kNames` as in `a1_failures` of the report of `check`: `Book<SortedLevels, RefusalCounts>`, then `book.listener().counts`. The default `NoListener` counts nothing.
- Queries: `best(locate, side)` returns `std::optional<LevelView>` (`price`, `shares`, `orders`); `depth(locate, side, span<LevelView>)` fills the best levels, best first, and returns how many; `symbol(locate)` and `locate_of(symbol)`; and lower-level access (`best_level`, `sides`, `pool`, `slot_of`). `side` is `'B'` or `'S'`.
- `check_invariants()` checks SPEC.md section 8 and throws `InvariantError` at the first violation; `reset()` empties every book and keeps the memory, the open index at the slots it has grown to; the growing paged index gives back what it took and maps a new one, for which there may be no memory: `CapacityError` then leaves the books as they were (D085).
- Listener: a struct derived from `NoListener` that declares the events it needs: `refused`, `executing`, `canceling`, `deleting` and `replacing` before a change, which see the book as it was and may throw, leaving the book unchanged; `level_changed`, `level_removed` and `added` after a change, which see the book whole again and must be `noexcept` (the constructor checks). Events are called inline; the default listener costs nothing. A U gives two changes of the levels, `level_changed` or `level_removed` as the original order leaves and then `level_changed` as the new one joins, and between them the book holds neither order, a state the feed never showed. A program that acts on the quote therefore reads it once the message is applied, as [examples/best_quote.cpp](../examples/best_quote.cpp) does for one symbol.

## Study (`study.hpp`, `check.hpp`, `dump.hpp`, `completeness.hpp`, `json.hpp`)

- `Study<L, Index = OrderIndex>(StudyConfig)` drives a `Book<L, RaCounts>` with R-a's counters (PROTOCOL.md section 4) and, at each System Event, checks the invariants and records the state digest, each if configured. `StudyConfig` carries `max_ref` and `index_pages` too. `CheckOptions::index` (`IndexKind::kOpen` or `kPaged`) picks the index of `run_check` and, through `DumpOptions::check`, of `run_dump`; with the paged index the report gives `peak_index_pages`. `on_payload` and `apply` as for `Book`; `book()`, `counts()` and `digests` give the results. `digest(book)` hashes every book with FNV-1a.
- `run_check(path, CheckOptions)` reads a file once and returns a `CheckResult`: C1 to C6, the counts by type and locate, the frames skipped for an unknown type (`unknown_types`, which make C1 not met), the messages the book left unapplied (`refused()`), R-a, the peak of live orders and the digests. `check_report` writes it as the JSON of `itchl3 check`. `read_file(result, path, options, after)` also calls `after(study, completeness, message)` after each message.
- `run_dump(path, DumpOptions)` writes the rows of PROTOCOL.md section 5.4 for chosen symbols, one CSV file each. `TopRows(symbols, depth)` makes these rows, and `TopRows(depth)` those of every symbol: called with a study and each message after the study has applied it, it passes the message's row, if it has one, to `sink(i, TopRow)`, `i` being the symbol's position in the list, or without a list its stock locate; `run_dump` writes them as text and the Python package's `top_levels` as numpy columns (D042). A `TopRow`'s levels point into the book and are valid until it next changes.
- `TradeRows(symbols)` makes the rows of the Python package's `trades` (D050): called with a book and each message before the book applies it, it passes the message's `TradeRow`, if it has one, to `sink(row)`, with the best levels of the two sides as they stand before the message. `ChosenSymbols`, which `symbols()` of both row makers returns, gives each chosen symbol's stock locate once a Stock Directory message has announced it.
- `OrderRows(symbols)` makes the rows of the Python package's `orders` (D058) in the same way: called with a book and each message before the book applies it, it passes the `OrderRow` of a message the book will apply. `TradeRows()`, `OrderRows()` and `ChosenSymbols()` without a list take every symbol, and `chosen(locate)` tells whether a locate is among them.
- `Completeness` keeps C1 to C6 and the counts; `Json` writes the reports.
- Header-only helpers: `DistanceRecorder` (`distance.hpp`), each update's distance from the best price in levels, and `CycleHistogram` (`histogram.hpp`).

## Ownership and threading

- `Book` and `Study` take all their memory in the constructor: pool, index and level arena as anonymous mappings aligned to 2 MiB (64 KiB on Windows), the per-locate tables as vectors. Applying a message allocates nothing (D012), except to build the message of an exception and, with `prefault` false, to double the open index: the message that needs it maps the larger table, moves the orders and unmaps the smaller one (D051). The growing paged index maps its table and its pages in the same way, 2 MiB of pages at a time, and moves no order (D074). Both are neither copied nor moved, since every level structure points to the book's own arena; create them in place, for example with `std::make_unique`.
- `GzipReader` and `ThreadedGzipReader` own their file and stream. `FrameReader` keeps a reference to its source and `MemorySource` a pointer to its bytes; the caller keeps them alive.
- A `Payload` passed to `on_frame` points into the reader's buffer and is valid only during that call. A `Level` pointer or reference from `best_level`, `sides` or a listener event is valid until the book next changes; `LevelView` is a copy.
- `ThreadedGzipReader` starts a thread, and `run_check`, `run_dump` and `read_file` read through it (D053). The thread takes no signals and has ended when the object is gone or the call returns. No other object starts a thread or takes a lock, and none uses mutable global state. One object is used by one thread at a time; separate objects may run on separate threads.

## Errors

| Exception | Base | Thrown when |
|---|---|---|
| `FrameError` | `std::runtime_error` | a payload of a known type has a wrong length, or `dispatch` is given an empty payload or a type outside SPEC.md section 4 (C1); holds `offset`, `type`, `expected` and `actual` |
| `TruncatedStream` | `std::runtime_error` | the stream ends inside a frame (C2); holds `offset` |
| `GzipError` | `std::runtime_error` | the gzip input is damaged or ends inside a member, or the input is empty (C2) |
| `DataError` | `std::runtime_error` | a field the book depends on holds a value the specification does not allow |
| `CapacityError` | `std::runtime_error` | the pool, the index or the level arena is full, a reference is at or above the paged index's cap, or its memory cannot be mapped, at construction or when an index grows; the message that needed a larger index is then left unapplied |
| `InvariantError` | `std::logic_error` | `check_invariants` or a digest finds the book inconsistent |
| `std::invalid_argument` | | `index_slots` is not a power of two of at least 8; `levels.window` is not 1 to 256 for `ArrayLevels`; `max_ref` is not 1 to 2^41 or `index_pages` not 1 to 2^32 − 2 for `PagedOrderIndex`; bad `DumpOptions` |
| `std::runtime_error` | | a file cannot be opened or written |

`run_check` and `run_dump` catch the first six while reading and report them in the result instead, as `stop_reason` and `stop_status` (`current_stop`: status 1 for C1 and C2, 3 for the others); anything else is thrown: a file that cannot be opened or written, or an error while the study is built, before reading, such as memory that cannot be mapped (`CapacityError`).

`itchl3` exits with the run's `stop_status`, 2 on a usage error, and 0 when the run read its whole input. `itchl3 check` exits with 4 when it read the whole file and completeness is not met (C1 for a frame of an unknown type, C3 or C5, PROTOCOL.md section 2), so a batch job can stop on the status alone; C4 and C6 are reported and do not change it. `check` and `dump` also exit with 4 when they read the whole file and the book refused messages (A1, PROTOCOL.md 4.2), and say how many on standard error: the file then lacks messages or repeats some, though completeness, which cannot see a gap in the middle, may be met (D055). The reports give the number as `refused_messages` beside `completeness`; `r_a.a1_failures` in that of `check` has it by type and reason. Executions that wait for R-b (`crossed_or_locked_pending_r_b`) are not refused messages, and a complete day may have some. `dump` exits with 0 when only completeness is not met, since its rows are right as far as the file goes, with a line on standard error if the file does not end with System Event C, and with 1 when a symbol was never announced.

## Python

The package `itchl3`, of the same version, binds `itchl3::study` with nanobind (D034). Decoding is `dispatch`, the `Reader`'s book is `Book<SortedLevels, RefusalCounts>` with `BookConfig{}`, `top_levels` is `TopRows` over `Study<SortedLevels>` with `StudyConfig{}`, the study of `itchl3 dump`, `trades` is `TradeRows` and `orders` is `OrderRows`, each over a book like the `Reader`'s, and `check` is `read_file` followed by `check_report`, each with `prefault` false, as in `itchl3 check`: the binding adds no logic of its own but the sampling of `every` (D057), and, like the installed libraries, has no guard and writes no run log. It needs CPython 3.10 or newer and numpy 2.0 or newer.

Each release from 3.0.0 on carries, for each system, a wheel for CPython 3.10, one for 3.11 and one for every CPython from 3.12 on, and the sdist, on PyPI and on its release page (D036, D038). This builds main, which needs the compiler, git and network access named below the table:

```bash
pip install "itchl3 @ git+https://github.com/sHyanorn/itch-l3"
```

In a checkout, `pip install .` builds that checkout.

| System | SYSTEM |
|---|---|
| Linux x86-64, glibc 2.27 or newer | `manylinux_2_27_x86_64.manylinux_2_28_x86_64` |
| Linux aarch64, glibc 2.26 or newer | `manylinux_2_26_aarch64.manylinux_2_28_aarch64` |
| macOS 11 or newer, arm64 | `macosx_11_0_arm64` |
| macOS 11 or newer, x86-64 | `macosx_11_0_x86_64` |
| Windows x86-64 | `win_amd64` |

A wheel's FILE is `itchl3-VERSION-PYTHON-SYSTEM.whl`, where VERSION is the release's, such as 3.0.0, and PYTHON is `cp310-cp310` for CPython 3.10, `cp311-cp311` for 3.11 and `cp312-abi3` for 3.12 and every later version; any other system builds from the sdist, `itchl3-VERSION.tar.gz`.

A release page has the same files, at `https://github.com/sHyanorn/itch-l3/releases/download/vVERSION/FILE`. The sdist and a build from git need GCC 13.3 or newer, Clang 18 or newer, Apple clang or MSVC 19.52 or newer, with git and network access: CMake fetches zlib-ng and nanobind at pinned commits.

- `Reader(path, *, book=False)` reads a file of BinaryFILE frames, gzip or plain as `GzipReader` tells them apart; `path` is a `str` or a path-like object.
- `read(n=1_048_576)` decodes the next `n` messages, fewer only at the end of the file or before an error, and returns `{type: {column: array}}` for each message type among them, or `{}` at the end. A type's columns are `index` (`uint64`, the message's number in the file from 0), `locate` and `tracking` (`uint16`), `timestamp` (`uint64`), then the fields of the message, [below](#the-columns-of-each-message-type): prices and numbers of shares as `int64`, so that arithmetic on them does not wrap (D056), other integers unsigned at their widths, text as bytes of its width (`S1` for a character, `S8` for a symbol padded with spaces, `S4` for an MPID). The arrays are handed over without a copy (D035). Iterating over a `Reader` gives `read()`'s batches.
- `advance(n)` reads `n` messages as `read` does without returning them, and returns how many it read. `messages` is the number read so far.
- With `book=True` every message read is also applied to the book of its symbol; the book takes its memory as the file needs it, up to 256 MiB for its order pool, and for its index 256 bytes for each range of 64 references with a live order and 4 bytes for each 64 references up to the highest (D047, D074). On the two days of 2019-12-30 that is 15 and 149 MiB. A file whose references are scattered at random below 2^32 takes up to 256 MiB more, and no file of an exchange does so; on Windows its working set does, while the pool and the level arena, 768 MiB, are committed at start. `best(locate, side)` gives `(price, shares, orders)` or `None` for an empty side; `depth(locate, side, n)` gives up to `n` levels, best first; `locate(symbol)` gives the stock locate under which the symbol was last announced, and `symbol(locate)` the symbol last announced under it, each `None` if there is none. `side` is `'B'` or `'S'`. `refused` counts the messages the book left unapplied so far (PROTOCOL.md 4.2, A1) as a dict by reason, under the names of `a1_failures` in the report of `check`: `unknown_reference`, `other_locate`, `too_many_shares` and `reference_already_live`. Without a book these raise `RuntimeError`. `unknown_types` counts the frames of a type outside SPEC.md section 4 that the reader skipped, as a dict by type byte under the names of the report of `check`, such as `{"0x5a": 1}`; it reads the file a block of 1 MiB at a time, so it also counts those after the last message read in its block.
- `top_levels(path, symbols=None, *, depth=5, market, every=None, trades=False, n=1_048_576)` gives the best levels of the symbols, a list of symbols of 1 to 8 characters each, or without `symbols` of the whole market, after each of their order messages: an iterator of `{column: array}`, one table for each `n` messages of the file, which `pandas.DataFrame` and `polars.DataFrame` take as it is. Its columns are [below](#the-columns-of-top_levels), [with `every`](#the-book-at-regular-times) it gives the book at regular times instead, [with `trades=True`](#the-levels-and-the-trades-in-one-reading) it gives the trades of the same messages beside it, and README.md saves such a table in dollars and with the time of day. A row follows each A, F, E, C, X, D and U of a chosen symbol once the book has applied it or left it unapplied; the rows of all the symbols are in file order, and they are those of `itchl3 dump` (PROTOCOL.md 5.4). A table without rows still has every column, at length 0. The rows of a symbol named start at its Stock Directory message; without `symbols` every locate has rows, also one that no such message announced, as in `trades`. An empty list is no symbol, here and in `trades` and `orders`: every table is without rows. The iterator also has `symbols`, a dict `{locate: symbol}` of the chosen symbols announced so far, and `refused` and `unknown_types`, the counts of the `Reader`'s, over every symbol of the file. `symbols` and `refused` stand as of the last table; `unknown_types` may also count frames that follow it in the same block of 1 MiB, as the `Reader`'s does. The three stay readable after an error. `market` is as for `check`. A `depth` outside 1 to 16, `n` or `every` below 1, a symbol given twice or not of 1 to 8 characters, or another `market` raises `ValueError` at the call, and a symbol the file never announces raises `ValueError` at the end of the file, after the rows before it and the warning of a file that lacks messages. The call holds its book, whose memory grows with the file as the `Reader`'s does, and one table. On the whole BX development day at depth 5, on a 4-CPU Linux x86-64 container with a 1-minute load average of 1.2 to 1.5, it took 3.3 s for the ten symbols of R-b and 7.5 s for every symbol, 608,000 and 3,588,000 rows per second, at peaks of 107 and 409 MiB, where the same machine took 5.5 and 9.6 s without the thread of D053 (`bench-results/python/packages-d053.json`, medians of three rounds); with prices as `int64` since then the peaks are about 15 and 80 MiB higher, and every symbol took a tenth more time (D056), and since 3.2.0 it takes 0.63 times as long (`bench-results/python/r7/parts-built.json`, D067); a `Reader` stepped one message at a time with two `depth` calls after each gave 6,612 rows per second on the day's first 1,048,576 messages in an earlier run (`bench-results/python/top_levels-d049.json`).
- `trades(path, symbols=None, *, n=1_048_576)` gives the executions of the symbols, or without `symbols` of the whole market, that count in the day's volume, each with the best quote of the book just before it: an iterator of tables as `top_levels` gives them, with the same attributes, arguments and errors, whose columns are [below](#the-columns-of-trades). A row follows each E, each C but those marked non-printable, each P and each Q of more than 0 shares, in file order. The feed's specification asks for this in volume and time and sales: a later bulk print, such as a cross, reports the shares of a non-printable C again. An E or C that the book refuses, such as one whose order was added in a part missing from the file, has no row and is counted in `refused`.
- `orders(path, symbols=None, *, n=1_048_576)` gives the order messages of the symbols, or of the whole market, each with its order's side, price and shares and with what remains of the order: an iterator of tables as `trades` gives them, whose columns are [below](#the-columns-of-orders). A row follows each A, F, E, C, X, D and U that the book applies, in file order; one that the book refuses has no row and is counted in `refused` (D058). In `top_levels`, `trades` and `orders` one `str` or `bytes` in place of the list of symbols raises a `TypeError` (D082).
- `check(path, *, market)` reads the file once and returns the report of `itchl3 check` as a dict; a run stopped by an error is reported in it, as the program reports it. `market` is the code of the file's own Operational Halt messages, `'Q'` for Nasdaq or `'B'` for BX; the program guesses it from the file name, which the package does not. A file of Nasdaq PSX reads as one of BX, with `'B'`, and in `top_levels` `market` only matters for `a2_crossed`.
- `python -m itchl3 convert DAY OUT` writes a day's tables to files, as [below](#files-for-other-tools).
- `__version__` is the package's version.

### The columns of `top_levels`

The rows cover the whole file, those before 9:30 and after 16:00 included. Characters are bytes: compare with `b"B"`. In pandas and numpy `== "B"` is false in every row, without an error.

| Column | Type | Holds |
|---|---|---|
| `index` | `uint64` | the message's number in the file from 0, the `index` of the `Reader`'s columns |
| `locate` | `uint16` | the symbol's stock locate; `symbols` gives its name. Nasdaq gives the locates anew each day, so use the `symbols` of the same file: those of another day name other stocks, without an error |
| `timestamp` | `uint64` | nanoseconds since midnight, New York time |
| `type` | `S1` | the message's type |
| `ref` | `uint64` | the order's reference, for U the new one |
| `a2_crossed` | `bool` | an E that failed A2 on a crossed or locked book (PROTOCOL.md 4.3) |
| `a1` | `uint8` | 0, or why the book left the message unapplied: 1 unknown reference, 2 another symbol's order, 3 more shares than the order has, 4 a new reference that is already live (PROTOCOL.md 4.2) |
| `bid_levels`, `ask_levels` | `uint8` | the levels the side has, at most `depth` |
| `bid_price_1`, `ask_price_1` | `int64` | the best price, in units of $0.0001: 101300 is $10.13 |
| `bid_shares_1`, `ask_shares_1` | `int64` | the displayed shares at that price |
| the same four with `_2` and so on to `_depth` | | the next levels, `bid_price_k`, `bid_shares_k`, `ask_price_k`, `ask_shares_k` for each `k` in turn |

Timestamps, references, match numbers and `index` are unsigned, so subtracting a later timestamp from an earlier one wraps to near 2^64. In file order they do not decrease on the real days read so far (C6 of `check` counts decreases), so differences down the rows, as `diff` takes them, are right; convert with `astype("int64")`, or in polars `cast(pl.Int64)`, before any other difference.

A level past the count holds price 0 and shares 0; the count tells it from a level at price 0, which the feed allows. Messages often share a timestamp, so a row is matched to the messages of a `Reader` by `index`: the quote just before message `i` is in the last row of its `locate` with an `index` below `i`, which polars finds with `join_asof(table, on="index", by="locate", allow_exact_matches=False, check_sortedness=False)` and pandas with `merge_asof` and the first three of these arguments.

### The book at regular times

With `every`, a number of nanoseconds, `top_levels` gives one row for each chosen symbol at each multiple of `every` since midnight: the levels as they stand after the last message whose timestamp is not later. `every=1_000_000_000` gives each second. The row is the symbol's last row of the full table at that time, with the same columns and that time in `timestamp`; `index`, `type`, `ref`, `a2_crossed` and `a1` are those of the symbol's last order message, so `index` tells whether anything changed since the row before (D057).

- A symbol's first row is at the first multiple at or after its first order message. The last is at the last multiple that the messages of the file reach, so a step longer than the day gives no row. A quiet symbol keeps its rows.
- The rows are in order of time and, at one time, in the order of `symbols`, or without `symbols` in that of the locates.
- A table ends after `n` messages or `n` rows, whichever comes first, so a small step takes no more memory than a large one.
- Without `every` nothing changes.

On the whole BX development day the five best levels of SPY, AAPL, QQQ, IWM and MSFT at each second are 217,466 rows, which took 3.0 s and, all kept, a peak of 104 MiB, where the 1,625,080 rows after each message took 3.4 s and 418 MiB; every symbol at each minute, 4,198,894 rows, took 5.3 s and 348 MiB without keeping them (version 3.0.0 on 4 vCPUs of a Linux container; the first two are medians of three rounds, the last is one run).

### The levels and the trades in one reading

With `trades=True` each step of `top_levels` gives a pair of tables, the levels and the trades of the same messages, so that one reading of the day serves both (D071):

```python
day = itchl3.top_levels(path, depth=1, market="B", trades=True)
for levels, trades in day:
    ...
```

- The first table is the one that `top_levels` gives without `trades`, and the second has the rows and [the columns of `trades`](#the-columns-of-trades), of the same symbols.
- **Each row of `trades` already has the quote before it,** in `bid_price`, `bid_shares`, `ask_price` and `ask_shares`. Most programs need no join.
- Both number the messages alike in `index`. An E has a row in each: in `trades` with the quote before it, in `levels` with the levels after it. A P and a Q are in `trades` alone.
- `every` thins the levels and not the trades. A step without trades gives a table with every column and no row.
- The iterator also has `broken` and `events`, as that of `trades`.

More than the best quote, such as the second level before each trade, takes a join, of the whole day and without the rows of the trade's own message. This one gives the two best bids before each trade:

```python
import itchl3, polars as pl
steps = list(itchl3.top_levels("sample.itch.gz", depth=2, market="Q", trades=True))
levels = pl.concat(pl.DataFrame(levels) for levels, _ in steps)
trades = pl.concat(pl.DataFrame(trades) for _, trades in steps)
bids = levels.select("locate", "index", "bid_price_1", "bid_price_2")
table = trades.join_asof(bids, on="index", by="locate", allow_exact_matches=False, check_sortedness=False)
print(table.select("index", "price", "bid_price", "bid_price_1", "bid_price_2").head(3).write_csv(), end="")
print("the same best bid:", table["bid_price"].equals(table["bid_price_1"].fill_null(0)))
```

```text
index,price,bid_price,bid_price_1,bid_price_2
233,299900,299900,299900,299800
257,300200,299900,299900,299800
260,500100,499900,499900,499700
the same best bid: True
```

With `allow_exact_matches` at its default an E would get the levels after itself. A join of each step by itself would leave the first trades of a step without the levels that came before it. A trade before the first order of its symbol has null in place of a level.

### The columns of `trades`

The rows cover the whole file, trades before 9:30 and after 16:00 included. README.md's daily bars show how to keep market hours: the messages between System Events `Q` and `M`, with the opening and closing crosses, since the closing one comes after `M`. Characters are bytes: compare with `b"B"`. In pandas and numpy `== "B"` is false in every row, without an error.

| Column | Type | Holds |
|---|---|---|
| `index`, `locate`, `timestamp` | | as in `top_levels` |
| `type` | `S1` | `E`, `C`, `P` or `Q` |
| `match` | `uint64` | the match number, by which a later B in the `Reader`'s columns breaks the trade |
| `side` | `S1` | for E and C the side of the resting order, `B` or `S`; for P the message's own, which has been `B` whatever the resting side since July 14, 2014; for Q a space |
| `price` | `int64` | in units of $0.0001; for E the price of its order |
| `shares` | `int64` | the shares executed |
| `bid_price`, `ask_price` | `int64` | the best prices just before the message, in units of $0.0001 |
| `bid_shares`, `ask_shares` | `int64` | the displayed shares at these prices; 0 means that the side was empty |
| `cross_type` | `S1` | for Q its cross type, `O` opening, `C` closing or `H` for an IPO or a halted or paused stock; a space for the others |

An incoming order that sweeps several resting orders gives a row for each, with the quote that the row before it left. The feed does not name the incoming order; taking the rows of one `locate` with one `timestamp` as one sweep, the quote before it is that of their first row, in polars `pl.col("bid_price").first().over("locate", "timestamp")`. Two incoming orders with one timestamp are then taken as one, so the second gets the quote before the first; and where a sweep begins with a non-printable C, which has no row, its first row has the quote that this C left.

Nasdaq can break a trade long after its message, so a row cannot tell whether its trade still counts. The iterator's `broken` holds the match numbers of the Broken Trade messages read so far, of every symbol, as `uint64`; it is complete after the last table, and `table.filter(~pl.col("match").is_in(trades.broken))` in polars or `table[~table["match"].isin(trades.broken)]` in pandas then leaves the trades that stand. By the specification a match number is unique in the day, and a B names that of an E, a C or a P. Where it names a C marked non-printable, no row goes, and the cross that reports its shares keeps them (D059).

The iterator's `events` is a dict `{event code: index}` of the System Event messages read so far, the last one of each code. It grows with the tables as `broken` does. On a whole day it has `O`, `S`, `Q`, `M`, `E` and `C`, and the trades of market hours are those with an `index` between `events["Q"]` and `events["M"]`; the closing crosses come after `M` (D070).

Without `symbols`, as in `orders`, every locate has rows, also one that no Stock Directory message announced. The iterator's `symbols` then holds every symbol announced so far, for a locate announced twice the last one, and no symbol can be missing, so the `ValueError` for a symbol never announced does not come. With a list both are as in `top_levels`.

### The columns of `orders`

Characters are bytes: compare with `b"B"`. In pandas and numpy `== "B"` is false in every row, without an error. An order that a U makes keeps the MPID of the one it replaces, so a count of `F` alone misses the replaced ones.

| Column | Type | Holds |
|---|---|---|
| `index`, `locate`, `timestamp` | | as in `top_levels` |
| `type` | `S1` | `A` or `F` where the order was added, `E` or `C` executed, `X` canceled in part, `D` deleted, `U` replaced |
| `ref` | `uint64` | the order's reference, for U the new one |
| `old_ref` | `uint64` | for U the reference of the order replaced, 0 for the others |
| `side` | `S1` | the order's side, `B` or `S` |
| `price` | `int64` | in units of $0.0001; the order's, but for C that of the execution |
| `shares` | `int64` | the shares added, executed or canceled; for D those that were left |
| `remaining` | `int64` | the order's shares after the message |

A U ends the order `old_ref` and adds `ref` at the end of its price's queue. Queues made so, each order at the end when it comes, give the shares ahead of an order nearly: on BX's day of 2019-12-30 all 21,191 E of AAPL, AMD, CSCO, INTC and MSFT took the first order of their price, on Nasdaq's day of 2019-10-30 all but 1,311 of 187,128, 0.7%. The orders taken out of turn had all come in the first 33 seconds after 9:30, and nothing in the feed marks them or tells why (`bench-results/python/queue_order-nasdaq.json`, D066). Take volumes from `trades`: here a non-printable C has its row too, whose shares a cross reports again, and a P, which took no order of the book, has none. `index` joins the table with those of `trades`, for the match number and the quote of an execution, and of `top_levels`, for the levels that the message left.

### The columns of each message type

Every type has `index` (`uint64`, the message's number in the file from 0), `locate` (`uint16`, 0 where no stock is meant), `tracking` (`uint16`, Nasdaq's own) and `timestamp` (`uint64`, nanoseconds since midnight, New York time), then these. Prices are `int64` in units of $0.0001 and shares are `int64`. A column with coded values holds one character as `S1`, so compare it with bytes, as in `c["side"] == b"B"`; a space means not available where the specification gives it. `stock` is the symbol as `S8`, padded with spaces. The values are those of Nasdaq's [TotalView-ITCH 5.0 specification](https://assets.ctfassets.net/mx0rke14e5yt/5Uz6MGJxbo4wRPou8KveFs/4d76437c8e57694acee9d767587a8dfa/6-11-26_TVITCH_5.0_1.pdf) of June 11, 2026, whose appendices C to E list the codes of `reason`, `issue_classification` and `issue_subtype`; nothing here checks them.

| Type | Message | Columns |
|---|---|---|
| `S` | System Event | `event_code`: `O` start of messages, `S` start of system hours, `Q` start of market hours, `M` end of market hours, `E` end of system hours, `C` end of messages |
| `R` | Stock Directory | `stock`; `market_category`: `Q` Nasdaq Global Select, `G` Global, `S` Capital Market, `N` NYSE, `A` NYSE American, `P` NYSE Arca, `M` NYSE Texas (since June 16, 2025), `F` Texas Stock Exchange ([since July 6, 2026](https://www.nasdaqtrader.com/TraderNews.aspx?id=DTN2026-10)), `Z` BATS Z, `V` IEX; `financial_status`: `N` normal, `D` deficient, `E` delinquent, `Q` bankrupt, `S` suspended, `G` D and Q, `H` D and E, `J` E and Q, `K` all three, `C` creations or redemptions suspended; `round_lot_size` in shares; `round_lots_only`: `Y`, `N`; `issue_classification`; `issue_subtype` (`S2`); `authenticity`: `P` live, `T` test; `short_sale_threshold`: `Y` restricted, `N`; `ipo_flag`: `Y`, `N`, `Z` new on Nasdaq without an IPO ([added in 2026](https://www.nasdaqtrader.com/TraderNews.aspx?id=DTN2026-1)); `luld_reference_price_tier`: `1`, `2`; `etp_flag`: `Y`, `N`; `etp_leverage_factor` (`uint32`), rounded down; `inverse_indicator`: `Y`, `N` |
| `H` | Stock Trading Action | `stock`; `trading_state`: `H` halted, `P` paused, `Q` quotation only, `T` trading; `reserved`; `reason` (`S4`) |
| `Y` | Reg SHO Short Sale Price Test | `stock`; `reg_sho_action`: `0` no test, `1` in effect after a price drop in the day, `2` remains in effect |
| `L` | Market Participant Position | `mpid` (`S4`); `stock`; `primary_market_maker`: `Y`, `N`; `market_maker_mode`: `N` normal, `P` passive, `S` syndicate, `R` pre-syndicate, `L` penalty; `market_participant_state`: `A` active, `E` excused or withdrawn, `W` withdrawn, `S` suspended, `D` deleted |
| `V` | MWCB Decline Level | `level1`, `level2`, `level3`: index values as `int64` in units of 0.00000001 |
| `W` | MWCB Status | `breached_level`: `1`, `2`, `3` |
| `K` | IPO Quoting Period Update | `stock`; `release_time` (`uint32`), seconds since midnight; `release_qualifier`: `A` anticipated, `C` canceled or postponed; `ipo_price` |
| `J` | LULD Auction Collar | `stock`; `reference_price`; `upper_price`; `lower_price`; `extension` (`uint32`), the number of extensions so far |
| `h` | Operational Halt | `stock`; `market_code`: `Q` Nasdaq, `B` BX, named Nasdaq Texas since February 2026, `X` PSX; `action`: `H` halted on that market, `T` trading again |
| `A` | Add Order | `ref` (`uint64`), the order's reference; `side`: `B` buy, `S` sell; `shares`; `stock`; `price` |
| `F` | Add Order with MPID | `ref`; `side`; `shares`; `stock`; `price`; `attribution` (`S4`), the MPID |
| `E` | Order Executed | `ref`; `shares` executed; `match` (`uint64`), the match number. The price is the order's |
| `C` | Order Executed With Price | `ref`; `shares`; `match`; `printable`: `Y`, or `N` for shares that a later bulk print reports again and that no volume should count; `price` of the execution |
| `X` | Order Cancel | `ref`; `shares` canceled, the rest stays |
| `D` | Order Delete | `ref` |
| `U` | Order Replace | `old_ref`, `new_ref` (`uint64`); `shares` and `price` of the new order, which keeps the side and the stock |
| `P` | Trade with a hidden order | `ref`, 0 since December 6, 2010; `side`: `B` whatever the resting side since July 14, 2014; `shares`; `stock`; `price`; `match` |
| `Q` | Cross Trade | `shares`, 0 where no cross took place; `stock`; `price`; `match`; `cross_type`: `O` opening, `C` closing, `H` IPO, halted or paused stock |
| `B` | Broken Trade | `match` of the trade that no longer counts |
| `I` | Net Order Imbalance | `paired_shares`; `imbalance_shares`; `imbalance_direction`: `B` buy, `S` sell, `N` none, `O` too few orders to tell, `P` paused; `stock`; `far_price`, for cross orders only; `near_price`, for cross and continuous orders; `current_reference_price`; `cross_type`: as Q, or `A` extended trading close; `price_variation_indicator`, how far `near_price` is from `current_reference_price`: `L` below 1%, `1` to `9` that percentage up to the next, `A` 10 to 19.99%, `B` 20 to 29.99%, `C` 30% or more |
| `N` | Retail Interest | `stock`; `interest_flag`: `B` buy side, `S` sell side, `A` both, `N` none |
| `O` | Direct Listing with Capital Raise | `stock`; `open_eligibility_status`: `Y`, `N`; `minimum_allowable_price`; `maximum_allowable_price`; `near_execution_price`; `near_execution_time` (`uint64`), nanoseconds since midnight; `lower_price_range_collar`; `upper_price_range_collar` |

The H messages tell how long a halt lasted. This gives each halt or pause with the seconds until the stock traded again, null if it did not in the file:

```python
halts = pl.concat(pl.DataFrame(batch["H"]) for batch in itchl3.Reader(day) if "H" in batch)
again = pl.when(pl.col("trading_state") == b"T").then(pl.col("timestamp"))
seconds = (again.backward_fill().over("locate").cast(pl.Int64) - pl.col("timestamp").cast(pl.Int64)) / 1e9
halts = halts.with_columns(seconds=seconds).filter(pl.col("trading_state").is_in([b"H", b"P"]))
```

### Files for other tools

`python -m itchl3 convert DAY OUT` writes the day's trades to one file, OUT, in Parquet whatever its name ends with. It needs polars, which the package does not install, and says so where it is missing (D060).

- `--table orders`, `levels` or `trades` picks the function whose rows it writes; `levels` has the five best and needs `--symbols`.
- `--symbols AAPL,MSFT` names the symbols; without it `trades` and `orders` are those of the whole market.
- `--date YYYY-MM-DD` gives the date where the file's name does not: names such as `20191230.BX_ITCH_50.gz`, `12302019.NASDAQ_ITCH50.gz` and `S112825-v50.txt.gz` do. Where the name tells another date, `--date` is taken and a line on standard error gives both (D083).

The columns are those of the function, with these changes. `symbol` stands in place of `locate` and is null for a locate never announced; `time`, in UTC, in place of `timestamp`; prices are dollars as floats, null where a side or a level has no shares; characters are text. `trades` also has `broken`, true for a trade that Nasdaq broke later. `levels` leaves out `a2_crossed` and `a1`. A file is written under its name with `.part` added and gets its name once it is whole; for LOBSTER's format the files of all symbols do together. After an error, a full disk or an unfinished input among them, nothing stays. An OUT that exists is written over if it is a Parquet file or empty; anything else there, such as a second day, stops the command before it reads DAY (D081). Messages of types that itchl3 does not know are skipped, and a line on standard error gives the types and their counts (D083). Where the functions give a `MissingMessagesWarning`, or the file cannot be read to its end, the command stops with one line, `error: ...`, and status 1. Download such a file again, or read what it holds with the functions. A symbol that the file never announces stops it the same way, by name.

`--table lobster` writes, for each symbol named, a message and an orderbook file of ten levels into the directory OUT, in [LOBSTER's format](https://php.lobsterdata.com/info/DataStructure.php) and under its names, from 9:30 to 16:00. On a day that closes at 16:00 the closing cross comes just after, so it is not in them, and LOBSTER's sample of 2012-06-21 ends before 16:00 too: take the cross from `trades`, where `cross_type` is `C`. On a half day, which closes at 13:00, the files hold the closing cross and the orders after it, up to 16:00. A symbol without an event in these hours gets empty files and is named on standard error (D064). The five stocks with the most order messages on Nasdaq's day of 2019-10-30, 8,402,238 events, took 4.5 minutes at a peak of 0.9 GiB and make 2.4 GB of files; the fifty with the most took 6.8 minutes at 1.1 GiB and make 11.8 GB (4 vCPUs of a Linux container, one run each, `bench-results/python/lobster_speed-nasdaq.json`).

These may differ from the files that LOBSTER sells:

- A replaced order is a deletion and a new order, whose two rows both hold the levels after the two.
- Every event has a row, also one behind the tenth level, whose row of levels repeats the one before.
- A cross (type 6) has order number 0 and direction -1, which the format does not fix.
- A hidden trade (type 5) has direction 1 since July 14, 2014, whatever the side of the hidden order, since the feed has marked each one `B` from that day on. Do not sign volumes with it. An estimate comes from its price and the best quotes in its row of levels: above their midpoint the hidden order was more likely a sell order, direction -1, below it a buy order, and at the midpoint nothing tells. On LOBSTER's sample of AAPL of 2012-06-21, which still has the side, this is right for 9,398 of the 11,332 hidden trades, wrong for 1,424 and silent on 510 (`bench-results/python/hidden_side.json`).
- A Cross Trade message of 0 shares, by which Nasdaq says that no cross took place, has no row.

The shares of types 4, 5 and 6 do not add up to the volume: an execution marked non-printable is of type 4, and the cross of type 6 reports its shares again. Take volumes from `trades`.

### Errors and threads

- The six exceptions of the table above are raised under the same names, each a subclass of `RuntimeError`, with the C++ message and no other attributes. If `messages` of a `Reader` is still 0 then, the file is probably no ITCH file: a text file fails so, at any offset. A `read` that meets one returns the messages decoded before it and the next call raises it, as `top_levels`, `trades` and `orders` give the rows before it and raise it at the next batch; with none before it, the error is raised at once. `advance` and an interrupt raise it at once, so a count below `n` always means the end of the file. After an error or an interrupt, every later `read`, `advance`, iteration, `best`, `depth`, `locate`, `symbol`, `refused` and batch of `top_levels`, `trades` or `orders` raises it again, since the book may be halfway through a message; `messages` still gives the number of messages read, and `unknown_types` the frames skipped.
- A file that lacks messages gives a `MissingMessagesWarning`, a subclass of `UserWarning`, from the call of `read`, `advance` or the iterators that reaches the end of the file (D054). It comes when the book of a `Reader`, `top_levels`, `trades` or `orders` refused messages, of any symbol, and then the levels, quotes and trades after the gap may be wrong; when the last message is not System Event C, and then the file holds only part of a day; and when a System Event comes a second time, and then the file holds more than one day or repeats messages, and a table such as the daily bars would mix them (D073). A `Reader` without a book sees only the last two. `warnings.simplefilter("error", itchl3.MissingMessagesWarning)` makes it an error, which that call raises in place of the batch it would have returned; that batch is lost, and a program that goes on may still get later ones, as with `every` and a small `n`. The filter `"ignore"` silences it for a part of a day read on purpose. Each `Reader` or iterator warns once, at the caller's line, though Python by default shows the same text for the same line once. Nothing is said before the end of the file, so an iterator dropped earlier gives no warning and its `refused` tells; a file that is still being written gives it at the end that the `Reader` met. No warning is no proof that the file is whole: a gap that no later message refers to stays unseen. `check` does not warn, since its report has `completeness` and `refused_messages`.
- A file that cannot be opened raises the `OSError` of `open()`, such as `FileNotFoundError`, with its path. A `side`, `market` or symbol outside its values raises `ValueError`.
- `read`, `advance`, `check`, `top_levels`, `trades` and `orders` release the GIL for their C++ work. All but `check` check for signals once per block of 1 MiB and once at the end of each call, and `check` once per 1,048,576 messages, and Ctrl-C raises `KeyboardInterrupt` at the next check. The batch of that call is lost, and every later call raises `KeyboardInterrupt` again. A signal that comes after the last check, while Python already has the batch, is Python's own, and the next call then goes on behind a batch that the program may not have. So after a Ctrl-C start again from a new `Reader` or iterator (D072). `check` sets up its book before the first message, and an interrupt during the setup takes effect when it ends, 120 to 260 ms after the call starts on a 4-CPU Linux x86-64 container. An interrupted `read(n)` frees the columns it was filling before it raises, which took 25 to 210 ms on the same machine for `n` of 2^24 or more.
- `Reader`, `top_levels`, `trades`, `orders` and `check` unpack a gzip file on a thread of its own, up to 4 MiB ahead of what is read (D053). It starts after the first 4 MiB and ends with the file, at an error, when the `Reader` or iterator is dropped or with the interpreter. A plain file, a pipe and a process that may use one CPU only are read without it. After a `fork`, open the file in each process that reads it: a `Reader` or iterator opened before may share its place in the file with the parent's, and when both read on, both fail or read wrong bytes.
- One thread uses a `Reader` at a time; a call from another thread while one is running raises `RuntimeError`. Separate `Reader` objects may run on separate threads.
