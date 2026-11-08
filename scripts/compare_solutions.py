#!/usr/bin/env python3
"""Compare a gnss_spp CSV with an RTKLIB .pos file and the IGS reference position (F3 acceptance checks).

Usage: python scripts/compare_solutions.py out/spp.csv out/rtklib.pos oracle/reference_BOR1_2026288.json [out/spp_zero.csv]
"""
import csv
import json
import math
import sys

sys.path.insert(0, __file__.rsplit("scripts", 1)[0] + "scripts")
from pos_stats import ecef_to_llh, enu, pct, rms  # noqa: E402


def load_spp(path):
    rows = {}
    with open(path) as f:
        for r in csv.DictReader(f):
            rows[round(float(r["tow"]), 3)] = (float(r["x"]), float(r["y"]), float(r["z"]), int(r["nsat"]), int(r["iters"]))
    return rows


def load_rtk(path):
    rows = {}
    for line in open(path):
        if line.startswith("%") or not line.strip():
            continue
        p = line.split()
        rows[round(float(p[1]), 3)] = (float(p[2]), float(p[3]), float(p[4]), int(p[6]))
    return rows


def main():
    spp = load_spp(sys.argv[1])
    rtk = load_rtk(sys.argv[2])
    ref = json.load(open(sys.argv[3]))["xyz_m"]
    lat, lon = ecef_to_llh(*ref)

    common = sorted(set(spp) & set(rtk))
    print(f"epochs: spp={len(spp)} rtklib={len(rtk)} common={len(common)} only-rtklib={len(set(rtk)-set(spp))} only-spp={len(set(spp)-set(rtk))}")
    d3 = [math.dist(spp[t][:3], rtk[t][:3]) for t in common]
    print(f"spp - rtklib 3D [m]: mean={sum(d3)/len(d3):.3f} rms={rms(d3):.3f} 95%={pct(d3,95):.3f} max={max(d3):.3f}")
    dens = [enu(spp[t][0]-rtk[t][0], spp[t][1]-rtk[t][1], spp[t][2]-rtk[t][2], lat, lon) for t in common]
    for i, n in enumerate("ENU"):
        v = [d[i] for d in dens]
        print(f"  diff {n}: mean={sum(v)/len(v):+.3f} rms={rms(v):.3f}")
    nsat_diff = sum(1 for t in common if spp[t][3] != rtk[t][3])
    print(f"epochs with different satellite count: {nsat_diff}")

    E, N, U = [], [], []
    for t in spp:
        e, n, u = enu(spp[t][0]-ref[0], spp[t][1]-ref[1], spp[t][2]-ref[2], lat, lon)
        E.append(e); N.append(n); U.append(u)
    h = [math.hypot(e, n) for e, n in zip(E, N)]
    print(f"spp vs IGS reference: mean E/N/U = {sum(E)/len(E):+.3f} {sum(N)/len(N):+.3f} {sum(U)/len(U):+.3f}")
    print(f"  RMS E/N/U = {rms(E):.3f} {rms(N):.3f} {rms(U):.3f}; horizontal RMS={rms(h):.3f} 95%={pct(h,95):.3f}; vertical RMS={rms(U):.3f} 95%={pct([abs(u) for u in U],95):.3f}")
    print(f"  max iterations in one pass: {max(v[4] for v in spp.values())}")

    if len(sys.argv) > 4:
        zero = load_spp(sys.argv[4])
        both = sorted(set(spp) & set(zero))
        dz = [math.dist(spp[t][:3], zero[t][:3]) for t in both]
        print(f"start header vs zero: epochs={len(both)} (only-header={len(set(spp)-set(zero))}, only-zero={len(set(zero)-set(spp))}) max diff={max(dz)*1000:.4f} mm")
        print(f"  max iterations (zero start): {max(v[4] for v in zero.values())}")


main()
