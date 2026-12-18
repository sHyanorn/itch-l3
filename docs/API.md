# API

The public interface of itchl3 2.0.0: the two installed libraries and their headers. Everything is in namespace `itchl3`. Prices are `std::uint32_t` with four implied decimals, shares are integers, timestamps are nanoseconds since midnight; nothing uses floating point (D004). It needs C++20, GCC or Clang (GNU attributes and builtins), a little-endian host and Linux or macOS (`mmap`; transparent huge pages where `MADV_HUGEPAGE` is defined).

## Package

```cmake
find_package(itchl3 2.0 CONFIG REQUIRED)
target_link_libraries(app PRIVATE itchl3::book)  # or itchl3::study
```

- `itchl3::book`: messages, framing, gzip input, the order pool and index, the level structures and `Book`. A static library that links zlib-ng statically, installed with it as `itchl3::ZLIB` (`itchl3::ZLIBSTATIC` when built with zlib through `ITCHL3_INFLATE_LIB=zlib`) (D006, D024).
- `itchl3::study`: `itchl3::book` plus `Study`, `run_check`, `run_dump`, `Completeness` and `Json`.
- `cmake --install` puts the two libraries, their 15 headers under `include/itchl3/`, zlib-ng under `lib/itchl3/` and the package files under `lib/cmake/itchl3/`; nothing else. `lib` is CMake's `CMAKE_INSTALL_LIBDIR`, which is `lib/x86_64-linux-gnu` for the prefix `/usr` on Debian and Ubuntu. The executable `itchl3` and its tool library (benchmark, guard, run log) are not installed. The version file accepts a request for any version 2.x up to the one installed, and no other major version.
- A project may instead add the source tree with `add_subdirectory` and link the same targets.

## Messages (`messages.hpp`, `endian.hpp`)

- `Payload`: `std::span<const std::uint8_t>`, one frame's bytes after its length field; the first byte is the type.
- One struct per type of SPEC.md section 4, 23 in all, from `SystemEvent` to `DirectListingCapitalRaise`. Each has `kType`, `kLength`, a `Header h` (`type`, `locate`, `tracking`, `timestamp`), its fields in the specification's order, and `static decode(MessageBytes<kLength>) noexcept`. `Symbol` is `std::array<char, 8>`, padded with spaces as in the feed.
- `dispatch(Payload p, std::uint64_t offset, Visitor&& v)` checks the payload's length against `kMessageLength`, decodes it and calls `v` with the message; `v` must accept all 23 types, for example a generic lambda. A visitor that overloads the 22 types of 1.0.0 by name does not compile against this version. It throws `FrameError` for an empty payload, a type outside the table or a wrong length.
- Tables: `kMessageTypes`, `kMessageLength` (0 for an unknown type), `kTypeIndex`, `is_book_message(char)`, `kLocates` (65,536).

## Input and framing (`gzip_reader.hpp`, `frame_reader.hpp`)

- `GzipReader(path)` streams the decompressed bytes of a gzip file through zlib's API; a file of several members is read whole, and each member's CRC-32 and length are checked. `read(out, cap)` returns fewer than `cap` bytes only at the end, or before damaged input, which the next call reports as `GzipError`. Neither copied nor moved.
- `FrameReader<Source>(source, block = 1 MiB)` splits a source with `std::size_t read(std::uint8_t*, std::size_t)` into BinaryFILE frames. `next_block(on_frame)` reads one block and calls `on_frame(offset, payload)` for each complete frame, the end frame as an empty payload; it returns false once the source is exhausted. `fill()` and `parse(on_frame)` do the same in two steps.
- `FrameParser` takes bytes in pieces of any size, as from a network: `feed(bytes, on_frame)` gives the frames those bytes complete, `finish()` checks that no frame is left open.
- `MemorySource(data, size)` is a source over bytes in memory.

## Book (`book.hpp`, `levels.hpp`, `orders.hpp`, `arena.hpp`)

- `Book<L, Listener = NoListener, Index = OrderIndex>` holds the books of every stock locate. `Index` is `OrderIndex` (open addressing, D007) or `PagedOrderIndex` (D026). `L` is one of the three level structures of D009: `SortedLevels` (the one measured), `MapLevels` or `ArrayLevels`; any family that meets the concept `PriceLevelsFamily` works.
- `BookConfig`: `orders` (pool capacity, 8,388,608), `index_slots` (a power of two of at least 8, 16,777,216; the index holds at most 7/8 of them), `arena_bytes` for the levels (512 MiB), `levels.window` (ticks of `ArrayLevels`' window, 256), `arena_touch_bytes` (the arena's first bytes touched in the constructor, 0) and, for `PagedOrderIndex`, `max_ref` (references from 0 to `max_ref` − 1, 2^32) and `index_pages` (pages of 512 references, 524,288; 1 GiB of pages). Defaults in brackets.
- Input: `on_payload(offset, payload)` dispatches one payload; `apply(offset, message)` and `operator()(message)` take one decoded message. Add Order, Add Order with MPID, Order Executed, Order Executed with Price, Order Cancel, Order Delete and Order Replace change the book; Stock Directory names a symbol; every other type changes nothing (D015).
- A message that names an unknown reference, an order under another locate, more shares than the order has, or that adds a reference already live is left unapplied, and the listener's `refused` is told why (`Refusal`).
- Queries: `best(locate, side)` returns `std::optional<LevelView>` (`price`, `shares`, `orders`); `depth(locate, side, span<LevelView>)` fills the best levels, best first, and returns how many; `symbol(locate)` and `locate_of(symbol)`; and lower-level access (`best_level`, `sides`, `pool`, `slot_of`). `side` is `'B'` or `'S'`.
- `check_invariants()` checks SPEC.md section 8 and throws `InvariantError` at the first violation; `reset()` empties every book and keeps the memory.
- Listener: a struct derived from `NoListener` that declares the events it needs: `refused`, `executing`, `canceling`, `deleting` and `replacing` before a change, which see the book as it was and may throw, leaving the book unchanged; `level_changed`, `level_removed` and `added` after a change, which see the book whole again and must be `noexcept` (the constructor checks). Events are called inline; the default listener costs nothing.

