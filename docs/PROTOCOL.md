# Protocol

Version 1, 2026-12-03. This document fixes what the results on the final file are judged by: the completeness checks, the two correctness checks R-a and R-b with what counts as agreement and which exceptions are allowed, and how the benchmarks run. Section 1 says when it is frozen and what may change afterwards.

**Status, 2026-12-04.** Version 1, frozen by the tag `protocol-freeze`, is closed: its results, its run log and its records stay as written, and the text below is version 1 as frozen. Development of version 2 is open from 2026-12-04 toward release v1.0.0. Until the tag `protocol-v2`, which PROTOCOL v2 will define, the code and documents may change; from that tag the rule of section 1.7 applies again, to the frozen set PROTOCOL v2 names. The files of 2020-01-30, `01302020.NASDAQ_ITCH50.gz` and `20200130.BX_ITCH_50.gz`, are never decompressed or decoded before that tag. Version 2 follows version 1, at the end of this document. This paragraph is not an entry of section 8, whose entries after the freeze are defect fixes only.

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

Version 2, written on 2026-12-04 before either file of 2020-01-30 was decompressed or decoded. It fixes what the results on those two files are judged by, how they are measured, and how this book is compared with other implementations on one machine. It is frozen by the annotated tag `protocol-v2` (section 1.3); until that tag exists it may change, and each change to a criterion is entered in section 8.

In this part, "section N" is a section of version 2 and "version 1 section N" a section of version 1 above. Where a section of version 2 says that a section of version 1 applies, that text applies as written, read as section 1.1 says.

Terms, besides those of version 1 (frame, payload, message, end frame):

- **Held-out files**: `01302020.NASDAQ_ITCH50.gz` (The Nasdaq Stock Market, 2020-01-30, 5,597,158,940 bytes), the **held-out main file**, and `20200130.BX_ITCH_50.gz` (Nasdaq BX, 2020-01-30, 721,906,618 bytes), the **held-out BX file**, both from Nasdaq's sample directory at https://emi.nasdaq.com/ITCH/. Their SHA-256 and the SHA-256 of their first MiB are in DATA.md.
- **Development files**: the two files of 2019-12-30, `20191230.BX_ITCH_50.gz` and `12302019.NASDAQ_ITCH50.gz`. The second was version 1's final file; version 1's results on it stand as published, and from version 2 on it is development data.
- **This book**: the book that `itchl3` builds. The program was named `itchbook` at the tag `protocol-freeze` (DECISIONS.md D023).
- **The laptop**: the machine of section 6.1. **The container**: the Linux machine of section 10.
- **Slot**: a measurement period in which the machine runs nothing but the measurement and its checks.

## 1. Freeze, runs and changes

### 1.1 How version 1's text is read

Version 1 sections 2 to 6 apply to each held-out file on its own, with these readings: "the final file" is that held-out file; "the freeze" is the tag `protocol-v2` and "after the freeze" means on a commit that descends from it; `itchbook` is `itchl3`; a reference inside version 1's text to its section 1.3 to 1.7 is a reference to section 1.3 to 1.7 here; "the development file" is either development file. Each held-out file gets its own statuses, and neither file's result stands for the other's.

### 1.2 What the tag fixes

The frozen set is:

- version 2 of this document, sections 1 to 10;
- SPEC.md section 4 (message types and lengths, used by C1) and section 7 (book rules, which define a live order);
- the tagged tree's `src/`, `include/`, `tools/`, `scripts/` and CMake files (`CMakeLists.txt`, `CMakePresets.json`, `cmake/`), with the pinned versions of every dependency and of the two reference implementations of section 5.

Outside it: the rest of SPEC.md, DATA.md, README.md, BENCHMARKS.md, DECISIONS.md, TASKS.md, `bench-results/`, and the drivers of the comparison (section 9) and of the container (section 10), kept in `compare/`. The drivers may be written after the tag. They run the commands and record the figures that sections 9 and 10 fix, and each version of them is committed before the slot that uses it.

### 1.3 How it is frozen

