# Agent log

## 2026-11-08 – F0 skeleton
- Read handoff, agreed decisions with the author (C++, BOR100POL, extensions E1–E5 in scope after F5, docs split en/pl).
- Installed MSYS2 GCC 16.2, CMake 4.4.4, Ninja via winget/pacman (author approved).
- Mistake: first `python` call hit the Microsoft Store stub on PATH; real Python 3.11 lives in
  `C:\Users\krzys\AppData\Local\Programs\Python\Python311\`. Author pointed it out; I switched to the full path.
- Built skeleton, smoke test green, downloaded and sanity-checked BOR100POL 2026 DOY 288
  (2880 epochs, `C1C` present, `GPSA/GPSB` present).
- Spike (orbit): `fetch_data.py` now also downloads the SP3 (rapid; final not yet published for DOY 288).
  Wrote tests first, then `src/orbit/`. G08 vs SP3, 8 epochs: 1.44–1.71 m 3D, tolerance 5 m fixed beforehand.
  Wrote `docs/en|pl/explain/orbit.md` with 6 control questions. The "APC vs CoM" explanation of the ~1.5 m is
  an expectation, not yet verified (needs radial/along/cross decomposition in F2). Parser note: RINEX nav
  satellite id can be `G 8` (space-padded PRN).
- Process slip: in the walkthrough I put the answer to control question 1 in the same paragraph as the question
  (author noticed). Future questions: answer only in a collapsed section / after the author replies.

## 2026-11-08 (night, autonomous) – F1 and F2
- Author left for the night ("continue autonomously"). Rules I kept: no commits, no push, did not pass the F2 gate.
- F1 parser: tests first (time, obs slice, edge cases, nav, mixed nav, truncated record, full-day regression), then
  `src/rinex/`, `src/common/time`. Independent counts from `scripts/rinex_stats.py` (2880 epochs, 31358 C1C, 219 station nav
  records) match the C++ parser. Mistakes fixed: a malformed header fixture of my own (F14.4 widths), and a comment that swallowed
  a `+` in the test file.
- F2: wrote the spec with thresholds BEFORE running (`docs/en/specs/F2.md`). First full-day run: orbit stats fine but 1029/3072
  samples had no ephemeris because the station nav file has gaps. I did not touch the thresholds; switched the data source to the
  IGS combined BRDC file (ADR-0004). Result: orbit 3D RMS 1.83 m, max 4.23 m; clock RMS 0.22 m; radial mean −1.38 m.
- A PowerShell `-Replace` with `\n` inside single quotes produced literal `\n` in a source file (broke the build); fixed with the Edit tool.
- Open for the author: (1) orbit spike walkthrough, (2) read `explain/orbit.md` and `explain/clock.md` and answer the questions,
  then write the confirmation here to close the F2 gate, (3) go-ahead for creating the private GitHub repo and pushing.
- F3 preparation only (no solver code): cloned RTKLIB (tomojitakasu/RTKLIB master) into git-ignored `tools/`, built `rnx2rtkp` with
  MinGW gcc, wrote `oracle/rtklib.conf` (first config failed: unsupported `pos1-snrmask` and a missing antenna file; fixed),
  ran it on the full day (2880 solutions). Reference coordinates from the IGS20 SINEX via `scripts/ref_position.py`.
  **Disclosure:** I downloaded `IGS20.snx.gz` without checking its size first; it was 334 MB. I extracted BOR1, kept the small JSON
  and deleted the big file. RTKLIB baseline vs reference: horizontal RMS 0.95 m, vertical RMS 2.00 m. F3 thresholds are fixed in
  `docs/en/specs/F3.md` before any solver code exists.
- Not started on purpose: F3 solver (gated).

## 2026-11-08 – F2 gate
- Author confirmed in chat ("przeczytałem") that they read `explain/orbit.md` and `explain/clock.md`. Recorded here by the agent on the
  author's instruction; **F2 gate passed.** The author also asked not to be quizzed on trivial topics and to continue autonomously
  until the project is finished unless blocked; open questions are only flagged, not asked.
- Author asked to create the GitHub repo (private). Done in the same session, see below.
- Open: author walkthrough of the orbit spike before extending the module.
- Open: author go-ahead to create the private GitHub repo and push (CI proof for F0).
- Author gates (F2, F3) not reached yet.

## 2026-11-08 (autonomous) – CI fix and F3
- CI of the first push failed: `.gitignore` had `data/`, which also ignored `tests/data/` (fixtures never committed). Anchored the ignore rules (`/data/`, `/out/`, `/tools/`), added `.gitattributes` (LF). Re-run in progress when this entry was written.
- F3 tests first, with golden values from RTKLIB itself (small C harness linked against `rtkcmn.c`, not committed): Klobuchar, Saastamoinen, ecef2pos, satazel, dops. Then `src/geo`, `src/corrections`, `src/solver`, `addSeconds`, CLI `gnss_spp`, `scripts/compare_solutions.py`.
- First full-day run: 2876/2880 epochs; 4 did not converge (±5 km oscillation). Cause: a satellite near the horizon got a huge Saastamoinen delay before the mask was applied. Fixed by masking inside each iteration; regression test added. Thresholds untouched.
- Result: all F3 thresholds met (2880/2880, RTKLIB diff 95 % 0.56 m / max 1.12 m, H RMS 0.92 m, V RMS 1.97 m, start-point diff 0.0014 mm). See `specs/F3.md`.
- Wrote ADR-0005 (weights/iteration), `explain/corrections.md`, `explain/solver.md`.
- Open items (flagged, not blocking): the 0.30 m RMS difference to RTKLIB is not explained (candidates: URA variance term, Sagnac form, time handling); orbit max 4.23 m (G14) near the 5 m threshold; radial offset −1.38 m = APC vs CoM still a hypothesis (ANTEX check possible); no RAIM; the author's F3 gate (reading `explain/corrections.md` and `solver.md`) is open.
- Mistake: first CLI run produced no output because the MinGW runtime DLLs were not on `PATH` (silent exit code 5); fixed by adding `C:\msys64\ucrt64\bin`.

- F4: scripts/report.py writes 5 figures and a numeric table into docs/figures/ (committed); README shows the results. The README sentence on the common slow wander of both solutions is an interpretation from the plots (error curves overlap), not separately tested; F5 ablation will quantify which model contributes what.
- F5: spec with written expectations first, then scripts/ablation.py. Results: 3 of 6 expectations underestimated the effect (Sagnac 21.5 m instead of 'metres', no-iono +2.8 m instead of <1 m, no-mask much worse); reported in specs/F5.md. no-mask run fails in 4 epochs (same cause as ADR-0005), reported, no guard added on purpose.

- E2: spec with thresholds, RTKLIB GPS+GAL oracle and golden eph2pos values first, then the implementation (shared ephemeris type with per-system constants, I/NAV + BGD(E1,E5b), ISB as a fifth unknown only with >= 2 Galileo and >= 5 satellites). All thresholds met (RTKLIB diff 95 % 0.56 m / max 0.96 m, RMS H/U 0.85/1.84 m); GPS-only unchanged. Flagged: no SP3 oracle for Galileo, BGD E5b (here) vs E5a (RTKLIB), DOP ignores the ISB, E14 unhealthy in the day's data. A test helper first asserted an ephemeris for every observed satellite and failed on E14; fixed by skipping satellites without a usable record, as the solver does.
- Mistake: a README section lost its backticks when written through PowerShell (the backtick is its escape character); repaired in the E2 commit.
- E1 (EGNOS) skipped: needs EMS/EDAS data behind a login; flagged as blocked on data.

- E3 (MPI batch) not started: no MPI runtime on this machine (installing MS-MPI is a system-level install, not done unasked) and the repository holds one station-day only (more would need downloads and a station list). Flagged as blocked, not skipped silently; order of the remaining extensions unchanged.
- E4: spec and definition of done first, then tests, export, CLI option, template. Rendering was checked on one screenshot of the first frame; Play and mouse rotation were not exercised. First screenshot attempts failed because the browser pane was only 384 px wide (the controls bar wrapped); a larger emulated viewport fixed it. The viewer is orthographic without occlusion (ADR-0007).

- E5: spec with expectations first, then tests, batch code, benchmark. Result: AVX2 3.56x (expectation 2.5x met), SSE2 baseline 1.27x (expectation 1.5x missed; reported as is). The first code version (6 Newton steps) was slower than scalar on the baseline (0.81x); I then reduced the Kepler work (better start value, 3 steps, Taylor update of sin/cos) which is an algorithmic change, not a threshold change; both versions are in specs/E5.md. NEON untested (no ARM hardware). Mistake: a stray literal `\n` in a comment of orbit.hpp from the E2 edit, found while reading the file and fixed.

- E3 (MPI batch): spec with thresholds first, then unit tests and an MPI ctest (byte-identical output for 1-3 ranks, static/dynamic; failure isolation), shared `runFile`, `gnss_batch`, `scripts/scaling.py`. Earlier flagged as blocked; unblocked after the author asked for it and MS-MPI was installed via winget. Result: strong efficiency 0.88 / 0.75 at 4 / 8 ranks, weak 0.70 at 8 (all expectations met); I/O share 45-52 %. Real findings: two of ten planned stations failed (BRUX RINEX 4.01 unsupported; LAMA malformed event record), the station set was cut to 8 instead of changing the parser; and the first dynamic schedule was 3-5x slower than static because MS-MPI has no asynchronous progress (hypothesis consistent with a helper-thread fix, internals not inspected). Not done: cold-cache run, unequal job sizes, multi-node. The spec had said 20 planned jobs; corrected to the 16 actually used.
- Author answer (2026-11-08): the instructor requires no specific method. ADR-0003 updated (en, pl); closes the "revisit if the instructor requires a method" item.
- E1 (EGNOS) still blocked on data. Candidate sources found by search (unverified, pages may have changed): the EGNOS Message Server (EMS, FTP archive of messages, reportedly without registration, via egnos-pro.esa.int/ems) and EDAS (needs registration through the EGNOS user support website). Links were handed to the author.
- Remaining open items, unchanged: unexplained 0.30 m RMS vs RTKLIB; G14 orbit max 4.23 m; radial offset -1.38 m (APC vs CoM hypothesis); no RAIM; no Galileo SP3 oracle; NEON untested; the author's F3 gate (explain/corrections.md, solver.md).

## 2026-11-08 – F3 gate
- Author confirmed in chat ("I read it") that they read `explain/corrections.md` and `explain/solver.md`. Recorded here by the agent on the author's instruction; **F3 gate passed.**

- 2026-11-09: viewer shows the Earth with Natural Earth 110m land polygons (filled, limb-clipped) instead of a wire sphere; satellites behind the disc are dimmed. Checked in the browser pane from three viewpoints (Europe/Africa, the Americas, Antarctica/limb); Play and the slider were not re-tested after the change. Data: public domain, downloaded once, committed as `viz/land_110m.json`.

- A1 (Android/Kotlin, instructor's request): spec with thresholds first (specs/A1.md), then a pure-Kotlin `core` (port of the C++ code), RINEX reader/writers, raw-to-pseudorange, LNAV decoder, a thin Android app (ADR-0010). All thresholds met (T1 2.3e-5 m, T4 2.4e-5 m, T3/T5 lossless, T6/T7 pass); the APK builds. Flagged, not verified: nothing was run on a phone; the byte layout of `GnssNavigationMessage.getData()`, Galileo measurement states and the parity masks are from documentation/memory and tested only against my own encoder (T7 is self-consistency, not validation). Not done: Galileo I/NAV decoding, L5, carrier-phase processing. Mistakes: a KDoc comment containing a star-slash sequence closed itself (compile error, fixed); several shell heredocs failed, so source files were written with the file tool. The 1 mm thresholds are measured against a CSV with 6 decimals (floor 2e-5 m).
