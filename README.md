# gnss-spp

GPS single point positioning (SPP) from RINEX 3 pseudoranges, written in C++20 and validated against IGS
reference coordinates and RTKLIB.

Status: **F0 (skeleton), F1 (RINEX parser) done; F2 (orbit + clock) implemented and validated, waiting for the author's
understanding gate; F3 (solver) not started.** Results (error plots, RMS, RTKLIB comparison) will be added here after F4.

Validation so far (BOR1, 2026-10-15): broadcast orbit vs IGS rapid SP3 over the whole day, 3072 satellite-epochs:
3D RMS 1.83 m (max 4.23 m); satellite clock polynomial vs SP3: RMS 0.22 m.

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

## Docs

English: `docs/en/` · Polski: `docs/pl/` (specs, tasks, ADRs, explanations, agent log).
