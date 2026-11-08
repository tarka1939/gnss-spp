# ADR-0002: Reference station and day

Status: accepted (2026-11-08)

## Decision
Primary dataset: station **BOR1** (Borowiec, Poland), RINEX 3 id `BOR100POL`, **2026-10-15 (year 2026, DOY 288)**,
30 s interval (2880 epochs).

Source: BKG IGS archive, `https://igs.bkg.bund.de/root_ftp/IGS/obs/2026/288/`
(`BOR100POL_R_20262880000_01D_30S_MO.crx.gz` and `..._GN.rnx.gz`, GPS-only navigation file from the station).

Verified on download: observation file RINEX 3.02 mixed, GPS observation types include `C1C`; navigation file
contains `GPSA`/`GPSB` ionospheric parameters. SHA-256 sums are written next to the data by `scripts/fetch_data.py`.

## Notes
- Reference coordinates must come from the IGS/EPN solution (SINEX), not from the RINEX `APPROX POSITION XYZ`.
- Fallback stations: `LAMA00POL`, `WROC00POL`, `JOZE00POL`.
- Every result table and plot states station and date.
