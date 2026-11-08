#!/usr/bin/env python3
"""Cut a small Galileo extract of the combined IGS broadcast file for use as a committed test fixture (E2).

Usage: python scripts/make_galileo_slice.py
Writes tests/data/BRDC00IGS_2026288_GAL.rnx: original header + verbatim Galileo records (I/NAV and F/NAV)
with a clock epoch between 2026-10-14 23:30 and 2026-10-15 00:30 (covers the 40-epoch obs slice).
Also prints the independent count of Galileo C1X observations in the 40-epoch obs slice.
"""
from pathlib import Path

SRC = Path("data/BOR100POL_2026288/BRDC00IGS_R_20262880000_01D_MN.rnx")
DST = Path("tests/data/BRDC00IGS_2026288_GAL.rnx")


def in_window(line):
    key = (int(line[4:8]), int(line[9:11]), int(line[12:14]), int(line[15:17]), int(line[18:20]))
    return (2026, 10, 14, 23, 30) <= key <= (2026, 10, 15, 0, 30)


def main():
    keep, header, take = [], True, False
    for l in SRC.read_text().splitlines(keepends=True):
        if header:
            keep.append(l)
            header = "END OF HEADER" not in l
        elif l[0] != " ":
            take = l[0] == "E" and in_window(l)
            if take:
                keep.append(l)
        elif take:
            keep.append(l)
    DST.write_text("".join(keep))
    print("records:", sum(1 for l in keep if l[0] == "E"))

    # independent count of E C1X observations in the obs slice
    obs = Path("tests/data/BOR100POL_2026288_first40ep_MO.rnx").read_text().splitlines()
    types, cur = {}, None
    for l in obs:
        if l[60:].strip() == "SYS / # / OBS TYPES":
            if l[0] != " ":
                cur = l[0]
                types[cur] = []
            types[cur] += l[7:60].split()
    idx = types["E"].index("C1X")
    n = 0
    for l in obs[obs.index(next(x for x in obs if 'END OF HEADER' in x)) + 1:]:
        if l.startswith("E") and l[3 + 16 * idx: 3 + 16 * idx + 14].strip():
            if float(l[3 + 16 * idx: 3 + 16 * idx + 14]) > 0:
                n += 1
    print("E C1X observations in slice:", n)


main()
