# itch-l3 Specification

Sections 4 and 7 belong to the frozen set of PROTOCOL.md section 1.2: after the tag `protocol-freeze` they change only by a defect fix entered in PROTOCOL.md section 8.

## 1. Summary

A C++20 handler for Nasdaq TotalView-ITCH 5.0. It decodes one full trading day of the exchange's binary messages, rebuilds the order-level book of every symbol, checks that book against the exchange's own executions and against two open-source implementations run on the same file, and measures throughput and per-message latency on one laptop.

## 2. What it shows

| Question | How it is answered |
|---|---|
| Is every message decoded as the specification defines it? | A length table per message type, checked on every message; completeness checks on the whole file (PROTOCOL.md section 3, C1 to C6); golden messages built byte by byte from the specification; fuzzing |
| Is the rebuilt book the exchange's book? | R-a: every execution message must name a live order with enough shares, and every Order Executed (`E`) message must hit the best price of its side, except in classes K1 to K3 that PROTOCOL.md section 4 defines and reports. R-b: after every book message of up to ten symbols, the top five levels are compared with two independent implementations; a row that agrees with only one of them must fit a mechanism frozen in advance, and none may agree with neither (PROTOCOL.md section 5) |
| How fast is it? | Messages per second for decompression, decoding, and decoding with the book, and end to end; the distribution of the time per message, by message type (PROTOCOL.md section 6) |
| Which price-level structure suits real order flow? | Three structures measured on the development file (DECISIONS.md, D009) |

## 3. Scope

### Does

- Reads a BinaryFILE of ITCH 5.0 messages as a stream: gzip-compressed, without decompressing it to disk, across any number of gzip members, or plain, when the file does not start with the gzip magic bytes `1f 8b` (D040).
- Decodes all 23 message types of the TotalView-ITCH 5.0 revision of April 28, 2023 (section 4).
- Skips a frame of a type outside section 4 by its length and counts it by type byte, which fails C1; stops the run at a known type of a wrong length, with its offset (C1; PROTOCOL.md, note of 2026-12-21).
- Keeps every displayed order of every symbol: reference number, side, price, shares, and its place in the queue of its price level.
- Applies Add, Executed, Executed With Price, Cancel, Delete and Replace messages to the book; tracks system events, trading states and the symbol directory.
- Counts the checks of PROTOCOL.md and writes them as JSON.
- Writes the top N levels of chosen symbols after each of their book messages, for the comparison of R-b.
- Times decompression, decoding, the book and each message.
- Logs every run on the final file, the files of 2020-01-30 and the file of 2025-11-28 when built from a clean commit that contains the day's tag (`protocol-freeze`, `protocol-v2`, `protocol-v3`; PROTOCOL.md sections 1.4 and 1.5). Any other build reads the days listed in `kReadOfRecord` off the record, refuses any other guarded day, and refuses every pipe (D041, D045).

### Does not

- Receive a live feed, or read MoldUDP64, SoupBinTCP or packet captures. Recovery from sequence gaps is not built (DECISIONS.md, D014). BinaryFILE carries no sequence numbers, so a message missing in the middle of a file cannot be detected; PROTOCOL.md C3 checks that the file starts and ends as a whole session does.
- Show non-displayed orders, among them the non-displayed part of orders with reserve size (SEC Release No. 34-74558, note 11). The specification sends no Add Order for non-displayed orders and reports their matches with Trade messages, which are counted and do not change the book (section 7).
- Use more than one thread for the handler (DECISIONS.md, D011).
- Match orders. The book follows the exchange's reports; it never decides a trade.

## 4. Input

A file holds the stream gzip-compressed or plain (section 3). C2 checks the gzip members of a gzip file. A plain file has none: its C2 is "not applicable" when it ends at the end of a frame, and its completeness then rests on C1, C3 and C5; a plain file cut inside a frame reports C2 not met (PROTOCOL.md, note of 2026-12-19). The stream is a sequence of frames: a two-byte big-endian payload length, then the payload. A payload of length zero ends the session (BinaryFILE 1.00). Each other payload is one ITCH message whose first byte is its type. All integers are big-endian and unsigned; Price (4) fields are integers with four implied decimals and at most 200,000.0000; timestamps are nanoseconds since midnight (TotalView-ITCH 5.0, section 3) and take six bytes in every message (the tables of section 4 of the specification).

