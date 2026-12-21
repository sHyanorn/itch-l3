# Protocol

Version 1, 2026-12-03. This document fixes what the results on the final file are judged by: the completeness checks, the two correctness checks R-a and R-b with what counts as agreement and which exceptions are allowed, and how the benchmarks run. Section 1 says when it is frozen and what may change afterwards.

**Status, 2026-12-04.** Version 1, frozen by the tag `protocol-freeze`, is closed: its results, its run log and its records stay as written, and the text below is version 1 as frozen. Development of version 2 is open from 2026-12-04 toward release v1.0.0. Until the tag `protocol-v2`, which PROTOCOL v2 will define, the code and documents may change; from that tag the rule of section 1.7 applies again, to the frozen set PROTOCOL v2 names. The files of 2020-01-30, `01302020.NASDAQ_ITCH50.gz` and `20200130.BX_ITCH_50.gz`, are never decompressed or decoded before that tag. Version 2 follows version 1, at the end of this document. This paragraph is not an entry of section 8, whose entries after the freeze are defect fixes only.

**Status, 2026-12-06.** Version 2, frozen by the tag `protocol-v2`, is closed: its results, its run logs and its records stay as written, and the text of version 2 below is version 2 as frozen. Development of version 3 is open from 2026-12-06. Until a tag that a version 3 of this document would define, the code and documents may change, SPEC.md section 4 and `src/`, `include/`, `tools/` and `scripts/` included; results of version 3 development are development results, judged against no criterion of version 1 or 2. This paragraph is not an entry of section 8 of either version.

**Status, 2026-12-12.** Version 3 is written below, after version 2, and is not yet frozen: until the tag `protocol-v3` (version 3, section 1.3) it may change. Its section 6.9 was completed on 2026-12-12, and its changes since the pods of its section 10.5 ran are the entries of its section 8. The file of 2025-11-28, `S112825-v50.txt.gz`, is not downloaded before that tag; from it, the rule of version 3 section 1.7 applies to the frozen set that version 3 names. This paragraph is not an entry of section 8 of any version.

**Status, 2026-12-18.** Version 3, frozen by the tag `protocol-v3`, is closed: its results, its run logs and its records stay as written, the result on 2025-11-28 included. Version 4 is written below, after version 3, and is not yet frozen: until the tag `protocol-v4` (version 4, section 1.2) it may change. Neither of its evaluation days is read by the drivers of its section 2 before that tag. This paragraph is not an entry of section 8 of any version.

**Status, 2026-12-19.** Version 4, frozen by the tag `protocol-v4`, is closed: its results, its run logs and its records stay as written. Every run of its drivers on its two evaluation days, twelve runs from a build of 1e83b24, each with a start line and an end line with exit status 0, is published in `bench-results/v4/runs.jsonl`, with the tag's record in `bench-results/v4/tag.txt`, each day's records in `bench-results/v4/12302019/` and `bench-results/v4/S112825/` and the results in `bench-results/v4/RESULTS.md`, committed in 4ec838d and in bf72ac8 to fba89c5. Its section 5 holds no entry. No version 5 is written: the code and documents may change, its frozen set included, and nothing that changes after this paragraph is judged against a criterion of versions 1 to 4. The guards of versions 1 to 4 and their run logs stay in force. This paragraph is not an entry of section 5 of version 4 or of section 8 of an earlier version.

**Note, 2026-12-16.** C5 counts each Stock Directory message as the announcement of the stock locate code it carries, so that message itself is no violation. `src/completeness.cpp` and the test `C5NeedsADirectoryMessageBeforeALocate` in `tests/test_check.cpp` have applied this reading since 3e86981, before the tag `protocol-freeze`. This paragraph is not an entry of section 8 of any version.

**Note, 2026-12-19.** `itchl3` reads a file that does not start with the gzip magic bytes `1f 8b` as the plain stream (D040). Such a file has no gzip member, so C2 is reported for it as "not applicable", a fourth status beside those of section 2, and never as met; a plain stream that ends inside a frame still stops the run with C2 not met. Completeness of a plain file is met if C1, C3 and C5 are met. The guards of every version refuse a decompressed copy of a file they guard as they refuse the file: by the copy's size or the SHA-256 of its first MiB (`kDecompressedDays` in `include/itchl3/guard.hpp`) or, for a file the guard knows by name, by that name without `.gz`. Every result of versions 1 to 4 was read from a gzip file, so none of them changes. This paragraph is not an entry of section 5 of version 4 or of section 8 of an earlier version.

**Note, 2026-12-21.** `itchl3` skips a frame whose type byte is not in SPEC.md section 4 by its length prefix and counts it by type byte (D048); until this note such a frame stopped the run, as the paragraph below the table of SPEC.md section 4 still says, and that paragraph is read with this note. C1 is reported as not met for a file that holds one, with the counts and the offset of the first, and C2 to C6 then run on the file, so its completeness is not met, as before. A frame of a type in the table whose length differs from the table's still stops the run with C1 not met, and a frame whose length runs past the end of the stream still fails C2. Every report of `itchl3 check` in `bench-results/` has C1 met, so no day read under versions 1 to 4 held such a frame and none of their results changes. This paragraph is not an entry of section 5 of version 4 or of section 8 of an earlier version.

Terms used throughout:

- **This book**: the book that `itchbook` builds.
- **Frame**: one record of the file: a two-byte big-endian length, then that many bytes, the **payload** (BinaryFILE 1.00). A **message** is the payload of a frame whose length is not zero. A frame of length zero is the end frame.
- **Slot**: a measurement period in which nothing runs on the laptop except the measurement and its checks (section 6).
- **Development file**: `20191230.BX_ITCH_50.gz` (Nasdaq BX, 2019-12-30). **Final file**: `12302019.NASDAQ_ITCH50.gz` (The Nasdaq Stock Market, 2019-12-30).

## 1. Freeze, runs and changes

### 1.1 The development file

Code, checks, exception classes, R2 mechanisms (section 5.6) and this document may change while the development file's results are looked at. Its results are published as development results and are not judged against the criteria. R-a's premise (section 4) is a description of Nasdaq's rule; on the BX file the same checks run as a development test of the code.

### 1.2 What the freeze fixes

The frozen set is:

- this document, all sections;
- SPEC.md section 4 (message types and lengths, used by C1) and section 7 (book rules, which define a live order);
- the code that produces the checks and the benchmarks: the tagged tree's `src/`, `include/`, `tools/`, `scripts/` and CMake files (`CMakeLists.txt`, `CMakePresets.json`, `cmake/`), including `itchbook check`, `itchbook dump`, `itchbook bench`, `tools/meatpy_dump.py`, `tools/compare.py`, `tools/bench_summary.py` and the pinned versions of the reference implementations;
- the choices made on the development file, written into section 6.8.

### 1.3 How it is frozen

- An annotated tag `protocol-freeze` is made on a commit of `main` that contains the whole frozen set, and is pushed to the public repository before the final file is decompressed or decoded. The tag is then public before any result on the final file exists, and every commit of the run log (section 1.5) descends from it.
- Until then the final file may be downloaded and its MD5, its SHA-256 and the SHA-256 of its first MiB computed, which reads only its compressed bytes. It is kept in its own directory, named by `ITCH_FINAL`, apart from the development file.
- Published results of other projects on the final file are not read before the freeze; any that is read is listed in BENCHMARKS.md with the date.

### 1.4 The guard

`itchbook` refuses to decompress or decode the final file unless the build it runs from contains the tag. At every build, a CMake script records whether `git merge-base --is-ancestor protocol-freeze HEAD` succeeds and whether the working tree is clean, and builds the answer into the binary with the commit hash; a tree without git metadata is recorded as lacking the tag. At run time `itchbook` recognises the final file by its size, 3,524,013,057 bytes, or by the SHA-256 of its first MiB, which is committed before the freeze; if either matches and the build lacks the tag or came from a dirty tree, it stops before decompressing or decoding the file. `tools/meatpy_dump.py` makes the same check with `git` at run time. The decompressed copy that martinobdl/ITCH reads is written only by `itchbook inflate`, so it passes the same guard.

### 1.5 The run log

Every run of `itchbook`, `tools/meatpy_dump.py` or martinobdl/ITCH on the final file, or on its decompressed copy, after the freeze appends to `bench-results/final/runs.jsonl`: the commit, the UTC start time, the command line, and at the end the UTC end time, the SHA-256 of every output file and the exit status. `itchbook` and `tools/meatpy_dump.py` write the start line before they decompress or decode the input, so a run that never ends leaves a start line without an end. A script wraps each martinobdl/ITCH run the same way. The log is committed after each run outside a benchmark slot, and after each benchmark slot as a whole, since a commit inside a slot would be another job (section 6.7); every run in it is published (section 7).

### 1.6 Which run counts

- Completeness, R-a and R-b: the first complete run after the freeze. A run is complete when it read the whole file and wrote every output it is defined to write.
- Benchmarks: the first slot whose preconditions pass (section 6.6). A second slot runs only for a configuration that got no figures in the first; every slot is published.
- A later run never replaces the one that counts; it is reported beside it, with its own statuses.

### 1.7 Changes after the freeze

- The frozen set changes only to fix a defect: code that does not do what the frozen text states. Each fix is a dated entry in section 8 that names the defect, the frozen text the code broke, and a test on synthetic messages or the development file that shows it. A rerun after the fix is reported beside the run that counts, never in its place.
- No exception class, R2 mechanism, criterion or threshold is added or changed after the freeze. An observation the frozen text did not foresee is reported under the limits of BENCHMARKS.md.
- If the final file was decompressed or decoded before the tag was pushed, or the frozen set changed in any other way, every result on the final file is published marked "freeze broken" and no criterion is called met.

## 2. Statuses

Every check, and every criterion built from checks, is reported with exactly one status:

| Status | When | Consequence |
|---|---|---|
| **met** | The check ran to its end and its criterion holds | Stated as met |
| **not met** | The check ran to its end and its criterion fails | Stated as not met, with the counts that fail it |
| **not run** | The check could not run to its end: a build failure, a tool failure (an installation failure, a crash, an input refused, no output written), or a run that never completed | Stated as not run, with the reason; never counted as met |

How statuses combine:

- **Completeness** is met if C1, C2, C3 and C5 are met. If it is not met or not run, R-a and R-b on that file are not run, with completeness as the reason, and its benchmark figures are published marked as from a file that failed completeness.
- **R-a** is not run if completeness is not met or not run, or if `itchbook check` did not complete.
- **R-b** has a status per symbol (section 5.7). Over all symbols: not met if any symbol is not met; otherwise not run if any symbol is not run; met only if every symbol is met.
- **A benchmark configuration** is not run if it has no figures (section 6.5).

## 3. Completeness

On each file, by `itchbook check`. The specification states that `O` is the first message of a day and `C` always the last (TotalView-ITCH 5.0, section 4.1), and that stock locate codes are communicated through Stock Directory messages (section 2). The rest of C3 and C5 is this project's expectation of a whole day, which the development file tests first.

| ID | Check | Criterion |
|---|---|---|
| C1 | Every payload's length equals the length of its type in SPEC.md section 4, and every type is in that table | Must hold. At the first violation the whole `check` run stops; C2 to C6 are then not run |
| C2 | The decompression library chosen in section 6.8 reports the CRC-32 and the length field (the uncompressed size modulo 2^32, RFC 1952) of every gzip member as correct, and the decompressed stream ends exactly at the end of a frame, the end frame of C4 included | Must hold |
| C3 | The first message is System Event `O` and the last message is System Event `C`; each of the events `O`, `S`, `Q`, `M`, `E`, `C` occurs exactly once, in that order. Other System Event codes are counted and reported and do not fail C3 | Must hold |
| C4 | An end frame follows the last message | Reported, not a criterion. BinaryFILE defines it; whether these sample files carry it is not documented |
| C5 | Every message with a nonzero stock locate code carries a code announced by an earlier Stock Directory message | Must hold |
| C6 | Timestamps never decrease from one message to the next | Reported as a count of decreases, not a criterion |

## 4. R-a: the exchange's own executions

The exchange reports each execution of a displayed order as an Order Executed (`E`) or Order Executed With Price (`C`) message naming the order. If this book is right, that order is live and has the shares, and, for an `E` message, sits at the best price of its side. In a 2015 rule filing Nasdaq describes its Rule 4757 as ranking orders for execution "first by price", then displayed before non-displayed, then by time (SEC Release No. 34-74558, note 11). The text of the rule in force on 2019-12-30 was not read; R-a tests this premise on the file instead of assuming it.

### 4.1 Definitions

- **Live order**: added by `A`, `F` or as the new reference of `U`, and not yet removed (SPEC.md section 7). Its **shares** are its remaining displayed shares.
- **Best price of a side**: the highest price among the symbol's live buy orders, or the lowest among its live sell orders, before the message is applied.
- **Market Hours**: from System Event `Q` to System Event `M`, in file order. The specification says that `Q` marks the time when Market Hours orders become available for execution and `M` the time when they no longer are (section 4.1).
- **Trading**: the symbol's last Stock Trading Action (`H`) has state `T`, and its last Operational Halt (`h`) with the file's own market code (`Q` for Nasdaq, `B` for BX), if there is one, has action `T`. Before its first `H` message a symbol is not trading: the specification tells firms to treat a symbol missing from the pre-opening spin as halted (section 4.2.2).
- **Crossed or locked**, for a book at a moment: both sides have live orders, and the best bid is at or above the best ask.

### 4.2 A1: references and sizes

For each `E`, `C`, `X`, `D` and `U` message, in this order, the first check that fails gives the kind:

1. unknown reference: the order reference names no live order;
2. other locate: the order's stock locate code differs from the message's;
3. too many shares (`E`, `C`, `X` only): the message's shares exceed the order's shares;
4. reference already live (`U` only): the new reference names a live order.

For each `A` and `F` message: reference already live, if its reference names a live order.

- **Criterion**: 0 failures. No exception class.
- A message that fails leaves this book unchanged; for a `U`, the original order stays and the new one is not added. This book still writes its row in R-b (section 5.4); section 5.5 says how the row of a message that failed with kind unknown reference or other locate is aligned.

### 4.3 A2: the best price

For each `E` message that passes A1: the order's price equals the best price of its side.

A failure is put in the first class it matches:

| Class | Condition before the message is applied | Allowed |
|---|---|---|
| K1 | Outside Market Hours | Any number, reported by symbol |
| K2 | The symbol is not trading | Any number, reported by symbol |
| K3 | This book is crossed or locked for the symbol, and so is each reference implementation's book in R-b: in each reference's last row before the message's own row, the best bid is at or above the best ask | Any number, reported by symbol |
| K4 | None of the above, including every failure on a crossed or locked book of a symbol outside R-b, of a symbol whose R-b comparison was not run or stopped at an alignment mismatch, or where a reference has no row before the message's own | 0 |

K1 rests on the specification's own description of `Q` and `M` (section 4.1 above): outside Market Hours the displayed book can hold orders that are not available for execution. K3 counts only when both references show the same crossed or locked book, so an error of this book that crosses it cannot excuse itself. R-a is therefore classified after R-b has run.

`C` messages that pass A1 are not held to A2. The specification sends them when an order executes at a price different from its display price, and says such executions may be marked non-printable when a later bulk print will report them, for example in a cross. They are counted by their Printable flag and by whether the order was at the best price of its side.

### 4.4 A3: time priority (information, no criterion)

The fraction of `E` messages passing A2 whose order was at the head of the queue of its price level. An order joins the tail of its queue when added by `A`, `F` or `U`; `X` and partial executions keep its place (SPEC.md section 7).

### 4.5 Result

R-a is **met** if A1 has 0 failures and K4 has 0 messages, and not met otherwise; not run as section 2 says. Reported in any case: messages by type; A1 failures by kind; `E` messages, passes of A2, and K1 to K4 by symbol; `C` messages that pass A1, by Printable flag and by best price or not; the A3 fraction; the numbers of Trade (`P`), Cross Trade (`Q`) and Broken Trade (`B`) messages; the peak number of live orders over the file, all symbols together; live orders after the last message; orders added with 0 shares, whether by `A`, `F` or as the new order of `U`, as one total.

## 5. R-b: two independent implementations

### 5.1 The implementations

| | martinobdl/ITCH | MeatPy |
|---|---|---|
| Version | commit `2c3ab0305ab51788ce3283d176e13d6b2910e62b` | 0.5.0 from PyPI, installed with hashes |
| Language, licence | C++11, Apache-2.0 | Python, BSD-3-Clause |
| Build or install | its Makefile with GCC 13.3.0, with the Makefile's own `CXXFLAGS` given on the `make` command line plus `-include cstdint`: its `include/utility.hpp` uses `uint64_t` and the other fixed-width integer types without including `<cstdint>`, which GCC 13's standard headers no longer include. If its `-Werror` stops the build, the same flags without `-Werror`. The command is recorded. Its source is not changed | a virtual environment with `meatpy==0.5.0` and its dependency `pyarrow` |
| Run | `scripts/martinobdl.sh` runs `bin/BookConstructor RAW DIR/ DIR/ 5 SYMBOL` on the copy written by `itchbook inflate`, once per symbol. Its wrapper script is not used (DATA.md) | `tools/meatpy_dump.py`: `ITCH50MessageReader` reads the `.gz`; `ITCH50Writer` keeps the compared symbols' messages, by the rules of section 5.2, in an intermediate file; one `ITCH50MarketProcessor` per symbol runs over it |
| Output | a message CSV and a book CSV with one row each per message it accepts, joined row by row | one CSV per symbol |

The decompressed copy and the intermediate file of `ITCH50Writer` are derived data: they stay on the laptop and are deleted with the rows after the comparison.

### 5.2 MeatPy's exceptions and the end frame

