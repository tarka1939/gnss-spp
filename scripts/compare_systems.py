#!/usr/bin/env python3
"""E2: GPS-only vs GPS+Galileo against the IGS reference and RTKLIB.

Usage: python scripts/compare_systems.py gps.csv gps_gal.csv rtklib_gps_gal.pos reference.json [gps_gal_zero.csv]
"""
import csv, json, math, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from pos_stats import ecef_to_llh, enu, pct, rms


def load(p):
    return [{k: float(v) for k, v in r.items()} for r in csv.DictReader(open(p))]


def rtk(p):
    d = {}
    for l in open(p):
        if l.startswith("%") or not l.strip():
            continue
        q = l.split()
        d[round(float(q[1]), 3)] = tuple(map(float, q[2:5]))
    return d


def main(a_path, b_path, r_path, ref_path, z_path=None):
    a, b, r = load(a_path), load(b_path), rtk(r_path)
    ref = json.load(open(ref_path))["xyz_m"]
    lat, lon = ecef_to_llh(*ref)
    E = lambda x, y, z: enu(x - ref[0], y - ref[1], z - ref[2], lat, lon)

    def stats(name, rows):
        e = [E(q["x"], q["y"], q["z"]) for q in rows]
        h = [math.hypot(x[0], x[1]) for x in e]
        u = [x[2] for x in e]
        return (f"| {name} | {len(rows)} | {sum(q['nsat'] for q in rows)/len(rows):.1f} | "
                f"{sum(q['pdop'] for q in rows)/len(rows):.2f} | {rms(h):.2f} | {pct(h,95):.2f} | {rms(u):.2f} | "
                f"{sum(u)/len(u):+.2f} |")

    print("| Solution | Epochs | Mean sats | Mean PDOP | RMS H [m] | 95 % H [m] | RMS U [m] | Mean U [m] |")
    print("|---|---|---|---|---|---|---|---|")
    print(stats("GPS only", a))
    print(stats("GPS + Galileo", b))
    d = []
    for q in b:
        t = round(q["tow"], 3)
        if t in r:
            x = E(q["x"], q["y"], q["z"]); y = E(*r[t])
            d.append(math.sqrt(sum((i - j) ** 2 for i, j in zip(x, y))))
    print(f"\nDifference to RTKLIB GPS+GAL (3D, {len(d)} epochs): RMS {rms(d):.2f} m, 95 % {pct(d,95):.2f} m, max {max(d):.2f} m")
    isb = [q["isb_m"] for q in b if q["ngal"] >= 2]
    m = sum(isb) / len(isb)
    sd = math.sqrt(sum((x - m) ** 2 for x in isb) / len(isb))
    print(f"ISB (epochs with Galileo, {len(isb)}): mean {m:.2f} m, std {sd:.2f} m; "
          f"Galileo sats mean {sum(q['ngal'] for q in b)/len(b):.1f}")
    if z_path:
        z = load(z_path)
        dz = max(math.dist((p["x"], p["y"], p["z"]), (q["x"], q["y"], q["z"])) for p, q in zip(z, b))
        print(f"Start (0,0,0) vs header, max position difference: {dz*1000:.4f} mm")


if __name__ == "__main__":
    main(*sys.argv[1:])
