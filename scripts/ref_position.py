#!/usr/bin/env python3
"""Reference ECEF position of an IGS station at a given date, from an IGS SINEX (position + velocity).

Usage:
    python scripts/ref_position.py data/ref/IGS20.snx.gz BOR1 2026 288 --out oracle/reference_BOR1_2026288.json

SINEX source (334 MB, not committed): https://files.igs.org/pub/station/coord/IGS20/IGS20.snx.gz
The position is linearly propagated from the SINEX reference epoch with the station velocity:
    X(t) = X0 + V * (t - t0)
Uncertainty grows with extrapolation (the IGS20 solution of BOR1 ends 2021-001); for SPP, whose errors are metres,
the centimetre-level extrapolation uncertainty is irrelevant. The position refers to the marker, not to the antenna phase centre.
"""
import argparse
import gzip
import json
from datetime import date


def decimal_year(y: int, doy: int) -> float:
    n = 366 if (y % 4 == 0 and (y % 100 != 0 or y % 400 == 0)) else 365
    return y + (doy - 0.5) / n  # middle of the day


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("snx")
    ap.add_argument("site")
    ap.add_argument("year", type=int)
    ap.add_argument("doy", type=int)
    ap.add_argument("--out")
    a = ap.parse_args()

    est: dict = {}
    in_est = False
    opener = gzip.open if a.snx.endswith(".gz") else open
    with opener(a.snx, "rt", errors="replace") as f:
        for line in f:
            if line.startswith("+SOLUTION/ESTIMATE"):
                in_est = True
            elif line.startswith("-SOLUTION/ESTIMATE"):
                break
            elif in_est and a.site in line[14:18]:
                p = line.split()
                # idx type site pt soln epoch unit s value sigma
                est[(p[1], int(p[4]))] = (p[5], float(p[8]))
    solns = sorted({s for (_, s) in est})
    soln = solns[-1]  # latest solution interval for the site
    t0_str = est[("STAX", soln)][0]  # YY:DDD:SSSSS
    yy, ddd, _ = t0_str.split(":")
    yy = int(yy)
    y0 = (1900 + yy) if yy >= 50 else (2000 + yy)
    t0 = decimal_year(y0, int(ddd)) - 0.5 / 365.0  # SINEX epoch is 00:00 of DDD
    t = decimal_year(a.year, a.doy)
    xyz0 = [est[(k, soln)][1] for k in ("STAX", "STAY", "STAZ")]
    vel = [est[(k, soln)][1] for k in ("VELX", "VELY", "VELZ")]
    xyz = [x + v * (t - t0) for x, v in zip(xyz0, vel)]
    out = dict(site=a.site, frame="IGS20", date=str(date.fromordinal(date(a.year, 1, 1).toordinal() + a.doy - 1)),
               sinex_solution=soln, sinex_epoch=t0_str, years_extrapolated=round(t - t0, 3),
               xyz0_m=xyz0, velocity_m_per_year=vel, xyz_m=xyz,
               note="marker position, linear propagation of the IGS20 solution; not antenna phase centre")
    print(json.dumps(out, indent=2))
    if a.out:
        with open(a.out, "w") as f:
            json.dump(out, f, indent=2)
            f.write("\n")


if __name__ == "__main__":
    main()
