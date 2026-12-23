"""T1: the golden messages of tests/test_messages.cpp, one of each of the 23 types, read from a
gzip file; every column of every type is checked, its name, its dtype and its value.

Run: python3 -m unittest discover -s python/tests
"""

import gzip
import os
import re
import struct
import tempfile
import unittest

import itchl3
import numpy as np
from days import ROOT

# Offsets 0 to 10 of every message: type, stock locate 0x012A, tracking number 0x0307, timestamp
# 0x123456789ABC.
LOCATE, TRACKING, TIMESTAMP = 0x012A, 0x0307, 0x123456789ABC


def h(hex_bytes):
    return bytes.fromhex(hex_bytes)


# Each type with the bytes after its header, as the C++ test writes them, and its fields in the
# order of the struct: name, dtype, value. The last level of V stays below 2^63, as its column is int64.
GOLDEN = [
    ("S", b"Q", [("event_code", "S1", b"Q")]),
    ("R", b"AAPL    QD" + h("00000064") + b"YCZ PNI1E" + h("00000003") + b"V", [
        ("stock", "S8", b"AAPL    "),
        ("market_category", "S1", b"Q"),
        ("financial_status", "S1", b"D"),
        ("round_lot_size", "i8", 100),
        ("round_lots_only", "S1", b"Y"),
        ("issue_classification", "S1", b"C"),
        ("issue_subtype", "S2", b"Z "),
        ("authenticity", "S1", b"P"),
        ("short_sale_threshold", "S1", b"N"),
        ("ipo_flag", "S1", b"I"),
        ("luld_reference_price_tier", "S1", b"1"),
        ("etp_flag", "S1", b"E"),
        ("etp_leverage_factor", "u4", 3),
        ("inverse_indicator", "S1", b"V"),
    ]),
    ("H", b"MSFT    T LUDP", [
        ("stock", "S8", b"MSFT    "),
        ("trading_state", "S1", b"T"),
        ("reserved", "S1", b" "),
        ("reason", "S4", b"LUDP"),
    ]),
    ("Y", b"ZVZZT   1", [("stock", "S8", b"ZVZZT   "), ("reg_sho_action", "S1", b"1")]),
    ("L", b"NITEQQQ     YNA", [
        ("mpid", "S4", b"NITE"),
        ("stock", "S8", b"QQQ     "),
        ("primary_market_maker", "S1", b"Y"),
        ("market_maker_mode", "S1", b"N"),
        ("market_participant_state", "S1", b"A"),
    ]),
    ("V", h("0000000102030405" "1000000000000001" "7FFFFFFFFFFFFFFE"), [
        ("level1", "i8", 0x0000000102030405),
        ("level2", "i8", 0x1000000000000001),
        ("level3", "i8", 0x7FFFFFFFFFFFFFFE),
    ]),
    ("W", b"2", [("breached_level", "S1", b"2")]),
    ("K", b"NEWCO   " + h("00008CA0") + b"A" + h("000249F0"), [
        ("stock", "S8", b"NEWCO   "),
        ("release_time", "u4", 36_000),
        ("release_qualifier", "S1", b"A"),
        ("ipo_price", "i8", 150_000),
    ]),
    ("J", b"TSLA    " + h("00000001" "00000100" "00010000" "01000000"), [
        ("stock", "S8", b"TSLA    "),
        ("reference_price", "i8", 1),
        ("upper_price", "i8", 0x100),
        ("lower_price", "i8", 0x10000),
        ("extension", "u4", 0x1000000),
    ]),
    ("h", b"IBM     BH", [
        ("stock", "S8", b"IBM     "),
        ("market_code", "S1", b"B"),
        ("action", "S1", b"H"),
    ]),
    ("A", h("0102030405060708") + b"S" + h("0000012C") + b"AAPL    " + h("77359400"), [
        ("ref", "u8", 0x0102030405060708),
        ("side", "S1", b"S"),
        ("shares", "i8", 300),
        ("stock", "S8", b"AAPL    "),
        ("price", "i8", 2_000_000_000),
    ]),
    ("F", h("0000000000000009") + b"B" + h("FFFFFFFF") + b"AAPL    " + h("0016E360") + b"GSCO", [
        ("ref", "u8", 9),
        ("side", "S1", b"B"),
        ("shares", "i8", 4_294_967_295),
        ("stock", "S8", b"AAPL    "),
        ("price", "i8", 1_500_000),
        ("attribution", "S4", b"GSCO"),
    ]),
    ("E", h("0000000000000009" "00000064" "8000000000000001"), [
        ("ref", "u8", 9),
        ("shares", "i8", 100),
        ("match", "u8", 0x8000000000000001),
    ]),
    ("C", h("0000000000000009" "00000032" "0000000000000002") + b"N" + h("0016E361"), [
        ("ref", "u8", 9),
        ("shares", "i8", 50),
        ("match", "u8", 2),
        ("printable", "S1", b"N"),
        ("price", "i8", 1_500_001),
    ]),
    ("X", h("0000000000000009" "0000000A"), [("ref", "u8", 9), ("shares", "i8", 10)]),
    ("D", h("FFEEDDCCBBAA9988"), [("ref", "u8", 0xFFEEDDCCBBAA9988)]),
    ("U", h("0000000000000009" "000000000000000A" "000000C8" "0016DF78"), [
        ("old_ref", "u8", 9),
        ("new_ref", "u8", 10),
        ("shares", "i8", 200),
        ("price", "i8", 1_499_000),
    ]),
    ("P", h("0000000000000000") + b"B" + h("000003E8") + b"SPY     " + h("0030D400" "0000000000000003"), [
        ("ref", "u8", 0),
        ("side", "S1", b"B"),
        ("shares", "i8", 1000),
        ("stock", "S8", b"SPY     "),
        ("price", "i8", 3_200_000),
        ("match", "u8", 3),
    ]),
    ("Q", h("0000000100000000") + b"SPY     " + h("0030D401" "0000000000000004") + b"O", [
        ("shares", "i8", 0x100000000),
        ("stock", "S8", b"SPY     "),
        ("price", "i8", 3_200_001),
        ("match", "u8", 4),
        ("cross_type", "S1", b"O"),
    ]),
    ("B", h("0000000000000004"), [("match", "u8", 4)]),
    ("I", h("00000000000186A0" "0000000000001388") + b"BAAPL    "
     + h("00000001" "00000002" "00000003") + b"CL", [
        ("paired_shares", "i8", 100_000),
        ("imbalance_shares", "i8", 5_000),
        ("imbalance_direction", "S1", b"B"),
        ("stock", "S8", b"AAPL    "),
        ("far_price", "i8", 1),
        ("near_price", "i8", 2),
        ("current_reference_price", "i8", 3),
        ("cross_type", "S1", b"C"),
        ("price_variation_indicator", "S1", b"L"),
    ]),
    ("N", b"AAPL    A", [("stock", "S8", b"AAPL    "), ("interest_flag", "S1", b"A")]),
    ("O", b"ZVZZT   Y" + h("000186A0" "00030D40" "000249F0" "0000218D8C5F1E00" "000222E0"
                           "00027100"), [
        ("stock", "S8", b"ZVZZT   "),
        ("open_eligibility_status", "S1", b"Y"),
        ("minimum_allowable_price", "i8", 100_000),
        ("maximum_allowable_price", "i8", 200_000),
        ("near_execution_price", "i8", 150_000),
        ("near_execution_time", "u8", 0x0000218D8C5F1E00),
        ("lower_price_range_collar", "i8", 140_000),
        ("upper_price_range_collar", "i8", 160_000),
    ]),
]
LENGTHS = {"S": 12, "R": 39, "H": 25, "Y": 20, "L": 26, "V": 35, "W": 12, "K": 28, "J": 35,
           "h": 21, "A": 36, "F": 40, "E": 31, "C": 36, "X": 23, "D": 19, "U": 35, "P": 44,
           "Q": 40, "B": 19, "I": 50, "N": 20, "O": 48}


