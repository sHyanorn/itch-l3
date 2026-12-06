# v3 development: results

Plan: PLAN.md beside this file, committed at `7cf6123` before any change or run.

## Step 1: the reference-number probe

`itchl3_ref_probe` at `106089e`, `native` build of a clean clone, run by `code/probe.sh` on 2026-12-06 from 23:11:40Z to 23:13:25Z at nice 19, while another task's job held the machine (no timing). Records in `probe/`: `bx.json`, `main.json`, `synth.json`, each file's `/usr/bin/time` output and the run log lines of the main file's run. The home directory is written as `~` in the committed copies, so the SHA-256 in `itchl3-runlog.jsonl` is that of `main.json` as written, before that change.

- The synthetic day gives the page counts computed by hand in `code/probe_synth.py`.
- Peak of live orders: 76,126 on BX and 1,924,078 on the main file, equal to the correctness runs'.
- Largest reference: 89,116,748 on BX and 308,631,072 on the main file, both below 2^32. Orders added: 13,996,869 and 140,270,523; of them 9,243,152 and 102,516,294 have a reference not above every earlier one.

Peak pages holding a live order, and the bytes they take with the page table for references below 2^32 (4 bytes per reference and per table entry):

| References per page | BX peak pages | BX MiB | Main peak pages | Main MiB |
|---|---|---|---|---|
| 512 | 25,723 | 82.2 | 262,674 | 545.0 |
| 1,024 | 20,756 | 97.1 | 189,644 | 756.8 |
| 2,048 | 15,841 | 131.8 | 123,241 | 970.8 |
| 4,096 | 11,484 | 183.4 | 70,185 | 1,100.6 |
| 8,192 | 7,664 | 241.5 | 36,957 | 1,156.9 |
| 16,384 | 4,652 | 291.8 | 18,706 | 1,170.1 |

By the page-size rule of PLAN.md, the main file's fewest peak bytes: 512 references per page (2^9), 571,510,784 bytes. Below 1.5 GiB, so the stage goes on. The minimum lies at the smallest size measured; the rule considers only 2^9 to 2^14 and is not changed.
