#!/usr/bin/env python3
"""Cut a small, UNMODIFIED slice of the real station-day for use as a committed test fixture.

Usage: python scripts/make_test_slice.py [--epochs 40]
Writes tests/data/BOR100POL_2026288_first<N>ep_MO.rnx (full header + first N epochs) and copies the
navigation file (0.1 MB) to tests/data/BOR100POL_2026288_GN.rnx.
"""
import argparse
import shutil
from pathlib import Path

SRC = Path("data/BOR100POL_2026288")
DST = Path("tests/data")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--epochs", type=int, default=40)
    n = ap.parse_args().epochs
    lines = (SRC / "BOR100POL_R_20262880000_01D_30S_MO.rnx").read_text().splitlines(keepends=True)
    out, seen = [], 0
    for l in lines:
        if l.startswith(">"):
            seen += 1
            if seen > n:
                break
        out.append(l)
    DST.mkdir(parents=True, exist_ok=True)
    (DST / f"BOR100POL_2026288_first{n}ep_MO.rnx").write_text("".join(out))
    shutil.copy(SRC / "BOR100POL_R_20262880000_01D_GN.rnx", DST / "BOR100POL_2026288_GN.rnx")
    print("epochs in slice:", min(seen, n))

    # GPS-only extract of the combined IGS broadcast file: original header, GPS records copied verbatim
    # (other systems dropped to keep the fixture small; mixed-file skipping is tested on the station files).
    brdc = (SRC / "BRDC00IGS_R_20262880000_01D_MN.rnx").read_text().splitlines(keepends=True)
    keep, in_gps, header = [], False, True
    for l in brdc:
        if header:
            keep.append(l)
            header = "END OF HEADER" not in l
        elif l[0] != " ":
            in_gps = l[0] == "G"
            if in_gps:
                keep.append(l)
        elif in_gps:
            keep.append(l)
    (DST / "BRDC00IGS_2026288_GPS.rnx").write_text("".join(keep))
    print("brdc gps extract lines:", len(keep))


if __name__ == "__main__":
    main()