- `tools/meatpy_dump.py` writes a row for every book message of the symbol that `ITCH50Writer` kept in the intermediate file, also when MeatPy raised on it; the row is MeatPy's book as the message left it. `ITCH50Writer` keeps every `A` and `F` that names a compared symbol and puts its reference into one set shared by all compared symbols; it keeps an `E`, `C`, `X` or `D` only if its order reference is in the set, and a `U` only if its original reference is; a kept `D` takes its reference out, a kept `U` replaces its original reference with its new one, and `E`, `C` and `X` take none out, even when they leave the order no shares (meatpy/itch50/itch50_writer.py in the 0.5.0 wheel, `process_message()`). The script therefore writes no row for a message whose reference is not in the set, and writes one for a message on an order that `E`, `C` or `X` emptied, on which MeatPy raises and leaves its book unchanged.
- Every exception is recorded with the position of the message being processed. MeatPy raises its priority errors as an `ExecutionPriorityExceptionList` during a later execution or at the end of the day, after applying each execution (`src/meatpy/lob.py` and `src/meatpy/level.py` at v0.5.0), so the script also records the timestamps and order references held in the exception's arguments.
- MeatPy's reader raises `ValueError` on a payload of length zero. The script treats that at the end of the input as the end frame of C4, not as a message exception.

### 5.3 The symbols

The symbols considered are those with at least one book message (`A`, `F`, `E`, `C`, `X`, `D`, `U`); there are N of them. They are ranked by their number of book messages, ties broken by the lower stock locate code. The ranks compared are those of 1, 2, 3, 5, 10, 30, 100, 300, 1000 and 3000 that are at most N, and also rank N if N is below 3000 and not already in that list. With N of 2,500 the ranks are 1, 2, 3, 5, 10, 30, 100, 300, 1000 and 2500; with N of 500 they are 1, 2, 3, 5, 10, 30, 100, 300 and 500. `itchbook check` computes the ranking. The same rule applies to both files.

### 5.4 Rows

- One row per book message of the symbol, in file order, written after the message is applied. For this book a message belongs to the symbol whose stock locate code it carries, and so does each row of `tools/meatpy_dump.py`. MeatPy's processor and martinobdl/ITCH take an `A` or `F` by the symbol it names, and any other book message by whether they hold its order for the symbol (MeatPy: meatpy/itch50/itch50_market_processor.py, `process_message()`, and section 5.2; martinobdl/ITCH: src/Reader.cpp, `createMessage()`, and src/BookConstructor.cpp, `updateMessage()`). On a file where each `A` and `F` names the symbol its stock locate code was announced for and every other book message carries its order's stock locate code, the three agree.
- Key: the timestamp in nanoseconds, the type, and the order reference (for `U`, the new reference). In its type column martinobdl writes `A` for `A` and `F`, `D` for `D` and `X`, `R` for `U`, and `E`, `C` and `P` unchanged; its types are compared after that mapping, and its `P` rows are dropped. MeatPy's processor turns timestamps into microseconds, so `tools/meatpy_dump.py` writes the message's own nanosecond timestamp.
- Values: price and total shares of levels 1 to 5 on both sides. A missing level is written as two empty fields by all three; that is the only form of a missing level.

### 5.5 Agreement

- This book is compared with each reference by that reference's own rule; a row agrees with a reference when every value is equal under its rule.
- With MeatPy, prices and shares are compared as integers.
- martinobdl stores a price as the `double` result of the integer divided by 10,000 and writes it through an output stream with the default precision of six significant digits, the `%g` format. `tools/compare.py` writes this book's price as `'%.6g' % (raw / 10000)` in Python, the same double division followed by a correctly rounded `%g` conversion, and compares the text; shares are compared as integers. Before the freeze this is checked by running martinobdl/ITCH on a synthetic file whose prices cover every digit position up to 200,000.0000, and every printed price must equal the script's text. Apart from this, `tools/compare.py` reads martinobdl's printed best bid and best ask as floating-point numbers for K3 (section 4.3), and the scripts record wall times in seconds with fractions; nothing else in the repository uses floating point: the book, the checks and every output of `itchbook` stay in integers.
- Six significant digits cannot show the cents of prices at or above 10,000.00. A row is **high-priced** if any price in this book's levels 1 to 5, on either side, is at or above 10,000.0000. High-priced rows are classified like every other row and are also counted separately; for them the comparison with martinobdl covers six significant digits only, which is stated with the results.
- **Alignment**: for each reference, the rows of a symbol must equal this book's rows in number, and their keys must be equal row by row, with one exception. A row of this book whose message failed A1 with kind unknown reference or other locate (section 4.2) is **unpaired** for a reference whose next row has a different key or that has no next row. Such a reference has not applied the message to the symbol's book: martinobdl/ITCH writes a row for an `E`, `C`, `X`, `D` or `U` exactly when its pool for the symbol holds the order (src/BookConstructor.cpp, `next()` and `updateMessage()`), and MeatPy writes none only when the reference is in no set of `ITCH50Writer` (section 5.2). An unpaired row is not compared with that reference, and the reference's next row is aligned with this book's next row. At the first other mismatch the symbol's comparison stops and is reported with the rows compared so far.

### 5.6 Classes and mechanisms

| Class | Row | Allowed |
|---|---|---|
| Agree | This book agrees with both references | |
| Unpaired | This book's row has no counterpart in one or both references (section 5.5) and agrees with every reference that has one | Any number, reported by reference |
| R2 | This book agrees with exactly one reference | Any number, if each R2 row matches a mechanism in the frozen list below; such rows are explained |
| R1 | This book agrees with neither reference, or an unpaired row disagrees with the reference that has a counterpart | 0 |

The list of mechanisms is written from the development file and frozen with this document. Each entry gives an identifier, the reference it concerns, the reference's code line, the specification's text that this book follows and the reference departs from, and a rule over the row and its message that `tools/compare.py` applies to assign rows to it without judgement. An R2 row on the final file that matches no frozen mechanism is unexplained. Any explanation written for it afterwards is published marked post hoc and does not make it explained. If this book and a reference share an error, their rows agree and R-b cannot see it; this is stated as a limit.

| ID | Reference | Code line | Specification | Rule |
|---|---|---|---|---|
| | | | | |

The list is empty. R-b on the development file gave no R2 row (2026-12-03). Reading the two references' code finds them departing from this book's rows only on messages that fail A1 (section 4.2), where this book's handling is its own and not the specification's, and on orders added with 0 shares: this book and MeatPy keep such an order, and with it a level whose orders have 0 shares in all, while martinobdl/ITCH removes a level whose total reaches 0 (src/OrderBook.cpp, `modifySize()`); the specification says that an order whose displayed shares reach zero is dead and should be removed (SPEC.md section 7), and nothing about an order added with none. Neither has the specification's text that this book follows and the development-file evidence that an entry needs. On the final file every R2 row is therefore unexplained.

### 5.7 Status per symbol

- **Met**: both references ran to the end, no alignment mismatch, R1 has 0 rows, and every R2 row is explained.
- **Not met**: an alignment mismatch, an R1 row, or an unexplained R2 row.
- **Not run**: a reference failed to build, install or run, crashed, or wrote no rows for the symbol.

Reported per symbol: rows, agreeing rows, unpaired rows by reference, R2 rows by mechanism and reference, unexplained R2 rows, R1 rows, high-priced rows by class, MeatPy exceptions by class, and each reference implementation's wall time.

## 6. Benchmarks

### 6.1 Machine

One laptop: Intel Core Ultra 7 256V, 4 performance cores and 4 low-power efficient cores, 8 threads, AVX2 without AVX-512, 12 MB cache, 16 GB LPDDR5X at 8533 MT/s; Windows 11; WSL2 with Ubuntu 24.04, 8 vCPUs and about 11 GiB of memory; GCC 13.3.0. Each slot records once, in `bench-results/<slot>/machine.txt`, the kernel, the compiler, `lscpu`, the flags of `/proc/cpuinfo` and the SHA-256 of the input; each run's result file records the build's commit, flags and decoding and decompression variants, and the input's size.

### 6.2 Builds

Both from the same commit, `-std=c++20`, no LTO, no profile-guided optimisation, the decompression library of section 6.8 linked statically:

| Build | Flags |
|---|---|
| `portable` | `-O2 -DNDEBUG` |
| `native` | `-O3 -march=native -DNDEBUG` |

### 6.3 Modes

Every mode reports messages per second: the number of messages in the file divided by the time of the timed part, in whole messages per second. Cycles are turned into time at the mean of the run's two calibrated counter rates (section 6.4), rounded down to whole hertz; times per message are in whole nanoseconds, rounded down.

| Mode | What runs; what is timed |
|---|---|
| `inflate` | Decompression only, all of it timed; the output is discarded. `itchbook bench` counts no messages in this mode; its messages per second use the correctness run's count |
| `decode` | Decompression, framing and decoding, one 1 MiB block after the other; the time of framing and decoding is summed over blocks. Each decoded message passes through a compiler barrier, so no field read is left out; no book |
| `handler` | Decompression, decoding and the book, one block after the other; the time of framing, decoding and the book is summed over blocks. The state digests at the system events (section 6.7) are inside the timed part; invariants are not checked. Also reported: wall time end to end, from opening the file to the last message, by `clock_gettime(CLOCK_MONOTONIC)` |
| `latency` | As `handler`, with each message timed (section 6.4); reported as the 50th, 90th, 99th, 99.9th and 99.99th percentiles and the maximum of the time per message, by type and over all messages. The time of a System Event message includes its state digest |
| `handler-memory` | Development file only, in the slot of section 6.8: the file is decompressed into memory before timing; then as `handler`. Its wall time end to end includes decompressing into memory |

### 6.4 Timer

- The time stamp counter, read with `lfence` before and after the timed region. Its rate is calibrated against `clock_gettime(CLOCK_MONOTONIC)` over 1 s before and after each run.
- Required: `constant_tsc` and `nonstop_tsc` among the flags in `/proc/cpuinfo`. If they are missing, `clock_gettime(CLOCK_MONOTONIC)` is the timer instead, by an amendment made before the freeze.
- Per-message times go into a histogram with 128 buckets per power of two of cycles, one cycle wide below 128 cycles, so each bucket is less than 0.8% wide relative to its value. A percentile is the lower bound of the bucket that holds it, turned into nanoseconds as section 6.3 says.
- The cost of an empty timed region is measured 10 million times in every run; its p50 and p99 are reported beside the results and not subtracted.

### 6.5 Rounds and figures

- The process is pinned to one vCPU with `taskset -c 2`. Which physical core, performance or low-power, runs that vCPU is up to Windows and is not controlled.
- Each slot starts with one warm-up run of every configuration, not counted. Its runs are listed with the checks of section 6.7 like any other, but their validity decides nothing, and an invalid warm-up run is not repeated.
- Then 10 rounds. Round r runs the slot's list of configurations once each, starting from its r-th configuration and wrapping round to its start; rounds 6 to 10 then leave out the configurations of `latency` mode. The warm-up runs the list in its own order. The list is that of `tools/bench_summary.py` for the slot, and the whole schedule is written to `bench-results/<slot>/schedule.txt` before the first run.
- Figures per configuration: the median over valid rounds (for an even number, the mean of the two middle values, rounded down to an integer), with the minimum and maximum. Percentiles come from each run's histogram and are reported the same way. Every round is kept in `bench-results/`.
- A configuration gets figures only with at least 8 valid rounds of 10, or 4 of 5; otherwise it has no figures and is reported as not run.
- Two configurations are called different only if their ranges over rounds, from minimum to maximum, do not overlap; otherwise "no difference shown".

### 6.6 Preconditions

Before each slot, `scripts/precheck.sh` (in WSL) and `scripts/precheck.ps1` (on Windows) check, and write to `bench-results/<slot>/precheck.txt` together with WSL's list of processes: that WSL has been up for at least 300 s; that the 1-minute load average in WSL is below 0.50; that Windows' total CPU use, sampled by `typeperf "\Processor(_Total)\% Processor Time" -si 1 -sc 60`, averages below 10.00% over the samples it returns, which must be at least 59, each read to the hundredth without rounding; that the laptop is on mains power, which `Win32_Battery` reports by listing no battery or no `BatteryStatus` of 1 (discharging); and that the Windows check was written at most 3 minutes before the WSL check and not after it. The scripts compare these values as integers in hundredths. A failed check is repeated after 5 minutes; after three failures the slot runs nothing and is listed, and the measurement moves to a later slot.

### 6.7 An invalid run

- A precondition was not met, or the vCPUs other than the one the run is pinned to were busy, summed over them, for more than 5% of the run's wall time. `itchbook bench` reads the user, nice, system, irq and softirq times of every vCPU from `/proc/stat`, in the clock ticks it counts (1/100 s in WSL), just before its first counter calibration and just after its second, and the run's wall time is taken over the same span. A job outside WSL during the slot cannot be seen this way; the slot excludes it by arrangement, and this is stated with the results.
- The vCPUs the process may run on, as `sched_getaffinity` reports them at the start of the run, are not vCPU 2 alone (section 6.5).
- Its result file shows a decoding variant, a decompression library, a mode or a level structure other than its configuration's, or a commit, a working tree or build flags other than those of the slot's builds (sections 6.1 and 6.2).
- Its output differs from the correctness run on the same file: the number of decompressed bytes in `inflate` mode, the number of messages and the count of each type in `decode` mode, and the number of messages and every state digest in the other modes.
- Its timed part counted no cycles.
- Its two counter calibrations differ by more than 0.1% of the smaller one: the difference times 1,000 exceeds the smaller rate. Cycles are turned into time at the mean of the two (section 6.3) whether or not the run is valid.
- It crashed or was stopped.

Invalid runs stay in `bench-results/`, listed with the reason, and are not used for figures. An invalid run is repeated at the end of its round, at most twice per configuration in a slot; a valid repeat counts for that round, and every attempt is listed.

### 6.8 Choices made on the development file

Before the freeze, three choices are measured on the development file, `native` build, in one slot: the decoding variants of DECISIONS.md D005 in `decode` mode; zlib-ng against zlib (D006) in `inflate` mode; the three level structures of D009 in `handler` mode (10 rounds) and `latency` mode (5 rounds). Each comparison uses the defaults of the other two choices. Google Benchmark v1.10.0 microbenchmarks on synthetic messages (`--benchmark_repetitions=10 --benchmark_enable_random_interleaving=true`), pinned as in section 6.5, and the three structures in `handler-memory` mode are reported beside them from the same slot and choose nothing. The slot is the first whose preconditions pass; this rule was entered before it ran (section 8), is not changed once its figures are seen, and a second slot runs only after a defect in the benchmark code is fixed and entered in section 8. Configurations without figures (section 6.5) take no part. For decoding and decompression, an alternative replaces the default, `memcpy` decoding and zlib-ng, only if both have figures, its median throughput is higher and the ranges do not overlap. A level structure takes part only if its `handler` and `latency` configurations both have figures. The candidates are the structures that take part with the highest median `handler` throughput and those whose range overlaps the range of one of them. A single candidate is chosen; among several, the one with the lowest median p99 per message over all messages in `latency` mode, in nanoseconds (section 6.3), then, on a tie, the one with the highest median `handler` throughput, then the first of the sorted array, the price-indexed array and the map. If no level structure takes part, the sorted array, `itchbook`'s default, stays. The choices are written into this table at the freeze, and the final file runs them in both builds.

| Choice | Result on the development file | Chosen |
|---|---|---|
| Decoding (D005) | `decode`, `native`, 10 valid rounds each: `memcpy` 120,705,320 (108,072,840 to 126,699,387), packed struct 129,163,596 (121,075,428 to 130,185,143) messages per second; the packed struct's median is higher, but the ranges overlap, so no difference is shown (`bench-results/dev-slot-1/summary.json`) | `memcpy` |
| Decompression library (D006) | `inflate`, `native`, 10 valid rounds each: zlib-ng 19,258,157 (16,918,758 to 19,388,388), zlib 12,269,012 (11,448,897 to 12,372,178) messages per second; zlib's median is lower and the ranges do not overlap (`bench-results/dev-slot-1/summary.json`) | zlib-ng |
| Level structure (D009) | `handler`, `native`, 10 valid rounds each: map 16,369,453 (13,578,493 to 16,619,007), sorted array 23,959,585 (20,635,919 to 24,187,349), price-indexed array 18,067,210 (13,847,817 to 18,254,541) messages per second; `latency`, 5 valid rounds each, median p99 per message over all messages: map 237 ns, sorted array 188 ns, price-indexed array 291 ns; the sorted array has the highest median `handler` throughput and its range overlaps neither other range, so it is the only candidate (`bench-results/dev-slot-1/summary.json`) | sorted array |

### 6.9 No performance threshold

The benchmarks set no threshold. Every figure is a result on this laptop, as section 6.1 describes it, and is not judged as met or not met; met and not met apply to completeness, R-a and R-b only.

## 7. What is published

- Every run in the run log of section 1.5, each with its statuses.
- The verdicts come from the runs that count (section 1.6); reruns are shown beside them, never in their place.
- Each criterion is stated as met, not met or not run (section 2). Development results are published as such (section 1.1).
- Published and withheld material is listed in DATA.md.

## 8. Amendments

- Before the freeze, any part of the frozen set may change. Each change to a criterion, a class, a mechanism or a threshold is entered here with its date and its evidence: from the development file for a mechanism (section 5.6), from the development file or from synthetic tests for any other change.
- After the freeze, entries are defect fixes only, as section 1.7 says; an entry cannot change a criterion, a class, a mechanism or a threshold, and this section's rules are themselves frozen.
- Entries are commits to this file on `main`.

