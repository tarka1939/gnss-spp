#!/usr/bin/env python3
"""Independent RINEX 3 statistics (oracle for the C++ parser; deliberately NOT sharing any logic with it).

Usage: python scripts/rinex_stats.py <obs.rnx> [<nav.rnx>]
Counts epochs (event flag 0 only) and GPS C1C observations by plain line scanning.
"""
import re
import sys


def obs_stats(path: str) -> dict:
    epochs = flagged = total = 0
    per_epoch = []
    with open(path) as f:
        lines = f.read().splitlines()
    i = next(k for k, l in enumerate(lines) if "END OF HEADER" in l) + 1
    # column of C1C among GPS observation types
    types = []
    current = None
    for l in lines[:i]:
        if l[60:79].strip() == "SYS / # / OBS TYPES":
            if l[0] != " ":
                current = l[0]  # new system block; continuation lines start with a blank
            if current == "G":
                types += l[7:58].split()
    c1c = types.index("C1C")
    while i < len(lines):
        l = lines[i]
        if not l.startswith(">"):
            i += 1
            continue
        flag, nsat = int(l[31:32]), int(l[32:35])
        sats = lines[i + 1 : i + 1 + nsat]
        i += 1 + nsat
        if flag != 0:
            flagged += 1
            continue
        epochs += 1
        n = 0
        for s in sats:
            if s[0] == "G":
                field = s[3 + 16 * c1c : 3 + 16 * c1c + 14]
                if field.strip():
                    n += 1
        per_epoch.append(n)
        total += n
    return dict(epochs=epochs, flagged=flagged, g_c1c_total=total, g_min=min(per_epoch),
                g_max=max(per_epoch), first_epochs=per_epoch[:40])


def nav_stats(path: str) -> dict:
    with open(path) as f:
        lines = f.read().splitlines()
    i = next(k for k, l in enumerate(lines) if "END OF HEADER" in l) + 1
    recs = [l for l in lines[i:] if re.match(r"^G\s*\d+ \d{4}", l)]
    prns = sorted({int(l[1:3]) for l in recs})
    return dict(g_records=len(recs), g_prns=len(prns))


if __name__ == "__main__":
    print(obs_stats(sys.argv[1]))
    if len(sys.argv) > 2:
        print(nav_stats(sys.argv[2]))
