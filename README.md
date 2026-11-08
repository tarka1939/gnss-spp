# gnss-spp

GPS single point positioning (SPP) from RINEX 3 pseudoranges, written in C++20 and validated against IGS
reference coordinates and RTKLIB.

Status: **F0 (skeleton), F1 (RINEX parser), F2 (orbit + clock) and F3 (solver) implemented and validated; F3 waits for the
author's understanding gate. F4 (report) done; F5 (ablation) is next.**

Validation so far (BOR1, 2026-10-15, 2880 epochs, GPS L1 C/A, Klobuchar + Saastamoinen, 10° mask):
- broadcast orbit vs IGS rapid SP3 (3072 satellite-epochs): 3D RMS 1.83 m (max 4.23 m); satellite clock polynomial vs SP3: RMS 0.22 m;
- positions: all 2880 epochs solved; horizontal RMS 0.92 m and vertical RMS 1.97 m against the IGS reference (RTKLIB: 0.95 m / 2.00 m);
- difference to RTKLIB per epoch: 95 % below 0.56 m, max 1.12 m; the start point (Earth's centre or header position) changes the result by 0.0014 mm.

Full tables and thresholds: `docs/en/specs/F3.md`. The ablation (F5) will be added next.

## Results (F4)

| Solution | Epochs | Mean E/N/U [m] | RMS E/N/U [m] | RMS horizontal [m] | 95 % horizontal [m] | 95 % vertical [m] | RMS 3D [m] |
|---|---|---|---|---|---|---|---|
| gnss-spp | 2880 | +0.26 / +0.15 / -1.44 | 0.47 / 0.79 / 1.97 | 0.92 | 1.59 | 3.71 | 2.17 |
| RTKLIB | 2880 | +0.28 / +0.15 / -1.52 | 0.48 / 0.82 / 2.00 | 0.95 | 1.60 | 3.77 | 2.21 |

Difference gnss-spp − RTKLIB (3D, 2880 epochs): mean 0.25 m, RMS 0.30 m, 95 % 0.56 m, max 1.12 m.

DOP (mean / max): GDOP 2.03 / 4.34, PDOP 1.79 / 3.65, HDOP 0.98 / 1.83, VDOP 1.50 / 3.16; satellites 7–12 (mean 9.2).

![E/N/U error time series](docs/figures/enu_timeseries.png)

![Horizontal scatter](docs/figures/horizontal_scatter.png) ![Error histograms](docs/figures/error_histograms.png)

![DOP and satellites](docs/figures/dop_satellites.png)

![Difference to RTKLIB](docs/figures/diff_to_rtklib.png)

The slow, hour-scale wander of the error is common to both programs (broadcast orbit/clock and ionosphere/troposphere model errors), which is why they agree to 0.3 m RMS while both are 1–2 m from the reference.

Reproduce: `python scripts/report.py out/spp.csv out/rtklib_BOR100POL_2026288.pos oracle/reference_BOR1_2026288.json docs/figures`.

Dataset: station BOR1 (`BOR100POL`), 2026-10-15 (DOY 288), 30 s, GPS L1 C/A (`C1C`). See `docs/en/adr/0002-station-and-day.md`.

## Build and test

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

## Data

```bash
python -m venv .venv && .venv/Scripts/pip install -r requirements.txt   # Windows; use .venv/bin on Linux/macOS
.venv/Scripts/python scripts/fetch_data.py
```

Downloads go to `data/` (git-ignored) with SHA-256 sums.

## Run the solver

`ash
build/gnss_spp --obs data/BOR100POL_2026288/BOR100POL_R_20262880000_01D_30S_MO.rnx \
  --nav data/BOR100POL_2026288/BRDC00IGS_R_20262880000_01D_MN.rnx --out out/spp.csv
python scripts/compare_solutions.py out/spp.csv out/rtklib_BOR100POL_2026288.pos oracle/reference_BOR1_2026288.json
`

Options: --mask DEG, --no-iono, --no-tropo, --no-sagnac, --equal-weights, --start header|zero.

## Docs

English: `docs/en/` · Polski: `docs/pl/` (specs, tasks, ADRs, explanations, agent log).