| Date | Section | Change | Evidence |
|---|---|---|---|
| 2026-12-03 | 6.9; SPEC.md section 10 | The first version's two performance thresholds (handler throughput at least 10 million messages per second, median of the rounds; p99 time per message at most 1 µs) are removed; benchmark figures are reported without a threshold | Removed before any benchmark ran and before the development file was downloaded |
| 2026-12-03 | 5.1 | martinobdl/ITCH is built with `-include cstdint` added to its own flags on the `make` command line | At commit 2c3ab03, `make` with GCC 13.3.0 stops at include/utility.hpp:16 ('uint64_t' does not name a type); with the flag it builds under -Werror with no warning |
| 2026-12-03 | 1.2, 1.5, 6.1, 6.3, 6.4, 6.5, 6.6, 6.7, 6.8 | The benchmark method made exact before any timed run: what each mode times and checks, latency in rounds 1 to 5, the median of an even count, prechecks compared in hundredths, a run invalid when the other vCPUs were busy for over 5% of its wall time, reruns at the end of the round, and the level structure chosen when several ranges overlap or p99 ties; a run is also invalid off vCPU 2, with a build or mode not its configuration's, or with no cycles counted; calibrations compared against the smaller rate; the busy check spans both calibrations | Written before the first slot; no benchmark had run on the development file; `itchbook bench` ran once on a 650 KB synthetic file and the microbenchmarks once under ASan, to check their output format, and no figure was kept |
| 2026-12-03 | 4.2, 4.3, 5.2, 5.5, 5.6, 5.7 | A row of this book whose message failed A1 with kind unknown reference or other locate is unpaired for a reference that has no row with its key at that point: it is not compared with that reference and alignment goes on; unpaired rows are counted and allowed, and one that disagrees with the reference that has a row is R1 | martinobdl/ITCH at 2c3ab03 writes a row for such a message only if its pool for the symbol holds the order (src/BookConstructor.cpp, lines 61 to 71 and 98 to 101); MeatPy's `ITCH50Writer` keeps it only while its reference is in the writer's set (meatpy/itch50/itch50_writer.py, lines 171 to 188, in the 0.5.0 wheel); on the file of `tools/synth_a1.py`, martinobdl/ITCH wrote no row for 6 such messages and MeatPy none for 4; `tools/compare.py` stopped at the first of them before the change; after it, A1SYM was met, and OTHER, whose order a message of A1SYM named, stopped at the row martinobdl/ITCH wrote for that message; the development file has 0 A1 failures |
| 2026-12-03 | 4.3, 4.5 | K3 reads each reference's last row before the message; a failure on a crossed or locked book of a symbol whose comparison was not run or stopped at an alignment mismatch, or that no reference row precedes, is K4, as `tools/compare.py` has counted it since M3; 4.5 also reports orders added with 0 shares, which `itchbook check` already counts | `classify_r_a` and `compare_symbol` in tools/compare.py at efeb67f, and two tests added to tools/test_tools.py in this commit that show it |
| 2026-12-03 | 8 | A mechanism's evidence comes from the development file, as section 5.6 says; any other change may rest on the development file or on synthetic tests | This section's first bullet had allowed evidence from the development file or from synthetic tests for every change, while section 5.6 writes the list of mechanisms from the development file; no mechanism had been entered, and the Unpaired class of 2026-12-03 is a class, whose synthetic evidence the rule still allows |
| 2026-12-03 | 4.5, 5.5 | 4.5 reports orders added with 0 shares as one total, whatever message added them; in 5.5, whether MeatPy writes a row for a message depends on the set of `ITCH50Writer` alone | Brought in line with the code before the freeze: `itchbook check` counts these orders in one total, `zero_share_orders` (include/itchbook/handler.hpp, `insert_order`; src/check.cpp); `tools/meatpy_dump.py` writes a row for every book message of the symbol's locate that `ITCH50Writer` kept in the intermediate file, whatever MeatPy's processor holds (`process_symbol`) |
| 2026-12-03 | 6.6 | The WSL check also requires WSL to have been up for at least 300 s, and fails a Windows check written after it | Brought in line with the code before the freeze: `scripts/precheck.sh` fails below 300 s of `/proc/uptime` and on a Windows time later than its own; in `bench-results/dev-slot-1/precheck.txt` the load average was read about 1 s after WSL started, so it covered no full minute, and the first warm-up run found the other vCPUs busy for 16.4% of its wall time |

---

# Version 2

Version 2, written on 2026-12-04 before either file of 2020-01-30 was decompressed or decoded, except for the deviation of section 1.3. It fixes what the results on those two files are judged by and how they are measured. It is frozen by the annotated tag `protocol-v2` (section 1.3); until that tag exists it may change, and each change to a criterion is entered in section 8.

In this part, "section N" is a section of version 2 and "version 1 section N" a section of version 1 above. Where version 2 imports a section of version 1, it names it by number and says "applies unchanged": that text then applies word for word, read as section 1.1 says. Everything else that version 2 uses is defined here.

Terms:

- **Frame**: one record of a file: a two-byte big-endian length, then that many bytes, the **payload** (BinaryFILE 1.00). A **message** is the payload of a frame whose length is not zero; a frame of length zero is the **end frame**.
- **Held-out files**: `01302020.NASDAQ_ITCH50.gz` (The Nasdaq Stock Market, 2020-01-30, 5,597,158,940 bytes), the **held-out main file**, and `20200130.BX_ITCH_50.gz` (Nasdaq BX, 2020-01-30, 721,906,618 bytes), the **held-out BX file**, both from Nasdaq's sample directory at https://emi.nasdaq.com/ITCH/. Their SHA-256 and the SHA-256 of their first MiB are in DATA.md.
- **Development files**: the two files of 2019-12-30, `20191230.BX_ITCH_50.gz` and `12302019.NASDAQ_ITCH50.gz`. The second was version 1's final file; version 1's results on it stand as published, and from version 2 on it is development data.
- **This book**: the book that `itchl3` builds. The program was named `itchbook` at the tag `protocol-freeze` (DECISIONS.md D023).
- **Correctness run**: the run of `itchl3 check` on a file that counts (section 1.6). It gives the file's message count, its peak of live orders, its state digests and its symbol ranking, which later runs use.
- **The laptop**: the machine of section 6.1. **The container**: the machine of section 10.
- **Slot**: one call of `scripts/bench_slot.sh v2` on one file and one machine. Its preconditions are checked once, at its start; it **starts** when its first run starts.

## 1. Freeze, runs and changes

### 1.1 How version 1's text is read

In every section of version 1 that version 2 imports: "the final file" is the held-out file at hand; "the freeze" is the tag `protocol-v2`, and "after the freeze" means from a commit that descends from it; `itchbook` is `itchl3`; a reference to version 1 section 1.3 to 1.7 is a reference to section 1.3 to 1.7 here; "the development file" is either development file. Each held-out file gets its own statuses, and neither file's result stands for the other's.

### 1.2 What the tag fixes

The frozen set is:

- version 2 of this document, sections 1 to 10, and the sections of version 1 it imports;
- SPEC.md section 4 (message types and lengths, used by C1) and section 7 (book rules, which define a live order);
- the tagged tree's `src/`, `include/`, `tools/`, `scripts/` and CMake files (`CMakeLists.txt`, `CMakePresets.json`, `cmake/`), with the pinned versions of every dependency and of the two reference implementations of section 5.

Outside it: the rest of SPEC.md, DATA.md, README.md, BENCHMARKS.md, DECISIONS.md, TASKS.md and `bench-results/`.

### 1.3 How it is frozen

- An annotated tag `protocol-v2` is made on a commit of `main` that contains the frozen set, and is pushed to the public repository before either held-out file is decompressed or decoded. Right after the push, the output of `git ls-remote origin refs/tags/protocol-v2` and the time from `date -u` are written to `bench-results/held-out/tag.txt`, which is committed before the first run on a held-out file.
- Before the tag, a held-out file is only downloaded whole and hashed: its MD5, its SHA-256 and the SHA-256 of its first MiB, which read only its compressed bytes. `itchl3 check`, `itchl3 inflate` and `itchl3 bench` may be run on it, and on a copy of it under another name, to show that the guard refuses them. No copy shorter than 1 MiB or not starting at the file's first byte is made: the guard does not recognise one.
- Published results of other projects on a held-out file are not read before the tag. Those read are listed here with the date: the README of bbalouki/itchcpp reports a parsing throughput measured on a slice of about 300 MB of `01302020.NASDAQ_ITCH50`, loaded into memory (read on 2026-12-04, before section 9 was written). It gives no book state and no count of the file's messages.
- Deviation, 2026-12-04. At 18:07:37Z a test of the guard ran `itchl3 check COPY --out REPORT --market Q` from a build without the tag, where COPY was a copy of the first 2,000,000 bytes of the held-out main file under another name and size, and the command's standard error went to a log. The guard did not yet hold that file's first-MiB hash and did not recognise the copy, so `itchl3 check` decompressed and decoded it, stopped with exit status 1 at its cut end and wrote REPORT. The last command of the same test deleted REPORT unread before 18:08:39Z; the log was deleted unread at 18:10:52Z. No run log recorded the run, since the build did not take the copy for a held-out file. The criteria of version 2, the symbol rule of section 5 included, were committed at `f89ae4e` (17:54:01Z) and `aee61d2` (17:54:45Z), before this run; these times are the local committer dates, since neither commit was public then. At 18:08:39Z a build of the uncommitted change that adds the file's first-MiB hash to the guard refused the same copy with exit status 3; the change was committed as `c73d5dc` at 18:10:03Z. `c73d5dc` and the commit that wrote this paragraph changed only the guard's hash, its copy in `tools/meatpy_dump.py`, DATA.md and this paragraph. The held-out main file stays held out.

### 1.4 The guard

- `itchl3` recognises a held-out file by its name, by its size or by the SHA-256 of its first MiB (`kHeldOutFiles` in `include/itchl3/guard.hpp`). It refuses to decompress or decode the file unless it was built from a clean tree whose commit contains the tag `protocol-v2`. At every build, `cmake/BuildInfo.cmake` records the commit, whether the working tree is clean and whether `git merge-base --is-ancestor protocol-v2 HEAD` succeeds, and builds the answers into the binary; a tree without git metadata is recorded as lacking the tag.
- `tools/meatpy_dump.py` and `scripts/martinobdl.sh` make the same check with `git` at run time. The decompressed copy that martinobdl/ITCH reads is written only by `itchl3 inflate`, so it passes the same guard.
- The guard of version 1 section 1.4 on the development main file stays. It needs the tag `protocol-freeze`, which every commit of version 2 contains.
- A run on a held-out file gives no `--market`: the market code comes from the file's name (section 4).

### 1.5 The run log

- Every run of `itchl3`, `tools/meatpy_dump.py` or `scripts/martinobdl.sh` on a held-out file that the guard lets through appends to `bench-results/held-out/runs.jsonl` of the tree it runs from: the commit, the UTC start time and the command line, and at the end the UTC end time, the SHA-256 of every output file and the exit status. The start line is written before the input is decompressed or decoded, so a run that never ends leaves a start line without an end line.
- The log is committed after each run outside a slot, and after each slot as a whole.
- Each slot keeps its own `runs.jsonl` with every attempt of every configuration and its validity.
- `itchl3` still appends each run on the development main file to `bench-results/final/runs.jsonl` of the tree it runs from. In version 2 those lines are kept in the slot's directory as `itchl3-runlog.jsonl`; version 1's committed `bench-results/final/runs.jsonl` stays as written.

### 1.6 Which run counts

- Every run that counts is from a clean build of a commit that descends from the tag `protocol-v2` and whose frozen set equals the tag's, or, after a defect fix (section 1.7), the fix's commit.
- The order on each held-out file: the correctness run; then `itchl3 dump`, `scripts/martinobdl.sh` and `tools/meatpy_dump.py` on the symbols the correctness run ranks; then `tools/compare.py` over their rows; then the slot. The held-out BX file goes first.
- Completeness and R-a: the first complete run of `itchl3 check` on the laptop after the tag. R-b: the first complete run on the laptop of each of `itchl3 dump`, `scripts/martinobdl.sh` and `tools/meatpy_dump.py`, read by `tools/compare.py`. A run is complete when it read the whole file, or stopped at a check that stops the run (C1, C2), and wrote every output it is defined to write; a run that crashed, was stopped from outside or ran out of a capacity is not complete, and is reported.
- Benchmarks: on each file and machine, the first slot started counts, whole or partial. Rounds a partial slot did not run count as invalid, so a configuration has figures in it only if its runs that did take place reach the rule of section 6.5. A later slot runs the whole list. It counts only for the configurations without figures in the first, the first later slot that gives one figures counting for it, marked as from that slot; for every other configuration it is reported beside the first. A slot run after a defect fix is reported beside the slot that counts and never replaces it.
- A later run never replaces the one that counts; it is reported beside it, with its own statuses.

### 1.7 Changes after the tag

- The frozen set changes only to fix a defect: code that does not do what the frozen text states. Each fix is a dated entry in section 8 that names the defect, the frozen text the code broke, and a test on synthetic messages or a development file that fails without the fix and passes with it. A rerun after the fix is reported beside the run that counts, never in its place.
- These are not defects, and are reported as found: a slower figure; a criterion not met; an R2 row that no mechanism explains; an observation the text did not foresee, which goes under the limits of BENCHMARKS.md; an invalid run; a run that stops at a capacity of the code. No capacity changes after the tag; a file that exceeds one has its check "not run", with the capacity named.
- No criterion, exception class, R2 mechanism, threshold, symbol rule, configuration, rounds rule or validity rule is added or changed after the tag.
- If a held-out file was decompressed or decoded before the tag was pushed, or the frozen set changed in any other way, every result on that file is published marked "freeze broken" and no criterion on it is called met. The one exception is the run recorded as a deviation in section 1.3: it does not count as a decompression or decoding of the held-out main file, and that file's results are published with the deviation beside them.

## 2. Statuses

Version 1 section 2 applies unchanged to each held-out file. In short: every check and every criterion has exactly one status, met, not met or not run, and not run is never counted as met. Completeness is met if C1, C2, C3 and C5 are met; if it is not met or not run, R-a and R-b on that file are not run. R-b is met only if every compared symbol is met. The container sets no criterion: its figures are reported, and a configuration without figures is "not run", with the reason.

## 3. Completeness

Version 1 section 3 applies unchanged to each held-out file, checked by `itchl3 check`:

| ID | Check | Criterion |
|---|---|---|
| C1 | Every payload's length equals the length of its type in SPEC.md section 4, and every type is in that table | Must hold; the run stops at the first violation, and C2 to C6 are then not run |
| C2 | zlib-ng reports the CRC-32 and the length field (the uncompressed size modulo 2^32, RFC 1952) of every gzip member as correct, and the decompressed stream ends exactly at the end of a frame, the end frame of C4 included | Must hold |
| C3 | The first message is System Event `O` and the last System Event `C`; each of the events `O`, `S`, `Q`, `M`, `E`, `C` occurs exactly once, in that order. Other System Event codes are counted and reported and do not fail C3 | Must hold |
| C4 | An end frame follows the last message | Reported |
| C5 | Every message with a nonzero stock locate code carries a code announced by an earlier Stock Directory message | Must hold |
| C6 | Timestamps never decrease from one message to the next | Reported, as a count of decreases |

## 4. R-a

Version 1 sections 4.1 (live order, best price of a side, Market Hours, trading, crossed or locked), 4.2 (A1), 4.3 (A2 and its classes K1 to K4), 4.4 (A3) and 4.5 (result) apply unchanged to each held-out file. In short: for each `E`, `C`, `X`, `D` and `U` message, A1 requires that the order it names is live and carries the message's stock locate code, for `E`, `C` and `X` that it has at least the shares the message removes, and for `U` and for each `A` and `F` that the new reference is not live; for each `E` message that passes A1, A2 requires that the order is at the best price of its side, a failure being put in the first of K1 (outside Market Hours), K2 (the symbol not trading), K3 (this book and both references' last rows of R-b crossed or locked) and K4 (anything else, a symbol whose R-b comparison was not run included). R-a is met if A1 has 0 failures and K4 has 0 messages. The market code of Operational Halt messages is `Q` on the held-out main file and `B` on the held-out BX file, taken from the file's name.

## 5. R-b

Version 1 sections 5.1 to 5.7 apply unchanged to each held-out file, with their two reference implementations, versions and commands: martinobdl/ITCH at commit `2c3ab0305ab51788ce3283d176e13d6b2910e62b`, built with its Makefile and GCC 13.3.0 with `-include cstdint` added to its own flags; MeatPy 0.5.0 from PyPI, installed with hashes (DATA.md). In short: after each book message of each compared symbol, the price and total shares of levels 1 to 5 on both sides are compared with each reference by that reference's rule (version 1 section 5.5); a row agrees with both (Agree), has no counterpart in a reference after an A1 failure of kind unknown reference or other locate and agrees with every reference that has one (Unpaired, any number allowed), agrees with one only (R2), or with neither (R1, none allowed); a symbol is met when both references ran to the end, no alignment mismatch occurred, R1 has 0 rows and every R2 row is explained (version 1 section 5.7).

**The symbols**, fixed by this rule before either file is seen, as version 1 section 5.3 fixed them. The symbols considered are those with at least one book message (`A`, `F`, `E`, `C`, `X`, `D`, `U`); there are N of them. They are ranked by their number of book messages, more first, ties broken by the lower stock locate code. The ranks compared are those of 1, 2, 3, 5, 10, 30, 100, 300, 1000 and 3000 that are at most N, and also rank N if N is below 3000 and not already in that list. The correctness run computes the ranking, and the symbols compared are the ones its report names at those ranks; no symbol is added, dropped or replaced.

**R2 mechanisms.** The list of version 1 section 5.6 is empty and stays empty: R-b gave no R2 row on either development file (version 1 section 5.6; BENCHMARKS.md section 5). Every R2 row on a held-out file is therefore unexplained, and its symbol is not met.

## 6. Benchmarks

Version 1 sections 6.3 (modes and figures), 6.4 (timer), 6.5 (rounds and figures), 6.6 (preconditions) and 6.7 (an invalid run) apply unchanged to each held-out file on the laptop, with the changes below. Each change but the `book` mode was made and measured on the development files before the tag (`bench-results/v2-dev/RESULTS.md`); the `book` mode is tested on synthetic messages only.

### 6.1 Machine

