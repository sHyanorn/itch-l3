#!/usr/bin/env python3
"""Carries a pod's records through its log (PROTOCOL.md version 3, section 10.4).

Usage: logpack.py pack ROOT PACK [--level core|full|all]
       logpack.py emit PACK [--name NAME] [--width N]
       logpack.py unpack LOG OUT_DIR [--name NAME]
       logpack.py check LOG [--name NAME]

A stopped pod keeps no log and no file, so its records leave it as lines of its log while it still
runs, and are checked by their SHA-256 where they are read.

pack: writes ROOT/MANIFEST.txt, one `sha256sum` line per file under ROOT with its size, then the
xz-compressed tar PACK of the files the level names and prints its SHA-256. Level core leaves out
every file in a directory named runs and every file larger than 1 MiB; full leaves out the files
larger than 1 MiB; all leaves out the files larger than 8 MiB, which no level holds. A file left
out is still in the manifest. The pack holds no data: every file under ROOT has to be a regular
file named .txt, .json, .jsonl, .stderr or .host; a member may not start with the gzip magic
number or hold the value of an environment variable whose name looks like a credential's. The
pack's members carry no time, owner or mode of the files.

emit: prints PACK as lines of the form
  ITCHL3-PACK NAME BEGIN bytes=B sha256=H lines=K
  ITCHL3-PACK NAME I/K C TEXT      I from 1; C the first 8 hex digits of TEXT's SHA-256
  ITCHL3-PACK NAME END sha256=H
where the TEXTs in order are the pack in base64.

unpack: reads those lines from LOG, whatever stands before them on a line, any number of times
over; requires every line of the newest BEGIN's count with its check, and the SHA-256 of the
whole; then applies pack's rules to the members and extracts them into OUT_DIR, which must not
exist. Lines that are missing or fail their check are listed, and nothing is extracted.

check: the same reading of the lines and of the SHA-256 of the whole, for bytes that are no pack.
"""

import argparse
import base64
import hashlib
import io
import os
import re
import sys
import tarfile

SUFFIXES = (".txt", ".json", ".jsonl", ".stderr", ".host")
FILE_LIMIT = 8 << 20
LEVEL_LIMIT = 1 << 20
MANIFEST = "MANIFEST.txt"
LINE = re.compile(r"ITCHL3-PACK (\S+) (\d+)/(\d+) ([0-9a-f]{8}) ([A-Za-z0-9+/=]+)")
BEGIN = re.compile(r"ITCHL3-PACK (\S+) BEGIN bytes=(\d+) sha256=([0-9a-f]{64}) lines=(\d+)")


class Refused(Exception):
    pass


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def credentials():
    """The values of the environment variables whose names look like a credential's."""
    return [v.encode() for k, v in os.environ.items()
            if re.search("key|token|secret|pass", k, re.IGNORECASE) and len(v) >= 8]


def check_name(name):
    if not name.endswith(SUFFIXES):
        raise Refused(f"{name} is not named {', '.join(SUFFIXES)}")


def check_member(name, data, secrets):
    check_name(name)
    if len(data) > FILE_LIMIT:
        raise Refused(f"{name} is larger than 8 MiB")
    if data[:2] == b"\x1f\x8b":
        raise Refused(f"{name} is gzip data")
    if any(s in data for s in secrets):
        raise Refused(f"{name} holds the value of an environment variable that looks like a credential")


def sha256_of_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def files_under(root):
    found = []
    for directory, subdirs, names in os.walk(root):
        subdirs.sort()
        for entry in subdirs + names:
            path = os.path.join(directory, entry)
            if os.path.islink(path) or not (os.path.isdir(path) or os.path.isfile(path)):
                raise Refused(f"{os.path.relpath(path, root)} is not a regular file")
        found += [os.path.relpath(os.path.join(directory, n), root) for n in names]
    return sorted(f for f in found if f != MANIFEST)


def in_level(name, size, level):
    if level == "all":
        return True
    if size > LEVEL_LIMIT:
        return False
    return level == "full" or "runs" not in name.split(os.sep)[:-1]


def pack(root, out, level):
    secrets = credentials()
    lines, members, too_large = [], {}, []
    for name in files_under(root):
        path = os.path.join(root, name)
        size = os.path.getsize(path)
        if size > FILE_LIMIT:
            # No pack holds it: its line of the manifest is what leaves the pod.
            check_name(name)
            lines.append(f"{sha256_of_file(path)}  {name}  {size}\n")
            too_large.append(name)
            continue
        with open(path, "rb") as f:
            data = f.read()
        check_member(name, data, secrets)
        lines.append(f"{sha256(data)}  {name}  {len(data)}\n")
        if in_level(name, len(data), level):
            members[name] = data
    if not lines:
        raise Refused(f"{root} holds no file")
    members[MANIFEST] = "".join(lines).encode()
    with open(os.path.join(root, MANIFEST), "wb") as f:
        f.write(members[MANIFEST])
    packed = io.BytesIO()
    with tarfile.open(fileobj=packed, mode="w:xz", format=tarfile.USTAR_FORMAT, preset=9) as tar:
        for name in sorted(members):
            info = tarfile.TarInfo(name)
            info.size = len(members[name])
            info.mode = 0o644
            tar.addfile(info, io.BytesIO(members[name]))
    with open(out, "wb") as f:
        f.write(packed.getvalue())
    print(f"level: {level}")
    print(f"files: {len(members)} of {len(lines) + 1}")
    for name in too_large:
        print(f"larger than 8 MiB, in the manifest only: {name}")
    print(f"bytes: {len(packed.getvalue())}")
    print(f"sha256: {sha256(packed.getvalue())}")