| Type | Message | Bytes | Effect here |
|---|---|---|---|
| `S` | System Event | 12 | Session state: start and end of messages, of system hours and of market hours |
| `R` | Stock Directory | 39 | Maps the stock locate code to the symbol |
| `H` | Stock Trading Action | 25 | Trading state of the symbol: halted, paused, quotation only, trading |
| `Y` | Reg SHO Short Sale Price Test | 20 | Counted |
| `L` | Market Participant Position | 26 | Counted |
| `V` | MWCB Decline Level | 35 | Counted |
| `W` | MWCB Status | 12 | Counted |
| `K` | IPO Quoting Period Update | 28 | Counted |
| `J` | LULD Auction Collar | 35 | Counted |
| `h` | Operational Halt | 21 | Operational state of the symbol on the market named in the message |
| `A` | Add Order | 36 | Adds an order |
| `F` | Add Order with MPID | 40 | Adds an order |
| `E` | Order Executed | 31 | Removes executed shares from an order |
| `C` | Order Executed With Price | 36 | Removes executed shares from an order |
| `X` | Order Cancel | 23 | Removes canceled shares from an order |
| `D` | Order Delete | 19 | Removes an order |
| `U` | Order Replace | 35 | Removes an order and adds its replacement under a new reference |
| `P` | Trade (non-cross) | 44 | Counted; no effect on the book |
| `Q` | Cross Trade | 40 | Counted; no effect on the book |
| `B` | Broken Trade | 19 | Counted; no effect on the book |
| `I` | NOII | 50 | Counted |
| `N` | Retail Price Improvement Indicator | 20 | Counted |
| `O` | Direct Listing with Capital Raise Price Discovery | 48 | Counted; no effect on the book |

A payload of a type in the table whose length differs from the table's stops the run with the file offset, the type, and the expected and actual lengths. A frame whose type is not in the table is skipped by its length and counted by type byte, and C1 is then not met (D048).

`O` was added in the revision of April 28, 2023. That revision also added the NOII Imbalance Direction `P`; the revision of January 7, 2022 added the NOII Cross Type `A`; no field here checks either value, so both pass as bytes.

## 5. Architecture

```text
.gz file → inflate (1 MiB blocks) → framer → decoder → book ──listener──→ study: checks, digests, dumps
                                                         │
                                       per stock locate: two sides of price levels
                                       shared: order index → order pool
```

- **Inflate** reads the file through zlib's streaming API into 1 MiB blocks, linked against the library chosen on the development file: zlib-ng unless zlib is faster (DECISIONS.md, D006; PROTOCOL.md section 6.8). A frame cut by a block boundary is carried into the next block.
- **Framer and decoder** check each frame's length against the table and read fields at fixed offsets (D005).
- **Book** routes each message by its stock locate code, an index from 1 that the specification provides for array lookup, to that symbol's book (D008), and updates the order index and pool (D007). It reports each change to a listener, a template parameter called inline; the default listener does nothing.
- **Study**, built on the book: **checks** count what PROTOCOL.md defines, R-a's counters as a listener; **digests** fold the state of all books at fixed points, so that every timed run can be checked against the correctness run; **dumps** write rows for R-b.
- Three CMake targets: `itchl3::book`, `itchl3::study` on top of it, and the `itchl3` executable with the benchmark, the guard and the run log.
- One thread runs all of it (D011), but that the Python package, `check` and `dump` unpack a gzip file on a second one (D053). The book and the study allocate no memory after start (D012), but for the open index with `prefault` false, which maps a larger table when it doubles (D051), and the growing paged index of the Python package, which maps pages as orders need them (D074).

## 6. Data structures

```text
OrderIndex   open addressing: order reference (u64) → pool slot (u32)        D007
PagedOrderIndex page table → pages of 512 references → pool slot (u32)       D026
GrowingPagedOrderIndex the same with pages of 64, mapped as they are needed   D074
OrderPool    array of Order, free list; capacity fixed at start              D007
Order        ref u64 | price u32 | shares u32 | locate u16 | side u8 | prev u32 | next u32
Book[locate] bids, asks: price levels                                        D008, D009
Level        price u32 | total shares u64 | order count u32 | head u32 | tail u32
```