The laptop of version 1 section 6.1: Intel Core Ultra 7 256V, 4 performance cores and 4 low-power efficient cores, 8 threads, AVX2 without AVX-512, 12 MB cache, 16 GB LPDDR5X at 8533 MT/s; Windows 11; WSL2 with Ubuntu 24.04, 8 vCPUs and about 11 GiB of memory; GCC 13.3.0. Each slot records the kernel, the compiler, `lscpu`, the flags of `/proc/cpuinfo` and the SHA-256 of the input in its `machine.txt`.

### 6.2 Builds

`portable` (`-O2 -DNDEBUG`) and `native` (`-O3 -march=native -DNDEBUG`), both from the same commit, `-std=c++20`, no LTO, no profile-guided optimisation, zlib-ng linked statically. The choices of version 1 section 6.8 stand: `memcpy` decoding (D005), zlib-ng (D006) and the sorted array (D009).

### 6.3 Modes and figures

The figures are those of version 1 section 6.3: messages per second, the file's messages divided by the time of the timed part, in whole messages per second (`inflate` takes the correctness run's count); times per message in whole nanoseconds, rounded down, as the 50th, 90th, 99th, 99.9th and 99.99th percentiles and the maximum, by type and over all messages (`latency`). Cycles are turned into time at the mean of the run's two calibrated counter rates, rounded down to whole hertz. The changes:

- `handler` and `latency`: the state digest after each System Event is computed outside the timed part, and its time is reported apart, per event (`digest_times`); in `latency` the time of a System Event message no longer includes its digest. The time with the digests added back gives the work that version 1's timed part held.
- The order pool, the order index and the level arena are mapped in memory aligned to 2 MiB, with transparent huge pages asked for (`madvise`); pool and index are written whole when the book is built, before the timed part. The first mebibytes of the level arena are touched before the first message: `--arena-touch 64` on a file whose name holds `NASDAQ_ITCH` and `--arena-touch 8` on one whose name holds `BX_ITCH`, the values of the development slots.
- Every run with a book reports `memory`: the bytes of pool and index, the process's anonymous memory in huge pages once the book is built (`huge_page_bytes`), the minor page faults taken while the messages are read (`loop_minor_faults`) and the bytes of arena touched. These are reported, not judged.
- `book`: the book alone, with no listener, so none of R-a's counters and no invariant check, on the file decompressed into memory before timing; framing, decoding and the book are timed, block by block; the state digests are computed outside the timed part, so a run is checked against the correctness run as `handler` is. Its wall time end to end includes decompressing into memory. It is in no slot of version 2; it serves the comparison of section 9.
- `handler-memory` is in no slot of version 2, and `itchl3` refuses it on a held-out file.

### 6.4 Timer

Version 1 section 6.4 applies unchanged: the time stamp counter, read with `lfence` around the timed region, its rate calibrated against `clock_gettime(CLOCK_MONOTONIC)` over 1 s before and after each run; `constant_tsc` and `nonstop_tsc` required; per-message times in a histogram with 128 buckets per power of two of cycles; the cost of an empty timed region reported and not subtracted.

### 6.5 Configurations, rounds and figures

- On each held-out file, eight configurations: `inflate`, `decode`, `handler` and `latency`, each in the `portable` and the `native` build. `handler` and `latency` run with `--levels sorted`, `--peak` set to the peak of live orders of the file's correctness run, and the arena touch of section 6.3.
- Pinned to vCPU 2 with `taskset -c 2`; one warm-up run of every configuration, not counted, whose validity decides nothing and which is not repeated; then 10 rounds. Round r runs the list once, starting from its configuration number ((r − 1) mod 8) + 1 and wrapping round, with `latency` left out of rounds 6 to 10. The list and the schedule are those `tools/bench_summary.py schedule CHECK_JSON v2` prints, and `scripts/bench_slot.sh v2` runs them.
- Figures per configuration: the median over valid rounds (for an even number, the mean of the two middle values, rounded down), with the minimum and maximum. A valid repeat counts for its round. A configuration gets figures only with at least 8 valid rounds of 10, or 4 of 5 for `latency`; otherwise it is "not run". Two configurations are called different only if their ranges share no value.

### 6.6 Preconditions

Version 1 section 6.6 applies unchanged, once at the start of each slot: `scripts/precheck.sh` in WSL and `scripts/precheck.ps1` on Windows check that WSL has been up for at least 300 s, that WSL's 1-minute load average is below 0.50, that Windows' total CPU use averages below 10.00% over at least 59 one-second samples, that the laptop is on mains power, and that the Windows check was written at most 3 minutes before the WSL check and not after it. A failed check stops the call before any run, and the check is repeated after 5 minutes by calling the script again; after three failures no slot starts on that day's attempt, and every failure is listed in `precheck.txt`.

### 6.7 An invalid run

Version 1 section 6.7 applies unchanged, and also a run whose reported arena touch is not its configuration's. In short: a precondition failed; the other vCPUs were busy, by the user, nice, system, irq and softirq ticks of `/proc/stat` read just before the first calibration and just after the second, for more than 5% of the run's wall time over the same span; the process could run on any vCPU but vCPU 2; the result file shows a build, mode, level structure or arena touch other than its configuration's; its output differs from the correctness run (decompressed bytes, message counts by type, state digests); it counted no cycles; its two calibrations differ by more than 0.1% of the smaller; it crashed or was stopped. An invalid run is kept and listed with its reason, and is repeated at the end of its round, at most twice per configuration in a slot.

### 6.8 No threshold

The benchmarks set no threshold. Every figure is a result on the machine that ran it and is not judged as met or not met.

## 7. What is published

- Every run in `bench-results/held-out/runs.jsonl`, each with its statuses, `bench-results/held-out/tag.txt`, and every slot's `runs.jsonl`.
- For each held-out file, completeness, R-a and R-b as met, not met or not run, from the runs that count (section 1.6), with reruns beside them.
- The figures of every slot, each with its machine.
- What DATA.md allows; no message, price, order reference, book row or decompressed copy.

## 8. Amendments

- Before the tag, any part of the frozen set may change. A change to a criterion, a class, a mechanism, a threshold or a rule of section 10 is entered below with its date and its evidence, from a development file or from synthetic tests.
- After the tag, entries are defect fixes only (section 1.7), and this section's rules are themselves frozen.
- Entries are commits to this file on `main`.

| Date | Section | Change | Evidence |
|---|---|---|---|
| | | | |

None at the time of writing.

## 9. Comparison with other implementations

No other implementation is run for a comparison of speed under version 2. Such a comparison runs only under its own text, `docs/COMPARE.md` version 1, frozen by an annotated tag `compare-v1` that is pushed before its first run; its drivers are committed, and tested on the development files, before that tag. In that text, a program's rate is valid only if the count of messages it reports equals the file's count from the correctness run. This book's part in it is `itchl3 bench --mode book` (section 6.3), built from a commit that descends from `protocol-v2`.

## 10. The Linux container

A second set of figures from a native Linux kernel outside WSL2, and hardware counters if the container gives them. It is not bare metal: the container shares its host with other tenants, and offers no isolated cores, no kernel parameters, and no control of frequency or SMT. It sets no criterion.

### 10.1 The machine

- One Runpod CPU pod, compute-optimised, with 4 vCPUs, 8 GB of memory and a container disk of 30 GB: of type `cpu3c` if Runpod offers it that day, otherwise `cpu5c`. Its type, CPU model and hourly price are recorded.
- It fetches its files from emi.nasdaq.com itself with `scripts/fetch.sh development`, `final`, `held-out-bx` and `held-out-main`, in that order, as the script requires; before `final` it runs `itchl3 check` on the development BX file with `--out $ITCH_DATA/20191230.BX_ITCH_50.check.json`, which `fetch.sh final` reads. A file whose SHA-256 differs from DATA.md's is not used, and its slot is not run.
- It builds this book from a git clone of the commit of section 1.6, so that the guard sees the tags, with the `portable` and `native` presets, and runs `itchl3 check` on each main-market file before its slot. These checks give the peaks the slots use; the correctness runs of section 1.6 stay the laptop's.
- Before the pod is deleted, its `bench-results/` (slot directories, `machine_check` output, its lines of the run logs) is copied to the laptop and committed under `bench-results/container/`; it holds no row-level data. The files and everything else derived from them are deleted with the pod (DATA.md).

### 10.2 What is recorded

- `machine_check.txt`, written once before the first slot by `machine_check`: whether `perf_event_open` opens the cycles and instructions counters for this process.
- Each slot's `machine.txt`, by `scripts/bench_slot.sh`: `uname -srvmo`, GCC's version, the flags of `/proc/cpuinfo`, which must include `constant_tsc` and `nonstop_tsc` (without them `itchl3 bench` refuses and the slot has no figures), the input's SHA-256 and `lscpu`.
- Each slot's `precheck.txt`, by `scripts/precheck_container.sh` at the slot's start: `/proc/uptime`, `/proc/loadavg`, the CPUs, CPU quota and memory limit of the container's control group (`cpuset.cpus.effective`, `cpu.max`, `memory.max`), the process's CPU affinity, the size of `/dev/shm` and the list of processes.

### 10.3 What runs, and the rules that change

- Two slots, first on the development main file, then on the held-out main file, each by `scripts/bench_slot.sh v2` with `PRECHECK=scripts/precheck_container.sh`, `ITCHL3_BUSY_CHECK=0`, `ITCHL3_CPU` set as below and `/dev/null` as WINDOWS_TXT. Sections 1.6, 6.2 to 6.5 and 6.7 apply except as below.
- The CPU: vCPU 2 if the control group's CPUs include it, otherwise the second-lowest CPU number among them, or the only one. A run off it is invalid.
- The preconditions of section 6.6 do not apply: there is no Windows side, and the load average and `/proc/stat` cover the whole shared host. For the same reason the busy check of section 6.7 is not applied; the busy ticks are still recorded. Every other check of section 6.7 applies.
- If `machine_check` finds the cycles and instructions counters open and `perf stat` runs in the container: after both slots, once per main-market file, `perf stat -x, -e cycles,instructions,LLC-load-misses,dTLB-load-misses -- taskset -c CPU itchl3 bench FILE --mode handler --levels sorted --peak P --arena-touch 64 --out RUN.json` from the `native` build, with P from that file's check. The counts cover the whole process, decompression included, and are reported per message of the file, with the command and its output. If `perf` cannot be installed or does not run, this is reported and nothing replaces it.
- Its figures are reported as from a container on a shared host and are not compared with the laptop's.

---

# Version 3

Version 3, written on 2026-12-11 before the file of 2025-11-28 was downloaded. It fixes what the results on that file are judged by and how they are measured. It is frozen by the annotated tag `protocol-v3` (section 1.3); until that tag exists it may change, and each change to a criterion is entered in section 8.

In this part, "section N" is a section of version 3, and "version 1 section N" and "version 2 section N" are sections of the versions above. Where version 3 imports a section, it names it by number and says that it applies, unchanged or with the changes it then lists: that text applies word for word apart from those changes, read as section 1.1 says. Where it says that a section of an earlier version does not apply, or that a rule is "as in" one, nothing is imported: the rule is the one stated here. Everything else that version 3 uses is defined here.

Version 3 differs from version 2 in these things:

- There is one held-out file, and the tag comes before its download (sections 1.3 and 3). The guard therefore knows the file by its name and its size and has no hash of its first MiB; the two reference tools count the tree as clean when nothing but the run log differs from the commit (section 1.4); and "freeze broken" also covers a download before the tag (section 1.7).
- A file may hold all 23 message types (section 3). A file under the name that Nasdaq gives the files of its own market is a main-market file (section 1.1).
- The two references read a copy without the frames of type `O` (section 5.1).
- A new check, I1, requires the paged order index to give the same report as the open one (section 5.4).
- The machines are rented pods in place of the laptop (section 10). At most two pods run the checks (section 1.6), a pod's records leave it as lines of its log (section 10.4), and its benchmark CPU is chosen from its control group (section 10.3).
- The timing is on three pods. Two configurations with the paged index are added, sized by `--peak-pages` (section 6.4). `latency` runs in all 10 rounds, where version 2 ran it in 5, and the order within a round comes from a seed (section 6.5). No precondition gates a slot, no busy check is applied, and a run is invalid if its control group was throttled during it (sections 6.6 and 6.7). The two indexes are compared by an exact paired signed-rank test on each pod, and a difference is shown only on all three (section 6.8). Three predictions are registered (section 6.9).

Terms:

- **Frame**: one record of a file: a two-byte big-endian length, then that many bytes, the **payload** (BinaryFILE 1.00). A **message** is the payload of a frame whose length is not zero; a frame of length zero is an **end frame**.
- **Held-out file**: `S112825-v50.txt.gz` (The Nasdaq Stock Market, 2025-11-28, 4,735,308,661 bytes), from Nasdaq's sample directory at https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/. The directory lists a file `S112825-v50.txt.done` of 66 bytes beside it and no `.md5sum`. The name and the two sizes are all that was read from the directory when this is written; what had been read elsewhere about that day is listed in section 1.3. Nasdaq closed early on 2025-11-28, at 1:00 p.m. Eastern Time (Equity Trader Alert 2025-92), so the file is a half day; the criteria take the session from the file's own System Event messages and assume no time of day.
- **Development files**: the two files of 2019-12-30 and the two of 2020-01-30. The files of 2020-01-30 were version 2's held-out files; version 2's results on them stand as published, and from version 3 on they are development data.
- **This book**: the book that `itchl3` builds. **Open index** and **paged index**: its two order indexes, `OrderIndex` and `PagedOrderIndex`, chosen per run with `--index open|paged`; `open` is the default (DECISIONS.md D026).
- **Correctness run**: the run of `itchl3 check` on the held-out file that counts (section 1.6), with the open index. It gives the file's message count, its peak of live orders, its state digests and its symbol ranking, which later runs use.
- **Report**: the JSON file that a run of `itchl3 check` writes. It holds the file's name as the run was given it, its sizes, the message counts by type and by symbol, the checks C1 to C6, the counts of A1 to A3 and of K1 and K2 with the `E` messages left for K3 or K4, the peak of live orders, the state digests and the ranking. It names no commit, machine or time. A **state digest** is a 64-bit value folded from the state of all books; the report lists one after each System Event (SPEC.md section 5).
- **Pod**: a rented container of section 10. **Pod H** runs the checks of sections 3 to 5; the three **timing pods** run the slots of section 6. No run of version 3 is on the laptop. The jobs of `container/run_v3.sh` are `h` (pod H), `w2` (a timing pod) and, before the tag, `p1` and `w1` (section 10.5). `cpu3c` and `cpu5c` are Runpod's names for two types of compute-optimised CPU pod.
- A letter in code type names a message type (`O`, `E`, `C`) unless the text says System Event, as in C3, or market code.
- **Slot**: one call of `scripts/bench_slot.sh v3` on the held-out file on one timing pod. It **starts** when its first run starts.

## 1. Freeze, runs and changes

### 1.1 How the text of versions 1 and 2 is read

In every section of version 1 or 2 that version 3 imports: "the final file", "a held-out file", "each held-out file" and "the held-out file at hand" are the held-out file; "the freeze" is the tag `protocol-v3`, and "after the freeze" means from a commit that descends from it; `itchbook` is `itchl3`; a reference to section 1.3 to 1.7 is a reference to section 1.3 to 1.7 here; "the development file" is any development file; "the laptop" is pod H. A reference to version 1 section 6.5 inside imported text is a reference to section 6.5 here.

What version 1 requires "before the freeze" was done before the tag `protocol-freeze` and is not done again: the check of the prices martinobdl/ITCH prints (version 1 section 5.5; TASKS.md), whose reference is at the same commit now. No amendment of version 1 section 6.4 exists: the timer is the time stamp counter (section 6.3). In the validity rule of version 1 section 6.7, "the correctness run" is, on a timing pod, that pod's own run of `itchl3 check` with the open index (section 10.3).

A file whose name is `S`, six digits and `-v50.txt.gz`, the form under which Nasdaq publishes the files of its own market, is a main-market file: its market code is `Q`, and the rules of version 2 for a file whose name holds `NASDAQ_ITCH` apply to it.

### 1.2 What the tag fixes

The frozen set is:

- version 3 of this document, from its heading to the end of section 10, the terms included, and the sections of versions 1 and 2 it imports;
- SPEC.md section 4 (message types and lengths, used by C1) and section 7 (book rules, which define a live order);
- the tagged tree's `src/`, `include/`, `tests/`, `fuzz/`, `bench/`, `tools/`, `scripts/` and `container/`, its CMake files (`CMakeLists.txt`, `CMakePresets.json`, `cmake/`) and its `.gitignore`, which decides what a clean tree is (section 1.4);
- the versions these pin: the commits that `cmake/Dependencies.cmake` fetches, and the commit and the hashed wheels of the two reference implementations of section 5 (`scripts/references.sh`). The packages a pod installs from Ubuntu's archive are not pinned (section 10.1).

Outside it: the rest of SPEC.md, DATA.md, README.md, BENCHMARKS.md, DECISIONS.md, TASKS.md and `bench-results/`, the code under `bench-results/v3-explain/code/` included, which runs before the tag only. The evidence that sections 5.3 and 6.9 cite is in those files and does not change a rule after the tag.

### 1.3 How it is frozen

- An annotated tag `protocol-v3` is made on a commit of `main` that contains the frozen set, and is pushed to the public repository before the held-out file is downloaded. Right after the push, the output of `git ls-remote origin refs/tags/protocol-v3` and the time from `date -u` are written to `bench-results/held-out-v3/tag.txt`, which is committed before the download. Each pod's record of its download states the UTC time of its request (section 3). These times are the author's own records, from the clocks of the machines and pods used; the project keeps no independent attestation of when the tag was pushed or the file first requested. The public repository is https://github.com/sHyanorn/itch-l3.
- Before the tag, no request is made for the held-out file or for its `.done` file. `scripts/fetch.sh held-out-v3`, the only thing that downloads them, refuses to run from a tree whose commit does not contain the tag.
- Before the tag, the guard is tested on files made for the test, which hold nothing of the held-out file: a synthetic day under its name, and a sparse file of its size, all zero bytes, under another name (`tests/test_guard.cpp`, `tools/test_tools.py`, `tools/test_scripts.py`).
- Published results of other projects on the held-out file are not read before the tag. Those read are listed here with the date. The README of groovg/itch-book was read on 2026-12-05 and 2026-12-06, before this version was planned; what was noted from it then: on the file of 2025-11-28 its book ends the day with no unresolved order reference and no crossed book; on three symbols, about 2,170,000 rows, its best prices agree with Databento's XNAS.ITCH feed at 99.69% to 99.88%, the day of that comparison not noted; its paged index is 1.8 times as fast as its hash table on bare metal and 1.07 times on a virtual machine, the file not noted (`bench-results/v3-dev/PLAN.md`). No message count, digest or book row of the held-out file was noted. The README is not read again before the tag. The day was chosen for this version on 2026-12-11, after that reading (DECISIONS.md D027).