def emit(path, name, width):
    with open(path, "rb") as f:
        data = f.read()
    text = base64.b64encode(data).decode()
    chunks = [text[i:i + width] for i in range(0, len(text), width)]
    digest = sha256(data)
    print(f"ITCHL3-PACK {name} BEGIN bytes={len(data)} sha256={digest} lines={len(chunks)}")
    for i, chunk in enumerate(chunks, 1):
        print(f"ITCHL3-PACK {name} {i}/{len(chunks)} {sha256(chunk.encode())[:8]} {chunk}")
    print(f"ITCHL3-PACK {name} END sha256={digest}", flush=True)


def read_pack(log, name):
    """The pack's bytes from the lines of the newest BEGIN of this name (or of the only name)."""
    with open(log, errors="replace") as f:
        text = f.read()
    begins = [m for m in BEGIN.finditer(text) if name in (None, m.group(1))]
    if not begins:
        raise Refused("no BEGIN line" + (f" of the pack {name}" if name else ""))
    name, size, digest, count = begins[-1].group(1), int(begins[-1].group(2)), begins[-1].group(3), int(begins[-1].group(4))
    chunks, bad = {}, set()
    for m in LINE.finditer(text):
        if m.group(1) != name or int(m.group(3)) != count:
            continue
        index, chunk = int(m.group(2)), m.group(5)
        if sha256(chunk.encode())[:8] != m.group(4):
            bad.add(index)
        elif chunks.setdefault(index, chunk) != chunk:
            raise Refused(f"line {index} stands twice with different text, both passing their check")
    missing = [i for i in range(1, count + 1) if i not in chunks]
    if missing:
        failed = sorted(bad & set(missing))
        raise Refused(f"{len(missing)} of {count} lines are missing or fail their check: "
                      f"{' '.join(map(str, missing))}" + (f" (failing: {' '.join(map(str, failed))})" if failed else ""))
    data = base64.b64decode("".join(chunks[i] for i in range(1, count + 1)), validate=True)
    if len(data) != size or sha256(data) != digest:
        raise Refused(f"the lines give {len(data)} bytes with SHA-256 {sha256(data)}; BEGIN says {size} and {digest}")
    return name, data


def unpack(log, out, name):
    name, data = read_pack(log, name)
    if os.path.lexists(out):
        raise Refused(f"{out} exists")
    secrets = credentials()
    members = {}
    with tarfile.open(fileobj=io.BytesIO(data), mode="r:xz") as tar:
        for info in tar:
            parts = info.name.split("/")
            if not info.isreg() or info.name.startswith("/") or ".." in parts or "" in parts:
                raise Refused(f"member {info.name!r} is not a regular file under the pack's root")
            members[info.name] = tar.extractfile(info).read()
    for member, content in members.items():
        if member != MANIFEST:
            check_member(member, content, secrets)
    listed = {}
    for line in members.get(MANIFEST, b"").decode().splitlines():
        digest, member, _ = line.split("  ")
        listed[member] = digest
    for member, content in members.items():
        if member != MANIFEST and listed.get(member) != sha256(content):
            raise Refused(f"{member} is not the file the manifest lists")
    for member, content in members.items():
        path = os.path.join(out, member)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(content)
    print(f"pack: {name}")
    print(f"files: {len(members)} of {len(listed) + 1}")
    print(f"bytes: {len(data)}")
    print(f"sha256: {sha256(data)}")


def main():
    ap = argparse.ArgumentParser(usage=__doc__)
    sub = ap.add_subparsers(dest="command", required=True)
    p = sub.add_parser("pack")
    p.add_argument("root")
    p.add_argument("pack")
    p.add_argument("--level", choices=["core", "full", "all"], default="full")
    e = sub.add_parser("emit")
    e.add_argument("pack")
    e.add_argument("--name", default="records")
    e.add_argument("--width", type=int, default=240)
    u = sub.add_parser("unpack")
    u.add_argument("log")
    u.add_argument("out")
    u.add_argument("--name")
    c = sub.add_parser("check")
    c.add_argument("log")
    c.add_argument("--name")
    args = ap.parse_args()
    try:
        if args.command == "pack":
            pack(args.root, args.pack, args.level)
        elif args.command == "emit":
            emit(args.pack, args.name, args.width)
        elif args.command == "check":
            name, data = read_pack(args.log, args.name)
            print(f"{name}: {len(data)} bytes, sha256 {sha256(data)}")
        else:
            unpack(args.log, args.out, args.name)
    except Refused as e:
        print(f"logpack.py: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
