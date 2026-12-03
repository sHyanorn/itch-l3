# Benchmark slot 1 on the development file

The files of the slot of 2026-12-03 on `20191230.BX_ITCH_50.gz`, as `scripts/bench_slot.sh` wrote them, with two replacements made by script before publishing: every home path of the WSL user is written `/home/user`, and the machine's host name `laptop`. Nothing else differs from the files the slot wrote.

`slot.check.json` is the report of `itchbook check` on the same file that the slot used (same replacements); with it, `python3 tools/bench_summary.py summary bench-results/dev-slot-1 bench-results/dev-slot-1/slot.check.json` rewrites `summary.json` byte for byte.

The WSL instance had been up about 1 s when `scripts/precheck.sh` read its load average (`precheck.txt`: process 1 and every service at an elapsed time of 1 s), so the 0.44 it passed covers no full minute, and the first warm-up run, `decode-memcpy`, was invalid with the other vCPUs busy for 16.4% of its wall time (680,000,000 of 4,144,684,428 ns, `runs.jsonl`); every run used for figures passed its own busy check of PROTOCOL.md section 6.7, and since this slot `scripts/precheck.sh` fails while WSL has been up for less than 300 s.
