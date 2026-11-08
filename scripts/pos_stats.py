#!/usr/bin/env python3
"""ENU error statistics of an RTKLIB .pos file (xyz format) against a reference position JSON.

Usage: python scripts/pos_stats.py out/rtklib_BOR100POL_2026288.pos oracle/reference_BOR1_2026288.json
Independent of the C++ solver; used to characterise the RTKLIB oracle itself.
"""
import json
import math
import sys

A, F = 6378137.0, 1 / 298.257223563
E2 = F * (2 - F)


def ecef_to_llh(x, y, z):
    lon = math.atan2(y, x)
    p = math.hypot(x, y)
    lat = math.atan2(z, p * (1 - E2))
    for _ in range(10):
        n = A / math.sqrt(1 - E2 * math.sin(lat) ** 2)
        h = p / math.cos(lat) - n
        lat = math.atan2(z, p * (1 - E2 * n / (n + h)))
    return lat, lon


def enu(dx, dy, dz, lat, lon):
    sl, cl, so, co = math.sin(lat), math.cos(lat), math.sin(lon), math.cos(lon)
    e = -so * dx + co * dy
    n = -sl * co * dx - sl * so * dy + cl * dz
    u = cl * co * dx + cl * so * dy + sl * dz
    return e, n, u


def rms(v):
    return math.sqrt(sum(x * x for x in v) / len(v))


def pct(v, p):
    s = sorted(v)
    return s[min(len(s) - 1, math.ceil(p / 100 * len(s)) - 1)]


def main(pos_path, ref_path):
    ref = json.load(open(ref_path))["xyz_m"]
    lat, lon = ecef_to_llh(*ref)
    E, N, U, ns = [], [], [], []
    for line in open(pos_path):
        if line.startswith("%") or not line.strip():
            continue
        p = line.split()
        x, y, z = float(p[2]), float(p[3]), float(p[4])
        e, n, u = enu(x - ref[0], y - ref[1], z - ref[2], lat, lon)
        E.append(e); N.append(n); U.append(u); ns.append(int(p[6]))
    h = [math.hypot(e, n) for e, n in zip(E, N)]
    print(f"epochs={len(E)} sats min/mean/max={min(ns)}/{sum(ns)/len(ns):.1f}/{max(ns)}")
    print(f"mean E/N/U [m] = {sum(E)/len(E):.3f} {sum(N)/len(N):.3f} {sum(U)/len(U):.3f}")
    print(f"RMS  E/N/U [m] = {rms(E):.3f} {rms(N):.3f} {rms(U):.3f}")
    print(f"horizontal RMS={rms(h):.3f} 95%={pct(h,95):.3f}  vertical 95%={pct([abs(u) for u in U],95):.3f}  3D RMS={math.sqrt(rms(E)**2+rms(N)**2+rms(U)**2):.3f}")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
