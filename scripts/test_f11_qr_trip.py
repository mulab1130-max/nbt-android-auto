#!/usr/bin/env python3
"""Reference F11QR v1 codec, deterministic vector generator, and NBT QR artifact test."""

import argparse
import calendar
import os
import datetime
import json
import re
import struct
import sys
import unittest
import zipfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("F11_BUILD_ROOT", ROOT / "build"))
PROJECT_ROOT = ROOT.parent / "f11-project"
DEFAULT_VECTORS = PROJECT_ROOT / "integration" / "f11qr_v1_vectors.json"

QR_PREFIX = "F11:1:"
BASE45_ALPHABET = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:"
BASE45_MAP = {ch: i for i, ch in enumerate(BASE45_ALPHABET)}
V14_M_MAX_ALNUM = 528
MAGIC = b"F1"
VERSION = 1

TX_RE_TIME = re.compile(r"^nbt_(\d{4})(\d{2})(\d{2})_(\d{2})(\d{2})(\d{2})_(0|[1-9]\d{0,6})$")
TX_RE_BOOT = re.compile(r"^nbt_boot_(0|[1-9]\d{0,6})_(0|[1-9]\d{0,5})$")
ISO_RE = re.compile(r"^(\d{4})-(\d{2})-(\d{2})T(\d{2}):(\d{2}):(\d{2})Z$")