- An annotated tag `protocol-v2` is made on a commit of `main` that contains the frozen set, and is pushed to the public repository before either held-out file is decompressed or decoded. Every run on a held-out file then comes from a commit that descends from it.
- Before the tag, a held-out file is only downloaded whole and hashed: its MD5, its SHA-256 and the SHA-256 of its first MiB, which read only its compressed bytes. `itchl3 check` may be run on it to show that the guard refuses it. DATA.md records the hashes and the refusals.
- Published results of other projects on a held-out file are not read before the tag. Those read are listed here with the date: the README of bbalouki/itchcpp reports a parsing throughput measured on a slice of about 300 MB of `01302020.NASDAQ_ITCH50`, loaded into memory (read on 2026-12-04, while section 9 was planned). It gives no book state and no count of the file's messages.
- Deviation, 2026-12-04. At 18:07:37Z a test of the guard ran `itchl3 check`, from a build without the tag, on a copy of the first 2,000,000 bytes of the held-out main file under another name and size, before the guard held that file's first-MiB hash. The guard did not recognise the copy, so `itchl3 check` decompressed and decoded it, stopped with exit status 1 at its cut end and wrote a report. The report and the log of the run's standard error were deleted unread, the log at 18:10:52Z. No run log recorded the run, since the build did not take the copy for a held-out file. Version 2's criteria, including the symbol rule of section 5, were committed at `f89ae4e` (17:54:01Z), before this run. Commit `c73d5dc` added the file's first-MiB hash to the guard, and the same copy was refused at 18:08:39Z. The held-out main file stays held out.

### 1.4 The guard

- `itchl3` recognises a held-out file by its name, by its size or by the SHA-256 of its first MiB (`kHeldOutFiles` in `include/itchl3/guard.hpp`). It refuses to decompress or decode the file unless it was built from a clean tree whose commit contains the tag `protocol-v2`. At every build, `cmake/BuildInfo.cmake` records the commit, whether the working tree is clean and whether `git merge-base --is-ancestor protocol-v2 HEAD` succeeds, and builds the answers into the binary; a tree without git metadata is recorded as lacking the tag.
- `tools/meatpy_dump.py` makes the same check with `git` at run time. The decompressed copy that martinobdl/ITCH and the comparison read is written only by `itchl3 inflate`, so it passes the same guard.
- The guard of version 1 section 1.4 on the development main file stays. It needs the tag `protocol-freeze`, which every commit of version 2 contains.

### 1.5 The run log

- Every run of `itchl3`, `tools/meatpy_dump.py` or martinobdl/ITCH (through `scripts/martinobdl.sh`) on a held-out file appends to `bench-results/held-out/runs.jsonl`: the commit, the UTC start time and the command line, and at the end the UTC end time, the SHA-256 of every output file and the exit status. The start line is written before the input is decompressed or decoded, so a run that never ends leaves a start line without an end line.
- The log is committed after each run outside a slot, and after each slot as a whole.
- Each slot keeps its own `runs.jsonl` with every attempt of every configuration and its validity: `scripts/bench_slot.sh` for the benchmarks, the drivers of `compare/` for the comparison, which also name the file each decompressed copy came from.

### 1.6 Which run counts

- Completeness, R-a and R-b on each held-out file: the first complete run after the tag. A run is complete when it read the whole file and wrote every output it is defined to write.
- Benchmarks on each held-out file: the first laptop slot whose preconditions pass (section 6.6). A second slot runs only for a configuration that got no figures in the first, or after a defect fix (section 1.7); every slot is published.
- The comparison and the container: the first slot of each that ran to its end on each file.
- A later run never replaces the one that counts; it is reported beside it, with its own statuses.

### 1.7 Changes after the tag

- The frozen set changes only to fix a defect: code that does not do what the frozen text states. Each fix is a dated entry in section 8 that names the defect, the frozen text the code broke, and a test on synthetic messages or a development file that fails without the fix and passes with it. A rerun after the fix is reported beside the run that counts, never in its place.
- These are not defects, and are reported as found: a slower figure; a criterion not met; an R2 row that no mechanism explains; an observation the text did not foresee, which goes under the limits of BENCHMARKS.md; an invalid run; an outside implementation that does not build or does not run to its end.
- No criterion, exception class, R2 mechanism, threshold, symbol rule, configuration, rounds rule or validity rule is added or changed after the tag.
- If a held-out file was decompressed or decoded before the tag was pushed, or the frozen set changed in any other way, every result on that file is published marked "freeze broken" and no criterion on it is called met.
- A driver of `compare/` that does not do what section 9 or 10 states is fixed with a commit that gives the reason; the slot it ran is run again, and both are published.

## 2. Statuses