### 1.4 The guard

- `itchl3` recognises the held-out file by its name or by its size (`kHeldOutV3Files` in `include/itchl3/guard.hpp`). It has no hash of the file's first MiB, since the tag comes before the download. It refuses to decompress or decode the file unless it was built from a clean tree whose commit contains the tag `protocol-v3`. At every build, `cmake/BuildInfo.cmake` records the commit, whether the working tree is clean and whether `git merge-base --is-ancestor protocol-v3 HEAD` succeeds, and builds the answers into the binary; a tree without git metadata is recorded as lacking the tag.
- A copy of the file under another name and of another size would not be recognised. None is made: on a pod the file keeps its name. The decompressed copy of section 5.1 is written only by `itchl3 inflate`, which passes this guard.
- `tools/meatpy_dump.py` and `scripts/martinobdl.sh` make the same check with `git` at run time. By then the runs before them have appended to the run log of section 1.5 in the same tree, and a pod commits nothing between its runs. For these two the tree is therefore clean if nothing but `bench-results/held-out-v3/runs.jsonl` differs from the commit. `itchl3` is built before the first run, from a tree without that file. Both tools are given the held-out file by its name, also when a reference reads the copy of section 5.1, so the guard and the run log act on the held-out file.
- A tree is clean when `git status --porcelain` prints nothing, untracked files included. Git does not list a file that `.gitignore` names, which is why `.gitignore` is in the frozen set.
- The guards of version 1 section 1.4 and version 2 section 1.4 stay. They need the tags `protocol-freeze` and `protocol-v2`, which every commit of version 3 contains.
- A run on the held-out file gives no `--market`: the market code comes from the file's name (section 1.1).

### 1.5 The run log

- Every run of `itchl3`, `tools/meatpy_dump.py` or `scripts/martinobdl.sh` on the held-out file that the guard lets through appends to `bench-results/held-out-v3/runs.jsonl` of the tree it runs from: the commit, the UTC start time and the command line, and at the end the UTC end time, the SHA-256 of every output file and the exit status. The start line is written before the input is decompressed or decoded, so a run that never ends leaves a start line without an end line.
- A pod's lines leave it with its records (section 10.4) and are committed under that pod's directory when the records are taken.
- Each slot keeps its own `runs.jsonl` with every attempt of every configuration and its validity.

### 1.6 Which run counts

- Every run that counts is from a clean build of a commit that descends from the tag `protocol-v3` and whose frozen set equals the tag's. The one exception is a run from the commit of a defect fix, under the conditions of section 1.7. Before a pod is created, `git diff protocol-v3 COMMIT` over the frozen set shows it; no script on the pod checks more than the tag's ancestry.
- The order: on pod H, the correctness run; the run of `itchl3 check` with the paged index (I1, section 5.4); then `itchl3 dump`, `scripts/martinobdl.sh --drop-o` and `tools/meatpy_dump.py --copy` on the symbols the correctness run ranks; then `tools/compare.py` over their rows. After pod H's records are taken, the three timing pods.
- Completeness and R-a: the first complete run of `itchl3 check` with the open index on a pod H after the tag. I1: the first complete run of `itchl3 check` with the paged index on that pod. R-b: the first complete run on a pod H of each of `itchl3 dump`, `scripts/martinobdl.sh` and `tools/meatpy_dump.py`, read by `tools/compare.py`.
- A run is complete when it read the whole file, or stopped at a check that stops the run (C1, C2), wrote every output it is defined to write, and its records were taken from the pod (section 10.4). A run that crashed, was stopped from outside, stopped at a capacity of the code, or whose records were not taken is not complete, and is reported.
- One case is set apart: a reference that fails on one symbol. `scripts/martinobdl.sh` runs martinobdl/ITCH once per symbol and goes on to the next symbol after a failure, and `tools/compare.py` then runs as it would have. A symbol on which a reference failed or wrote no rows is "not run", with the reason (section 5.1; version 1 section 5.7), the other symbols are compared, and R-b follows from the symbols' statuses (section 2). Such a run is complete, and it is no reason for a second pod H.
- A status that has no complete run when the pods H of this section have ended is "not run", with the reason; for a capacity, the capacity is named (section 1.7). This is the "not run" of version 1 section 2. A run that is not complete never gives "met" or "not met".
- A correctness run that stops at C1 or C2 is complete. It ends its pod's job: the report's core, the report's line in the manifest (section 10.4) and the run log leave the pod, no later run is made on the file, and no second pod H is created.
- A correctness run that is complete with completeness not met (C3 or C5) does not end the job. Pod H makes its other runs; I1, R-a and R-b are "not run" by section 2, and what those runs wrote is published marked as from a file that failed completeness. The timing pods still run. Their figures carry the same mark (version 1 section 2), and the two configurations with the paged index are "not run" on them (section 5.4).
- **Pods H: at most two.** A second pod H is created if the first one's job stopped before its last step, other than at C1 or C2 (above), or its records were not taken, and in no other case. Where that holds it is created; this is not a choice. It is never created because of a status. The decision, with its reason and its UTC time, is written to `bench-results/held-out-v3/pods.txt` when the first pod H has stopped and before any timing pod is created. It runs the whole job again, so that every run reads a report made on its own pod, and its records are kept in `bench-results/held-out-v3/h-2/`.
  - If the first pod H gave a complete correctness run, that run stays the correctness run. The second pod's repeats of complete runs are reported beside the ones that count. Its other runs count as the first complete ones only if its report of `itchl3 check` is the same as the correctness run's (section 10.4); if the two reports differ, both are published with what differs, and the statuses that still lack a complete run are "not run".
  - If the first pod H gave no complete correctness run, the second pod's runs are the first complete ones.
  - No third pod H is created. What the second leaves without a complete run is "not run".
- **Timing pods: three places**, numbered 1 to 3. The first three timing pods are created after pod H's records are taken, within one hour of each other, at one commit, with the hard limit and the read window of section 10.1. That commit is the tag's, or, if a defect fix was entered in section 8 after the tag and before the first of them is created, the newest such fix's commit (section 1.7); which one is written to `pods.txt` before the first of them is created, when no timing figure exists. The three pods differ in their number, their seed (section 6.5) and their data centre. A timing pod counts for its place once its slot has started, whole or partial. Rounds a partial slot did not run count as invalid, so a configuration has figures on that pod only if its runs that did take place reach the rule of section 6.5. A pod whose hard limit passes before its job has ended prints no records (section 10.1) and gives its place no figures.
- A timing pod whose job stopped before its slot started (at the packages, the build, the speed step of section 3, the download, the SHA-256 of the file, or its runs of `itchl3 check`) does not count for its place. It is replaced by a pod with its number, its seed and the same settings, at the same commit or, after a defect fix, at the fix's commit (section 1.7), while fewer than two timing pods have been replaced and the limits over all pods (below) allow it; this is not a choice. Stops are taken in the order in which they are seen in the pods' logs, and a replacement's stop counts as any other. The decision is written to `pods.txt`, with the step at which the pod stopped and the UTC time, as soon as the stop is seen in the pod's log and before the pack of any timing pod is read; if a pack had been read by then, the results say so. Once two have been replaced, a timing pod whose job stops before its slot is not replaced, and its place is "not run", with no figures; so at most five timing pods are created. The limit of two was written before any timing figure existed, so it does not follow from one. Every timing pod that stopped before its slot, replaced or not, is listed in the results with the step at which it stopped, and its records, if taken, are kept in `bench-results/held-out-v3/pod-N-stopped/`, or `pod-N-stopped-2/` for a second one of place N.
- **Limits over all pods.** Three limits stand above the rules of this section and of section 10.5 that create a pod, and none of those rules passes them.
  - Replacements: the `w1` pods (section 10.5) and the timing pods that are replaced are counted together. Once two have been replaced, no pod is created as a replacement.
  - The speed step: of the `w1` pods and the timing pods, the first whose job stops at the step `speed` is replaced as its rule says. A second one whose job stops at that step is not replaced.
  - The whole of version 3: at most 12 pods are created, the two of `p1` included, and at most 6.60 US dollars are spent on them, counted as what the platform billed for the pods already deleted plus, for every other pod, its hourly price over its hard limit. A pod that would be the thirteenth, or that could carry the sum past that amount, is not created.
  - Where a limit stops a pod, none is created in its place: a timing pod's place is "not run", a `w1` pod's place has no figures, a second pod H is not created and what the first left without a complete run is "not run". The results name the limit and the pod it stopped. Before the tag a limit is changed only by an entry in section 8; after the tag it is not changed.
- A pod created beyond these, or a later slot, is reported beside these and replaces none of them. A later run never replaces the one that counts; it is reported beside it, with its own statuses.
- Every pack that a pod prints in its log is read (section 10.4). A pod's records are "not taken" only if it printed no pack, or no pack it printed passes its checks; the results say which.
- Every pod created for the held-out file is listed with its identifier, type, data centre, start and end, the step its job reached, and whether its records were taken.

### 1.7 Changes after the tag

- The frozen set changes only to fix a defect: code that does not do what the frozen text states. Each fix is a dated entry in section 8 that names the defect, the frozen text the code broke, and a test on synthetic messages or a development file that fails without the fix and passes with it. A rerun after the fix is reported beside the run that counts, never in its place.
- A run from a fix's commit counts only where no run of its kind counts yet, because the run that showed the defect was not complete (section 1.6). It runs on a pod that section 1.6 allows: the second pod H, a replacement timing pod, or the first three timing pods where the fix was entered before the first of them was created. A fix adds no pod to those limits. Its results are published marked "after fix", with the date of the entry, beside everything the incomplete run left.
- These are not defects, and are reported as found: a slower figure; a criterion not met; a prediction of section 6.9 not held; an R2 row that no mechanism explains; an observation the text did not foresee, which goes under the limits of BENCHMARKS.md; an invalid run; a run that stops at a capacity of the code; a pod that ends early. No capacity changes after the tag; a file that exceeds one has its check "not run", with the capacity named.
- No criterion, exception class, R2 mechanism, threshold, symbol rule, configuration, rounds rule, validity rule, comparison rule or prediction is added or changed after the tag.
- If the held-out file was downloaded, decompressed or decoded before the tag was pushed, or the frozen set changed in any other way, every result on the file is published marked "freeze broken", no criterion on it is called met and no prediction is called held.

## 2. Statuses

Version 1 section 2 applies unchanged to the held-out file. In short: every check and every criterion has exactly one status, met, not met or not run, and not run is never counted as met. Completeness is met if C1, C2, C3 and C5 are met; if it is not met or not run, R-a, R-b and I1 are not run. R-b is not met if any compared symbol is not met; otherwise it is not run if any is not run, or if the correctness run ranks no symbol; it is met only if every compared symbol is met. The benchmarks set no criterion: their figures are reported, and a configuration without figures is "not run", with the reason. The predictions of section 6.9 are not criteria: each is "held" or "not held", and the results say what a "not held" comes from (section 7). A status is a statement about this one file, and R-b about the compared symbols of it; none is a statement about other days, about the symbols not compared or about absolute speed.

## 3. Integrity and completeness

**Integrity**, by `scripts/fetch.sh held-out-v3`, before any run:

- A pod makes each request once, and no redirect is followed. The `.done` file is requested first, with at most 4 KiB accepted. An answer of 200 is kept; an answer of 404 is recorded and the script goes on without a `.done` file, as it does for the `.md5sum` name; any other answer stops the script, and so does a request that curl ended with an error, whatever its status. After an answer of 200 or 404, and before anything is compared with the file, the record of the request is written to `S112825-v50.txt.done.fetch.txt`: the UTC time of the request, the HTTP status and, with 200, the file's size, its SHA-256, its text on one line and the digests it states. After any other answer no such record is written, and the status is in `S112825-v50.txt.gz.fetch-failed.txt` (below). The record leaves the pod with the other records (section 10.2); the `.done` file itself stays on the pod. The name `S112825-v50.txt.gz.md5sum` is then requested, as for the earlier files: an answer of 200 must state the MD5 computed from the download, an answer of 404 is recorded, and any other answer stops the script.
- The data file is fetched whole over one HTTPS request, with no range request and no retry. Its size must be 4,735,308,661 bytes.
- **The speed step.** Before these requests, `scripts/fetch.sh speed` makes one request of its own, for the first 32 MiB of the development file `20191230.BX_ITCH_50.gz` (a range request) and for 30 s at most. None of its bytes is kept, and it asks for nothing of the held-out day. `speed.fetch.txt` records the bytes that came, the seconds they took and their quotient in whole bytes per second. The seconds left run from the step's start to the pod's hard limit, less what pod H and a timing pod keep for later: the longest time their steps after the download take by the records of section 10.1, 2,502 s on pod H and 12,270 s on a timing pod, and the read window of 3,600 s. If the job's files (4,735,308,661 bytes on pod H and on a timing pod) would not arrive at that rate within the seconds left, less the request's own seconds rounded up, or if no rate was measured, nothing is downloaded: neither the `.done` file nor the data file is requested, the job ends at the step `speed`, and the pod is listed with that step. A rate is measured only from a request that ended whole, with at least the 32 MiB (a server that ignores the range sends the whole file), or at its 30 s; the request of a connection that broke, an answer other than 200 or 206, an answer that ended with fewer bytes than were asked for, and less than one byte per second measure none, and the record says which. A job on pod H or on a timing pod whose download goes at least at the measured rate therefore ends a whole read window before its hard limit, as far as the records of section 10.1 bound its later steps. The rule was written on 2026-12-12, after two downloads from this host on pods: 4,636,480,714 bytes in 190 s, with their hashes, in the data centre US-MD-1 on 2026-12-05 (`bench-results/compare/pod/pod.log`), and 390,561,039 bytes in 3,869 s in EU-RO-1 on 2026-12-12 (job `p1`, section 10.5). These are the only two observations, and the cause of the difference is not known. What is kept for later was added on 2026-12-13 (section 8); the jobs of section 10.5 ran before it and kept nothing.
- A digest that the `.done` file states is a longest run of hexadecimal digits in it that is exactly 32 or exactly 64 digits long. Each is compared with the MD5 and the SHA-256 of the download and, if it is neither, with the MD5 and the SHA-256 of the download's decompressed stream: the `.done` file carries the name of the `.txt`, not of the `.gz`, so its digest may be the stream's. The stream is hashed only then, and the record states its two digests. The record gives each stated digest a line of its own that says which of the four it equals, or that it equals none of them. A digest that equals none of the four differs: if gzip decompresses the download whole (`gzip -dc` ends with status 0, having checked the CRC-32 and the length of every member), the record says `done: differs` and the download is kept; if not, the download is deleted and the script stops. Otherwise the record says `done: match (decompressed stream)` if a digest equals one of the stream's, and `done: match` if each equals one of the download's. A `.done` file with no such run states no digest, and that is recorded. With an answer of 404 there is no `.done` file to compare: the record says `done: not available (HTTP 404)`, and the download is checked by its size and by the `.md5sum` file if the host has one.
- What the `.done` files of this directory hold is still not known, and the held-out day's is not requested before the tag. On 2026-12-12 job `p1` requested the `.done` files of three other days once each, `S120825-v50.txt.done`, `S121125-v50.txt.done` and `S071321-v50.txt.done`, and each was answered with HTTP 404 (`bench-results/v3-pipeline/fetch/`). Whether the directory lists a `.done` file for those days was not read; for the held-out day it lists one of 66 bytes (section 2). The two items above were therefore widened, with entries in section 8: on 2026-12-12 an answer of 404 no longer stops the script and a digest of the decompressed stream is accepted; on 2026-12-13 a digest that equals none of the four no longer deletes a download that gzip decompresses whole, since a second pod H reads the same `.done` file and would stop as the first did. **Format of the `.done` files: not read; the three that were requested were answered 404.**
- A download that fails the size or the MD5 of the `.md5sum` file, or that has a digest of none of the four and does not decompress whole, is deleted, and nothing is run on it. A failed attempt ends the pod's job, and the pod is listed with the step at which it stopped. Whenever the script stops after its first request, `S112825-v50.txt.gz.fetch-failed.txt` states where it stopped and what was known by then, and leaves the pod with the other records. While no download has passed, every check on the file is "not run".
- The MD5, the SHA-256 and the SHA-256 of the first MiB of the download that passed on pod H are recorded in DATA.md. Each timing pod fetches the file itself and uses it only if its SHA-256 is the one pod H recorded.

**Completeness.** Version 1 section 3 applies unchanged to the held-out file, checked by `itchl3 check`, with C1 against the 23 types of SPEC.md section 4 (DECISIONS.md D025):

| ID | Check | Criterion |
|---|---|---|
| C1 | Every payload's length equals the length of its type in SPEC.md section 4, and every type is in that table | Must hold; the run stops at the first violation, and C2 to C6 are then not run |
| C2 | zlib-ng reports the CRC-32 and the length field (the uncompressed size modulo 2^32, RFC 1952) of every gzip member as correct, and the decompressed stream ends exactly at the end of a frame, the end frame of C4 included | Must hold |
| C3 | The first message is System Event `O` and the last System Event `C`; each of the events `O`, `S`, `Q`, `M`, `E`, `C` occurs exactly once, in that order. Other System Event codes are counted and reported and do not fail C3 | Must hold |
| C4 | An end frame follows the last message | Reported |
| C5 | Every message with a nonzero stock locate code carries a code announced by an earlier Stock Directory message | Must hold |
| C6 | Timestamps never decrease from one message to the next | Reported, as a count of decreases |

