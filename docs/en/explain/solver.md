# Solver: transmit time, least squares, DOP

Code: [src/solver/solver.cpp](../../../src/solver/solver.cpp), header [solver.hpp](../../../src/solver/solver.hpp). Decisions: [ADR-0003](../adr/0003-solution-method.md), [ADR-0005](../adr/0005-weighting-and-iteration-strategy.md).

## Idea
Four unknowns `(x, y, z, c·dt_r)` and at least four pseudoranges. The model `P_i + c·dt_sv,i − I_i − T_i = ρ_i(x) + c·dt_r` is nonlinear in the position, so it is linearised
around the current estimate and solved repeatedly (Gauss–Newton) until the update is below 0.1 mm.

## Equations
| # | Equation | Where | Why |
|---|---|---|---|
| 1 | `t_sv = t_tag − P/c` | `satelliteState` | satellite-clock time of transmission; the receiver clock bias is inside `P`, so it cancels in `t_tag − P/c` |
| 2 | `t_tx = t_sv − dt_sv`, `dt_sv` evaluated twice | `satelliteState` | GPS time of transmission, at which the orbit is evaluated |
| 3 | `r_s = R_z(−Ω̇e τ) · r_s(t_tx)`, `τ = ‖r_s − r‖/c` | `sagnacRotate` | ECEF frame at reception |
| 4 | `ρ = ‖r_s − r‖`, `e = (r_s − r)/ρ` | `solveEpoch` | geometry |
| 5 | `v = P + c·dt_sv − I − T − ρ − c·dt_r` | `solveEpoch` | pre-fit residual (observed minus computed) |
| 6 | `G = [−eᵀ  1]` | `solveEpoch` | design matrix, one row per satellite |
| 7 | `δx = (GᵀWG)⁻¹ GᵀW v`, `W = diag(1/σ²)` | `solveEpoch` | weighted normal equations; `(x, c dt_r) += δx` |
| 8 | `Q = (GᵀG)⁻¹` in ENU: GDOP = √tr Q, PDOP = √(Q₁₁+Q₂₂+Q₃₃), HDOP = √(Q₁₁+Q₂₂), VDOP = √Q₃₃ | `computeDops` | geometry strength; unweighted |

`W` uses the RTKLIB-compatible variance (ADR-0005). The linearisation point also drives `I`, `T` and the elevation, so they are recomputed every iteration.

## Decisions and rejected alternatives
- **Receiver clock in time tags:** the receiver clock offset (up to ms) is not estimated before computing the satellite position. Because `P` contains `c·dt_r`, `t_tag − P/c` is exactly the satellite-clock time of transmission, and the position error from an
  uncorrected 1 ms offset (≈ 4 m) never appears. Verified by a simulation with a 1 ms receiver clock offset (`tests/unit/test_solver.cpp`).
- **Start point:** arbitrary. From (0,0,0) 6 iterations are needed at most for the BOR1 day, from the header position 3; the results agree to 0.0014 mm.
- **Mask inside the iteration** (ADR-0005), after the first iterate has brought the position near the Earth.
- **No RAIM / chi-square test** (RTKLIB has one): not needed for this dataset (no epoch failed), flagged as a possible extension.
- DOP is unweighted and computed in local ENU, so HDOP/VDOP are horizontal/vertical.

## Results (BOR100POL 2026-10-15, 2880 epochs, 7–12 satellites, mean 9.2)
| Check | Threshold (fixed before) | Result |
|---|---|---|
| Epochs with a solution | 2880 | 2880 (0 skipped) |
| Difference to RTKLIB, 3D, per epoch | 95 % < 1.5 m, max < 5 m | 95 % 0.56 m, max 1.12 m, RMS 0.30 m |
| Horizontal RMS to IGS reference | ≤ 1.9 m | 0.92 m (RTKLIB 0.95 m) |
| Vertical RMS to IGS reference | ≤ 4.0 m | 1.97 m (RTKLIB 2.00 m) |
| Start (0,0,0) vs header | < 1 mm | 0.0014 mm |
| Iterations per pass | ≤ 10 | 6 (zero start), 3 (header start) |
DOP: GDOP 1.3–4.3 (mean 2.0), PDOP mean 1.8, HDOP mean 0.98, VDOP mean 1.5.
Mean error E/N/U = +0.26/+0.15/−1.44 m: a systematic vertical bias that RTKLIB shows as well (−1.52 m), so it is not specific to this implementation. Its cause is not analysed yet (the F5 ablation will break it down).

## Control questions
<details><summary>1. Why can the receiver clock offset be ignored when computing the satellite position, and what would it cost otherwise?</summary>

It is inside `P`, so `t_tag − P/c` equals the satellite clock time of transmission and the clock bias cancels. If one used `t_tag` as GPS time of reception with a 1 ms offset, the satellite position would be taken
at a wrong time: the satellite moves ~3.9 km/s, i.e. ~4 m along the orbit, which maps into a position error of metres.
</details>

<details><summary>2. Why is `G` row `[−e 1]` with a minus sign?</summary>

`ρ = ‖r_s − r‖`, so `∂ρ/∂r = −(r_s − r)/ρ = −e`. The clock column is `+1` because `c·dt_r` enters `P` with a plus sign.
</details>

<details><summary>3. What does it mean physically that the solver converges from (0,0,0)?</summary>

The problem is only mildly nonlinear: the satellites are 20 000 km away, so the line-of-sight vectors change little for position changes of the order of the Earth's radius, and Gauss–Newton converges quickly even from a start point 6 370 km off (measured: at most 6 iterations over the whole day).
</details>

<details><summary>4. What did the four non-converging epochs teach?</summary>

A discontinuity in the model (the troposphere at the horizon) breaks Gauss–Newton: the Jacobian ignores the delay's dependence on position, so the update oscillates. Fix: keep satellites below the mask out of every iteration (ADR-0005).
</details>

<details><summary>5. Why is the vertical error larger than the horizontal one?</summary>

All satellites are above the horizon, so the geometry has no "from below" constraint: VDOP (1.5) is larger than HDOP (1.0). In addition, the vertical position is correlated with the receiver clock and the troposphere error, which both act on every range with almost the same sign.
</details>

<details><summary>6. What does DOP tell you and what does it not?</summary>

It scales the range error to the position error for the given geometry (`σ_pos ≈ DOP · σ_range`). It says nothing about the actual range error (bias from the ionosphere, multipath), and with weights the true covariance is `(GᵀWG)⁻¹`, not `(GᵀG)⁻¹`.
</details>

<details><summary>7. How is the comparison with RTKLIB meaningful if both use broadcast models?</summary>

It tests the implementation, not the models: with the same models and weighting the two should agree to well below the model error. The remaining 0.30 m RMS difference is not yet explained; candidates are RTKLIB's ephemeris variance term (not taken over, ADR-0005), its first-order Sagnac term and its different time handling. The error against the IGS reference (1–2 m) is dominated by the models and is nearly equal for both programs.
</details>
