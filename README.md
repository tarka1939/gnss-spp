# gnss-spp

GPS single point positioning (SPP) from RINEX 3 pseudoranges, written in C++20 and validated against IGS
reference coordinates and RTKLIB.

## What it solves

A GPS receiver doesn't measure its position. It measures how long signals took to arrive, with errors from the
satellite clocks, the Earth's rotation, the ionosphere and the troposphere mixed in. This program takes a standard
recording of those measurements (RINEX 3) and the broadcast satellite orbits, removes the errors with explicit models
and computes the receiver position for every epoch.

Established tools such as RTKLIB do this too. The point here is a small, readable implementation where each step is
checked against an independent reference and [each correction can be switched off](#ablation-f5) to see how many metres
it is worth.

**What's in the repo:** the C++ solver (GPS and Galileo), a [3D satellite viewer](#3d-viewer-e4), a
[SIMD orbit batch](#simd-orbit-batch-e5), an [MPI program for many station-days](#mpi-batch-e3) and an
[Android app](#android-app-a1-kotlin) that has not been tested on a phone yet. The codes in the headings (F1, E2, A1)
name the matching document in `docs/en/specs/`.

To install it, go to [Quick start](#quick-start-windows) or [Build and test](#build-and-test).

Validation so far (BOR1, 2026-10-15, 2880 epochs, GPS L1 C/A, Klobuchar + Saastamoinen, 10° mask):
- broadcast orbit vs IGS rapid SP3 (3072 satellite-epochs): 3D RMS 1.83 m (max 4.23 m); satellite clock polynomial vs SP3: RMS 0.22 m;
- positions: all 2880 epochs solved; horizontal RMS 0.92 m and vertical RMS 1.97 m against the IGS reference (RTKLIB: 0.95 m / 2.00 m);
- difference to RTKLIB per epoch: 95 % below 0.56 m, max 1.12 m; the start point (Earth's centre or header position) changes the result by 0.0014 mm.

Full tables and thresholds: `docs/en/specs/F3.md`. Ablation: see below.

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

## Ablation (F5)

Each model switched off in turn (full day, error against the IGS reference; docs/en/specs/F5.md has the expectations written before the runs and how they fared):

| Configuration | Epochs | Mean E/N/U [m] | RMS H [m] | RMS U [m] | 95 % H [m] | 95 % U [m] | RMS 3D [m] | Δ RMS 3D vs base [m] |
|---|---|---|---|---|---|---|---|---|
| base | 2880 | +0.26 / +0.15 / -1.44 | 0.92 | 1.97 | 1.59 | 3.71 | 2.17 | +0.00 |
| no-iono | 2880 | +0.06 / +0.80 / +4.14 | 1.14 | 4.82 | 1.71 | 8.13 | 4.95 | +2.78 |
| no-tropo | 2880 | +0.22 / +0.00 / +6.75 | 1.19 | 7.04 | 2.02 | 9.91 | 7.14 | +4.97 |
| no-sagnac | 2880 | +21.52 / +0.17 / -1.32 | 21.54 | 2.02 | 22.18 | 3.94 | 21.64 | +19.46 |
| no-mask | 2876 | +0.28 / -0.85 / -3.78 | 4.91 | 8.63 | 4.24 | 9.53 | 9.93 | +7.76 |
| equal-w | 2880 | +0.33 / +0.09 / -1.60 | 1.04 | 2.11 | 1.72 | 4.09 | 2.36 | +0.18 |
| none | 2880 | +22.31 / +2.68 / +23.25 | 22.96 | 24.78 | 28.34 | 38.87 | 33.78 | +31.61 |

![Ablation](docs/figures/ablation.png)

The Sagnac correction (21.5 m east-west shift when omitted), the troposphere (+6.8 m vertical) and the elevation mask matter most; the Klobuchar model is worth ~2.8 m RMS 3D. Without the mask, 4 epochs do not converge (satellite at the horizon, 1/sin(el) tropospheric mapping).

## Quick start (Windows)

Double-click `run.bat` in the repository root: it prepares the Python environment, downloads the BOR1 DOY 288 data if missing, builds, runs all tests, solves the full day with GPS+Galileo (`out/spp.csv`) and opens the 3D viewer (`out/viewer.html`). Expects MSYS2 UCRT64, CMake and Ninja at their default install paths.

## Build and test

You need Git, CMake 3.24 or newer, Ninja, and GCC (Windows: MSYS2 UCRT64). Python 3 is needed for the data download and
the plots. The first configure downloads Eigen and Catch2. MPI is optional: without it, only the batch program is left
out.

```bash
git clone https://github.com/tarka1939/gnss-spp.git
cd gnss-spp
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Two full-day tests are skipped until you download the data below.

## Data

```bash
python -m venv .venv && .venv/Scripts/pip install -r requirements.txt   # Windows; use .venv/bin on Linux/macOS
.venv/Scripts/python scripts/fetch_data.py
```

Downloads go to `data/` (git-ignored) with SHA-256 sums.

## Galileo (E2)

GPS L1 C/A plus Galileo E1 (`C1X`, I/NAV, BGD(E1,E5b)), with the Galileo-minus-GPS inter-system bias (ISB) as a fifth unknown. Full day, same station and day; RTKLIB (`oracle/rtklib_gps_gal.conf`) is the oracle (docs/en/specs/E2.md has the thresholds, ADR-0006 the decisions):

| Solution | Epochs | Mean sats | Mean PDOP | RMS H [m] | 95 % H [m] | RMS U [m] | Mean U [m] |
|---|---|---|---|---|---|---|---|
| GPS only | 2880 | 9.2 | 1.79 | 0.92 | 1.59 | 1.97 | -1.44 |
| GPS + Galileo | 2880 | 17.6 | 1.22 | 0.85 | 1.36 | 1.84 | -1.53 |

Difference to RTKLIB GPS+GAL (3D): RMS 0.31 m, 95 % 0.56 m, max 0.96 m. ISB over the day: mean -1.00 m, std 0.19 m. Start (0,0,0) vs header: 0.0014 mm. Galileo reduces PDOP by a third but the accuracy gain is modest (RMS H 0.92 -> 0.85 m): the error is dominated by the common ionosphere/troposphere models, not by geometry.
Reproduce: `python scripts/compare_systems.py out/e2_gps.csv out/e2_gal.csv out/rtklib_gps_gal.pos oracle/reference_BOR1_2026288.json out/e2_gal_zero.csv`.

## 3D viewer (E4)

`gnss_spp ... --galileo --json out/sats.json --json-stride 10` exports the satellites used per epoch; `python scripts/make_viewer.py out/sats.json docs/figures/viewer.html` builds a self-contained HTML (no network): drag to rotate, wheel to zoom, slider/Play for time. The committed `docs/figures/viewer.html` is the full BOR1 day (288 epochs, 0.47 MB). Orthographic projection; the Earth is drawn with Natural Earth 110m coastlines (public domain), satellites behind the disc are dimmed (ADR-0007).

## SIMD orbit batch (E5)

`satellitePositionsEcef(ephemerides, times)` (`src/orbit/orbit_simd.hpp`) computes satellite positions four at a time with portable vector extensions and agrees with the scalar reference to <= 1e-6 m (tested on 12 003 GPS+Galileo pairs). Benchmark `build/bench_orbit GPS_NAV GAL_NAV` (n = 4096, x86-64, gcc 16.2, Release, best of 200):

| Build | Scalar [ns/sat] | Batch [ns/sat] | Speed-up |
|---|---|---|---|
| default (SSE2) | 143 | 113 | 1.27x (expected 1.5x: missed) |
| `-DGNSS_AVX2=ON` | 142 | 40 | 3.56x (expected 2.5x: met) |

NEON is not tested (no ARM hardware). Details and the iteration history: docs/en/specs/E5.md, ADR-0008.

## MPI batch (E3)

`mpiexec -n 8 build/gnss_batch --jobs jobs.txt --schedule dynamic --summary summary.csv` processes many station-days (one job per line: `OBS NAV OUT [galileo] [mask=DEG]`); output files equal the serial `gnss_spp` output byte for byte, a failing job does not stop the others (exit code != 0). Requires MPI (optional in CMake); `python scripts/scaling.py --batch build/gnss_batch.exe` repeats the study. Measured on 16 station-days (8 stations x 2 days), 16 logical cores, warm cache:

![scaling](docs/figures/scaling.png)

| Ranks | 1 | 2 | 4 | 8 | 16 |
|---|---|---|---|---|---|
| Strong-scaling efficiency (dynamic) | 1.00 | 1.07 | 0.88 | 0.75 | 0.46 |
| Weak-scaling efficiency (dynamic) | 1.00 | 0.98 | 0.95 | 0.70 | 0.43 |

45-52 % of the job time is RINEX parsing plus CSV writing. Cold-cache runs were not done; the first dynamic version was slow until a helper thread was added on rank 0 (MS-MPI has no asynchronous progress): see docs/en/specs/E3.md and ADR-0009.

## Android app (A1, Kotlin)

`android/` holds the instructor's requested Kotlin application: it records raw GNSS measurements and GPS navigation messages, logs them (CSV), converts them to RINEX 3.04 (observation + navigation files), decodes LNAV subframes 1-3 (and the Klobuchar terms) into ephemerides, computes satellite positions and a live single-point position. `android/core` is a pure Kotlin port of the C++ algorithms (no Android classes), tested on the PC; `android/app` is a thin Activity (ADR-0010).

```bash
cd android
./gradlew :core:test :app:assembleDebug    # needs a JDK 17+ and the Android SDK (android/local.properties: sdk.dir=...)
```

Tests: Kotlin SPP equals the C++ solution on the BOR1 slice to 2e-5 m (reference CSV precision), RINEX written in Kotlin is solved by the C++ `gnss_spp` to the same positions, nav/obs round trips are lossless, raw-to-pseudorange and the LNAV decoder pass synthetic tests. **Not tested on a phone**; the LNAV bit layout and Galileo state handling are unverified on real data. See docs/en/specs/A1.md.

## Run the solver

The last command compares the result with RTKLIB, so it also needs an RTKLIB solution of the same day in `out/`, which
is not in the repo.

```bash
mkdir -p out
build/gnss_spp --obs data/BOR100POL_2026288/BOR100POL_R_20262880000_01D_30S_MO.rnx   --nav data/BOR100POL_2026288/BRDC00IGS_R_20262880000_01D_MN.rnx --out out/spp.csv
python scripts/compare_solutions.py out/spp.csv out/rtklib_BOR100POL_2026288.pos oracle/reference_BOR1_2026288.json
```

Options: `--mask DEG`, `--no-iono`, `--no-tropo`, `--no-sagnac`, `--equal-weights`, `--start header|zero`, `--json PATH`, `--json-stride N`, `--galileo` (also use Galileo E1; adds columns `ngps,ngal,isb_m` to the CSV regardless).

## Docs

English: `docs/en/` · Polski: `docs/pl/` (specs, tasks, ADRs, explanations, agent log).