## 4. R-a

Version 2 section 4 applies unchanged to the held-out file, and with it version 1 sections 4.1 to 4.5. In short: for each `E`, `C`, `X`, `D` and `U` message, A1 requires that the order it names is live and carries the message's stock locate code, for `E`, `C` and `X` that it has at least the shares the message removes, and for `U` and for each `A` and `F` that the new reference is not live; for each `E` message that passes A1, A2 requires that the order is at the best price of its side, a failure being put in the first of K1 (outside Market Hours), K2 (the symbol not trading), K3 (this book and both references' last rows of R-b crossed or locked) and K4 (anything else, a symbol whose R-b comparison was not run included). R-a is met if A1 has 0 failures and K4 has 0 messages. The market code of Operational Halt messages is `Q`, from the file's name (section 1.1). A message of type `O` names no order and changes no book, so it enters neither A1 nor A2.

## 5. R-b and I1

Version 2 section 5 applies to the held-out file, with its two reference implementations and their versions, and with one change, that of section 5.1: each reference reads the copy without `O` in place of the file, so `tools/meatpy_dump.py` reads no `.gz`. In short: after each book message of each compared symbol, the price and total shares of levels 1 to 5 on both sides are compared with each reference by that reference's rule (version 1 section 5.5); a row agrees with both (Agree), has no counterpart in a reference after an A1 failure of kind unknown reference or other locate and agrees with every reference that has one (Unpaired, any number allowed), agrees with one only (R2), or with neither (R1, none allowed); a symbol is met when both references ran to the end, no alignment mismatch occurred, R1 has 0 rows and every R2 row is explained.

### 5.1 The copy without `O`

Both references stop at a frame of type `O`, which neither knows (DECISIONS.md D028). They therefore read a copy of the decompressed file without those frames, and this book reads the file itself:

- `scripts/martinobdl.sh --drop-o` has `itchl3 inflate FILE --out COPY --drop O` write the copy and print the count of frames it read and the count it left out; martinobdl/ITCH reads the copy, and `tools/meatpy_dump.py FILE --copy COPY` has MeatPy read the same one.
- `tools/compare.py --drop-report` requires four things of the counts: the frames `inflate` read are the correctness run's messages plus its end frames, so the copy was written from the file the correctness run read; the frames left out are as many as the correctness run counts of type `O`; MeatPy's reader counted the correctness run's messages less the frames left out; and martinobdl/ITCH did so in each symbol's run. The count martinobdl/ITCH prints is one more than the messages it read, for the read that ends its loop, with an end frame in the copy or without one.
- If one of the first three fails, or `inflate` wrote no count, every symbol is "not run", with the reason. If the fourth fails for a symbol, that symbol is "not run", with the reason.
- The frames left out are reported as a count. Type `O` changes no book (section 4), so the rows of the three implementations are compared as in version 2.
- No development file holds a frame of type `O` or an end frame. The rule is tested before the tag on synthetic days with both, with and without an end frame, read by the two references themselves (`tools/test_drop_o.py`).

### 5.2 The symbols

The rule of version 2 section 5 applies unchanged, fixed before the file is seen. The symbols considered are those with at least one book message (`A`, `F`, `E`, `C`, `X`, `D`, `U`); there are N of them. They are ranked by their number of book messages, more first, ties broken by the lower stock locate code. The ranks compared are those of 1, 2, 3, 5, 10, 30, 100, 300, 1000 and 3000 that are at most N, and also rank N if N is below 3000 and not already in that list. The correctness run computes the ranking, and the symbols compared are the ones its report names at those ranks; no symbol is added, dropped or replaced.

### 5.3 R2 mechanisms

The list of version 1 section 5.6 is empty and stays empty: R-b gave no R2 row on any of the four development files (BENCHMARKS.md). Every R2 row on the held-out file is therefore unexplained, and its symbol is not met.

### 5.4 I1, the two indexes agree

After the correctness run, `itchl3 check FILE --index paged --index-pages 1048576` runs on the same pod. `tools/bench_summary.py i1` compares its report with the correctness run's.

- I1 is met if the two reports are equal in every field but two, the index's name and the paged index's peak of pages (`r_a.index` and `r_a.peak_index_pages`). The fields that must be equal include the counts by type and by symbol, C1 to C6, the counts of A1 to A3 and of K1 and K2 with the `E` messages left for K3 or K4, the peak of live orders, the state digests and the ranking. K3 and K4 are classed after R-b (section 4) and are in neither report, so they are no part of I1.
- I1 is not met if anything else differs. What differs is listed.
- I1 is not run if completeness is not met, if the run with the paged index is not complete (section 1.6), or if it stops at a capacity: an order reference of 2^32 or more, or more than 1,048,576 pages of 512 references in use at once (2 GiB at 4 bytes a reference). The capacity is named.
- On a timing pod the same comparison is made between that pod's two reports before its slot, with completeness read from the pod's own report. The two configurations with the paged index run there only if it is met; if it is not met or not run, they are "not run" on that pod.

## 6. Benchmarks

The figures are those of version 2, measured on three pods instead of one laptop. Each change from version 2 was tested before the tag on synthetic messages, and the slot as a whole on a synthetic day; the paged index was measured on the development files in `bench-results/v3-dev/` and `bench-results/v3-explain/`.

### 6.1 Machines

The three timing pods of section 10.1. Each is a container on a host shared with other tenants: it offers no isolated cores, no kernel parameters, and no control of frequency or SMT. Figures are reported per pod and marked as from such a container. They are not compared with the laptop's figures of versions 1 and 2, and no figure is compared from one pod to another. Section 6.8 combines the three pods' verdicts, not their figures.

### 6.2 Builds

Version 2 section 6.2 applies unchanged: `portable` and `native`, both from the same commit.

### 6.3 Modes, figures and timer

Version 2 sections 6.3 and 6.4 apply unchanged, read as section 1.1 says: the level arena's first 64 MiB are touched before the first message. `book` and `handler-memory` are in no slot of version 3, and `itchl3` refuses `handler-memory` on the held-out file. The timer is the time stamp counter, as in version 1 section 6.4, with no amendment: on a pod whose CPU lacks `constant_tsc` or `nonstop_tsc`, `itchl3 bench` refuses to run, and every configuration is "not run" there.

### 6.4 Configurations

Ten. Eight are `inflate`, `decode`, `handler` and `latency`, each in the `portable` and the `native` build, as in version 2: `inflate-portable`, `decode-portable`, `handler-portable`, `latency-portable`, `inflate-native`, `decode-native`, `handler-native` and `latency-native`. Two are `handler-native-paged` and `latency-native-paged`, which are `handler` and `latency` of the `native` build with `--index paged --peak-pages P`, P being the peak of pages that the pod's run with the paged index reported. Every `handler` and `latency` configuration runs with `--levels sorted`, `--peak` set to the peak of live orders of the pod's own run of `itchl3 check`, and the arena touch of section 6.3. A configuration without `paged` in its name runs with the open index.

### 6.5 Rounds, order and figures

- Pinned to one CPU with `taskset`, chosen as section 10.3 says. One warm-up run of every configuration, not counted, whose validity decides nothing and which is not repeated; then 10 rounds, each of which runs every configuration once, `latency` included.
- Within round r, from 1 to 10, the configurations run in ascending order of the SHA-256, written as 64 lower-case hexadecimal digits and compared as text, of the ASCII text "SEED:r:NAME", where SEED and r are written in decimal without padding and NAME is the configuration's name. The warm-up runs in the order of section 6.4. The seeds are 41, 42 and 43, for the timing pods numbered 1, 2 and 3; a pod's number and seed are in its environment (section 10.1), and a replacement takes the number and the seed of the pod it replaces (section 1.6). The schedule is the one `tools/bench_summary.py schedule CHECK_JSON v3` prints, and `scripts/bench_slot.sh v3` runs it.
- Figures per configuration and pod: the median over valid rounds (for an even number, the mean of the two middle values, rounded down), with the minimum and maximum. A valid repeat counts for its round. A configuration gets figures on a pod only with at least 8 valid rounds of 10; otherwise it is "not run" there.
- Outside the comparisons of section 6.8, two configurations of one pod are called different only if their ranges, minimum to maximum, share no value. The rule is applied when the results are written, to four pairs and no other: the `portable` against the `native` build of `inflate`, of `decode` and of `handler` in messages per second, and of `latency` in the p50 over all messages.

### 6.6 What is recorded in place of preconditions

Version 2 section 6.6 does not apply: there is no Windows side, and a container sees the load of its whole host. Nothing gates a slot or a run on load. `scripts/precheck_container.sh` writes the record of version 2 section 10.2 at the slot's start. Beside each run, `scripts/bench_slot.sh` writes the 1-minute load average read just before it and the control group's count of throttled periods (`nr_throttled` of `cpu.stat`) read just before and just after it. The load is reported per configuration and judged nothing.

### 6.7 An invalid run

Version 2 section 6.7 applies with these changes. No precondition exists to fail (section 6.6). The busy check of the other CPUs is not applied, as in version 2 section 10.3; the busy ticks are still recorded. The CPU is the one of section 10.3. A run is also invalid if:

- the result file shows another order index than its configuration's;
- the run has no host record; or the control group's count of throttled periods was read on one side of the run only; or the count read after the run is not the count read before it. A run whose record shows the count on neither side, because the pod's control group shows none, has no such check, and the summary then says so (`throttled_periods_read` false).

An invalid run is kept and listed with its reason, and is repeated at the end of its round, at most twice per configuration in a slot.

### 6.8 The paired comparisons

Three comparisons, each of a configuration with the paged index against the same one with the open index: `handler-native-paged` against `handler-native` in messages per second; `latency-native-paged` against `latency-native` in the p50 over all messages; and the same pair in the p99 over all messages.

- Per pod: the differences, paged minus open, within every round in which both configurations are valid, provided both have figures on that pod; so at least 6 and at most 10 pairs.
- The test is the exact two-sided Wilcoxon signed-rank test of these differences, `signed_rank` in `tools/bench_summary.py`, in whole numbers. Differences of zero are left out, and n differences remain. They are ranked by absolute value, tied values each getting the mean of their ranks. The statistic is the smaller of the two rank sums, of the positive and of the negative differences. p is the share of the 2^n assignments of signs to those ranks whose smaller rank sum is at most the one seen. With fewer than 6 differences left, p cannot be below 0.05.
- The direction is the sign with the larger rank sum, "paged higher" or "paged lower"; with equal sums it is "none". The median difference is published beside it and may have the other sign.
- Over the pods: a difference is **shown** only if the timing pods of all three places (section 1.6) give p < 0.05 and the same direction. Otherwise the result is "no difference shown", and that includes the case in which fewer than three pods have both configurations with figures.
- Each pod's count of pairs, count of differences that are not zero, median difference, p as a fraction and direction are published, whatever the result over the pods.
- `tools/bench_summary.py summary` computes the per-pod part into each slot's `summary.json`. The rule over the pods, the verdicts of section 6.9 and the mark "report differs" of section 10.3 are applied to the three summaries and manifests when the results are written; no script applies them.

### 6.9 Registered predictions

Predictions are made before the tag and judged after the runs as "held" or "not held". They are not criteria: none changes a status of sections 2 to 5.

The three comparisons of section 6.8 are predicted from measurements on the development main file, `12302019.NASDAQ_ITCH50.gz`, which job `w1` makes before the tag on three pods of type `cpu3c` (section 10.5; `bench-results/v3-explain/PLAN.md`, with the results in its `RESULTS.md`). The sources are close to the timed configurations and are not all the same thing:

- the first row is that plan's anchor: `itchl3 bench --mode handler --levels sorted` with the paged against the open index, in messages per second;
- the second and third rows are the p50 and the p99 over all messages of that plan's probe (`probe latency` of experiment X2, built at commit `024fd7b`), `paged` minus `open`. The probe times the same loop as `itchl3 bench --mode latency` and is another program.

On each `w1` pod the differences are tested as in section 6.8, and a difference is shown on `w1` under the same rule over its three pods. On the laptop the same file gave the paged index 31.0% more messages per second in `handler`, a p50 87 ns lower and a p99 56 ns higher (`bench-results/v3-dev/RESULTS.md`).

The table is completed before the tag, with an entry in section 8, by this rule, which is fixed before `w1` runs:

- if `w1` shows a difference in a row, the prediction is its direction, and it is held if section 6.8 shows a difference in that direction;
- if all three `w1` pods have figures for a row and no difference is shown, the prediction is "no difference shown", and it is held if the timing pods of all three places have both configurations with figures and no difference is shown;
- if fewer than three `w1` pods have figures for a row, the prediction stays the laptop's direction below.

The sizes `w1` measured are entered beside the directions for information; no size is predicted. The table was completed on 2026-12-12 (section 8): all three `w1` pods have figures for every row, and the third row's prediction replaces the laptop's direction, "paged higher". The column `w1` gives each pod's median difference, paged minus open, in the order of pods 1, 2 and 3, and its p. A prediction is "not held" for lack of figures when fewer than three places have both configurations with figures. If the timing pods are of type `cpu5c` (section 10.1), `w1` ran on another type, and the results say so beside each prediction.

| Comparison | `w1` | Predicted | Held if |
|---|---|---|---|
| `handler`, messages per second | shown, paged higher: +1,534,896, +4,308,663 and +2,534,069; p = 2/1024 on each pod | paged higher | a difference is shown and paged is higher |
| `latency`, p50 | shown, paged lower: -80, -70 and -70 ns; p = 2/1024 on each pod | paged lower | a difference is shown and paged is lower |
| `latency`, p99 | no difference shown: 0, -30 and -30 ns; p = 10/32, 2/1024 and 74/1024 | no difference shown | the timing pods of all three places have both configurations with figures and no difference is shown |

### 6.10 No threshold

The benchmarks set no threshold. Every figure is a result on the pod that ran it and is not judged as met or not met.

## 7. What is published

- Every run in `bench-results/held-out-v3/runs.jsonl` and in each pod's copy of it, each with its statuses, `bench-results/held-out-v3/tag.txt`, and every slot's `runs.jsonl`.
- Completeness, R-a, R-b and I1 as met, not met or not run, from the runs that count (section 1.6), with reruns beside them.
- The figures of every slot, each with its pod, and the comparisons of section 6.8. For each prediction of section 6.9: held or not held, each pod's p, direction and counts, and for a "not held" whether a difference was shown in the other direction, none was shown, or figures were lacking. The results are published whatever they show; with no timing pod's figures, every prediction is "not held" for lack of figures.
- The list of pods of section 1.6, and for each pod the manifest of its records with their SHA-256 (section 10.4).
- What DATA.md allows; no message, price, order reference, book row or decompressed copy. A list of more than 64 entries in a report leaves a pod as its count (section 10.4).

## 8. Amendments

- Before the tag, any part of the frozen set may change. A change to a criterion, a class, a mechanism, a threshold, a comparison rule, a prediction or a rule of section 10 is entered below with its date and its evidence: a development file, synthetic tests, or the records of the pods of section 10.5.
- After the tag, entries are defect fixes only (section 1.7), and this section's rules are themselves frozen.
- Entries are commits to this file on `main`.

