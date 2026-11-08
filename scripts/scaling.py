#!/usr/bin/env python3
"""E3 scaling study: runs gnss_batch for several rank counts and writes a CSV, a table and a plot.

  python scripts/scaling.py --batch build/gnss_batch.exe --mpiexec mpiexec --data data --out out/scaling

Strong scaling: the same 16 station-days for every rank count.
Weak scaling:   2 jobs per rank (the 16 station-days are repeated cyclically).
Each configuration is run `--repeats` times after one warm-up pass; the median wall time is reported.
"""
import argparse
import csv
import re
import statistics
import subprocess
import sys
from pathlib import Path

STATIONS = ["BOR100POL", "WTZR00DEU", "POTS00DEU", "JOZE00POL", "MATE00ITA", "ONSA00SWE",
            "HERS00GBR", "WARN00DEU"]
DAYS = ["2026288", "2026289"]
LINE = re.compile(r"ranks=(\d+) schedule=(\w+) jobs=(\d+) failed=(\d+) wall_s=([\d.]+) sum_read_s=([\d.]+) "
                  r"sum_solve_s=([\d.]+) sum_write_s=([\d.]+)")


def station_days(data: Path):
    jobs = []
    for st in STATIONS:
        for day in DAYS:
            d = data / f"{st}_{day}"
            obs = sorted(d.glob("*_MO.rnx"))
            nav = sorted(d.glob("BRDC*_MN.rnx"))
            if not obs or not nav:
                sys.exit(f"missing data in {d} (run scripts/fetch_data.py --obs-only)")
            jobs.append((obs[0], nav[0], f"{st}_{day}"))
    return jobs


def write_jobs(path: Path, jobs, outdir: Path, count: int):
    outdir.mkdir(parents=True, exist_ok=True)
    with open(path, "w") as f:
        for i in range(count):
            obs, nav, name = jobs[i % len(jobs)]
            f.write(f"{obs} {nav} {outdir / (name + '_' + str(i) + '.csv')}\n")


def run(args, jobs, njobs, ranks, schedule, tag):
    work = Path(args.out) / "work"
    jf = work / f"jobs_{tag}.txt"
    jf.parent.mkdir(parents=True, exist_ok=True)
    write_jobs(jf, jobs, work / "results", njobs)
    cmd = [args.mpiexec, "-n", str(ranks), args.batch, "--jobs", str(jf), "--schedule", schedule,
           "--summary", str(work / f"summary_{tag}.csv")]
    res = subprocess.run(cmd, capture_output=True, text=True)
    m = LINE.search(res.stdout)
    if res.returncode != 0 or not m:
        sys.exit(f"run failed: {' '.join(cmd)}\n{res.stdout}\n{res.stderr}")
    return dict(wall=float(m[5]), read=float(m[6]), solve=float(m[7]), write=float(m[8]))


def median_run(args, jobs, njobs, ranks, schedule, tag):
    runs = [run(args, jobs, njobs, ranks, schedule, tag) for _ in range(args.repeats)]
    best = sorted(runs, key=lambda r: r["wall"])[len(runs) // 2]
    best["wall"] = statistics.median(r["wall"] for r in runs)
    return best


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--batch", required=True)
    ap.add_argument("--mpiexec", default="mpiexec")
    ap.add_argument("--data", default="data")
    ap.add_argument("--out", default="out/scaling")
    ap.add_argument("--ranks", default="1,2,4,8,16")
    ap.add_argument("--repeats", type=int, default=3)
    args = ap.parse_args()
    ranks_list = [int(x) for x in args.ranks.split(",")]
    jobs = station_days(Path(args.data))
    Path(args.out).mkdir(parents=True, exist_ok=True)

    # warm-up: read all files once so that the timed runs see a warm file cache
    run(args, jobs, len(jobs), 1, "static", "warm")

    rows = []
    for kind in ("strong", "weak"):
        for sched in ("static", "dynamic"):
            base = None
            for p in ranks_list:
                n = len(jobs) if kind == "strong" else 2 * p
                r = median_run(args, jobs, n, p, sched, f"{kind}_{sched}_{p}")
                if base is None:
                    base = r["wall"] / n  # time per job on one rank
                if kind == "strong":
                    speedup = base * n / r["wall"]
                    eff = speedup / p
                else:
                    speedup = float("nan")
                    eff = base * 2 / r["wall"]
                io = (r["read"] + r["write"]) / max(r["read"] + r["solve"] + r["write"], 1e-9)
                rows.append(dict(kind=kind, schedule=sched, ranks=p, jobs=n, wall_s=r["wall"], speedup=speedup,
                                 efficiency=eff, read_s=r["read"], solve_s=r["solve"], write_s=r["write"], io_share=io))
                print(f"{kind:6s} {sched:7s} P={p:2d} jobs={n:2d} wall={r['wall']:.2f}s eff={eff:.2f} io={io:.2f}",
                      flush=True)
    out = Path(args.out) / "scaling.csv"
    with open(out, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0]))
        w.writeheader()
        w.writerows(rows)
    plot(rows, Path(args.out))
    print("wrote", out)


def plot(rows, outdir: Path):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    fig, ax = plt.subplots(1, 3, figsize=(14, 4))
    for sched, style in (("static", "o--"), ("dynamic", "s-")):
        s = [r for r in rows if r["kind"] == "strong" and r["schedule"] == sched]
        w = [r for r in rows if r["kind"] == "weak" and r["schedule"] == sched]
        ax[0].plot([r["ranks"] for r in s], [r["speedup"] for r in s], style, label=sched)
        ax[1].plot([r["ranks"] for r in w], [r["efficiency"] for r in w], style, label=sched)
    pmax = max(r["ranks"] for r in rows)
    ax[0].plot([1, pmax], [1, pmax], "k:", label="ideal")
    ax[0].set(title="Strong scaling (16 station-days)", xlabel="ranks", ylabel="speedup")
    ax[1].axhline(1.0, color="k", ls=":")
    ax[1].set(title="Weak scaling (2 jobs per rank)", xlabel="ranks", ylabel="efficiency")
    d = [r for r in rows if r["kind"] == "strong" and r["schedule"] == "dynamic"]
    ps = [str(r["ranks"]) for r in d]
    tot = [r["read_s"] + r["solve_s"] + r["write_s"] for r in d]
    ax[2].bar(ps, [r["read_s"] / t for r, t in zip(d, tot)], label="read")
    ax[2].bar(ps, [r["solve_s"] / t for r, t in zip(d, tot)], bottom=[r["read_s"] / t for r, t in zip(d, tot)],
              label="solve")
    ax[2].bar(ps, [r["write_s"] / t for r, t in zip(d, tot)],
              bottom=[(r["read_s"] + r["solve_s"]) / t for r, t in zip(d, tot)], label="write")
    ax[2].set(title="Share of summed job time (strong, dynamic)", xlabel="ranks", ylabel="fraction")
    for a in ax:
        a.legend()
        a.grid(alpha=0.3)
    fig.tight_layout()
    fig.savefig(outdir / "scaling.png", dpi=130)


if __name__ == "__main__":
    main()
