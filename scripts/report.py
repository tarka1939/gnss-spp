#!/usr/bin/env python3
"""F4 report: statistics, tables and plots of a gnss_spp solution against the IGS reference and RTKLIB.

Usage:
    python scripts/report.py out/spp.csv out/rtklib.pos oracle/reference_BOR1_2026288.json docs/figures
Writes PNG figures and `report.md` (the numeric table) into the output directory.
"""
import csv
import json
import math
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pos_stats import ecef_to_llh, enu, pct, rms  # noqa: E402


def load_spp(path):
    rows = []
    with open(path) as f:
        for r in csv.DictReader(f):
            rows.append({k: float(v) for k, v in r.items()})
    return rows


def load_rtk(path):
    out = {}
    for line in open(path):
        if line.startswith("%") or not line.strip():
            continue
        p = line.split()
        out[round(float(p[1]), 3)] = (float(p[2]), float(p[3]), float(p[4]))
    return out


def stats(label, E, N, U):
    h = [math.hypot(e, n) for e, n in zip(E, N)]
    d3 = [math.sqrt(e * e + n * n + u * u) for e, n, u in zip(E, N, U)]
    ab = [abs(u) for u in U]
    return {
        "label": label,
        "n": len(E),
        "mean_E": sum(E) / len(E), "mean_N": sum(N) / len(N), "mean_U": sum(U) / len(U),
        "rms_E": rms(E), "rms_N": rms(N), "rms_U": rms(U),
        "rms_H": rms(h), "p95_H": pct(h, 95),
        "p95_U": pct(ab, 95), "rms_3D": rms(d3), "p95_3D": pct(d3, 95),
    }


def hours(tow, t0):
    return [(t - t0) / 3600.0 for t in tow]


