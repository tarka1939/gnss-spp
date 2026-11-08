# ADR-0005: Observation weighting and iteration strategy of the solver

Status: accepted (2026-11-08)

## Context
Weighted least squares needs a variance per pseudorange. The author gave no constraint, and the F3 spec left the weighting scheme open.
Also, the first full-day run showed that the order of "apply mask" and "apply atmosphere" matters (see Consequences).

## Options for the weights
1. **Equal weights.** Simplest; a 10° satellite counts as much as a zenith one although its multipath, troposphere and ionosphere errors are several times larger.
2. **Elevation-dependent variance `σ² = a² + b²/sin²(el)`.** Standard textbook model; needs `a`, `b` chosen by us (free tuning parameters).
3. **RTKLIB variance terms** (`pntpos.c`): `0.09(1 + 1/sin el) + 0.09 (code bias) + (0.5·I)² + (0.3/(sin el + 0.1))²`.

## Decision
Default is option 3 (`Weighting::RtklibLike`); option 1 stays available (`--equal-weights`) and is a row of the F5 ablation.
Reason: RTKLIB is the oracle of F3. With the same weighting, the remaining differences between the two programs come from the
implementation (orbit, clock, Sagnac, iteration), which is what the comparison is meant to test. Choosing own constants `a`, `b`
would add two tuning parameters that cannot be justified without fitting them to the result, which the project forbids.
Not taken over: RTKLIB's ephemeris variance term (URA) and chi-square residual test; flagged as an open item.

## Iteration strategy
- State `(x, y, z, c·dt_r)`; start point is arbitrary, including the Earth's centre.
- Atmospheric models and the elevation mask are only evaluated once the iterate is near the Earth (|r| > 6200 km, |h| < 100 km);
  at the centre geodetic angles and elevations are meaningless.
- From then on, satellites below the mask at the *current iterate* are left out of that iteration (as RTKLIB does). After convergence,
  satellites below the mask at the *converged* position are removed permanently and the system is solved again until the set is stable.
- Transmit time uses `t_sv = t_tag − P/c` and `t_tx = t_sv − dt_sv`; the receiver clock bias is inside `P` and drops out of the time computation.

## Consequences
- First version applied the mask only after convergence. In 4 of 2880 epochs a satellite near the horizon received a Saastamoinen delay of
  `~1/sin(el)` (hundreds of metres), and the iteration oscillated with ±5 km (no convergence in 10 or 30 iterations). Fixed by masking per iteration;
  regression test in `tests/unit/test_solver.cpp`.
- DOP uses unweighted geometry (`(GᵀG)⁻¹` in local ENU), independent of the weighting choice.