def message(mtype, body):
    return mtype.encode() + struct.pack(">HH", LOCATE, TRACKING) + TIMESTAMP.to_bytes(6, "big") + body


class Decoding(unittest.TestCase):
    def setUp(self):
        fd, self.path = tempfile.mkstemp(suffix=".gz")
        os.close(fd)
        self.addCleanup(os.remove, self.path)

    def test_every_column_of_the_23_types(self):
        self.assertEqual(len(GOLDEN), 23)
        with gzip.open(self.path, "wb") as f:
            for mtype, body, _ in GOLDEN:
                payload = message(mtype, body)
                self.assertEqual(len(payload), LENGTHS[mtype], mtype)
                f.write(struct.pack(">H", len(payload)) + payload)
        batch = itchl3.Reader(self.path).read()
        self.assertEqual(sorted(batch), sorted(t for t, _, _ in GOLDEN))
        for index, (mtype, _, fields) in enumerate(GOLDEN):
            header = [("index", "u8", index), ("locate", "u2", LOCATE),
                      ("tracking", "u2", TRACKING), ("timestamp", "u8", TIMESTAMP)]
            columns = batch[mtype]
            with self.subTest(type=mtype):
                self.assertEqual(list(columns), [name for name, _, _ in header + fields])
                for name, dtype, value in header + fields:
                    self.assertEqual(columns[name].dtype, np.dtype(dtype), name)
                    self.assertEqual(columns[name].tolist(), [value], name)

    def test_api_md_lists_the_columns_of_every_type(self):
        text = (ROOT / "docs" / "API.md").read_text(encoding="utf-8")
        table = text.split("### The columns of each message type\n")[1].split("\n### ")[0]
        rows = dict(re.findall(r"^\| `(\w)` \| [^|]+ \| (.*) \|$", table, re.MULTILINE))
        for mtype, _, fields in GOLDEN:
            names = [name for name, _, _ in fields]
            found = dict.fromkeys(w for w in re.findall(r"`(\w+)`", rows[mtype]) if w in names)
            self.assertEqual(list(found), names, mtype)
        self.assertEqual(len(rows), len(GOLDEN))


if __name__ == "__main__":
    unittest.main()
