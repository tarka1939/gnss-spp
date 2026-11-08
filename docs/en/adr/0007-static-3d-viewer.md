# ADR-0007: Static, dependency-free 3D viewer

Status: accepted (2026-11-08)

## Context
E4 needs a 3D view of the satellites used per epoch. Options: CesiumJS, three.js, or a hand-written canvas projection.

## Decision
The solver exports JSON (`--json`, `src/export/`) and `scripts/make_viewer.py` embeds it into a single HTML file rendered by a ~100-line canvas 2D script with its own rotation/projection.
- CesiumJS: best globe, but needs a CDN or a bundled ~10 MB library and, for imagery, an access token. Rejected: the viewer must work offline and be reproducible from the repository alone.
- three.js: loaded from a CDN or vendored (~1 MB). Rejected: a dependency for what is a wireframe sphere and a few dozen points.
- Own canvas projection: chosen. Orthographic view, no perspective, no occlusion (satellites behind the Earth are drawn too), which is acceptable for an inspection tool and stated in the viewer's behaviour, not hidden.
The JSON is the stable interface; a Cesium/CZML exporter can be added without touching the solver.

## Consequences
- `SatInfo` now carries the ECEF satellite position used in the solution (additive change).
- The viewer is a snapshot of the exported epochs (stride), not a streaming view; full day at stride 10 is 0.47 MB.
- Rendering correctness is checked by eye on a screenshot, not by automated tests (spec E4).