- Prices stay in the integer form of the file, four implied decimals, from decoding to output. The C++ code uses no floating point (D004); in the repository only `tools/compare.py`, which reproduces and reads martinobdl/ITCH's printed prices (PROTOCOL.md section 5.5), and the wall times that the scripts record use it.
- A level's orders form a queue through `prev` and `next` in the pool, in the order they were added, so the book holds each order's place.
- The price-level structure behind `bids` and `asks` is chosen from three candidates by measurement on the development file (D009): an ordered map, a sorted array with the best price at the end, and an array indexed by price around a moving base.
- The order index is chosen per run, `--index open|paged` (D026). The paged index holds a page table for references below a cap (`max_ref`, 2^32), pages of 512 entries from a pool fixed at start (`index_pages`), and a count of live entries per page; a page whose last entry is erased goes back to the pool, empty.

## 7. Book rules

| Message | Rule |
|---|---|
| `A`, `F` | Add the order at the tail of the queue of its side and price. Its reference must not belong to a live order |
| `E`, `C` | Subtract the executed shares; remove the order when its shares reach zero. The order's price is the price on the book; `C` also carries an execution price, which is counted and does not move the order. A partial execution keeps the order's place in its queue |
| `X` | Subtract the canceled shares; remove the order when its shares reach zero. The order keeps its place in its queue |
| `D` | Remove the order |
| `U` | Remove the original order; add the new reference with the new price and shares, the original's side and symbol, at the tail of its queue |
| `P`, `Q`, `B` | No change. The specification says Trade messages do not affect the book and Broken Trade messages have no impact on it |

A live order is one added by `A`, `F` or as the new reference of `U` and not yet removed; its shares are its remaining displayed shares. The specification's own wording: modify messages are cumulative, and an order whose displayed shares reach zero "is dead and should be removed from the book" (TotalView-ITCH 5.0, section 4.4).

A message that fails a check of PROTOCOL.md A1 leaves the book unchanged; for a `U`, the original order stays and the new one is not added.

## 8. Invariants

Checked by `Book::check_invariants()` in tests and at the system events of every correctness run:

- A level's total shares equal the sum of its orders' shares, and its order count equals the length of its queue.
- Every live order is in exactly one queue: that of its symbol, side and price. No level is empty.
- The index and the pool hold the same set of live orders.
- Live orders equal orders added minus orders removed.

An uncrossed book is not among them. The specification says Market Hours orders become available for execution only at System Event `Q` (section 4.1), and a symbol can be in a quotation-only period (state `Q` of the Stock Trading Action, section 4.2.2); in both, displayed orders can rest without being matched, so the book is not assumed uncrossed. PROTOCOL.md section 4.3 says how executions on a crossed or locked book are classified.

## 9. Command line