Version 1 section 2 applies to each held-out file. Every check and every criterion has exactly one status: met, not met, or not run, which is never counted as met. Completeness is met if C1, C2, C3 and C5 are met; if it is not met or not run, R-a and R-b on that file are not run. R-b is met only if every compared symbol is met. The comparison and the container set no criterion: their figures are reported, and an implementation or configuration without figures is "not run", with the reason.

## 3. Completeness

Version 1 section 3 applies to each held-out file, checked by `itchl3 check`:

| ID | Check | Criterion |
|---|---|---|
| C1 | Every payload's length equals the length of its type in SPEC.md section 4, and every type is in that table | Must hold; the run stops at the first violation, and C2 to C6 are then not run |
| C2 | zlib-ng reports the CRC-32 and the length field of every gzip member as correct, and the decompressed stream ends exactly at the end of a frame | Must hold |
| C3 | The first message is System Event `O` and the last System Event `C`; each of `O`, `S`, `Q`, `M`, `E`, `C` occurs exactly once, in that order | Must hold |
| C4 | An end frame follows the last message | Reported |
| C5 | Every message with a nonzero stock locate code carries a code announced by an earlier Stock Directory message | Must hold |
| C6 | Timestamps never decrease from one message to the next | Reported, as a count of decreases |

## 4. R-a

Version 1 section 4 applies to each held-out file. In short, and with version 1 section 4 governing every detail: for each `E`, `C`, `X`, `D` and `U` message, A1 requires that the order it names is live and carries the message's stock locate code, for `E`, `C` and `X` that it has at least the shares the message removes, and for `U` and for each `A` and `F` that the new reference is not live; for each `E` message that passes A1, A2 requires that the order is at the best price of its side, a failure being allowed only in classes K1 (outside Market Hours), K2 (the symbol not trading) and K3 (this book and both references of R-b crossed or locked), and counted in K4 otherwise. R-a is met if A1 has 0 failures and K4 has 0 messages. The market code of Operational Halt messages is `Q` on the held-out main file and `B` on the held-out BX file; `itchl3` takes it from the file name.

## 5. R-b

Version 1 section 5 applies to each held-out file, with the same two reference implementations, versions and commands: martinobdl/ITCH at commit `2c3ab0305ab51788ce3283d176e13d6b2910e62b`, built with its Makefile and GCC 13.3.0 with `-include cstdint` added to its own flags; MeatPy 0.5.0 from PyPI, installed with hashes (DATA.md). After each book message of each compared symbol, the price and total shares of levels 1 to 5 on both sides are compared with each reference by that reference's rule; a row may agree with both (Agree), have no counterpart in a reference after an A1 failure (Unpaired), agree with one only (R2), or with neither (R1, none allowed).

**The symbols**, fixed by this rule before either file is seen, as version 1 section 5.3 fixed them. The symbols considered are those with at least one book message (`A`, `F`, `E`, `C`, `X`, `D`, `U`); there are N of them. They are ranked by their number of book messages, more first, ties broken by the lower stock locate code. The ranks compared are those of 1, 2, 3, 5, 10, 30, 100, 300, 1000 and 3000 that are at most N, and also rank N if N is below 3000 and not already in that list. `itchl3 check` computes the ranking on each held-out file, and the symbols compared are the ones its report names at those ranks; no symbol is added, dropped or replaced.

**R2 mechanisms.** The list of version 1 section 5.6 is empty and stays empty: R-b gave no R2 row on either development file (version 1 section 5.6; BENCHMARKS.md section 5). Every R2 row on a held-out file is therefore unexplained, and its symbol is not met.

## 6. Benchmarks

Version 1 section 6 applies to each held-out file on the laptop, with the changes below. Each change was made and measured on the development files before the tag (`bench-results/v2-dev/RESULTS.md`).

### 6.1 Machine

The laptop of version 1 section 6.1: Intel Core Ultra 7 256V, 4 performance cores and 4 low-power efficient cores, 8 threads, AVX2 without AVX-512, 12 MB cache, 16 GB LPDDR5X at 8533 MT/s; Windows 11; WSL2 with Ubuntu 24.04, 8 vCPUs and about 11 GiB of memory; GCC 13.3.0. Each slot records the kernel, the compiler, `lscpu`, the flags of `/proc/cpuinfo` and the SHA-256 of the input in its `machine.txt`.

### 6.2 Builds

`portable` (`-O2 -DNDEBUG`) and `native` (`-O3 -march=native -DNDEBUG`), both from the same commit, `-std=c++20`, no LTO, no profile-guided optimisation, zlib-ng linked statically. The choices of version 1 section 6.8 stand: `memcpy` decoding (D005), zlib-ng (D006) and the sorted array (D009).