| Date | Section | Change | Evidence |
|---|---|---|---|
| 2026-12-12 | 10.1 | The platform's stop time is not used; a pod is stopped by its own requests and by whoever reads its records. | Both pods of `p1` asked for a stop time at their start and were refused with HTTP 403: `bench-results/v3-pipeline/log-lines.txt` for the second pod; the first pod's line was read in its log and not kept |
| 2026-12-12 | 3, 10.1, 10.5 | The speed step before a pod's downloads; every later pod in North America, pod H alone elsewhere if no data centre there offers its type; a `w1` pod that stops at `speed` is replaced, within the limits over all pods of section 1.6. | The two downloads of section 3: 4,636,480,714 bytes in 190 s in US-MD-1 and 390,561,039 bytes in 3,869 s in EU-RO-1 (`bench-results/compare/pod/pod.log`, `bench-results/v3-pipeline/steps.txt`) |
| 2026-12-12 | 3 | An answer of 404 for the held-out file's `.done` file is recorded and the script goes on, where any answer other than 200 stopped it. A digest that file states may also be the MD5 or the SHA-256 of the decompressed stream. The format of the `.done` files stays unread. | Job `p1`: the `.done` files of three other days, each answered 404 (`bench-results/v3-pipeline/fetch/`); the synthetic tests of `scripts/fetch.sh` in `tools/test_scripts.py` |
| 2026-12-12 | 6.9 | The table is completed by its rule: `handler` paged higher, `latency` p50 paged lower, and `latency` p99 "no difference shown" in place of the laptop's "paged higher". | Job `w1` on three pods: `bench-results/v3-explain/RESULTS.md` and each `pod-N/summary.json` |
| 2026-12-12 | 10.1 | Pod H's fallback to another type is removed: it waits for a data centre that offers `cpu5c`. | None of these kinds: the platform's catalogue, read on 2026-12-12 and not kept here, listed `cpu5c` in EU-RO-1 and EUR-IS-1 only |
| 2026-12-13 | 3 | A stated digest that equals none of the four is recorded as differing (`done: differs`), and the download is kept if gzip decompresses it whole; only a download that gzip does not decompress whole is deleted. The record gives each stated digest a line saying which of the four it equals. | Both pods H read the same `.done` file, whose format is unread (this section's entry of 2026-12-12 on section 3); the synthetic tests of `scripts/fetch.sh` in `tools/test_scripts.py` |
| 2026-12-13 | 3, 10.1 | On pod H and on a timing pod the speed step keeps free the longest time of the job's steps after the download, 2,502 and 12,270 s, and the read window of 3,600 s, and it does not count its own request's seconds as left. It had set the download alone against the time left, so a slow download could pass it and leave less than a whole read window, or end past the hard limit with no records. | The times of section 10.1; the tests of `container/run_v3.sh` in `tools/test_container.py` and of `scripts/fetch.sh speed` in `tools/test_scripts.py` |
| 2026-12-13 | 10.1 | The hard limits and read windows are set from the times of `p1` and `w1` by the rule of section 10.1: 14,400 and 3,600 s for pod H, as planned; 16,367 and 3,600 s for a timing pod, in place of the planned 16,200, which those times exceed. | `steps.txt` and `log-lines.txt` in `bench-results/v3-pipeline/`; `steps.txt` and `runs.jsonl` in each `bench-results/v3-explain/pod-N/` and `bench-results/v3-explain/log-lines.txt`; for the steps `w1` did not run, `bench-results/container/steps.txt` and `dev-main-slot-1/`; the sums are in section 10.1 |
| 2026-12-13 | 10.1 | A second pod H created because the speed step stopped the first is of type `cpu3c` with 8 vCPUs, 16 GB of memory and a container disk of 80 GB, in North America, within the limits over all pods of section 1.6; if no data centre there offers that type, it waits until one does. A first pod H, and a second created for any other reason, keep the rule of `cpu5c`. | The records of the speed step of section 3 on the three `w1` pods: 27,358,431 to 62,621,764 bytes per second in US-MD-1, US-IL-1 and US-GA-2 (`bench-results/v3-explain/pod-N/fetch/speed.fetch.txt`). `p1` downloaded 390,561,039 bytes in 3,869 s in EU-RO-1 (`bench-results/v3-pipeline/steps.txt`), less than a fifth of the 584,751 bytes per second that pod H needs (section 10.1). On 2026-12-12 only EU-RO-1 and EUR-IS-1 offered `cpu5c` (section 10.1), so after a stop at `speed` in EUR-IS-1 the rule of `cpu5c` leaves a second pod H only EU-RO-1. The type and size are the fallback that section 10.1 named until this section's entry of 2026-12-12 on pod H's fallback removed it |
| 2026-12-13 | 10.1 | A second pod H created for a reason other than the speed step follows the rule of a first pod H, and is no longer sent to another data centre than the first. While only EU-RO-1 and EUR-IS-1 offer `cpu5c`, that other data centre was EU-RO-1, where such a pod would be likely to stop at the speed step, and no third pod H exists. | `p1` downloaded 390,561,039 bytes in 3,869 s in EU-RO-1 (`bench-results/v3-pipeline/steps.txt` and `RESULTS.md`), less than a fifth of the 584,751 bytes per second that pod H needs (section 10.1). This section's entry of 2026-12-12 on pod H's fallback records that only EU-RO-1 and EUR-IS-1 offered `cpu5c` |

The three entries that were due before the tag are among these: the format of the `.done` files (section 3), the table of section 6.9, and the hard limits and read windows of section 10.1.

## 9. Comparison with other implementations

No other implementation is run for a comparison of speed under version 3. Version 2 section 9 stands for such a comparison: it runs only under its own text, frozen by its own tag before its first run.

## 10. The pods

### 10.1 The machines

- Every pod is a Runpod CPU pod with Ubuntu 24.04, started from the image `runpod/base:3.1.0-ubuntu2404`, which holds curl; a pod whose image holds none runs no job (`container/pod_start.sh`). Its type, CPU model, data centre, identifier and hourly price are recorded. Every pod created after the second pod of `p1` (section 10.5) is in a data centre in North America, in the United States where one offers the type: the faster of the two downloads of section 3 was in one, and nothing else is known of the difference. Pod H alone may be elsewhere, as the next item says.
- **Pod H**: type `cpu5c` with 4 vCPUs, 8 GB of memory and a container disk of 60 GB, in a data centre in North America if one offers that when the pod is created, otherwise in any data centre that offers it; the speed step of section 3 then decides whether the pod downloads anything, and a pod H it stops is a first pod H whose job stopped (section 1.6). On 2026-12-12 only EU-RO-1 and EUR-IS-1 offered the type; the slower of the two downloads of section 3 was in EU-RO-1, so while only those two offer it, a first pod H is in EUR-IS-1. If no data centre anywhere offers the type, a first pod H waits until one does; it is of no other type. A second pod H created because the speed step stopped the first is of type `cpu3c` with 8 vCPUs, 16 GB of memory and a container disk of 80 GB, in a data centre in North America, in the United States where one offers that type, and another than the first's where one offers it; if no data centre in North America offers that type, this pod H waits until one does, and it is of no other type and in no other place. A second pod H created for any other reason follows the rule of a first. Pod H times nothing, so neither its type nor its data centre decides a figure.
- **Timing pods**: 4 vCPUs, 8 GB of memory and a container disk of 40 GB, each of the first three in a different data centre, all of one type. The type is decided when the first is created: `cpu3c` if three data centres that the first item of this list allows offer it then, otherwise `cpu5c` if three such data centres offer that. If neither is offered in three such data centres, no timing pod is created then. A replacement (section 1.6) has the type of the pod it replaces and may be in any data centre that offers it and that the first item of this list allows.
- Each pod runs one start command, the text of `container/pod_start.sh`, which is the same on every pod. The pod's environment names the work: the repository, the commit, the job of `container/run_v3.sh` (`h` on pod H, `w2` on a timing pod), the pod's number, a timing pod's seed and the SHA-256 that pod H recorded, the hard limit and the read window.
- In order, the pod clones the public repository at that commit, so that the guard sees the tags; installs the packages `container/run_v3.sh` names from Ubuntu's archive, at the versions the archive offers that day, of which GCC 13.3.0 and CMake 3.28.3 are required and the job stops on any other; builds; on pod H installs the two references at their pinned versions; measures the speed of a download and goes on only if the file would arrive in time for the job's later steps and its read window before the hard limit (section 3); fetches the held-out file itself from emi.nasdaq.com (section 3); and runs its job once. A job is never started twice on a pod. Every pod works under `/work`, so a report names the file by the same path on each.
- The file and everything derived from it are deleted with the pod (DATA.md). The pod stops itself when its read window ends or at its hard limit, whichever comes first, and is then deleted. The window never runs past the hard limit.
- **The hard limit**, in seconds from the pod's start: the pod asks to be stopped then whatever it is doing, and asks again every 10 minutes for as long as it still runs. A job that has not ended by the limit prints no pack after it, so its records are not taken (section 1.6). The platform's own stop time (the pod API's `stopAt`) is not used: both pods of `p1` asked for it at their start and were refused with HTTP 403 (section 8). A pod is therefore stopped in two ways only: by its own requests, at the end of its read window or at its hard limit, and by whoever reads its records, who deletes it.
- The values, in seconds, set on 2026-12-13 from the times of `p1` and `w1`, with those of the pod of 2026-12-05 for what they did not run (section 8); both are recorded in each pod's `pod.txt`. A hard limit is at least the longest time those times give for its job plus 3,600 s, so that a job that ends late keeps a whole read window.

| Pod | Hard limit | Read window |
|---|---|---|
| Pod H | 14,400 | 3,600 |
| Timing pod | 16,367 | 3,600 |

- The times are those the pods of `p1` and `w1` recorded, all of type `cpu3c` with 4 vCPUs: the lines of each `steps.txt`, the pods' own log lines (`log-lines.txt`) and the runs of `w1` in each `runs.jsonl`. For what those pods did not run, they are those of the pod of 2026-12-05, of the same type (`bench-results/container/`). Each item is the longest time any of these pods took for it. A time read between two time stamps, which have whole seconds, counts one second more than their difference. A time on the main file is scaled to the held-out file by 4,735,308,661 against 3,524,013,057 bytes, one on the BX file by 4,735,308,661 against 390,561,039, and one on both files by 4,735,308,661 against 3,914,574,096; every result is rounded up, and no other margin is added. Two items do not follow this: the hashes, which no pod timed apart from its download, are the two downloads of `w1` pod 1 with their hashes, the fastest of the three; and the driver's 77 intervals are summed as read, without a second each.
- **Pod H**: 6,273 s without its download, the read window included. Before it, 171 s: from the pod's start to the job 3 s, preflight 1, packages 15, tree 1, the build of `native` with the machine check 144, the references 5 and the speed step 2. After it, 2,502 s: the requests of the `.done` and the `.md5sum` file 74 (one answer of 404 to `p1` took 37 s), the hashes 75 (the two downloads of `w1` pod 1 took 62 s with their hashes), the two runs of `itchl3 check` with I1 182 (135 on the main file) and R-b 2,171 (179 on the BX file). Then the read window, 3,600 s. That leaves 8,127 s of the limit for the download and for whatever the speed step's request takes over its 2 s: at 584,751 bytes per second or more the file arrives in time, the speed step's request having run its 30 s, as it does below 1,118,481 bytes per second. The three `w1` pods measured 27,358,431 to 62,621,764 bytes per second; the rate in EUR-IS-1 is not known.
- **Timing pod**: 16,367 s. Before the download, 323 s: the start 3, preflight 1, packages 15, the scan of processes 2, tree 1, the builds of `portable` and `native` 295 and the machine check 4, both on the pod of 2026-12-05 (`w1` built `native` alone), and the speed step 2. The download, 174 s, at the slowest rate a `w1` pod measured, 27,358,431 bytes per second; a pod that measures less than 27,214,418 bytes per second (more than 174 s for the file) and whose earlier steps took as long stops at the speed step. After it, 12,270 s: the two requests 74, the hashes 75 and the two runs of `itchl3 check` 182, as on pod H, then the slot 11,927 and its driver 12. Then the read window, 3,600 s.
- The slot is one warm-up and 10 rounds over the ten configurations of section 6.4, 806.912 s a round on the main file, so 11 rounds come to 11,927 s on the held-out file. A round counts the longest run on `w1` pod 1, the slowest of the three, of `handler-native` (76.925 s, line 54 of its `runs.jsonl`) for each of `inflate-native`, `decode-native` and `handler-native`, and of `handler-native-paged` (63.728 s, line 55). `w1` ran no `portable` build, no `inflate` or `decode` and no `latency` configuration; for those the slot of the pod of 2026-12-05 on the main file is used (`bench-results/container/dev-main-slot-1/`), whose longest runs took 71.554 s for `handler-portable`, 69.558 s for `handler-native` and 86.156 s for `latency-native`. A `portable` configuration counts as its `native` one times 71.554 / 69.558. `latency-native` counts as `handler-native` times 86.156 / 69.558, 95.281 s, and `latency-native-paged` as `latency-native` times the ratio of the longest runs of the probe with the paged and with the open index on `w1` pod 1 (80.049 s, line 6, and 93.338 s, line 19), 81.715 s. Counting `inflate` and `decode` as `handler` overstates them: on the pod of 2026-12-05 they took at most 26 s a run, `handler` at least 70. The driver took 4 s before the first run there and 5 s between the 78 runs, so 12 s for 110 runs.
- What these times leave out:
  - The held-out file's compression ratio is not known before the tag, and times on the main file are scaled by its compressed size. The files of these records decompress to 2.21 to 2.34 times their size. Each 1% more decompressed bytes per compressed byte than the main file's adds about 121 s to a timing pod's job and 24 s to pod H's; a timing pod that passed the speed step with no second to spare still ends before its hard limit with a ratio up to 29.7% higher, with a shorter read window.
  - R-b is scaled from the BX file by size, and pod H is of type `cpu5c`, which none of these pods was; a second pod H after a stop at the speed step is of type `cpu3c` with 8 vCPUs and 16 GB of memory, where these pods had 4 vCPUs and 8 GB.
  - Repeats of invalid runs (section 6.7, at most two per configuration in a slot) are not counted: none of the 327 runs of `w1` and of the pod of 2026-12-05 was invalid. A slot that needed every repeat would take up to 2,169 s more, and its job would keep a shorter read window, or end after its hard limit with no records taken.
  - When a stated digest is neither of the download's, the stream is decompressed twice to be hashed (section 3); no record times that.
  - The requests of `scripts/fetch.sh` have no time limit of their own: a request that hangs holds its pod until the hard limit, and on pod H that is a first pod H whose job stopped (section 1.6).
  - Every time on a pod is read from its clock, which is not checked. The speed step keeps 3,600 s for the read window whatever the read window in the pod's environment is.
  - After its read window a pod asks to be stopped within one turn of its loop, 60 s, and the printing of a pack (`container/pod_start.sh`): time that is billed and voids nothing. A pack whose printing began before the hard limit may end after it; it is the record of a job that ended before the limit and is read as section 10.4 says.

### 10.2 What is recorded

- `pod.txt`, by `container/run_v3.sh` before anything else: the pod's number and seed, its identifier, its type, price and data centre as its environment gave them, its hard limit and read window, the CPU model, the system and kernel, the control group's CPU list, CPU quota and memory limit where it shows them, its `cpu.stat`, the load average, the setting of transparent huge pages, the affinity, the benchmark CPU and the list it was chosen from, the free disk space and the clone's commit.
- `packages.txt`: the version of each package the script installs. `machine_check.txt`, by `scripts/machine_check.sh`: the build's flags, the compiler and tools, `lscpu`, the counter flags and the clock source, among others, and whether `perf_event_open` opens the cycles and instructions counters for this process.
- `fetch/`: the records of `scripts/fetch.sh` (section 3): of the speed step, of the data file, of the `.done` file, and of a download that stopped.
- `steps.txt`: the UTC start and end of every step of the job, and where it stopped if it did.
- Each slot's `machine.txt`, `precheck.txt` and per-run host records, as section 6.6 and version 2 section 10.2 say.

### 10.3 What each pod runs, and the rules for a container

- Pod H, job `h`: `scripts/fetch.sh speed`; `scripts/fetch.sh held-out-v3`; the correctness run; the run with the paged index and I1; `itchl3 dump`, `scripts/martinobdl.sh --drop-o`, `tools/meatpy_dump.py --copy` and `tools/compare.py --drop-report` on the ranked symbols. The job ends at the correctness run if that run's exit status is not zero (section 1.6). The rows are counted and hashed for the record and deleted with the pod.
- Timing pod, job `w2`: `scripts/fetch.sh speed`; `scripts/fetch.sh held-out-v3`, with the SHA-256 that pod H recorded required; `itchl3 check` with the open index and with `--index paged --index-pages 1048576`, and their comparison (section 5.4); one slot by `scripts/bench_slot.sh v3` with `PRECHECK=scripts/precheck_container.sh`, `ITCHL3_BUSY_CHECK=0`, and `ITCHL3_SEED` and `ITCHL3_CPU` set as sections 6.5 and 10.3 say. These runs of `itchl3 check` give the peaks the slot uses and the outputs its runs are checked against; the correctness run stays pod H's.
- A timing pod's report with the open index must equal the correctness run's byte for byte, which is checked by the SHA-256 of the two reports. A report names no commit, machine or time, and every pod reads the file at the same path (section 10.1), so the same build on the same file writes the same bytes. If it differs, that pod's figures are published marked "report differs" and take no part in section 6.8.
- The CPU: the control group's CPUs are read from `cpuset.cpus.effective` (cgroup v2), else from `cpuset/cpuset.effective_cpus` (cgroup v1), else from the process's affinity. The CPU is number 2 if they include it, otherwise the second-lowest number among them, or the only one. A run off it is invalid.
- No run of a slot reads a hardware performance counter (cycles, instructions) under version 3; the timer of section 6.3 is not one. `machine_check.txt` records only whether the counters open (section 10.2).

### 10.4 How the records leave a pod

A stopped pod keeps neither files nor log, and no file is copied from a pod. Its records leave it as lines of its log while it still runs:

- At the end of its job the pod runs `container/logpack.py pack` over its records. That writes `MANIFEST.txt`, one line per record file with its SHA-256 and size, and packs the files into an xz-compressed tar. The pack `full` leaves out every file larger than 1 MiB; the pack `core` also leaves out the per-run files of a slot (its `runs/`). A file left out is still in the manifest. The records may hold only files named `.txt`, `.json`, `.jsonl`, `.stderr` or `.host`, none starting with the gzip magic number and none holding the value of an environment variable named like a credential; a file that breaks this stops the pack. A file larger than 8 MiB is in no pack and keeps its line in the manifest. The records hold no row and no part of the input file: MeatPy's messages on standard error stay on the pod with the rows. If the job stopped, the last 60 lines of its own output are added as `diagnostic/run-log-tail.txt`; the job prints commands, step lines and the tools' messages there, and the rows go to files that are never packed.
- `container/logpack.py emit` prints each pack in base64 as numbered lines, each with a check of its own, between a first line that states the pack's size, SHA-256 and line count and a last line that repeats the SHA-256. The pod then keeps running for a read window and prints the `core` pack again every 15 minutes.
- The records are **taken** when `container/logpack.py unpack` has read every line of one pack from the log, each check and the SHA-256 of the whole agree, and the files are extracted. If only the `core` pack is taken, the per-run files are not published; each is still in the manifest with its SHA-256, the slot's `runs.jsonl` holds every run's validity, and `summary.json` holds every configuration's figures or its "not run", and for each configuration with figures the figures of every valid round, the three of section 6.8 among them. Records are committed only from a pack taken this way, under `bench-results/held-out-v3/` (pod H; `h-2/` below it for a second one) or `bench-results/held-out-v3/pod-N/` (the timing pod that counts for place N; `pod-N-stopped/` for one that was replaced).
- A report of `itchl3 check` is larger than 1 MiB on each of the four development files, and such a report is in neither pack. Its record is its line in the manifest, with the SHA-256 of the whole report, and `check.core.json`, the same report with every list of more than 64 entries replaced by its count. Statuses and counts are read from the core report. Two whole reports are the same when their SHA-256 in the manifests are the same.
- Every pack a pod printed is tried (section 1.6). If none of a pod's packs is taken before it stops, its runs are not complete.

### 10.5 The pods before the tag

Two jobs of `container/run_v3.sh` run before the tag, on development files only, and the guard keeps the held-out file from both:

- `p1`, one pod: the pipeline of pod H on `20191230.BX_ITCH_50.gz`, whose results are known (29,156,757 messages, 2,029,579 rows of R-b), with the references reading the copy that `--drop O` writes. It shows that the packages, the references, the log pack and the count rule of section 5.1 work on a pod; that file holds no frame of type `O` and no end frame, so the copy leaves nothing out there, and those two cases rest on the synthetic tests of section 5.1. Its first start showed that a pod may not set the platform's stop time (section 10.1). It also shows how much of a log is read back whole, and it requests the `.done` files of up to three other days of the directory, never the held-out day's, for section 3. It ran on 2026-12-12; records and results in `bench-results/v3-pipeline/`.
- `w1`, three pods of type `cpu3c` in three data centres (section 10.1): the experiments of `bench-results/v3-explain/PLAN.md` on `12302019.NASDAQ_ITCH50.gz`, from which section 6.9 is completed by its rule. Both jobs run the speed step of section 3 before their first download, for the bytes of their own files (390,561,039 for `p1`; that and 3,524,013,057 for `w1`); the second pod of `p1` ran before that step existed. A `w1` pod whose job stopped at the step `speed`, before any download and so before any timing, is replaced by a pod with its number and its seed in another data centre of section 10.1, while fewer than two `w1` pods have been replaced and the limits over all pods of section 1.6 allow it; this is not a choice. Those limits leave one such replacement: a second `w1` pod that stops at `speed` is not replaced. No other `w1` pod is replaced: one whose job stopped elsewhere or whose records were not taken, or one that a limit left without a replacement, gives its place no figures, section 6.9's rule for fewer than three pods applies, and `RESULTS.md` lists every `w1` pod that stopped with the step at which it stopped. The three pods ran on 2026-12-12 and none stopped or was replaced; records in `bench-results/v3-explain/pod-N/`.
- The times both jobs took, with those of the pod of 2026-12-05 for what they did not run, set the hard limits and read windows of section 10.1 (section 8): pod H's as planned, and a timing pod's at 16,367 s in place of the planned 16,200.

# Version 4

Version 4, written on 2026-12-18 before the all-symbol comparison runs on either of its evaluation days. It adds one check, R-c, which compares the book of every symbol with two more implementations after every order message, and fixes how the 23 Order Executed messages that version 3 counted as K4 on 2025-11-28 are read under version 1's K3 rule. It is frozen by the annotated tag `protocol-v4` (section 1.2); until that tag exists it may change, and each change is entered in section 5.

Versions 1 to 3 stay as written: no result, run log or record of theirs changes, and version 4 judges nothing that they judged. In this part, "section N" is a section of version 4; a section of an earlier version is named with its version. Everything that version 4 uses is defined here or named where it is defined.

Terms:

- **Evaluation days**: `12302019.NASDAQ_ITCH50.gz` (The Nasdaq Stock Market, 2019-12-30, version 1's final file) and `S112825-v50.txt.gz` (The Nasdaq Stock Market, 2025-11-28, version 3's held-out file). Both were decoded before, by this book and, on ten symbols each, by R-b's two references. Neither has been read here by the two implementations of R-c, and no comparison of all their symbols exists.
- **Development files**: `20191230.BX_ITCH_50.gz` and `20200130.BX_ITCH_50.gz` (Nasdaq BX). The mechanisms of section 2.6 are written from these two only.
- **Order message**: a message of type `A`, `F`, `E`, `C`, `X`, `D` or `U`.
- **This book**: the book that `itchl3` builds. **R-c's references**: groovg/itch-book and bbalouki/itchcpp (section 2.1). R-b's references, martinobdl/ITCH and MeatPy, take no part in version 4.
- **Row**: what one implementation's driver writes after one order message (section 2.2).
- **Correctness check**: a run of `itchl3 check` on the same file, whose report gives the counts of section 2.3.

## 1. Freeze, runs and changes

### 1.1 What the tag fixes

The frozen set is:

- version 4 of this document, from its heading to its end;
- the tagged tree's `comparison/diff/` (the drivers, the comparator, `run.py`, `k3.py`, `build.sh` and their tests), the lines of `comparison/pins.txt` for groovg and itchcpp, and the commit of fixed-decimal that groovg's `CMakeLists.txt` names at its pinned commit;
- the tagged tree's `src/`, `include/`, `tests/`, `tools/`, `scripts/`, `cmake/`, `CMakeLists.txt`, `CMakePresets.json` and `.gitignore`: the decoder and the book, `itchl3 check`, the study code the list of section 3 comes from, and the guards and run logs of section 1.2.

Outside it: README.md, BENCHMARKS.md, DECISIONS.md, TASKS.md, DATA.md and `bench-results/`.

### 1.2 The tag, the guard and the run logs

- An annotated tag `protocol-v4` is made on a commit of `main` that contains the frozen set, and is pushed to the public repository before any driver of section 2 reads an evaluation day. Right after the push, the output of `git ls-remote origin refs/tags/protocol-v4` and the time from `date -u` are written to `bench-results/v4/tag.txt`, which is committed before that first read.
- The drivers refuse an evaluation day, before any of it is decompressed, unless they were built from a clean tree whose commit contains the tag. The guard checks that commit's history; that the tag was pushed before the first read is shown by `bench-results/v4/tag.txt`. They know the final file by its name, its size or the SHA-256 of its first MiB, and the file of 2025-11-28 by its name or its size (`kEvaluationV4Files` and `enforce_v4_guard` in `include/itchl3/guard.hpp`); `cmake/BuildInfo.cmake` records whether the commit contains the tag. They also apply the guards of versions 1 to 3 as `itchl3` does. `itchl3` itself and `scripts/fetch.sh final` keep version 1's guard for the final file, which has been decoded since version 1: version 4 restricts its own drivers and the fetch of the file of 2025-11-28 (section 1.3).
- Every driver run on an evaluation day appends to `bench-results/v4/runs.jsonl`: a start line before the file is read, and an end line with the exit status and the SHA-256 of each output file (its report, and its export or list of section 3 if it writes one). The rows go through pipes and are no output file. A driver that is killed leaves a start line without an end line. It also appends the same lines to the day's own run log, `bench-results/final/runs.jsonl` or `bench-results/held-out-v3/runs.jsonl`, to which the runs of `itchl3 check` that give the counts of section 2.3 append as before (version 1 section 1.5, version 3 section 1.5). The logs are committed after each run.
- Before the tag the guard is tested on files made for the test: empty files under the two names and sparse files of the two sizes (`tests/test_guard.cpp`), and each driver on empty files under the two names (`comparison/diff/test_plant.py`).

### 1.3 The machines

- Both evaluation days are read in the container of the cloud session that runs version 4's runs, as the development files were; no pod is rented. Version 3 read the file of 2025-11-28 on rented pods for the sake of its timing runs, and version 4 has none. What protects its results, the tag before the fetch, the guard and the run log, holds the same in a container.
- The container fetches each day itself, whole: the final file with `scripts/fetch.sh final`, and the file of 2025-11-28 with `scripts/fetch.sh held-out-v4`, which refuses to run from a tree that lacks the tag `protocol-v4` or is not clean. Version 3's target, `held-out-v3`, also refuses until the tree contains that tag. The file of 2025-11-28 is therefore first requested by version 4 after the tag, from a clean clone that contains it. The SHA-256 that `scripts/fetch.sh` records for each day must be the one DATA.md gives; with any other, nothing of that day is read and R-c on it is not run.
- Nothing of either day passes from the container to another machine; what is committed holds counts, digests and logs only (DATA.md). Each day is deleted after its runs, with every row exported from it.

### 1.4 Which run counts

- On each evaluation day, the first valid run (section 2.3) of the three drivers of section 2.1 after the tag counts, as its `run.json` records it. The planted builds of section 2.4 refuse an evaluation day. An invalid run is reported with its reason. A run that stopped for a cause outside the frozen code, such as a machine that stopped or a disk that filled, is followed by another; an invalid run caused by the frozen code is a defect (section 1.5).
- A later run never replaces the one that counts; it is reported beside it.

### 1.5 Changes after the tag

- The frozen set changes only to fix a defect: code that does not do what the frozen text states. Each fix is a dated entry in section 5 that names the defect, the text the code broke, and a test on synthetic messages or a development file that fails without the fix and passes with it. A run after a fix is reported beside the run it follows, marked "after fix".
- No class, mechanism, validity rule, pass rule or rule of section 3 is added or changed after the tag. A disagreeing row that matches no frozen mechanism is unexplained; any explanation written for it afterwards is published marked post hoc and does not make it explained.
- If a driver read an evaluation day before the tag was pushed, or the frozen set changed in any other way, every result of version 4 on that day is published marked "freeze broken" and nothing on it is called met.

## 2. R-c: every symbol against two more implementations

### 2.1 The implementations

| | groovg/itch-book | bbalouki/itchcpp |
|---|---|---|
| Version | commit `b502b002abf650760b79c010b3ae3a8f82896ae8` (v0.2.1) | commit `c77aec5271df909855fe4010908e207aed0bc55e` |
| Language, licence | C++23, MIT | C++20, built as C++23 as COMPARE.md builds it, MIT |
| Build | its CMake files, Release, target `book_throughput`; its dependency fixed-decimal is cloned with git at the commit its `CMakeLists.txt` names and given to CMake as `FETCHCONTENT_SOURCE_DIR_FIXED_DECIMAL`, since the archive it downloads is not reachable from every machine | its CMake files, Release, `ITCH_CXX_STANDARD=23`, target `itch` |
| Interface the driver calls | `itch::parse` over each frame into the default `itch::BookManager<>`; a side's levels from `Book::side()` and `Book::level()` | `itch::Parser::parse` over each frame, each message to `itch::book::BookManager::process`; a side's levels from `L3Book::depth(side, 5)` |

This book's driver uses `itchl3::Study<SortedLevels>` with the default configuration of `itchl3 check`, the market code taken from the file's name as `itchl3 check` takes it, and reads its levels with `Book::depth`. `comparison/diff/build.sh` builds the two references and compiles each driver with its implementation's own compile options. The references run as published: their code is neither changed nor copied (DECISIONS.md D020). The two were chosen because they rebuild the book of every symbol, are independent of this book and of each other, and built and ran on the files of COMPARE.md.

### 2.2 Rows

- Each driver reads the gzip file through `itchl3::GzipReader` in blocks of 1 MiB, frames it itself and hands each frame, its two length bytes included, to its implementation. The run writes nothing decompressed to disk. An end frame ends the file.
- After every order message, whether its implementation applied it or not, the driver writes one row of 24 bytes: the frame's index in the file from 0, the hash of the book of the message's stock locate code in its implementation, the locate code and the type.
- The hash covers the best five levels of each side as the implementation reports them: the number of bid levels and of ask levels, up to five each, then the price and the total shares of each bid level, best first, then of each ask level. Each of these values is one 64-bit word, and the words are folded by a multiply and xor that is a bijection of the state for each word, then by the splitmix64 finalizer (`comparison/diff/record.hpp`). Two books that differ in exactly one of these values therefore always have different hashes; books that differ in more than one value are missed with a probability of about 2^-64 per row.
- The three drivers run at once, each writing its rows into a pipe that the comparator reads in step (`comparison/diff/run.py run`). The comparator writes to disk only its report and, for each disagreeing row, the frame, locate, type and three hashes; the passes of sections 2.8 and 3 write the rows they export. All of these stay on the machine (section 1.3).

### 2.3 Validity

A run is valid if all of these hold, and invalid otherwise:

- every driver and the comparator exit normally;
- the three streams carry the same frame index, locate code and type in the same order, and none ends before another or inside a row;
- each stream has as many rows as the correctness check counts order messages (`messages_by_type`, the seven types added);
- each stock locate code has as many rows as the correctness check counts order messages under it (`symbols`, `by_type`).

An invalid run has no result of R-c.

### 2.4 Tests made before the tag

- The comparator (`comparison/diff/test_cmp.cpp`): three equal streams give no disagreeing row; one share more at level 5 of either side in any one stream is reported at that row only, in that stream's class; a level missing in one stream is reported; three different hashes give all differ; a row missing from any one stream, at its start, middle or end, makes the run invalid; the same row missing from all three makes it invalid by the counts, and so does a wrong count of one locate; a stream cut inside a row makes it invalid.
- Planted errors (`comparison/diff/test_plant.py`), with three builds that exist for these tests only: `diff-itchl3-plant-e`, in which the first `E` of one locate takes one share more than it carries, and `diff-groovg-plant-drop` and `diff-itchcpp-plant-drop`, which never apply every N-th order message of one locate to that reference. N is the smallest from 10 up whose message changes the top five levels of the locate in this book, so that the first affected row is the dropped message's own. Each planted run must be valid, its first disagreeing row must be at exactly the frame the test finds by reading the file itself, every disagreeing row must be on that locate and in the planted implementation's class, and the rows on all other symbols must be those of the unplanted run. A planted error that gives no disagreeing row fails the test. They run on a synthetic day in CI and on both development files.
- The tests are shown to fail on four defects made for the purpose: a hash without bid level 5, a comparator blind to the third stream, a comparator that does not check that the rows are aligned, and one that also ignores the end of a stream (`bench-results/v4-dev/RESULTS.md`).
- The guard (section 1.2) and the reading of section 3 (`comparison/diff/test_k3.py`).

### 2.5 Classes

| Class | Row |
|---|---|
| Agree | The three hashes are equal |
| Alone this book | The two references' hashes are equal and this book's differs |
| Alone groovg, alone itchcpp | This book's hash equals one reference's and the other reference's differs |
| All differ | No two hashes are equal |

### 2.6 Mechanisms

A disagreeing row is explained if it matches an entry of the list below. Each entry gives an identifier, the implementation it concerns, that implementation's code line, the specification's text that this book follows and the implementation departs from, and a rule over the row, its message and the levels of the second pass (section 2.8) that decides without judgement whether the row matches. Entries are written from the development files only.

| ID | Implementation | Code line | Specification | Rule |
|---|---|---|---|---|
| | | | | |

The list is empty. On both development files every row agreed: 26,748,132 rows on 7,380 symbols of `20191230.BX_ITCH_50.gz` and 48,681,898 rows on 7,315 symbols of `20200130.BX_ITCH_50.gz` (`bench-results/v4-dev/RESULTS.md`), so no row gives the evidence an entry needs. Reading the references' code finds them departing from this book only on messages that neither development file holds: groovg drops an order added with 0 shares or a price of 0 (`include/itch/book_manager.hpp`, `on_add()`), where this book keeps it; groovg takes at most an order's shares on an execution or cancel that asks for more, and replaces a live order when an add reuses its reference, where this book refuses the message (A1); and itchcpp looks for the order of an `E`, `C`, `X`, `D` or `U` only in the book of the message's own locate. Both development files have 0 orders added with 0 shares and 0 failures of A1. On an evaluation day a row caused by any of these is unexplained.

### 2.7 Status per day

- **Met**: a valid run in which every row agrees or is explained.
- **Not met**: a valid run with at least one unexplained disagreeing row.
- **Not run**: no valid run, with the reason.

Reported in any case: rows, symbols, rows by class, the symbols with a disagreeing row with their rows by class, the counts each implementation reports of its own, and each driver's time and peak resident memory. A status is a statement about this book's top five levels after order messages of this one file, compared with two implementations; an error that all three share stays invisible. A row covers the book of its message's own locate only: a change that an implementation makes to another symbol's book is seen at that symbol's next order message, and not at all if it has none.

### 2.8 The second pass

For each symbol with disagreeing rows, `comparison/diff/run.py export` takes a window of 2,000 frames before and after each run of them and has each driver write, for each order message of the symbol in the window, the message and up to ten levels a side with their order counts. These rows stay on the machine and are deleted with the file (DATA.md); the counts by symbol, by class and by the type of each window's first disagreeing message are published. The second pass explains nothing by itself: only section 2.6 does.

## 3. The 23 executions under version 1's K3 rule

- Version 3's result on 2025-11-28 stands: R-a not met, 23 Order Executed messages in K4. This section reads the same messages once more, under version 1's rule for K3 with R-c's references in place of R-b's, and the reading is published beside version 3's result, never in its place. The same reading is made on the final file.
- The messages read are the `E` messages that pass A1, are not at the best price of their side, are inside Market Hours on a trading symbol, and meet this book crossed or locked (version 1 sections 4.1 and 4.3): those that R-a leaves waiting on K3. This book's driver lists them from the same counters as `itchl3 check` (`RaCounts` in `include/itchl3/study.hpp`). Their count, in all and by symbol, must be the correctness check's `crossed_or_locked_pending_r_b`, or the reading is not run.
- Version 1's rule: K3 holds for such a message if each reference's book is crossed or locked in that reference's last row before the message's own row: the best bid is at or above the best ask. In R-c every implementation has a row after every order message of every symbol, so that row is the reference's row of the last order message of the same locate before the `E`. If the locate has no order message before the `E`, the message is K4.
- `comparison/diff/k3.py` reads the R-c run's list and takes each reference's levels at those rows from an export pass of the three drivers, each the build that made the run. This book's levels there must be crossed or locked, and a reference whose hash equalled this book's at that row must show the same best levels, or the reading is not run.
- Reported: for each day, the messages read, K3 and K4, by symbol, and for each K4 which reference's book was not crossed or locked. The README keeps version 3's verdict on 2025-11-28; the reading is added beside it with its version named.
- If R-c's run on the day is not valid, the reading is not run.

## 4. What is published

- `bench-results/v4/tag.txt`, every line of the run logs of section 1.2, and the results of each run of `run.py` and `k3.py` without rows: counts, statuses, times and peak memory.
- R-c's status per evaluation day and section 3's reading, with every run beside the one that counts.
- What DATA.md allows; no message, price, order reference, timestamp, book row or exported window.

## 5. Amendments

- Before the tag, any part of the frozen set may change, and a change to a class, a mechanism, a validity rule, a pass rule or the rule of section 3 is entered below with its date and its evidence.
- After the tag, entries are defect fixes only (section 1.5).

| Date | Section | Change | Evidence |
|---|---|---|---|