| Command | Output |
|---|---|
| `itchl3 check FILE [--index open\|paged] [--index-pages N]` | JSON: message counts by type and by symbol, the symbol ranking of R-b, checks C1 to C6, A1 to A3 with K1 to K4 by symbol, `C` messages by Printable flag and best price, peak live orders, digests, input bytes |
| `itchl3 dump FILE --symbols S1,S2 --depth 5 --out DIR [--index open\|paged] [--index-pages N]` | One CSV per symbol: a row after each book message of that symbol, with the top levels of both sides, a flag on each `E` that failed A2 on a crossed or locked book (PROTOCOL.md 4.3) and the kind of the message's A1 failure, 0 if it passed (PROTOCOL.md 4.2); the report also goes to `DIR/dump.json` |
| `itchl3 inflate FILE --out PATH [--drop O]` | The decompressed stream, for martinobdl/ITCH. With `--drop O` the frames of type `O` are left out, and the counts of frames read and left out are printed as JSON (PROTOCOL.md version 3, section 5.1). A file that is not gzip is refused with exit status 1 and its first two bytes (D040) |
| `itchl3 bench FILE --mode inflate\|decode\|handler\|latency\|handler-memory\|book --out PATH [--levels map\|sorted\|array] [--peak N] [--arena-touch MIB] [--index open\|paged] [--peak-pages N] [--market Q\|B]` | JSON: the timed part's cycles, the counter's rate before and after, messages per second (not `inflate`, which counts no messages; the slot summary uses the correctness run's count, PROTOCOL.md 6.3), the cost of an empty timed region, wall time (modes with a book), build and input size, percentiles per message (`latency`), and what PROTOCOL.md 6.7 checks: decompressed bytes, counts by type or state digests, the vCPUs the process may run on and the other vCPUs' busy ticks; `--peak`, required in the modes with a book, sizes the order pool and index from the correctness run's peak of live orders (D007); `--arena-touch` touches the first MIB mebibytes of the level arena before the first message, so the arena's first-touch faults up to that size fall outside the timed part; `book` times the book alone, with no listener, over the file decompressed into memory first, for the comparison of PROTOCOL.md version 2 section 9, and needs no market; `inflate` refuses a file that is not gzip, as the command `inflate` does |

`check`, `dump` and `bench` (in the modes with a book) take `[--index open|paged]` (default `open`, D026). `check` with `paged` reports `peak_index_pages`; `bench --index paged` requires `--peak-pages N`, which sizes the page pool from it, as `--peak` sizes the order pool. `check` and `dump` with `paged` use a pool of 524,288 pages, or of `--index-pages N`, and stop if a day needs more.

Exit status: 0 the run read its whole input, with completeness met for `check`; 1 the input broke C2, or C1 by a frame of a wrong length, or a symbol given to `dump` was never announced; 2 a usage error; 3 refused, or stopped by a forbidden value, a full capacity or a broken invariant; 4, from `check` only, the file was read to its end and completeness is not met (C1 for a frame of an unknown type, C3 or C5).

Every command applies the guard of PROTOCOL.md section 1.4 and, on the final file, writes the run log of section 1.5; on a file of 2020-01-30 it applies the guard of PROTOCOL.md version 2 section 1.4 and writes the run log of its section 1.5, `bench-results/held-out/runs.jsonl`; on the file of 2025-11-28, the guard and the run log of version 3 sections 1.4 and 1.5, `bench-results/held-out-v3/runs.jsonl`. A path that is not a regular file, such as a pipe, is read only by a clean build that contains every protocol tag, since the guard cannot check it, and a run on it is written to no run log unless its name is a held-out file's (D041). Every guarded day has been read of record, so a build that may not read one of record reads it all the same as a regular file: the report of `check`, `dump` or `bench` starts with `"of_record": false`, no `--out` is needed and no run log holds the run; `bench --mode handler-memory` is refused on it, and a pipe is refused whatever its name (D045). The market code of Operational Halt messages comes from `--market` or from the file's name: `B` if it holds `BX_ITCH`, `Q` if it holds `NASDAQ_ITCH` or has the form `S`, six digits, `-v50.txt.gz`. Scripts in `tools/` and `scripts/` build and run the reference implementations and compare their rows with `dump` (PROTOCOL.md section 5).

## 10. Correctness and performance

PROTOCOL.md fixes, before any result on the final file, what counts as agreement for R-a and R-b, which exceptions are allowed, how the benchmarks run and what invalidates a run.

The benchmarks set no threshold (PROTOCOL.md section 6.9): throughput and time per message are reported as results on this laptop, as PROTOCOL.md section 6.1 describes it. Published figures from other machines are context, not comparisons.

## 11. Testing

- Golden messages: one of every type in section 4, built byte by byte from the specification's offsets, decoded field by field.
- Framing: frames cut at every byte position across a block boundary; a file of several gzip members; a damaged gzip trailer; a truncated file; a zero-length message; an unknown type, skipped and counted; a wrong length.
- Book: table-driven scenarios for every rule in section 7; the three level structures, each with both order indexes, share one typed test suite.
- Order indexes: random inserts and erases against a hash map, and for the paged index on rising and on scattered references against a model of its live pages; an add whose reference is at the cap, or needs a page when none is free, is refused before any change; the cap is tested while a page is free.
- Property test: random valid message flows checked after every message against a plain model (a map of orders), with the invariants of section 8.
- Fuzzing: two libFuzzer targets. One feeds arbitrary bytes through framer, decoder and handler; the other turns its input into a valid session of book messages over the orders it has added, so it reaches books with many levels and orders. Both run all three level structures with both order indexes: no crash, no sanitizer report, invariants hold, equal books (the two indexes compared when neither ran out of a capacity).
- Dictionary: a test reads `fuzz/itch.dict` and requires an entry for every type with its length.
- Guard and run log: with the final file's fingerprint replaced by that of a synthetic file, a build without the tag refuses it, and a run on it writes start and end lines.
- Sanitizers: AddressSanitizer and UndefinedBehaviorSanitizer on the debug builds.
- No allocation after start: a test counts allocations during a synthetic day.
- CI runs only synthetic messages (DATA.md).

## 12. Deliverables

- The library and `itchl3`, built with CMake.
- `docs/PROTOCOL.md`, frozen before the final file is decoded; `docs/BENCHMARKS.md` with the results; `docs/DECISIONS.md`.
- `bench-results/` with the JSON of every run, valid or not, and `bench-results/final/runs.jsonl`.
- README: summary, results with their machine, how to run, limits.
