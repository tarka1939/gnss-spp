# ADR-0006: Galileo E1 and the multi-system solver

Status: accepted (2026-11-08)

## Context
E2 adds Galileo E1 to the GPS L1 C/A solver. Galileo uses the same Keplerian broadcast parameterisation (IS-GPS-200 Table 20-IV form, Galileo OS SIS ICD) but with its own constants, its own clock-group-delay conventions and its own time scale offset to GPS (a few ns, ignored; the RINEX week of Galileo equals the GPS week).

## Decisions
1. **One ephemeris type.** `GpsEphemeris` carries `sys`, `tgd`, `tgd2` and `dataSource`; only the constants differ: mu = 3.986004418e14 (GPS 3.9860050e14), relativistic F = -4.442807309e-10 s/sqrt(m) (GPS -4.442807633e-10), same Omega-dot-e. Rejected: a `std::variant` of two types (duplicated Kepler code, no gain: the formulas are identical).
2. **I/NAV records, E1-E5b group delay.** For E1 (single-frequency) the clock is corrected with BGD(E1,E5b) from I/NAV records (`dataSource` bit 0), and only healthy records (`(health & 7) == 0`) are used. RTKLIB takes BGD(E1,E5a) from the same RINEX record. The two BGDs differ by about 1 ns (about 0.3 m) and the E1-E5b one matches the I/NAV clock reference; the 0.31 m RMS difference to RTKLIB did not grow with Galileo.
3. **ISB as a fifth unknown.** `P_gal = rho + c dt_r + ISB - c dt_sv + I + T`: Galileo rows get a 1 in the clock and the ISB column. ISB is estimated per epoch, only if at least 2 Galileo satellites and at least 5 satellites in total are available; otherwise Galileo is dropped for that iteration (one Galileo satellite would only be absorbed by the ISB and carries no information). Rejected: a fixed ISB from a calibration (not available; it would be a tuned value) and a random-walk ISB filter (needs a dynamics model; a different solver architecture, see ADR-0003).
4. **Atmosphere.** Klobuchar with the GPS coefficients and the same Saastamoinen model for E1 (the frequency is the same as L1; as RTKLIB). NeQuick-G is not implemented.
5. **Observations.** E1 pseudorange is `C1X` (E1 B+C), falling back to `C1C`. Galileo is read only when requested (`--galileo`), so GPS-only runs stay bit-identical.
6. **DOP** stays the unweighted 4-parameter geometric DOP over all used satellites; the ISB is not part of it (slightly optimistic, flagged).

## Consequences
- GPS-only behaviour unchanged: all F3 tests green, same numbers.
- No SP3 oracle for Galileo orbits (the IGS rapid product is GPS-only): the Galileo orbit is validated against RTKLIB `eph2pos` (golden values in `tests/unit/test_galileo.cpp`) and the position solution against RTKLIB GPS+GAL, so a bug common to both implementations would not be seen.
- Results: docs/en/specs/E2.md.
