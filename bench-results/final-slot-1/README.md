# Benchmark slot 1 on the final file

These are the files that `scripts/bench_slot.sh` wrote for the slot of 2026-12-04, 01:52:36Z to 02:41:52Z UTC, on `12302019.NASDAQ_ITCH50.gz`. Beside them is `precheck-windows.txt`, which `scripts/precheck.ps1` wrote on Windows just before the slot. Its line ends were changed from CRLF to LF.

One change was made by script before publishing. In the precheck line of `machine.txt`, the WSL user's home path is written `/home/user`. No other file differs from what the slot wrote. The runs were started with relative paths, so the run files hold no home path. Each run's JSON file matches the SHA-256 in its end line in `bench-results/final/runs.jsonl`.

`bench-results/final/check.json` is the report of `itchbook check` on the same file. On Linux, `python3 tools/bench_summary.py summary bench-results/final-slot-1 bench-results/final/check.json` rewrites `summary.json` from it byte for byte.

Both builds are at 416edac, the commit that the tag `protocol-freeze` points to. The precheck passed on its first attempt (`precheck.txt`). WSL had been up for 362 s, its 1-minute load average was 0.00, and the Windows check was written 4 s before. All 78 runs were valid and none was repeated (`runs.jsonl`).

The busy check of PROTOCOL.md section 6.7 sees only WSL. During the slot, every other WSL job was held off. Work on the Windows side was not stopped and was not measured.
