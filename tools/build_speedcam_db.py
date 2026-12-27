#!/usr/bin/env python3
"""Convert Korean National Police Agency speed camera CSV to F11C v1 binary (cameras.bin).

Matches src/android_auto/knob/f11_speedcam.hpp exactly:
  Header (16B): b"F11C", uint16 ver=1, uint16 reserved=0, uint32 count, uint32 yyyymmdd
  Record (16B): int32 lat_e6, int32 lon_e6, uint16 heading (360=omni), uint8 speed_kmh,
                uint8 cam_type (1=S fixed, 2=T signal+speed, 3=A section start,
                                4=B section end, 5=C mobile/caution), uint16 r1=0, uint16 r2=0
Sorted ascending by lat_e6.
"""

from __future__ import annotations

import argparse
import csv
import datetime
import hashlib
import io
import re
import struct
import sys
import tempfile
from collections import Counter
from pathlib import Path

HDR_STRUCT = struct.Struct("<4sHHII")
REC_STRUCT = struct.Struct("<iiHBBHH")

TYPE_LABELS = {
    1: "고정식(S)",
    2: "신호+과속(T)",
    3: "구간시작(A)",
    4: "구간종료(B)",
    5: "이동식/주의(C)",
}

COL_ALIASES = {
    "lat": ("위도", "latitude", "lat", "y"),
    "lon": ("경도", "longitude", "lon", "lng", "x"),
    "speed": ("제한속도", "단속제한속도", "속도", "speed", "speed_kmh", "limit"),
    "type": ("단속구분", "카메라구분", "구분", "설치구분", "type", "cam_type"),
    "heading": ("방향각", "진행방향각", "방위각", "heading", "angle", "bearing"),
    "desc": ("설치장소", "설치위치", "단속구간위치구분", "비고", "소재지도로명주소", "desc"),
}


def decode_csv_bytes(raw: bytes) -> str:
    for enc in ("utf-8-sig", "utf-8", "cp949", "euc-kr"):
        try:
            return raw.decode(enc)
        except UnicodeDecodeError:
            continue
    raise ValueError("Unsupported CSV encoding (tried utf-8-sig, utf-8, cp949, euc-kr)")


def pick_col(headers: list[str], key: str) -> str | None:
    norm_map = {h.strip().lower().replace(" ", ""): h for h in headers}
    for alias in COL_ALIASES[key]:
        a = alias.lower().replace(" ", "")
        if a in norm_map:
            return norm_map[a]
    for alias in COL_ALIASES[key]:
        a = alias.lower().replace(" ", "")
        for nk, orig in norm_map.items():
            if a in nk:
                return orig
    return None


def parse_float(val: str | None) -> float | None:
    if val is None:
        return None
    s = val.strip().replace(",", "")
    if not s:
        return None
    m = re.search(r"-?\d+(?:\.\d+)?", s)
    if not m:
        return None
    return float(m.group(0))


def classify_cam_type(type_str: str, desc_str: str) -> int:
    s = f"{type_str} {desc_str}".lower().replace(" ", "")
    if s in ("1", "s"):
        return 1
    if s in ("2", "t"):
        return 2
    if s in ("3", "a"):
        return 3
    if s in ("4", "b"):
        return 4
    if s in ("5", "c"):
        return 5
    if "구간" in s:
        if any(k in s for k in ("종료", "종점", "끝", "end")):
            return 4
        return 3
    if "신호" in s:
        return 2
    if any(k in s for k in ("이동", "박스", "주의", "이동식")):
        return 5
    return 1


def parse_csv_records(csv_text: str) -> tuple[list[tuple[int, int, int, int, int, int, int]], dict]:
    reader = csv.DictReader(io.StringIO(csv_text))
    if not reader.fieldnames:
        raise ValueError("CSV has no header row")
    headers = list(reader.fieldnames)
    lat_col = pick_col(headers, "lat")
    lon_col = pick_col(headers, "lon")
    if not lat_col or not lon_col:
        raise ValueError(f"Could not locate lat/lon columns in: {headers}")
    spd_col = pick_col(headers, "speed")
    type_col = pick_col(headers, "type")
    hdg_col = pick_col(headers, "heading")
    desc_col = pick_col(headers, "desc")

    recs = []
    skipped = 0
    seen = set()
    for row in reader:
        lat = parse_float(row.get(lat_col))
        lon = parse_float(row.get(lon_col))
        if lat is None or lon is None or not (32.0 <= lat <= 39.5 and 124.0 <= lon <= 132.5):
            skipped += 1
            continue
        lat_e6 = int(round(lat * 1_000_000))
        lon_e6 = int(round(lon * 1_000_000))
        spd_f = parse_float(row.get(spd_col)) if spd_col else None
        speed = int(round(spd_f)) if spd_f is not None and 0 < spd_f <= 255 else 0
        hdg_f = parse_float(row.get(hdg_col)) if hdg_col else None
        heading = int(round(hdg_f)) % 360 if hdg_f is not None and 0.0 <= hdg_f < 360.0 else 360
        cam_type = classify_cam_type(
            str(row.get(type_col) or "") if type_col else "",
            str(row.get(desc_col) or "") if desc_col else "",
        )
        dedup_key = (lat_e6, lon_e6, cam_type, speed)
        if dedup_key in seen:
            skipped += 1
            continue
        seen.add(dedup_key)
        recs.append((lat_e6, lon_e6, heading, speed, cam_type, 0, 0))

    if not recs:
        raise ValueError("No valid Korean coordinate camera records found in CSV")
    recs.sort(key=lambda r: (r[0], r[1], r[4]))
    stats = {
        "total": len(recs),
        "skipped": skipped,
        "types": Counter(r[4] for r in recs),
    }
    return recs, stats