### 6.3 Modes

As version 1 section 6.3, with these changes:

- `handler` and `latency`: the state digest after each System Event is computed outside the timed part, and its time is reported apart, per event (`digest_times`); in `latency` the time of a System Event message no longer includes its digest. The time with the digests added back gives the work that version 1's timed part held.
- The order pool, the order index and the level arena are mapped in memory aligned to 2 MiB, with transparent huge pages asked for (`madvise`); pool and index are written whole when the book is built, before the timed part. The first mebibytes of the level arena are touched before the first message: `--arena-touch 64` on a main-market file and `--arena-touch 8` on a BX file, the values of the development slots.
- Every run with a book reports `memory`: the bytes of pool and index, the process's anonymous memory in huge pages once the book is built (`huge_page_bytes`), the minor page faults taken while the messages are read (`loop_minor_faults`) and the bytes of arena touched. These are reported, not judged.
- `book`: the book alone, with no listener, so none of R-a's counters and no invariant check, on the file decompressed into memory before timing; framing, decoding and the book are timed, block by block; the state digests are computed outside the timed part, so a run is checked against the correctness run as `handler` is. Its wall time end to end includes decompressing into memory. It serves the comparison (section 9).
- `handler-memory` runs on development files only.

### 6.4 Timer

Version 1 section 6.4: the time stamp counter, read with `lfence` around the timed region, its rate calibrated against `clock_gettime(CLOCK_MONOTONIC)` over 1 s before and after each run; `constant_tsc` and `nonstop_tsc` required; per-message times in a histogram with 128 buckets per power of two of cycles; the cost of an empty timed region reported and not subtracted.

### 6.5 Configurations, rounds and figures

- On each held-out file, eight configurations: `inflate`, `decode`, `handler` and `latency`, each in the `portable` and the `native` build. `handler` and `latency` run with `--levels sorted`, `--peak` set to the peak of live orders that `itchl3 check` reported on that file, and the arena touch of section 6.3.
- Pinned to vCPU 2 with `taskset -c 2`; one warm-up run of every configuration, not counted; then 10 rounds, round r starting from the r-th configuration of the list and wrapping round, with `latency` left out of rounds 6 to 10. The list and the schedule are those `tools/bench_summary.py schedule CHECK_JSON v2` prints, and `scripts/bench_slot.sh v2` runs them.
- Figures per configuration: the median over valid rounds (for an even number, the mean of the two middle values, rounded down), with the minimum and maximum. A configuration gets figures only with at least 8 valid rounds of 10, or 4 of 5. Two configurations are called different only if their ranges do not overlap.

### 6.6 Preconditions

Version 1 section 6.6: before each job of a slot, `scripts/precheck.sh` in WSL and `scripts/precheck.ps1` on Windows check that WSL has been up for at least 300 s, that WSL's 1-minute load average is below 0.50, that Windows' total CPU use averages below 10.00% over at least 59 one-second samples, that the laptop is on mains power, and that the Windows check was written at most 3 minutes before the WSL check and not after it. A failed check is repeated after 5 minutes; after three failures the job runs nothing and its measurement moves to a later slot.

### 6.7 An invalid run

Version 1 section 6.7, and also a run whose reported arena touch is not its configuration's. In short: a precondition failed; the other vCPUs were busy for more than 5% of the run's wall time; the process could run on any vCPU but vCPU 2; the result file shows a build, mode, level structure or arena touch other than its configuration's; its output differs from the correctness run (decompressed bytes, message counts by type, state digests); it counted no cycles; its two calibrations differ by more than 0.1%; it crashed or was stopped. An invalid run is kept and listed with its reason, and is repeated at the end of its round, at most twice per configuration in a slot.

### 6.8 No threshold

The benchmarks set no threshold. Every figure is a result on the machine that ran it and is not judged as met or not met. A figure on a held-out file that differs from the development files' is reported as found; an explanation written after it is seen is published as such.

## 7. What is published

- Every run in `bench-results/held-out/runs.jsonl`, each with its statuses, and every slot's `runs.jsonl`.
- For each held-out file, completeness, R-a and R-b as met, not met or not run, from the runs that count (section 1.6), with reruns beside them.
- The figures of every slot, the comparison and the container, each with its machine.
- What DATA.md allows; no message, price, order reference, book row or decompressed copy.

