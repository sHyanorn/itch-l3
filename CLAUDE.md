# CLAUDE.md

This repository is a C++20 handler for Nasdaq TotalView-ITCH 5.0: it rebuilds the order-level book of every symbol from one sample trading day, checks the book against references written elsewhere, and measures it. A result counts only if it can be checked.

## Read before starting

1. `docs/SPEC.md`: scope, input format, architecture; it takes precedence in any conflict
2. `docs/PROTOCOL.md`: the criteria, the freeze and the benchmark method
3. `docs/TASKS.md`: start from the first unchecked item
4. `docs/DECISIONS.md`: decisions already made; to change one, give the reason and add an update line under it
5. `docs/DATA.md`: which files are used and what may be committed

## Working practices

- Write a plan before starting each milestone
- Commit after each completed task, in English, with Conventional Commits: a short subject and at most a brief body saying what changed and why
- Check off finished tasks in TASKS.md; append new decisions to DECISIONS.md
- Everything committed (code, comments, docs, commit messages) is in English and concise

## Common commands

To be created in M0:

```bash
cmake --preset debug-asan && cmake --build --preset debug-asan && ctest --preset debug-asan
cmake --preset native && cmake --build --preset native
build/native/itchl3 check "$ITCH_DATA/20191230.BX_ITCH_50.gz"
uvx clang-format==23.1.5 --dry-run --Werror $(git ls-files '*.cpp' '*.hpp')
uvx ruff==0.17.6 check tools container bench-results/v3-explain/code
comparison/diff/build.sh "$EXT" build/native && "$EXT/bin/diff-test"
python3 comparison/diff/run.py run FILE --check CHECK.json --bin "$EXT/bin" --out OUT
python3 -m pip install . polars && ITCHL3_CLI=build/native/itchl3 python3 -m unittest discover -s python/tests
pipx run --spec build==1.6.1 pyproject-build   # the sdist, then the wheel from it, in dist/
scripts/check_assets.sh DIR   # DIR holds exactly the release's fifteen wheels and sdist
```

## Versions

- v1, frozen by the tag `protocol-freeze`, is closed. Its results, run log and records stay as written
- v2, frozen by the tag `protocol-v2` and released as v1.0.0, is closed. Its results, run logs and records stay as written
- v3, frozen by the tag `protocol-v3`, is closed. Its results, run logs and records stay as written, the result on 2025-11-28 included
- v4, frozen by the tag `protocol-v4`, is closed. Its results, run logs and records stay as written. Its drivers in `comparison/diff/` still refuse both evaluation days, `12302019.NASDAQ_ITCH50.gz` and `S112825-v50.txt.gz`, by name or size, and the final file also by the SHA-256 of its first MiB, from a build without the tag or from a dirty tree. Every driver run on either day is appended to `bench-results/v4/runs.jsonl` and to the day's own run log
- After v4 no protocol is open: the code and documents may change, and nothing changed after v4 is judged against the criteria of v1 to v4 (PROTOCOL.md, status of 2026-12-19)
- Every guarded day has been read of record. Since D045 `itchl3` built without a day's tag or from a dirty tree reads the day all the same, marks its report `"of_record": false` and appends to no run log; it still refuses every pipe and any day not in `kReadOfRecord`, the guards below still decide which runs are of record, and the drivers and `tools/meatpy_dump.py` still refuse
- The file of 2025-11-28, `S112825-v50.txt.gz`: under version 3 it was downloaded only after the tag `protocol-v3`, and only by rented pods that fetched it themselves with `scripts/fetch.sh held-out-v3`. Under version 4 it is downloaded only after the tag `protocol-v4`, by the container of the cloud session that runs version 4, from a clean clone that contains the tag, with `scripts/fetch.sh held-out-v4`, and deleted after the runs; `held-out-v3` refuses until that tag (PROTOCOL.md version 4, section 1.3). `itchl3` knows it by name or size: only a clean build with the tag `protocol-v3` logs runs on it, any other build reads it off the record (D045), and the drivers of version 4 refuse it without `protocol-v4`. Every run on it is appended to `bench-results/held-out-v3/runs.jsonl` (PROTOCOL.md version 3, sections 1.3 to 1.5)
- The files of 2020-01-30, `01302020.NASDAQ_ITCH50.gz` and `20200130.BX_ITCH_50.gz`, are never decompressed or decoded before the tag `protocol-v2`; `tools/meatpy_dump.py` refuses them, by name, size or first-MiB hash, from a build without that tag or from a dirty tree, and `itchl3` reads them from such a build only off the record (D045). Every run on them is appended to `bench-results/held-out/runs.jsonl` and committed (PROTOCOL.md version 2, section 1.5)

## Hard rules

- Never commit data: no `.gz` files but the synthetic `examples/sample.itch.gz`, no decoded messages, no rows from `itchl3 dump` or from the reference implementations. `.gitignore` covers `*.gz`, `*.csv` and `data/`
- The final file `12302019.NASDAQ_ITCH50.gz` stays in `ITCH_FINAL` and is never decompressed or decoded before the annotated tag `protocol-freeze` is pushed. Do not weaken or bypass the guards of `itchl3` and `tools/meatpy_dump.py` beyond D045: no run-log line from a build not of record, and off the record only the days listed in `kReadOfRecord`, whose results are published
- While a protocol is frozen, its frozen set (for v1, PROTOCOL.md section 1.2: PROTOCOL.md, SPEC.md sections 4 and 7, `src/`, `include/`, `tools/`, `scripts/`, CMake files) changes only to fix a defect, entered in its PROTOCOL.md amendments section (section 8; section 5 in version 4). Every run on the final file is appended to `bench-results/final/runs.jsonl` and committed
- Prices are integers with four implied decimals and shares are integers; the C++ code uses no floating point. The exceptions are in the scripts: `tools/compare.py` formats this book's prices with `%g` as martinobdl/ITCH prints them and reads martinobdl/ITCH's printed best bid and best ask as floating-point numbers for K3, and `tools/meatpy_dump.py` and `scripts/martinobdl.sh` record wall times in seconds with fractions (PROTOCOL.md sections 4.3 and 5.5)
- A frame of a type outside SPEC.md section 4 is skipped by its length and counted by type byte, and C1 is then reported not met with the counts; a frame of a known type and a wrong length stops the run with its offset, type, and expected and actual length (D048)
- With `prefault`, the default in C++, the handler allocates no memory after start, and a test shows it. With it off, as in the Python package and `itchl3 check`, the open order index maps a larger table each time it doubles (D051)
- The reference implementations run as published: their code is neither changed nor copied into this repository
- Every published timing comes from a run made as PROTOCOL.md section 6 says; every run, valid or not, is kept in `bench-results/`
- A change made for speed comes with before and after figures measured by the same rules
- Dependencies and CI actions are pinned by full commit hash