def base45_encode(data: bytes) -> str:
    out = []
    n = len(data)
    i = 0
    while i + 1 < n:
        x = (data[i] << 8) | data[i + 1]
        c = x % 45
        x //= 45
        d = x % 45
        e = x // 45
        out.append(BASE45_ALPHABET[c])
        out.append(BASE45_ALPHABET[d])
        out.append(BASE45_ALPHABET[e])
        i += 2
    if i < n:
        x = data[i]
        out.append(BASE45_ALPHABET[x % 45])
        out.append(BASE45_ALPHABET[x // 45])
    return "".join(out)


def base45_decode(text: str) -> bytes:
    if len(text) % 3 == 1:
        raise ValueError("Invalid Base45 length")
    out = bytearray()
    i = 0
    while i + 2 < len(text):
        try:
            c = BASE45_MAP[text[i]]
            d = BASE45_MAP[text[i + 1]]
            e = BASE45_MAP[text[i + 2]]
        except KeyError as exc:
            raise ValueError(f"Invalid Base45 character: {exc}") from exc
        x = c + d * 45 + e * 2025
        if x > 0xFFFF:
            raise ValueError("Base45 triplet overflow")
        out.append((x >> 8) & 0xFF)
        out.append(x & 0xFF)
        i += 3
    if i < len(text):
        try:
            c = BASE45_MAP[text[i]]
            d = BASE45_MAP[text[i + 1]]
        except KeyError as exc:
            raise ValueError(f"Invalid Base45 character: {exc}") from exc
        x = c + d * 45
        if x > 0xFF:
            raise ValueError("Base45 pair overflow")
        out.append(x & 0xFF)
    return bytes(out)


def encode_uvarint(val: int, buf: bytearray) -> None:
    if val < 0:
        raise ValueError(f"uvarint cannot be negative: {val}")
    while True:
        b = val & 0x7F
        val >>= 7
        if val:
            buf.append(b | 0x80)
        else:
            buf.append(b)
            return


def decode_uvarint(data: bytes, pos: int) -> tuple[int, int]:
    val = 0
    shift = 0
    while True:
        if pos >= len(data) or shift > 63:
            raise ValueError("Truncated or overflowing uvarint")
        b = data[pos]
        pos += 1
        val |= (b & 0x7F) << shift
        if not (b & 0x80):
            return val, pos
        shift += 7


def encode_svarint(val: int, buf: bytearray) -> None:
    zz = val * 2 if val >= 0 else (-val * 2 - 1)
    encode_uvarint(zz, buf)


def decode_svarint(data: bytes, pos: int) -> tuple[int, int]:
    zz, pos = decode_uvarint(data, pos)
    val = (zz // 2) if (zz % 2 == 0) else (-(zz + 1) // 2)
    return val, pos


def fmt_scaled(scaled: int, decimals: int) -> str:
    if decimals == 0:
        return str(scaled)
    sign = "-" if scaled < 0 else ""
    a = abs(scaled)
    div = 10 ** decimals
    return f"{sign}{a // div}.{a % div:0{decimals}d}"


def iso_to_epoch(iso: str) -> int:
    m = ISO_RE.match(iso)
    if not m:
        raise ValueError(f"Invalid ISO UTC timestamp: {iso}")
    y, mo, d, h, mi, s = (int(g) for g in m.groups())
    return int(calendar.timegm((y, mo, d, h, mi, s, 0, 0, 0)))


def epoch_to_iso(epoch: int) -> str:
    dt = datetime.datetime.fromtimestamp(epoch, tz=datetime.timezone.utc)
    return dt.strftime("%Y-%m-%dT%H:%M:%SZ")


def round_scaled(val: float, scale: int) -> int:
    return int(round(val * scale))


def compute_fuel_pct_x10(fuel_l_x10: int) -> int:
    fuel_l = fuel_l_x10 / 10.0
    pct = (fuel_l / 70.0) * 100.0
    if pct < 0.0:
        pct = 0.0
    if pct > 100.0:
        pct = 100.0
    return int(round(pct * 10.0))


def build_raw_and_memo(
    samples: int,
    trip_km: int,
    trip_min: int,
    cold_start: int,
    dpf_valid: int,
    avg_cons_x10: int | None,
    dpf_ash_x100: int | None,
    dpf_since: int | None,
    dpf_avg: int | None,
    max_egt: int | None,
) -> tuple[str, str]:
    avgc = fmt_scaled(avg_cons_x10, 1) if avg_cons_x10 is not None else "null"
    ash = fmt_scaled(dpf_ash_x100, 2) if dpf_ash_x100 is not None else "null"
    since = str(dpf_since) if dpf_since is not None else "null"
    davg = str(dpf_avg) if dpf_avg is not None else "null"
    megt = str(max_egt) if max_egt is not None else "null"
    raw_json = (
        f'{{"samples":{samples},"trip_km":{trip_km},"trip_min":{trip_min},'
        f'"avg_cons_l100":{avgc},"cold_start":{cold_start},'
        f'"dpf_ash_g":{ash},"dpf_since_km":{since},"dpf_avg_km":{davg},"max_egt_c":{megt}}}'
    )
    if dpf_valid:
        ash1 = fmt_scaled(int(round(((dpf_ash_x100 or 0) / 100.0) * 10.0)), 1)
        memo = f"trip {trip_km}km {trip_min}m, samples {samples}, ash {ash1}g, since {dpf_since or 0}/{dpf_avg or 0}km"
    else:
        memo = f"trip {trip_km}km {trip_min}m, samples {samples}"
    return raw_json, memo


# (bit, json_key, scale, signed)
BITMAP_FIELDS = [
    (0, "ambient_temp_c", 10, True),
    (1, "fuel_l", 10, False),
    (2, "range_km", 1, False),
    (3, "battery_soc_pct", 1, False),
    (4, "avg_cons_l100", 10, False),
    (5, "battery_v", 100, False),
    (6, "min_batt_v", 100, False),
    (7, "coolant_c", 1, True),
    (8, "oil_c", 10, True),
    (9, "intake_c", 1, True),
    (10, "atf_c", 1, True),
    (11, "max_boost_bar", 100, True),
    (12, "last_boost_bar", 100, True),
    (13, "start_clt_c", 1, True),
    (14, "warmup_to_75c_s", 1, False),
    (15, "max_clt_c", 1, True),
    (16, "max_eoil_c", 10, True),
    (17, "max_atf_c", 1, True),
    (18, "max_egt_c", 1, True),
    (19, "diffp_idle_hpa", 10, True),
    (20, "diffp_load_hpa", 10, True),
    (21, "dpf_soot_g", 100, False),
    (22, "dpf_ash_g", 100, False),
    (23, "dpf_dist_since_km", 1, False),
    (24, "dpf_avg_regen_km", 1, False),
]


def encode_trip_record(trip: dict, buf: bytearray) -> None:
    tx_id = str(trip["tx_id"])
    tx_epoch = None
    m_time = TX_RE_TIME.match(tx_id)
    m_boot = TX_RE_BOOT.match(tx_id)
    if m_time:
        y, mo, d, h, mi, s, pid = (int(g) for g in m_time.groups())
        tx_epoch = int(calendar.timegm((y, mo, d, h, mi, s, 0, 0, 0)))
        buf.append(0)
        encode_uvarint(tx_epoch, buf)
        encode_uvarint(pid, buf)
        tx_type = 0
    elif m_boot:
        pid, tail = (int(g) for g in m_boot.groups())
        buf.append(1)
        encode_uvarint(pid, buf)
        encode_uvarint(tail, buf)
        tx_type = 1
    else:
        raw = tx_id.encode("utf-8")
        if not (1 <= len(raw) <= 47):
            raise ValueError("Invalid fallback tx_id length")
        buf.append(2)
        encode_uvarint(len(raw), buf)
        buf.extend(raw)
        tx_type = 2

    encode_uvarint(int(trip.get("samples", 0)), buf)
    encode_uvarint(int(trip.get("trip_km", 0)), buf)
    encode_uvarint(int(trip.get("trip_min", 0)), buf)

    cold_start = 1 if trip.get("cold_start") else 0
    dpf_regen_int = 1 if trip.get("dpf_regen_interrupted") else 0
    dpf_valid = 1 if (trip.get("dpf_soot_g") is not None or trip.get("dpf_soot") is not None) and trip.get("dpf_ash_g") is not None else 0
    has_batt_cnt = 1 if trip.get("avg_batt_v") is not None else 0
    flags = cold_start | (dpf_regen_int << 1) | (dpf_valid << 2) | (has_batt_cnt << 3)
    buf.append(flags)

    bitmap = 0
    encoded_values = bytearray()
    for bit, key, scale, is_signed in BITMAP_FIELDS:
        if key == "last_boost_bar":
            val = trip.get("boost_bar") if trip.get("max_boost_bar") is None else None
        elif key == "dpf_soot_g":
            val = trip.get("dpf_soot_g")
            if val is None:
                val = trip.get("dpf_soot")
        else:
            val = trip.get(key)
        if val is None:
            continue
        scaled = round_scaled(float(val), scale)
        if not is_signed and scaled < 0:
            raise ValueError(f"Negative value for unsigned field {key}: {val}")
        bitmap |= 1 << bit
        if is_signed:
            encode_svarint(scaled, encoded_values)
        else:
            encode_uvarint(scaled, encoded_values)

    scanned_at = trip.get("scanned_at") or ""
    if scanned_at:
        sc_epoch = iso_to_epoch(scanned_at)
        bitmap |= 1 << 25
        if tx_type == 0:
            encode_svarint(sc_epoch - tx_epoch, encoded_values)
        else:
            encode_uvarint(sc_epoch, encoded_values)

    buf.extend(struct.pack("<I", bitmap))
    buf.extend(encoded_values)


def encode_frame(trips: list[dict], batch_id: int, page_idx: int, page_cnt: int) -> bytes:
    if not (1 <= len(trips) <= 16):
        raise ValueError("trip_cnt must be 1..16")
    buf = bytearray()
    buf.extend(MAGIC)
    buf.append(VERSION)
    buf.append(0)
    buf.extend(struct.pack("<I", batch_id & 0xFFFFFFFF))
    buf.append(page_idx & 0xFF)
    buf.append(page_cnt & 0xFF)
    buf.append(len(trips) & 0xFF)
    buf.append(0)
    for trip in trips:
        encode_trip_record(trip, buf)
    crc = zlib.crc32(buf) & 0xFFFFFFFF
    buf.extend(struct.pack("<I", crc))
    return bytes(buf)


def encode_qr_text(trips: list[dict], batch_id: int, page_idx: int, page_cnt: int) -> tuple[str, bytes]:
    frame = encode_frame(trips, batch_id, page_idx, page_cnt)
    return QR_PREFIX + base45_encode(frame), frame


def decode_qr_text(qr_text: str) -> dict:
    if not qr_text.startswith(QR_PREFIX):
        raise ValueError("Missing F11:1: prefix")
    frame = base45_decode(qr_text[len(QR_PREFIX):])
    if len(frame) < 16:
        raise ValueError("Frame too short")
    expected_crc = struct.unpack_from("<I", frame, len(frame) - 4)[0]
    actual_crc = zlib.crc32(frame[:-4]) & 0xFFFFFFFF
    if expected_crc != actual_crc:
        raise ValueError("CRC32 mismatch")
    if frame[0:2] != MAGIC:
        raise ValueError("Bad magic")
    if frame[2] != VERSION:
        raise ValueError("Unsupported version")
    if frame[3] != 0:
        raise ValueError("Unsupported frame_flags")
    batch_id = struct.unpack_from("<I", frame, 4)[0]
    page_idx, page_cnt, trip_cnt, reserved = frame[8], frame[9], frame[10], frame[11]
    if reserved != 0 or page_cnt < 1 or page_cnt > 64 or page_idx >= page_cnt or trip_cnt < 1 or trip_cnt > 16:
        raise ValueError("Invalid header fields")

    pos = 12
    end = len(frame) - 4
    trips = []
    for _ in range(trip_cnt):
        if pos >= end:
            raise ValueError("Truncated trip record")
        tx_type = frame[pos]
        pos += 1
        tx_epoch = None
        if tx_type == 0:
            tx_epoch, pos = decode_uvarint(frame, pos)
            pid, pos = decode_uvarint(frame, pos)
            dt = datetime.datetime.fromtimestamp(tx_epoch, tz=datetime.timezone.utc)
            tx_id = f"nbt_{dt.strftime('%Y%m%d_%H%M%S')}_{pid}"
        elif tx_type == 1:
            pid, pos = decode_uvarint(frame, pos)
            tail, pos = decode_uvarint(frame, pos)
            tx_id = f"nbt_boot_{pid}_{tail}"
        elif tx_type == 2:
            tlen, pos = decode_uvarint(frame, pos)
            if not (1 <= tlen <= 47) or pos + tlen > end:
                raise ValueError("Invalid fallback tx_id length")
            tx_id = frame[pos:pos + tlen].decode("utf-8")
            pos += tlen
        else:
            raise ValueError("Invalid tx_type")

        samples, pos = decode_uvarint(frame, pos)
        trip_km, pos = decode_uvarint(frame, pos)
        trip_min, pos = decode_uvarint(frame, pos)
        if pos + 5 > end:
            raise ValueError("Truncated flags/bitmap")
        flags = frame[pos]
        pos += 1
        if flags & 0xF0:
            raise ValueError("Reserved flag bits set")
        cold_start = flags & 1
        dpf_regen_int = (flags >> 1) & 1
        dpf_valid = (flags >> 2) & 1
        has_batt_cnt = (flags >> 3) & 1
        bitmap = struct.unpack_from("<I", frame, pos)[0]
        pos += 4
        if bitmap & 0xFC000000:
            raise ValueError("Reserved bitmap bits set")

        scaled_map = {}
        for bit, key, scale, is_signed in BITMAP_FIELDS:
            if not (bitmap & (1 << bit)):
                scaled_map[key] = None
                continue
            if is_signed:
                sv, pos = decode_svarint(frame, pos)
            else:
                sv, pos = decode_uvarint(frame, pos)
            scaled_map[key] = sv

        scanned_at = ""
        if bitmap & (1 << 25):
            if tx_type == 0:
                delta, pos = decode_svarint(frame, pos)
                scanned_at = epoch_to_iso(tx_epoch + delta)
            else:
                sc_ep, pos = decode_uvarint(frame, pos)
                scanned_at = epoch_to_iso(sc_ep)

        def val(key: str, scale: int):
            sv = scaled_map[key]
            return None if sv is None else round(sv / scale, 2 if scale == 100 else (1 if scale == 10 else 0))

        def val_int(key: str):
            sv = scaled_map[key]
            return None if sv is None else int(sv)

        fuel_pct = None
        if scaled_map["fuel_l"] is not None:
            fuel_pct = round(compute_fuel_pct_x10(scaled_map["fuel_l"]) / 10.0, 1)

        boost_bar = val("max_boost_bar", 100)
        if boost_bar is None:
            boost_bar = val("last_boost_bar", 100)

        batt_v = val("battery_v", 100)
        avg_batt_v = batt_v if has_batt_cnt and batt_v is not None else None
        dpf_soot = val("dpf_soot_g", 100)

        raw_json, memo = build_raw_and_memo(
            samples, trip_km, trip_min, cold_start, dpf_valid,
            scaled_map["avg_cons_l100"], scaled_map["dpf_ash_g"],
            scaled_map["dpf_dist_since_km"], scaled_map["dpf_avg_regen_km"],
            scaled_map["max_egt_c"],
        )

        trips.append({
            "tx_id": tx_id,
            "scanned_at": scanned_at,
            "source": "nbt_most2_trip",
            "odometer_km": None,
            "battery_v": batt_v,
            "coolant_c": val_int("coolant_c"),
            "oil_c": val("oil_c", 10),
            "intake_c": val_int("intake_c"),
            "fuel_pct": fuel_pct,
            "boost_bar": boost_bar,
            "atf_c": val_int("atf_c"),
            "dpf_soot": dpf_soot,
            "dtc_codes": "",
            "fuel_l": val("fuel_l", 10),
            "range_km": val_int("range_km"),
            "battery_soc_pct": val_int("battery_soc_pct"),
            "ambient_temp_c": val("ambient_temp_c", 10),
            "start_clt_c": val_int("start_clt_c"),
            "warmup_to_75c_s": val_int("warmup_to_75c_s"),
            "min_batt_v": val("min_batt_v", 100),
            "max_clt_c": val_int("max_clt_c"),
            "max_eoil_c": val("max_eoil_c", 10),
            "max_atf_c": val_int("max_atf_c"),
            "diffp_idle_hpa": val("diffp_idle_hpa", 10),
            "diffp_load_hpa": val("diffp_load_hpa", 10),
            "dpf_regen_interrupted": dpf_regen_int,
            "raw_json": raw_json,
            "memo": memo,
            "samples": samples,
            "trip_km": trip_km,
            "trip_min": trip_min,
            "avg_cons_l100": val("avg_cons_l100", 10),
            "cold_start": cold_start,
            "avg_batt_v": avg_batt_v,
            "max_boost_bar": val("max_boost_bar", 100),
            "max_egt_c": val_int("max_egt_c"),
            "dpf_soot_g": dpf_soot,
            "dpf_ash_g": val("dpf_ash_g", 100),
            "dpf_dist_since_km": val_int("dpf_dist_since_km"),
            "dpf_avg_regen_km": val_int("dpf_avg_regen_km"),
        })

    if pos != end:
        raise ValueError(f"Trailing bytes in payload: {end - pos}")
    return {
        "batch_id": batch_id,
        "page_idx": page_idx,
        "page_cnt": page_cnt,
        "trip_cnt": trip_cnt,
        "trips": trips,
    }


def sample_vectors() -> dict:
    full_trip = {
        "tx_id": "nbt_20261225_083015_412",
        "scanned_at": "2026-12-25T09:12:45Z",
        "battery_v": 14.32,
        "avg_batt_v": 14.32,
        "min_batt_v": 12.18,
        "coolant_c": 88,
        "oil_c": 94.5,
        "intake_c": 21,
        "atf_c": 74,
        "boost_bar": 1.48,
        "max_boost_bar": 1.48,
        "fuel_l": 42.5,
        "range_km": 612,
        "battery_soc_pct": 84,
        "ambient_temp_c": 3.5,
        "start_clt_c": 6,
        "warmup_to_75c_s": 420,
        "max_clt_c": 92,
        "max_eoil_c": 98.2,
        "max_atf_c": 79,
        "max_egt_c": 412,
        "diffp_idle_hpa": 11.4,
        "diffp_load_hpa": 142.8,
        "dpf_regen_interrupted": 0,
        "samples": 184,
        "trip_km": 28,
        "trip_min": 42,
        "avg_cons_l100": 6.4,
        "cold_start": 1,
        "dpf_soot_g": 18.75,
        "dpf_ash_g": 23.46,
        "dpf_dist_since_km": 318,
        "dpf_avg_regen_km": 520,
    }
    edge_trip = {
        "tx_id": "nbt_boot_518_987654",
        "scanned_at": "",
        "battery_v": None,
        "avg_batt_v": None,
        "min_batt_v": None,
        "coolant_c": None,
        "oil_c": None,
        "intake_c": None,
        "atf_c": None,
        "boost_bar": -0.15,
        "max_boost_bar": None,
        "fuel_l": None,
        "range_km": None,
        "battery_soc_pct": None,
        "ambient_temp_c": -12.5,
        "start_clt_c": None,
        "warmup_to_75c_s": None,
        "max_clt_c": None,
        "max_eoil_c": None,
        "max_atf_c": None,
        "max_egt_c": None,
        "diffp_idle_hpa": -3.5,
        "diffp_load_hpa": None,
        "dpf_regen_interrupted": 0,
        "samples": 12,
        "trip_km": 0,
        "trip_min": 4,
        "avg_cons_l100": None,
        "cold_start": 0,
        "dpf_soot_g": None,
        "dpf_ash_g": None,
        "dpf_dist_since_km": None,
        "dpf_avg_regen_km": None,
    }
    batch5 = []
    for i in range(5):
        t = dict(full_trip)
        t["tx_id"] = f"nbt_2026122{i}_083015_{410 + i}"
        t["scanned_at"] = f"2026-12-2{i}T09:05:15Z"
        t["trip_km"] = 12 + i * 5
        t["trip_min"] = 18 + i * 7
        t["samples"] = 90 + i * 25
        batch5.append(t)

    vectors = []
    for name, batch_id, page_idx, page_cnt, trips in [
        ("full_normal_trip", 0x1A2B3C4D, 0, 1, [full_trip]),
        ("edge_boot_negative_null", 0x55AA1234, 0, 1, [edge_trip]),
        ("v14m_batch_5_full_trips", 0x9E3779B9, 0, 1, batch5),
    ]:
        qr_text, frame = encode_qr_text(trips, batch_id, page_idx, page_cnt)
        decoded = decode_qr_text(qr_text)
        vectors.append({
            "name": name,
            "batch_id": batch_id,
            "page_idx": page_idx,
            "page_cnt": page_cnt,
            "frame_bytes": len(frame),
            "qr_chars": len(qr_text),
            "avg_bytes_per_trip": round((len(frame) - 16) / len(trips), 1),
            "frame_hex": frame.hex(),
            "qr_text": qr_text,
            "input_trips": trips,
            "expected_reconstructed": decoded["trips"],
        })
    return {
        "schema": "F11QR-v1",
        "v14_m_max_alnum_chars": V14_M_MAX_ALNUM,
        "vectors": vectors,
    }


class F11QrTripTests(unittest.TestCase):
    def test_vectors_roundtrip_and_capacity(self):
        data = sample_vectors()
        for vec in data["vectors"]:
            self.assertTrue(all(ch in BASE45_ALPHABET for ch in vec["qr_text"][len(QR_PREFIX):]))
            self.assertLessEqual(vec["qr_chars"], V14_M_MAX_ALNUM, vec["name"])
            decoded = decode_qr_text(vec["qr_text"])
            self.assertEqual(decoded["batch_id"], vec["batch_id"])
            self.assertEqual(decoded["page_idx"], vec["page_idx"])
            self.assertEqual(decoded["page_cnt"], vec["page_cnt"])
            self.assertEqual(decoded["trips"], vec["expected_reconstructed"])
        # Edge case specifics
        edge = data["vectors"][1]["expected_reconstructed"][0]
        self.assertEqual(edge["tx_id"], "nbt_boot_518_987654")
        self.assertEqual(edge["scanned_at"], "")
        self.assertIsNone(edge["odometer_km"])
        self.assertEqual(edge["ambient_temp_c"], -12.5)
        self.assertEqual(edge["diffp_idle_hpa"], -3.5)
        self.assertEqual(edge["boost_bar"], -0.15)
        self.assertIsNone(edge["max_boost_bar"])
        self.assertIsNone(edge["avg_batt_v"])
        self.assertIsNone(edge["dpf_soot_g"])
        # 5 full-field trips fit in V14-M (<= 528 Alnum chars)
        b5 = data["vectors"][2]
        self.assertEqual(len(b5["expected_reconstructed"]), 5)
        self.assertLessEqual(b5["qr_chars"], V14_M_MAX_ALNUM)

    def test_rejects_corruption_and_reserved(self):
        vec = sample_vectors()["vectors"][0]
        raw = bytearray.fromhex(vec["frame_hex"])
        bad_crc = bytearray(raw)
        bad_crc[-1] ^= 1
        with self.assertRaises(ValueError):
            decode_qr_text(QR_PREFIX + base45_encode(bytes(bad_crc)))
        bad_ver = bytearray(raw)
        bad_ver[2] = 2
        bad_ver[-4:] = struct.pack("<I", zlib.crc32(bad_ver[:-4]) & 0xFFFFFFFF)
        with self.assertRaises(ValueError):
            decode_qr_text(QR_PREFIX + base45_encode(bytes(bad_ver)))
        bad_res = bytearray(raw)
        bad_res[11] = 1
        bad_res[-4:] = struct.pack("<I", zlib.crc32(bad_res[:-4]) & 0xFFFFFFFF)
        with self.assertRaises(ValueError):
            decode_qr_text(QR_PREFIX + base45_encode(bytes(bad_res)))

    def test_committed_vectors_match_reference(self):
        if not DEFAULT_VECTORS.is_file():
            self.skipTest("f11qr_v1_vectors.json not present")
        saved = json.loads(DEFAULT_VECTORS.read_text(encoding="utf-8"))
        self.assertEqual(saved, sample_vectors())

    def test_r4_favourite_paths(self):
        import xml.etree.ElementTree as ET
        for name, target, request, weight in (
            ("NbtF11Drive", "10", b"f11-fav-drive", "500"),
            ("NbtF11Dtc", "30", b"f11-fav-qr", "499"),
        ):
            base = BUILD / "f11_plugins" / name
            self.assertEqual(ET.parse(base / (name + ".manifest")).findtext(".//autoStart"), "yes")
            xml_txt = (base / (name + ".xml")).read_text(encoding="utf-8")
            self.assertTrue(all(ord(c) < 128 for c in xml_txt), f"{name}.xml must be pure ASCII")
            self.assertGreater(len(xml_txt.splitlines()), 10, f"{name}.xml must be multi-line")
            xml = ET.fromstring(xml_txt)
            app = xml.find("pluginApp")
            self.assertEqual(app.get("applicationWeight"), weight)
            actions = list(app.find("actions"))
            self.assertEqual(actions[0].tag, "hmiAction")
            self.assertEqual(actions[0].get("id"), "2")
            self.assertEqual(actions[0].get("target"), target)
            states = list(app.find("hmiStates"))
            roots = [s for s in states if s.get("parentId") is None]
            self.assertEqual(len(roots), 1)
            self.assertIs(states[0], roots[0])
            self.assertEqual(roots[0].get("id"), target)
            if name == "NbtF11Drive":
                st10 = xml.find(".//toolbarHmiState[@id='10']")
                self.assertIsNotNone(st10)
                tb_btns = st10.findall("./toolbarComponents/button")
                self.assertEqual(len(tb_btns), 7)
                for idx, btn in enumerate(tb_btns):
                    self.assertIsNone(btn.get("model"))
                    self.assertEqual(btn.get("selectAction"), str(290 + idx))
                    self.assertEqual(btn.get("tooltipModel"), str(102 + idx))
                    self.assertEqual(btn.get("imageModel"), str(201 + idx))
                    self.assertIsNotNone(xml.find(f".//actionEvent[@id='{780 + idx}'][@action='{760 + idx}']"))
                self.assertEqual(len(st10.findall("./components/button")), 0)
                self.assertEqual(len(st10.findall("./components/label[@id='509']")), 1)
                img400 = st10.find("./components/image[@id='400'][@model='300']")
                self.assertIsNotNone(img400)
                self.assertEqual(img400.find("./properties/property[@id='10']").get("value"), "340")
                self.assertEqual(img400.find("./properties/property[@id='21']").get("value"), "0")
                with zipfile.ZipFile(base / "NbtF11Drive_ALL_Images.zip", "r") as zf:
                    names = set(zf.namelist())
                    for idx in range(7):
                        self.assertIn(f"{101 + idx}.png", names)
                st18 = xml.find(".//hmiState[@id='18']")
                self.assertIsNotNone(st18)
                self.assertEqual(st18.get("parentId"), "10")
                self.assertEqual(len(st18.findall("./components/button")), 0)
                img18 = st18.find("./components/image[@id='401'][@model='301']")
                self.assertIsNotNone(img18)
                st17 = xml.find(".//hmiState[@id='17']")
                self.assertIsNotNone(st17)
                self.assertEqual(st17.get("parentId"), "12")
                self.assertEqual(len(st17.findall("./components/button")), 0)
                img17 = st17.find("./components/image[@id='408'][@model='308']")
                self.assertIsNotNone(img17)
            event = xml.find(".//actionEvent[@id='790']")
            action = xml.find(".//combinedAction[@id='%s']/actions" % event.get("action"))
            self.assertEqual(action.find("raAction").get("id"), "792")
            self.assertEqual(action.find("hmiAction").get("target"), target)
            found_target = xml.find(".//hmiState[@id='%s']" % target)
            if found_target is None:
                found_target = xml.find(".//toolbarHmiState[@id='%s']" % target)
            self.assertIsNotNone(found_target)
            blob = (BUILD / "most2" / ("lib" + name + ".so")).read_bytes()
            self.assertIn(request, blob)
            self.assertIn(b"triggerEvent", blob)
        for name in ("nbt_knob", "libNbtAndroidAutoMain.so"):
            self.assertIn(b"f11-fav-key", (BUILD / "most2" / name).read_bytes())

    def test_built_dtc_plugin_and_resources(self):
        so = BUILD / "most2" / "libNbtF11Dtc.so"
        xml = BUILD / "f11_plugins" / "NbtF11Dtc" / "NbtF11Dtc.xml"
        img_zip = BUILD / "f11_plugins" / "NbtF11Dtc" / "NbtF11Dtc_ALL_Images.zip"
        if not so.is_file():
            self.skipTest("libNbtF11Dtc.so not built yet")
        blob = so.read_bytes()
        self.assertEqual(blob[:6], b"\x7fELF\x01\x01")
        self.assertEqual(blob[18:20], b"\x03\x00")
        self.assertIn(b"F11QR v1 trip sync ready", blob)
        xml_txt = xml.read_text(encoding="utf-8")
        self.assertIn('hmiState id="30"', xml_txt)
        self.assertNotIn('hmiState id="10"', xml_txt)
        self.assertNotIn('hmiState id="20"', xml_txt)
        self.assertNotIn('hmiState id="40"', xml_txt)
        self.assertIn('<hmiAction id="2" target="30"/>', xml_txt)
        self.assertIn('<button id="441" action="208"', xml_txt)
        self.assertNotIn('id="442"', xml_txt)
        self.assertIn('<optionComponents>', xml_txt)
        self.assertIn('<button id="450" action="209"', xml_txt)
        self.assertIn('hmiState id="31" parentId="30"', xml_txt)
        self.assertIn('<raAction id="211"/>', xml_txt)
        self.assertIn('<image id="440" model="315">', xml_txt)
        self.assertIn('property id="9" value="668"', xml_txt)
        self.assertIn('property id="10" value="280"', xml_txt)
        self.assertIn('property id="21" value="60"', xml_txt)
        self.assertNotIn(b"archive moved=", blob)
        import xml.etree.ElementTree as ET
        for pname in ("NbtF11Dpf", "NbtF11Dtc", "NbtF11Drive", "NbtF11Xdrive"):
            pxml = BUILD / "f11_plugins" / pname / f"{pname}.xml"
            if not pxml.is_file():
                continue
            seen = {}
            for elem in ET.fromstring(pxml.read_text(encoding="utf-8")).iter():
                if elem.tag == "property":
                    continue
                eid = elem.attrib.get("id")
                if eid is not None:
                    self.assertNotIn(eid, seen, f"{pname}: duplicate XML id={eid} ({seen.get(eid)} vs {elem.tag})")
                    seen[eid] = elem.tag
        self.assertTrue(img_zip.is_file())
        with zipfile.ZipFile(img_zip) as zf:
            self.assertGreaterEqual(len(zf.namelist()), 1)

    def test_dpf_regen_5fb4_in_resources_and_plugin(self):
        so = BUILD / "most2" / "libNbtF11Dpf.so"
        xml = BUILD / "f11_plugins" / "NbtF11Dpf" / "NbtF11Dpf.xml"
        if not so.is_file():
            self.skipTest("libNbtF11Dpf.so not built yet")
        blob = so.read_bytes()
        self.assertIn(b"f11-dpf-regen-req", blob)
        self.assertIn(b"2E 5FB4", blob)
        self.assertIn(b"2E 5FB4 READY", blob)
        self.assertNotIn(b"AB75", blob)
        xml_txt = xml.read_text(encoding="utf-8")
        self.assertIn("2E 5FB4", xml_txt)

    def test_dpf_status_banner_renders_in_png(self):
        zig = ROOT.parent / "nbt-f11-diag" / "build" / "most" / "compiler" / "ziglang" / "zig.exe"
        if not zig.is_file():
            self.skipTest("zig compiler not present")
        import subprocess, tempfile
        hdr = (ROOT / "src" / "idrive" / "f11_diag" / "f11_cluster_png.hpp").as_posix()
        harness = f'''
#include <assert.h>
#include <string.h>
#include "{hdr}"
int main() {{
    static uint8_t a[f11viz::MAX_PNG_BYTES];
    static uint8_t b[f11viz::MAX_PNG_BYTES];
    static uint8_t c[f11viz::MAX_PNG_BYTES];
    f11viz::DpfTelemetry d;
    memset(&d, 0, sizeof(d));
    d.connected = 1; d.soot_g = 24.0f; d.coolant_c = 88.0f;
    size_t na = f11viz::renderDpfPng(d, a, sizeof(a));
    assert(na > 100 && na <= f11viz::MAX_PNG_BYTES);
    strcpy(d.status_msg, "REJECTED: Coolant < 75C prerequisite");
    size_t nb = f11viz::renderDpfPng(d, b, sizeof(b));
    assert(nb > 100 && nb <= f11viz::MAX_PNG_BYTES);
    assert(na != nb || memcmp(a, b, na) != 0);
    d.connected = 0;
    size_t nc = f11viz::renderDpfPng(d, c, sizeof(c));
    assert(nc > 100 && nc <= f11viz::MAX_PNG_BYTES);
    return 0;
}}
'''
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            src = t / "t_banner.cpp"
            exe = t / "t_banner.exe"
            src.write_text(harness, encoding="utf-8")
            cr = subprocess.run([str(zig), "c++", "-std=c++98", "-fno-exceptions", "-fno-rtti", str(src), "-o", str(exe)],
                                capture_output=True, text=True, timeout=120)
            self.assertEqual(cr.returncode, 0, cr.stderr + cr.stdout)
            rr = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
            self.assertEqual(rr.returncode, 0, rr.stderr + rr.stdout)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--emit-vectors", type=Path, default=None)
    args, rest = ap.parse_known_args()
    if args.emit_vectors is not None:
        args.emit_vectors.parent.mkdir(parents=True, exist_ok=True)
        payload = sample_vectors()
        args.emit_vectors.write_text(json.dumps(payload, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        for v in payload["vectors"]:
            print(f"{v['name']}: frame={v['frame_bytes']}B qr={v['qr_chars']}ch avg={v['avg_bytes_per_trip']}B/trip")
        return 0
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(F11QrTripTests)
    res = unittest.TextTestRunner(verbosity=2).run(suite)
    return 0 if res.wasSuccessful() else 1


if __name__ == "__main__":
    raise SystemExit(main())