## Study (`study.hpp`, `check.hpp`, `dump.hpp`, `completeness.hpp`, `json.hpp`)

- `Study<L, Index = OrderIndex>(StudyConfig)` drives a `Book<L, RaCounts>` with R-a's counters (PROTOCOL.md section 4) and, at each System Event, checks the invariants and records the state digest, each if configured. `StudyConfig` carries `max_ref` and `index_pages` too. `CheckOptions::index` (`IndexKind::kOpen` or `kPaged`) picks the index of `run_check` and, through `DumpOptions::check`, of `run_dump`; with the paged index the report gives `peak_index_pages`. `on_payload` and `apply` as for `Book`; `book()`, `counts()` and `digests` give the results. `digest(book)` hashes every book with FNV-1a.
- `run_check(path, CheckOptions)` reads a file once and returns a `CheckResult`: C1 to C6, the counts by type and locate, R-a, the peak of live orders and the digests. `check_report` writes it as the JSON of `itchl3 check`. `read_file(result, path, options, after)` also calls `after(study, completeness, message)` after each message.
- `run_dump(path, DumpOptions)` writes the rows of PROTOCOL.md section 5.4 for chosen symbols, one CSV file each.
- `Completeness` keeps C1 to C6 and the counts; `Json` writes the reports.
- Header-only helpers: `DistanceRecorder` (`distance.hpp`), each update's distance from the best price in levels, and `CycleHistogram` (`histogram.hpp`).

## Ownership and threading

- `Book` and `Study` take all their memory in the constructor: pool, index and level arena as anonymous mappings aligned to 2 MiB, the per-locate tables as vectors. Applying a message allocates nothing (D012), except to build the message of an exception. Both are neither copied nor moved, since every level structure points to the book's own arena; create them in place, for example with `std::make_unique`.
- `GzipReader` owns its file and stream. `FrameReader` keeps a reference to its source and `MemorySource` a pointer to its bytes; the caller keeps them alive.
- A `Payload` passed to `on_frame` points into the reader's buffer and is valid only during that call. A `Level` pointer or reference from `best_level`, `sides` or a listener event is valid until the book next changes; `LevelView` is a copy.
- No object starts a thread, takes a lock or uses mutable global state. One object is used by one thread at a time; separate objects may run on separate threads.

## Errors

| Exception | Base | Thrown when |
|---|---|---|
| `FrameError` | `std::runtime_error` | a payload breaks SPEC.md section 4 (C1); holds `offset`, `type`, `expected` and `actual` |
| `TruncatedStream` | `std::runtime_error` | the stream ends inside a frame (C2); holds `offset` |
| `GzipError` | `std::runtime_error` | the gzip input is damaged or ends inside a member (C2) |
| `DataError` | `std::runtime_error` | a field the book depends on holds a value the specification does not allow |
| `CapacityError` | `std::runtime_error` | the pool, the index or the level arena is full, a reference is at or above the paged index's cap, or its memory cannot be mapped |
| `InvariantError` | `std::logic_error` | `check_invariants` or a digest finds the book inconsistent |
| `std::invalid_argument` | | `index_slots` is not a power of two of at least 8; `levels.window` is not 1 to 256 for `ArrayLevels`; `max_ref` is not 1 to 2^41 or `index_pages` not 1 to 2^32 − 2 for `PagedOrderIndex`; bad `DumpOptions` |
| `std::runtime_error` | | a file cannot be opened or written |

`run_check` and `run_dump` catch the first six while reading and report them in the result instead, as `stop_reason` and `stop_status` (`current_stop`: status 1 for C1 and C2, 3 for the others); anything else is thrown: a file that cannot be opened or written, or an error while the study is built, before reading, such as memory that cannot be mapped (`CapacityError`).

`itchl3` exits with the run's `stop_status`, 2 on a usage error, and 0 when the run read its whole input. `itchl3 check` exits with 4 when it read the whole file and completeness is not met (C3 or C5, PROTOCOL.md section 2), so a batch job can stop on the status alone; C4 and C6 are reported and do not change it.