def main(spp_path, rtk_path, ref_path, outdir):
    out = Path(outdir)
    out.mkdir(parents=True, exist_ok=True)
    spp = load_spp(spp_path)
    rtk = load_rtk(rtk_path)
    ref = json.load(open(ref_path))["xyz_m"]
    lat, lon = ecef_to_llh(*ref)
    t0 = spp[0]["tow"]

    def to_enu(x, y, z):
        return enu(x - ref[0], y - ref[1], z - ref[2], lat, lon)

    mine = [to_enu(r["x"], r["y"], r["z"]) for r in spp]
    tow = [r["tow"] for r in spp]
    E, N, U = ([m[i] for m in mine] for i in range(3))
    common = [(t, to_enu(*rtk[round(t, 3)])) for t in tow if round(t, 3) in rtk]
    rE, rN, rU = ([c[1][i] for c in common] for i in range(3))
    s_mine = stats("gnss-spp", E, N, U)
    s_rtk = stats("RTKLIB", rE, rN, rU)

    # ---- E/N/U time series ----
    fig, ax = plt.subplots(3, 1, figsize=(10, 7), sharex=True)
    for i, name in enumerate("ENU"):
        ax[i].plot(hours(tow, t0), [m[i] for m in mine], lw=0.6, label="gnss-spp")
        ax[i].plot(hours([c[0] for c in common], t0), [c[1][i] for c in common], lw=0.6, alpha=0.7, label="RTKLIB")
        ax[i].axhline(0, color="k", lw=0.4)
        ax[i].set_ylabel(f"{name} error [m]")
        ax[i].grid(alpha=0.3)
    ax[0].legend(loc="upper right", ncol=2)
    ax[2].set_xlabel("hours since 2026-10-15 00:00 GPST")
    fig.suptitle("BOR1 SPP error against the IGS20 reference (L1 C/A, broadcast, Klobuchar + Saastamoinen)")
    fig.tight_layout()
    fig.savefig(out / "enu_timeseries.png", dpi=130)
    plt.close(fig)

    # ---- horizontal scatter ----
    fig, ax = plt.subplots(figsize=(5.5, 5.5))
    ax.scatter(E, N, s=3, alpha=0.5, label="gnss-spp")
    ax.scatter(rE, rN, s=3, alpha=0.3, label="RTKLIB")
    for r_, ls in ((s_mine["p95_H"], "-"),):
        ax.add_patch(plt.Circle((0, 0), r_, fill=False, ls=ls, color="C0", lw=1, label=f"95 % gnss-spp = {r_:.2f} m"))
    ax.axhline(0, color="k", lw=0.4)
    ax.axvline(0, color="k", lw=0.4)
    ax.set_aspect("equal")
    ax.set_xlabel("East [m]")
    ax.set_ylabel("North [m]")
    ax.legend(loc="upper left", fontsize=8)
    ax.grid(alpha=0.3)
    fig.tight_layout()
    fig.savefig(out / "horizontal_scatter.png", dpi=130)
    plt.close(fig)

    # ---- histograms ----
    fig, ax = plt.subplots(1, 3, figsize=(11, 3.4))
    for i, (name, v) in enumerate((("East", E), ("North", N), ("Up", U))):
        ax[i].hist(v, bins=50, color="C0", alpha=0.8)
        ax[i].axvline(sum(v) / len(v), color="k", lw=1)
        ax[i].set_xlabel(f"{name} error [m]")
        ax[i].set_title(f"mean {sum(v)/len(v):+.2f}, RMS {rms(v):.2f} m", fontsize=9)
    fig.tight_layout()
    fig.savefig(out / "error_histograms.png", dpi=130)
    plt.close(fig)

    # ---- DOP and satellites ----
    fig, ax = plt.subplots(2, 1, figsize=(10, 5), sharex=True)
    h = hours(tow, t0)
    for key in ("gdop", "pdop", "hdop", "vdop"):
        ax[0].plot(h, [r[key] for r in spp], lw=0.7, label=key.upper())
    ax[0].set_ylabel("DOP")
    ax[0].legend(ncol=4)
    ax[0].grid(alpha=0.3)
    ax[1].step(h, [r["nsat"] for r in spp], lw=0.7)
    ax[1].set_ylabel("satellites used")
    ax[1].set_xlabel("hours since 2026-10-15 00:00 GPST")
    ax[1].grid(alpha=0.3)
    fig.tight_layout()
    fig.savefig(out / "dop_satellites.png", dpi=130)
    plt.close(fig)

    # ---- difference to RTKLIB ----
    d = [(t, tuple(a - b for a, b in zip(to_enu(r["x"], r["y"], r["z"]), to_enu(*rtk[round(t, 3)]))))
         for r, t in zip(spp, tow) if round(t, 3) in rtk]
    d3 = [math.sqrt(sum(x * x for x in v)) for _, v in d]
    fig, ax = plt.subplots(figsize=(10, 3.4))
    for i, name in enumerate("ENU"):
        ax.plot(hours([x[0] for x in d], t0), [x[1][i] for x in d], lw=0.6, label=name)
    ax.set_ylabel("gnss-spp minus RTKLIB [m]")
    ax.set_xlabel("hours since 2026-10-15 00:00 GPST")
    ax.legend(ncol=3)
    ax.grid(alpha=0.3)
    fig.tight_layout()
    fig.savefig(out / "diff_to_rtklib.png", dpi=130)
    plt.close(fig)

    # ---- numeric table ----
    def row(s):
        return (f"| {s['label']} | {s['n']} | {s['mean_E']:+.2f} / {s['mean_N']:+.2f} / {s['mean_U']:+.2f} | "
                f"{s['rms_E']:.2f} / {s['rms_N']:.2f} / {s['rms_U']:.2f} | {s['rms_H']:.2f} | {s['p95_H']:.2f} | "
                f"{s['p95_U']:.2f} | {s['rms_3D']:.2f} |")

    lines = [
        "| Solution | Epochs | Mean E/N/U [m] | RMS E/N/U [m] | RMS horizontal [m] | 95 % horizontal [m] | 95 % vertical [m] | RMS 3D [m] |",
        "|---|---|---|---|---|---|---|---|",
        row(s_mine), row(s_rtk), "",
        f"Difference gnss-spp − RTKLIB (3D, {len(d3)} epochs): mean {sum(d3)/len(d3):.2f} m, RMS {rms(d3):.2f} m, "
        f"95 % {pct(d3, 95):.2f} m, max {max(d3):.2f} m.", "",
        f"DOP (mean / max): GDOP {sum(r['gdop'] for r in spp)/len(spp):.2f} / {max(r['gdop'] for r in spp):.2f}, "
        f"PDOP {sum(r['pdop'] for r in spp)/len(spp):.2f} / {max(r['pdop'] for r in spp):.2f}, "
        f"HDOP {sum(r['hdop'] for r in spp)/len(spp):.2f} / {max(r['hdop'] for r in spp):.2f}, "
        f"VDOP {sum(r['vdop'] for r in spp)/len(spp):.2f} / {max(r['vdop'] for r in spp):.2f}; "
        f"satellites {int(min(r['nsat'] for r in spp))}–{int(max(r['nsat'] for r in spp))} "
        f"(mean {sum(r['nsat'] for r in spp)/len(spp):.1f}).",
    ]
    (out / "report.md").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    main(*sys.argv[1:])
