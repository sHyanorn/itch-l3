# Benchmark slot 1 on the development file

The files of the slot of 2026-12-03 on `20191230.BX_ITCH_50.gz`, as `scripts/bench_slot.sh` wrote them, with two replacements made by script before publishing: every home path of the WSL user is written `/home/user`, and the machine's host name `laptop`. Nothing else differs from the files the slot wrote.

`slot.check.json` is the report of `itchbook check` on the same file that the slot used (same replacements); with it, `python3 tools/bench_summary.py summary bench-results/dev-slot-1 bench-results/dev-slot-1/slot.check.json` rewrites `summary.json` byte for byte.
