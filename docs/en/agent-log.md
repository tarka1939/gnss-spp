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