def write_f11c(out_path: Path, recs: list[tuple], yyyymmdd: int) -> None:
    if not (1 <= len(recs) <= 500_000):
        raise ValueError(f"Record count out of range: {len(recs)}")
    out_path.parent.mkdir(parents=True, exist_ok=True)
    tmp_path = out_path.with_suffix(out_path.suffix + ".tmp")
    with tmp_path.open("wb") as f:
        f.write(HDR_STRUCT.pack(b"F11C", 1, 0, len(recs), yyyymmdd))
        for rec in recs:
            f.write(REC_STRUCT.pack(*rec))
    tmp_path.replace(out_path)


def verify_f11c(path: Path) -> tuple[int, int, Counter]:
    data = path.read_bytes()
    if len(data) < 16:
        raise ValueError("File smaller than 16B header")
    magic, ver, _res, count, yyyymmdd = HDR_STRUCT.unpack_from(data, 0)
    if magic != b"F11C" or ver != 1:
        raise ValueError(f"Invalid header: magic={magic!r} ver={ver}")
    if count == 0 or count > 500_000 or len(data) != 16 + count * 16:
        raise ValueError(f"Size mismatch: count={count} bytes={len(data)}")
    prev_lat = -2_147_483_648
    types: Counter = Counter()
    for i in range(count):
        lat_e6, _lon, _hdg, _spd, cam_type, _r1, _r2 = REC_STRUCT.unpack_from(data, 16 + i * 16)
        if lat_e6 < prev_lat:
            raise ValueError(f"Records not sorted by lat_e6 at index {i}")
        prev_lat = lat_e6
        types[cam_type] += 1
    return count, yyyymmdd, types


def self_test() -> int:
    sample_csv = (
        "위도,경도,제한속도,단속구분,설치위치,방향각\n"
        "37.566535,126.977969,50,신호과속,서울시청앞,90\n"
        "35.179554,129.075642,80,구간단속 시작,부산대로,\n"
        "35.190000,129.080000,80,구간단속 종료,부산대로,\n"
        "37.400000,127.100000,60,고정식,분당로,180\n"
        "37.400000,127.100000,60,고정식,분당로,180\n"  # duplicate
        "0.0,0.0,50,고정식,무효좌표,\n"  # invalid
        "36.350412,127.384548,0,이동식,대전로,\n"
    )
    recs, stats = parse_csv_records(sample_csv)
    assert stats["total"] == 5, stats
    assert stats["skipped"] == 2, stats
    assert stats["types"][1] == 1 and stats["types"][2] == 1
    assert stats["types"][3] == 1 and stats["types"][4] == 1 and stats["types"][5] == 1
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "cameras.bin"
        write_f11c(out, recs, 20261226)
        cnt, dt, types = verify_f11c(out)
        assert cnt == 5 and dt == 20261226 and types == stats["types"]
        assert out.stat().st_size == 16 + 5 * 16
        # Verify cp949 auto-detection
        decoded = decode_csv_bytes(sample_csv.encode("cp949"))
        assert "신호과속" in decoded
    print("build_speedcam_db.py self-test PASS (5 records, dedup+sort+cp949+F11C v1 OK)")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description="Build F11C v1 cameras.bin from Korean speed camera CSV.")
    ap.add_argument("--csv", type=Path, help="Input CSV path")
    ap.add_argument("--out", type=Path, default=Path("cameras.bin"), help="Output cameras.bin path")
    ap.add_argument("--prev", type=Path, default=None, help="Previous cameras.bin for diff report")
    ap.add_argument("--date", type=int, default=int(datetime.date.today().strftime("%Y%m%d")), help="YYYYMMDD stamp")
    ap.add_argument("--self-test", action="store_true", help="Run built-in verification test")
    args = ap.parse_args()

    if args.self_test:
        return self_test()
    if not args.csv or not args.csv.is_file():
        ap.error("--csv path is required and must exist")

    text = decode_csv_bytes(args.csv.read_bytes())
    recs, stats = parse_csv_records(text)
    write_f11c(args.out, recs, args.date)
    cnt, dt, types = verify_f11c(args.out)
    sha = hashlib.sha256(args.out.read_bytes()).hexdigest()

    print(f"OK: {args.out} ({cnt} cameras, date={dt}, size={args.out.stat().st_size} B)")
    print(f"SHA-256: {sha}")
    print(f"Skipped (invalid/duplicate): {stats['skipped']}")
    for k in sorted(types):
        print(f"  {TYPE_LABELS.get(k, k)}: {types[k]}")
    if args.prev and args.prev.is_file():
        old_cnt, old_dt, _ = verify_f11c(args.prev)
        print(f"Diff vs {args.prev.name} (date={old_dt}): {old_cnt} -> {cnt} ({cnt - old_cnt:+d})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