## 8. Amendments

- Before the tag, any part of the frozen set may change. A change to a criterion, a class, a mechanism, a threshold or a rule of sections 9 and 10 is entered below with its date and its evidence, from a development file or from synthetic tests.
- After the tag, entries are defect fixes only (section 1.7), and this section's rules are themselves frozen.
- Entries are commits to this file on `main`.

| Date | Section | Change | Evidence |
|---|---|---|---|
| | | | |

None at the time of writing.

## 9. The same-machine comparison

How fast this book and four open-source implementations build the books of every symbol from one file, on one machine, from the same decompressed input in memory. It measures speed only; no implementation's book is checked here.

### 9.1 Implementations

Each at the commit read on 2026-12-04 from its repository's default branch:

| Implementation | Commit | Licence | Program run | Its own time covers |
|---|---|---|---|---|
| This book | the tag `protocol-v2` | MIT | `itchl3 bench GZ --mode book --levels sorted --peak P --arena-touch T --out RUN.json`, `native` build, P and T as in section 6.5 | framing, decoding and the books, from memory |
| chronoxor/CppTrader | `d9625c83e4d592eff65281b00e3e79348d413eeb` | MIT | `cpptrader-performance-market_manager`, `cpptrader-performance-market_manager_optimized` and `cpptrader-performance-market_manager_optimized_aggressive`, each `< COPY`, as three entries | reading standard input in 8 KiB blocks, decoding and the books (`Processing time`) |
| charles-cooper/itch-order-book | `095ac97ef46c72411a62dd9148d96d2e3ace3305` | BSD-3-Clause with an added clause on machine-learning training | `a.out < COPY` | from its first Add Order to the end of the input, reading standard input in 1 KiB blocks (`nanos`) |
| groovg/itch-book | `b502b002abf650760b79c010b3ae3a8f82896ae8` | MIT | `book_throughput COPY pooled`, its default book | parsing and the books over the input already in memory (`ns/msg`) |
| bbalouki/itchcpp | `c77aec5271df909855fe4010908e207aed0bc55e` | MIT | `book_bench COPY --benchmark_filter=BM_BookRebuild --benchmark_min_time=1x --benchmark_out=OUT.json --benchmark_out_format=json` | one iteration of its book rebuild over the input already in memory, the parser and book manager built inside it (`real_time`) |

The arguments given to `book_bench` choose one of its own benchmarks and one iteration, so that its process builds the books once, as the other programs do; they change none of its code. CppTrader's three programs are its three market managers: its README describes the optimised one as keeping a count of orders per level instead of their list, and the aggressive one as also dropping symbols and most fields of orders and levels.

### 9.2 Builds

Each is fetched at its commit and built as its README says, with no change to its source, by the machine's GCC:

- CppTrader: the packages `binutils-dev` and `uuid-dev`; `pip3 install gil`; `gil update`; `cd build && ./unix.sh`. `gil update` fetches its modules at the heads of their branches, so the commit of every module fetched is recorded.
- charles-cooper/itch-order-book: `./build.sh`. Its last line builds `a.out` with `g++ -O3 -march=native -std=c++1y`; its first line calls `clang++`, and where Clang is missing that line fails and leaves the g++ build.
- groovg/itch-book: `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release` and `cmake --build build`.
- bbalouki/itchcpp: `cmake -S . -B build -DITCH_BUILD_BENCHMARKS=ON -DITCH_CXX_STANDARD=23 -DCMAKE_BUILD_TYPE=Release` and `cmake --build build`, as its README's "How to reproduce" gives them.
- This book: the `native` preset at the tag.

The commands, the compiler's version and the commit of every dependency fetched are recorded. An implementation that does not build this way on a machine is "not run" there, with the error; nothing is patched, and no other command is tried.

### 9.3 Input

- On the laptop: the development BX file and the held-out BX file. On the container: the development main file and the held-out main file.
- COPY is the file's decompressed stream, written by `itchl3 inflate` and placed on a tmpfs (`/dev/shm`), so that every program reads it from memory. If no tmpfs on the machine can hold it, the comparison on that file and machine is not run. Its size and SHA-256 are recorded.
- This book reads the `.gz` file and decompresses it into memory before its timed part; the stream it times is the same bytes (C2).

### 9.4 Figures

