# ADR-0004: Ephemeris source for orbit validation and solver

Status: accepted (2026-11-08)

## Context
The first full-day orbit comparison used the station's own navigation file (`BOR100POL..._GN.rnx`): 1029 of 3072 SP3
satellite-epochs (33 %) had no valid ephemeris. Cause: the station file only contains ephemerides its receiver decoded, so a
satellite below the BOR1 horizon has gaps (e.g. G08 has toe 367200 then 388800). This is a data property, not a parser bug.

## Decision
- Orbit/clock validation (F2) uses the **IGS combined broadcast file** `BRDC00IGS_R_<yyyydoy>0000_01D_MN.rnx` (all stations
  merged), GPS records only: 452 records, all 32 satellites covered.
- The solver (F3) will use the same file by default, because a position solution needs all satellites in view, and RTKLIB is
  normally run with such a file; the station GN file remains available as an option.
- Mixed multi-GNSS files are parsed by skipping non-GPS records (tested on the real 10.8 MB file: 452 GPS records survive).
- The test fixture is a GPS-only extract with the original header and verbatim GPS records (`scripts/make_test_slice.py`).

## Consequences
Thresholds were not changed after the first (incomplete) run; only the data source was. The first result is kept in the agent log.
