#!/usr/bin/env python3
"""F5 ablation: run gnss_spp with models switched off and compare against the IGS reference.

Usage: python scripts/ablation.py build/gnss_spp OBS NAV oracle/reference_BOR1_2026288.json docs/figures
"""
import csv
import json
import math
import subprocess
import sys
import tempfile
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pos_stats import ecef_to_llh, enu, pct, rms  # noqa: E402

CONFIGS = [
    ("base", []),
    ("no-iono", ["--no-iono"]),
    ("no-tropo", ["--no-tropo"]),
    ("no-sagnac", ["--no-sagnac"]),
    ("no-mask", ["--mask", "0"]),
    ("equal-w", ["--equal-weights"]),
    ("none", ["--no-iono", "--no-tropo", "--no-sagnac", "--mask", "0", "--equal-weights"]),
]


def run(exe, obs, nav, extra, out):
    p = subprocess.run([str(Path(exe).resolve()), "--obs", obs, "--nav", nav, "--out", str(out), *extra], capture_output=True, text=True)
    if p.returncode != 0:
        sys.exit(p.stderr)
    return p.stderr.strip()


def main(exe, obs, nav, ref_path, outdir):
    ref = json.load(open(ref_path))["xyz_m"]
    lat, lon = ecef_to_llh(*ref)
    rows = []
    with tempfile.TemporaryDirectory() as tmp:
        for name, extra in CONFIGS:
            out = Path(tmp) / f"{name}.csv"
            log = run(exe, obs, nav, extra, out)
            E, N, U = [], [], []
            for r in csv.DictReader(open(out)):
                e, n, u = enu(float(r["x"]) - ref[0], float(r["y"]) - ref[1], float(r["z"]) - ref[2], lat, lon)
                E.append(e); N.append(n); U.append(u)
            h = [math.hypot(e, n) for e, n in zip(E, N)]
            d3 = [math.sqrt(e * e + n * n + u * u) for e, n, u in zip(E, N, U)]
            rows.append({
                "name": name, "log": log, "n": len(E),
                "mE": sum(E) / len(E), "mN": sum(N) / len(N), "mU": sum(U) / len(U),
                "rmsH": rms(h), "rmsU": rms(U), "p95H": pct(h, 95), "p95U": pct([abs(u) for u in U], 95), "rms3": rms(d3),
            })
    base = rows[0]["rms3"]
    lines = ["| Configuration | Epochs | Mean E/N/U [m] | RMS H [m] | RMS U [m] | 95 % H [m] | 95 % U [m] | RMS 3D [m] | Δ RMS 3D vs base [m] |",
             "|---|---|---|---|---|---|---|---|---|"]
    for r in rows:
        lines.append(f"| {r['name']} | {r['n']} | {r['mE']:+.2f} / {r['mN']:+.2f} / {r['mU']:+.2f} | {r['rmsH']:.2f} | {r['rmsU']:.2f} | "
                     f"{r['p95H']:.2f} | {r['p95U']:.2f} | {r['rms3']:.2f} | {r['rms3'] - base:+.2f} |")
    out = Path(outdir)
    out.mkdir(parents=True, exist_ok=True)
    (out / "ablation.md").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))
    for r in rows:
        print(r["name"], r["log"])

    fig, ax = plt.subplots(figsize=(8, 3.8))
    x = range(len(rows))
    ax.bar([i - 0.2 for i in x], [r["rmsH"] for r in rows], 0.4, label="RMS horizontal")
    ax.bar([i + 0.2 for i in x], [r["rmsU"] for r in rows], 0.4, label="RMS vertical")
    ax.set_xticks(list(x))
    ax.set_xticklabels([r["name"] for r in rows])
    ax.set_ylabel("error vs IGS reference [m]")
    ax.legend()
    ax.grid(axis="y", alpha=0.3)
    fig.tight_layout()
    fig.savefig(out / "ablation.png", dpi=130)


if __name__ == "__main__":
    if len(sys.argv) != 6:
        sys.exit(__doc__)
    main(*sys.argv[1:])
