# Data

This repository holds no market data and no row-level data derived from it. It holds code, synthetic test messages, counts, timings, agreement rates and the hashes of the input files. The one gzip file it holds, `examples/sample.itch.gz`, is the synthetic day of 2,018 messages that the README examples read, written by `comparison/diff/synth_day.py --messages 2000`.

## Files

Version 1 used two files of one trading day, 2019-12-30, from the sample directory that Nasdaq publishes at https://emi.nasdaq.com/ITCH/ (no account needed). Sizes are those the directory lists.

| Role | File | Bytes | Checksum file | Market |
|---|---|---|---|---|
| Development | [`20191230.BX_ITCH_50.gz`](https://emi.nasdaq.com/ITCH/Nasdaq%20BX%20ITCH/20191230.BX_ITCH_50.gz) | 390,561,039 | `20191230.BX_ITCH_50.gz.md5sum`, 70 bytes | Nasdaq BX |
| Final | [`12302019.NASDAQ_ITCH50.gz`](https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/12302019.NASDAQ_ITCH50.gz) | 3,524,013,057 | `12302019.NASDAQ_ITCH50.gz.md5sum`, 72 bytes | The Nasdaq Stock Market |

Version 2 of PROTOCOL.md holds out two files of a later day, 2020-01-30, from the same directory. They are downloaded and hashed, and were never decompressed or decoded before the tag `protocol-v2` (PROTOCOL.md version 2, sections 1.3 and 1.4). Only a clean build of `itchl3` that contains the tag writes runs on them to the run log; any other build reads them off the record (D045). From version 2 on, both files of 2019-12-30 are development files.

| Role | File | Bytes | Checksum file | Market |
|---|---|---|---|---|
| Held out | [`20200130.BX_ITCH_50.gz`](https://emi.nasdaq.com/ITCH/Nasdaq%20BX%20ITCH/20200130.BX_ITCH_50.gz) | 721,906,618 | `20200130.BX_ITCH_50.gz.md5sum`, not served | Nasdaq BX |
| Held out | [`01302020.NASDAQ_ITCH50.gz`](https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/01302020.NASDAQ_ITCH50.gz) | 5,597,158,940 | `01302020.NASDAQ_ITCH50.gz.md5sum`, not served | The Nasdaq Stock Market |

Version 3 of PROTOCOL.md holds out one file of 2025-11-28 from the same directory. It was not downloaded before the tag `protocol-v3` (PROTOCOL.md version 3, sections 1.3 and 1.4). `itchl3` knows it by its name or its size; only a clean build that contains that tag writes runs on it to the run log, and any other build reads it off the record (D045). From version 3 on, the files of 2020-01-30 are development files too.

| Role | File | Bytes | Checksum file | Market |
|---|---|---|---|---|
| Held out | [`S112825-v50.txt.gz`](https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/S112825-v50.txt.gz) | 4,735,308,661 | `S112825-v50.txt.done`, 66 bytes; no `.md5sum` listed | The Nasdaq Stock Market |

Its hashes, message count and uncompressed size are entered below after the tag, from the pod that downloads it first (PROTOCOL.md version 3, section 3). It falls under the specification's revision of April 28, 2023, which adds the message `O` (SPEC.md section 4).

The Python package's daily bars were also compared on two files of 2019-01-30, which hold broken trades (D059) and belong to no protocol:

| Role | File | Bytes | SHA-256 | Market |
|---|---|---|---|---|
| Broken trades | [`01302019.NASDAQ_ITCH50.gz`](https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/01302019.NASDAQ_ITCH50.gz) | 4,764,426,091 | 8c97b5b13bc451c012c2466fb7e258da134dab29aa47b67fe7b0088c78e870be | The Nasdaq Stock Market |
| Broken trades | [`20190130.BX_ITCH_50.gz`](https://emi.nasdaq.com/ITCH/Nasdaq%20BX%20ITCH/20190130.BX_ITCH_50.gz) | 1,097,205,622 | b581ad9a3b2cea24927b54bf977c12484e20c047b0aed2d3fa46deea9fc2812c | Nasdaq BX |

LOBSTER's files were timed and the queues of `orders` counted (D064, D066) on a file of 2019-10-30, which belongs to no protocol either. The package was also timed on it beside itch-book (BENCHMARKS.md, section 20):

| Role | File | Bytes | SHA-256 | Market |
|---|---|---|---|---|
| Queues and LOBSTER's files | [`10302019.NASDAQ_ITCH50.gz`](https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/10302019.NASDAQ_ITCH50.gz) | 3,872,931,242 | 0ad86b61a0eb7f1bce2cffca0e08c8658026451c68657ea6b06f61ff3710b999 | The Nasdaq Stock Market |

Each file is gzip-compressed, as its name says. The framing inside is expected to be BinaryFILE: every message preceded by a two-byte big-endian length, and a message of length zero marking the end of the session ([BinaryFILE 1.00](https://web.archive.org/web/20101010034816id_/http://nasdaqtrader.com/content/technicalSupport/specifications/dataproducts/binaryfile.pdf)). Nasdaq's description of its historical FTP service says that service's TotalView-ITCH 5.0 files are processed with the BinaryFile protocol ([ITCHFTP](https://web.archive.org/web/20150316033823id_/http://nasdaqtrader.com/content/technicalSupport/specifications/dataproducts/ITCHFTP.pdf)); those files are reached with an account and named differently (`SMMDDYY-v50.txt.gz`). That the two sample files use the same framing is checked by C1 on the first read, and whether they end with the zero-length message by C4 (PROTOCOL.md section 3).

On 2027-01-01 the directory also listed eight later days of the main market, 2025-12-08 to 12 and 2025-12-16 to 18 by their names, of 7.9 to 12.8 GB each. None of them was fetched for this repository.

The messages follow Nasdaq TotalView-ITCH 5.0 and BX TotalView-ITCH 5.0. The BX specification gives the same field offsets for the messages it defines; the revision read here, archived on 2017-09-15, defines two fewer, with no IPO Quoting Period Update and no Operational Halt message. The decoder accepts all types of the Nasdaq specification on both files. The specifications are read from the copies the Internet Archive holds: [TotalView-ITCH 5.0, revision of May 3, 2018](https://web.archive.org/web/20190713085337id_/https://www.nasdaqtrader.com/content/technicalsupport/specifications/dataproducts/NQTVITCHspecification.pdf), the revision in force on 2019-12-30, and [BX TotalView-ITCH 5.0](https://web.archive.org/web/20170915195426id_/http://nasdaqtrader.com/content/technicalsupport/specifications/dataproducts/BXTVITCHSpecification.pdf).

In version 1 the BX file is the development file: code, checks, exception classes and R2 mechanisms are worked out on it. The Nasdaq file was decompressed and decoded only after the tag `protocol-freeze` was pushed (PROTOCOL.md sections 1.3 and 1.4); only a clean build of `itchl3` that contains the tag writes runs on it to the run log, and any other build reads it off the record (D045).

## Getting the files

`scripts/fetch.sh` fetches one file at a time, each as a whole file over a single HTTPS request, with no range requests and no retries; any status other than 200 for a data file stops it. Before the data file it requests, once, the checksum file the directory lists beside it (`.md5sum`): an answer of 200 must state the MD5 computed here, or the download is deleted and the script stops; an answer of 404, which the host gave for the checksum files of both files on 2026-12-03, is recorded and the script goes on; any other answer stops it. The script requires the size in the table above and records the MD5, the SHA-256 and the SHA-256 of the first MiB that it computes; `itchl3 check` then verifies the CRC-32 and length of every gzip member (C2). The BX file is fetched and checked before the Nasdaq file is requested. `scripts/fetch.sh held-out-bx` and `held-out-main` fetch the held-out files the same way, into the directory named by `ITCH_HELD_OUT`, the BX file first; they are only hashed there. `scripts/fetch.sh held-out-v3` fetches the file of 2025-11-28 into the directory named by `ITCH_HELD_OUT_V3`, and only from a tree whose commit contains the tag `protocol-v3`. It first requests the `.done` file the directory lists beside it, at most 4 KiB: with 200 it records the file's size, its SHA-256, its text and the digests it states before comparing anything; with 404 it records the answer and goes on; any other answer stops it. A digest is a longest run of exactly 32 or exactly 64 hexadecimal digits in the file. Each is compared with the MD5 and the SHA-256 computed from the download and, if it is neither, from the download's decompressed stream, and the record says which of the four it equals. One that equals none of them is recorded as differing, and the download is kept if gzip decompresses it whole; otherwise the download is deleted and the script stops. `scripts/fetch.sh done-format NAME` requests the `.done` file of another day, at most 4 KiB, and records the same; it refuses the held-out day's name. Before the tag `protocol-v3` it is run on a pod for up to three days, to learn what such a file holds (PROTOCOL.md version 3, section 10.5). The host's rate limits are not published, so nothing else is requested from it.

| File | MD5 (computed here) | SHA-256 | SHA-256 of the first MiB | Messages | Uncompressed bytes |
|---|---|---|---|---|---|
| `20191230.BX_ITCH_50.gz` | 343ce64e5c0eb20c270ed65ad91bdbe5 | b7a56dafeaa8300308e24828b21f5595909b0fff3b5182b5c2f160917f76302f | 431a46810bd6b773468c57333ad1d3bd7a6c0484502e77e737ff69be32d36dd0 | 29,156,757 | 862,946,629 |
| `12302019.NASDAQ_ITCH50.gz` | 23514ef98821448a3f8f4c5b4095f3f5 | ef03df46a27e6bda4dead017f84c2e3979df7211f02c7868b51d53fceb99c689 | 25cc37f670f9b742e5fe3837845a22272cbb1b983001b0693911196559d02d69 | 268,744,780 | 8,251,407,909 |
| `20200130.BX_ITCH_50.gz` | 94800963da8c79c587d1b38c70bbf39f | 88441729b65575d518b3e9132925a91f994182af9b5b45b60218296be0c257a8 | 49cd0a8feceb3591b4682d2ad623977092ee2f20cf331d0be95fab1edc665078 | not read before the tag `protocol-v2` | not read before the tag `protocol-v2` |
| `01302020.NASDAQ_ITCH50.gz` | baa0a7dfbf4384841a01594cd931e5c0 | 8f5399155242f8d84338c36fdd78a47c0b0aa3df5707829b20c5158c258364c6 | dc548ebe9347db57ebebb91d4f511905bd296e194e7860d572aa7c788b6ab1b9 | not read before the tag `protocol-v2` | not read before the tag `protocol-v2` |
| `S112825-v50.txt.gz` | 65ef35f77892ba5833ac9c24d5b970c8 | e965ea6f9779c1b5d7b74de4549836ffe29a5f6ff64bb7894186a6f6404baaa4 | e352e4ffd2c30a4c6d2e965741ed7fb5ce0d39da215e091447ee7dfe8d210540 | 353,357,889 | 11,269,366,583 |

No MD5 here was checked against a published value: the host answered 404 for the checksum files of all four files of 2019 and 2020. The held-out BX file was fetched on 2026-12-04 from 17:30:46Z to 17:38:26Z, and the held-out Nasdaq file from 17:38:26Z to 18:07:33Z. From a build without the tag `protocol-v2`, `itchl3 check`, `itchl3 inflate` and `itchl3 bench` each refused each file with exit status 3 and wrote nothing, and `itchl3 check` refused each under another name (17:52:08Z for BX, 18:07:37Z for Nasdaq). It also refused a copy of the BX file's first 2,000,000 bytes under another name, by its first-MiB hash. The same test on the Nasdaq file ran at 18:07:37Z from a build that did not yet hold that file's first-MiB hash: `itchl3 check` decompressed and decoded the copy of its first 2,000,000 bytes, stopped at the copy's cut end with exit status 1, and wrote a report; the report and the log of the run's standard error were deleted unread, and no run log recorded the run. At 18:08:39Z a build of the uncommitted change that adds the hash to the guard refused the same copy with exit status 3; the change was committed as `c73d5dc` at 18:10:03Z. PROTOCOL.md version 2 section 1.3 records the run's command, the deletion times and the commits before it, as a deviation.

The file of 2025-11-28 was fetched by the first pod H (6xeb8o4qw4zti0, EUR-IS-1) on 2026-12-14 from 03:11:15Z to 03:17:36Z, after the tag `protocol-v3`. Its size matched the listing. The host answered 404 for `S112825-v50.txt.done`, which the directory had listed at 66 bytes, and for `S112825-v50.txt.gz.md5sum`, so its MD5 was checked against no published value either (`bench-results/held-out-v3/fetch/`). Messages and uncompressed bytes are those of the correctness run's report. The timing pods use the file only if its SHA-256 is the one above (PROTOCOL.md version 3, section 3).

The files are kept outside the repository: the development file in the directory named by `ITCH_DATA`, the final file in its own directory named by `ITCH_FINAL`, the held-out files of version 2 in theirs, named by `ITCH_HELD_OUT`, and the held-out file of version 3 in its own, named by `ITCH_HELD_OUT_V3`, or by `ITCH_HELD_OUT_V4` when version 4 fetches it (PROTOCOL.md version 4, section 1.3). `.gitignore` excludes `*.gz`, apart from `examples/sample.itch.gz`, `*.csv` and `data/`.

## Terms

The directory pages at emi.nasdaq.com state no terms of use, and no licence was found for these files. Nasdaq's data policy pages could not be read on 2026-12-03 (they return a security check page). The files are therefore never passed from one computer to another. The files of 2019 and 2020 are used on the laptop, and any file on a rented machine only if that machine fetches it itself, whole, from emi.nasdaq.com; there they are deleted with the machine, together with everything derived from them there, except the figures and run log lines listed below as published, which are copied out first. Under version 3 these leave a rented machine as lines of its log, in a pack that may hold only small text records (PROTOCOL.md version 3, section 10.4). Nothing published here contains them or lets them be rebuilt:

- Published: hashes of the input files, message counts by type and by symbol, counts and rates of the checks in PROTOCOL.md, timings, memory figures, the run logs of the final file and of the held-out files (`bench-results/held-out/runs.jsonl`, `bench-results/held-out-v3/runs.jsonl`), and the symbols of R-b with their row counts and agreement rates.
- Not published: messages, prices, sizes, order reference numbers, timestamps of single messages, book snapshots, or the rows written by `itchl3 dump` and by the reference implementations. These rows, the decompressed copies written for martinobdl/ITCH and for any comparison with other implementations, and the intermediate file that MeatPy's `ITCH50Writer` writes stay on the computer that made them and are deleted after the comparison.

## Reference implementations

PROTOCOL.md section 5 runs two open-source implementations on the same files. They are fetched as published and not copied into this repository:

| Implementation | Version | Licence | Source |
|---|---|---|---|
| martinobdl/ITCH (C++) | commit `2c3ab0305ab51788ce3283d176e13d6b2910e62b`, 2021-10-22 | Apache-2.0 | https://github.com/martinobdl/ITCH |
| MeatPy (Python) | 0.5.0, wheel SHA-256 `449203dfddd238bcea4341112d329b57d1c9e426ca5a318044fc7b7564d3d1ad` | BSD-3-Clause | https://pypi.org/project/meatpy/0.5.0/ |

martinobdl/ITCH's wrapper script `BookConstructor.sh` requests the stock locate list from emi.nasdaq.com (line 177 of the script at that commit) and copies the input to `/tmp`; it is not used. Its binary is run directly on the decompressed copy that `itchl3 inflate` writes.