- **Messages per second**: the file's message count from `itchl3 check` divided by the program's own time: CppTrader's `Processing time`; charles-cooper's `nanos`; for groovg, its printed `ns/msg` times the file's message count, at the 0.1 ns per message it prints; itchcpp's `real_time` of its one iteration; this book's timed part (section 6.3). The scopes differ as the table of section 9.1 says, and the results table states them.
- **Process wall time and peak resident memory**, for every program, by `/usr/bin/time -f "%e %M"`: reported beside, not compared. For this book they include decompressing into memory and the two calibrations of its timer (2 s).
- A count of messages that a program prints is recorded, not compared.

### 9.5 Rounds

- On each machine and file, every entry of section 9.1 runs pinned to one CPU with `taskset` (vCPU 2 on the laptop; the container's CPU of section 10.3), its standard output and error kept in files.
- One warm-up round, not counted; then 10 rounds. Round r runs the entries of section 9.1, in that table's order, once each, starting from the r-th and wrapping round.
- Per entry: the median over valid rounds (for an even number, the mean of the two middle values, rounded down), with the minimum and maximum. An entry gets figures only with at least 8 valid rounds of 10; otherwise it is "not run". Two entries are called different only if their ranges do not overlap.
- On the laptop, a job of the comparison starts only after the preconditions of section 6.6 pass; on the container, section 10.3 applies.

### 9.6 An invalid run

- It exited with a status other than 0, or crashed, or was stopped.
- Its output does not hold the time of section 9.4.
- The process could run on a CPU other than its own (the driver reads the affinity `taskset` set).
- On the laptop, the other vCPUs were busy for more than 5% of its process wall time, from the user, nice, system, irq and softirq ticks of `/proc/stat` that the driver reads before the start and after the exit.
- For this book, any reason of section 6.7.

An invalid run is kept and listed with its reason, and is repeated at the end of its round, at most twice per entry in a slot.

### 9.7 What each one does

Beside the figures, a table per implementation, read from its code and README at the pinned commit and stated as read, not tested: whether it keeps each order and its place in the queue of its level, or totals per level only; which of the 22 message types it decodes, and what it does with a type it does not; whether its books have been checked against another implementation, and how.

## 10. The Linux container

A second set of figures from a native Linux kernel outside WSL2, and hardware counters if the container gives them access. It is not bare metal: the container shares its host with other tenants, and offers no isolated cores, no kernel parameters, and no control of frequency or SMT.

### 10.1 The machine

One Runpod CPU pod. It fetches the files it needs from emi.nasdaq.com itself, with `scripts/fetch.sh`, and they are deleted with it (DATA.md). It builds this book from a git clone at the tag, so that the guard sees the tags, as section 6.2 says, and runs `itchl3 check` on each file before any timed run.

### 10.2 What is recorded

In the slot's `machine.txt`, before the first run: `lscpu`; `uname -a`; the flags of `/proc/cpuinfo`, which must include `constant_tsc` and `nonstop_tsc` (section 6.4; without them `itchl3 bench` refuses and no timed run takes place there); GCC's version; the CPUs and the CPU quota of the container's control group (`cpuset.cpus.effective`, `cpu.max`) and its memory limit (`memory.max`); the size of `/dev/shm`; whether `perf_event_open` opens the cycles and instructions counters for this process (`machine_check`), and whether `perf stat` runs and counts last-level cache and data TLB load misses. Before and after each job: `/proc/uptime` and `/proc/loadavg`.

### 10.3 What runs, and the rules that change

- The eight configurations of section 6.5 on the held-out main file and on the development main file, each file in its own slot, with the rounds, figures and validity rules of section 6, except as below; then the comparison of section 9 on the same two files.
- The CPU: vCPU 2 if the control group's CPUs include it, otherwise the second-lowest of them, or the only one. It is recorded, and a run off it is invalid.
- The preconditions of section 6.6 do not apply: there is no Windows side, and the load average and `/proc/stat` cover the whole shared host. The busy check of the other CPUs (sections 6.7 and 9.6) is not applied for the same reason; the busy ticks are still recorded. Every other check of sections 6.7 and 9.6 applies.
- If the cycles and instructions counters open and `perf stat` runs: after the slot, each `handler` configuration and the `book` entry of section 9 run once more under `perf stat -e cycles,instructions,LLC-load-misses,dTLB-load-misses`, outside the rounds. The counts cover the whole process, decompression included, and are reported per message of the file. If `perf` cannot be installed or does not run in the container, this is reported and nothing replaces it.
- Its figures are reported as from a container on a shared host and are not compared with the laptop's.
