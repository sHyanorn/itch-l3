# Changelog

All notable changes to this project are listed here, in the form of [Keep a Changelog](https://keepachangelog.com/en/1.1.0/); versions follow [Semantic Versioning](https://semver.org/). Each line names its commits.

## [Unreleased]

### Added

- The Direct Listing with Capital Raise message `O`, decoded and counted (024fd7b; D025)
- `PagedOrderIndex` beside `OrderIndex`, `--index open|paged`, `--peak-pages` (024fd7b; D026)
- `itchl3_ref_probe`, the reference-number probe (106089e)
- PROTOCOL.md version 3, frozen by the tag `protocol-v3` on 2026-12-14: one held-out file, `S112825-v50.txt.gz` of 2025-11-28, tagged before its download (D027); the index agreement check I1; the slot of version 3 on three rented pods with paired comparisons of the two order indexes (D029)
- `--index-pages N` for `check` and `dump`; `itchl3 inflate --drop O`, and the references reading that copy (`scripts/martinobdl.sh --drop-o`, `tools/meatpy_dump.py --copy`, `tools/compare.py --drop-report`; D028)
- The guard and `scripts/fetch.sh held-out-v3` for the held-out file of version 3; a file named `S`, six digits, `-v50.txt.gz` is a main-market file
- `scripts/bench_slot.sh v3` and the `v3` slot of `tools/bench_summary.py`; `container/run_v3.sh`, `container/pod_start.sh` and `container/logpack.py` for the pods
- `scripts/fetch.sh done-format NAME`, which records what the `.done` file of another day holds; `container/proc_scan.py`, the process scan before a timed step
- `bench-results/v3-explain/`: the plan and probe that explain the paged index's p99
- `bench-results/held-out-v3/`: the records of version 3's pods on the held-out file (9bb81a2, c32b9eb to 5e48557), with its results in BENCHMARKS.md sections 16 and 17

### Changed

- `dispatch`'s visitor must accept 23 types (024fd7b)
- `itchl3 check` exits with status 4 when completeness is not met; `container/run_v3.sh` goes on after it (D031)

## [1.0.0] - 2026-12-05

Changes since the tag `protocol-freeze`. The results of version 2 were measured at the tag `protocol-v2` (PROTOCOL.md version 2); 1.0.0 adds packaging after it (D024).

### Added

- `cmake --install` and `find_package(itchl3 CONFIG)`, with the targets `itchl3::book` and `itchl3::study`; CI builds a project against the installed package and checks the installed files (de686b4, 635257a; D024)
- The library split into `itchl3::book` (messages, framing, gzip input, pool, index, levels, `Book`) and `itchl3::study` (checks, R-a, digests, `check`, `dump`); the project can be added with `add_subdirectory` (0b9597b, af3c7fc, bdcc61d)
- `Book` takes a listener called inline, and answers `best`, `depth`, `symbol` and `locate_of`; `FrameParser` splits bytes that arrive in pieces into frames (af3c7fc, 22e3c40, 15cea2a)
- The level structures meet a C++20 concept, `PriceLevels` (3ff06d4)
- `itchl3 bench`: the mode `book`, the book alone over the file in memory; the state digests timed apart from the messages; `--arena-touch`; memory figures in every result of a run with a book (9a12459, 6c8d924, 3d1cc29, 05c0155)
- The guard refuses the files of 2020-01-30 before the tag `protocol-v2`, knows them by name, size or first-MiB hash, and logs every run on them (91e7ab0, 1d2b447, c73d5dc)
- PROTOCOL.md version 2, frozen by the tag `protocol-v2`, the scripts that fetch the held-out files and run its slots, and its results on the held-out files of 2020-01-30 (f89ae4e, aee61d2, 40fe7b4, e9a1a29, 75ce5d4, c3a3189, b1f1d14 to f54c249)
- COMPARE.md version 1, frozen by the tag `compare-v1`, its drivers and its run on a Runpod pod (a26d875 to 5372364, a6972f7 to 1fea34c, 2610b8e, 9b169b5)
- The scripts and record of the run on a Linux container (0d6bec5, e9a1a29, 0e1a0fe)
- The experiments on three results of version 1 that it left unexplained (fed9e17 to 3978214), and the development slots that measured the changes for speed below (e82f36d to 1647728)
- CI: the `native` build, clang-tidy, three more warnings, a structure-aware fuzz target with seeds and a dictionary, an hour of fuzzing per target every week; `scripts/lint.sh` runs the static checks before a push (7b3665e, f78e0c4, 801025c, 9c61b33)

### Changed

- Renamed from itch-book (`itchbook`) to itch-l3 (`itchl3`); version 1's records keep the old name (f1d81c2; D023)
- Payloads are passed as spans; `check` and `dump` decode each frame once (48369e7, 2cead18)
- The dispatch and the message decoders are always inlined (7ac9d2d; measured out of line in 7661bd7, reverted in caa8d28)
- The order index is searched once per message (4fb133e)
- The order pool, the order index and the level arena are mapped in 2 MiB pages with transparent huge pages asked for (05c0155); a prefetch of index slots was measured and reverted (9d9a4be, 998d800)
- `ArrayLevels` recentres its window on the best price (58bab7f)
- Every command exits with one status per stop reason: 1 for C1 and C2, 3 for the others (202d409)

### Fixed

- An empty payload is rejected before its type is read (6051f83)
- Objects in the arena, the pool and the index start their lifetimes before use (9c1f847, 9d2bfc0)
- A book can no longer be moved away from its arena (823ef08, 5a58a1b)
- A listener is told of a change only once the book is whole again (15cea2a)
- Fixes to the scripts of the container and the comparison (6004fb8, 4cf376d, 2b9bf30, bb5852c, 56d652c, 5372364)

## Before 1.0.0

Version 1 of the protocol, frozen by the tag `protocol-freeze` on 2026-12-03, and its results on the files of 2019-12-30 (BENCHMARKS.md); no release.
