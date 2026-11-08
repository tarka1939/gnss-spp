# Clock module: satellite clock correction

Code: [src/clock/clock.cpp](../../../src/clock/clock.cpp), header [clock.hpp](../../../src/clock/clock.hpp).
Source: IS-GPS-200, 20.3.3.3.3.1 (clock correction polynomial, relativistic term) and 20.3.3.3.3.2 (group delay `TGD`);
RINEX 3.0x nav record (first line: `af0 af1 af2`, seventh line: `TGD`).

## Idea
The satellite clock is not exactly GPS time. The message gives a quadratic model of its offset, valid around `toc`.
The receiver needs the offset at transmission time because 1 µs of clock error is ~300 m of pseudorange error.

## Equations (function `satelliteClockOffsetL1`)
| # | Equation | Function | Why |
|---|---|---|---|
| 1 | `Δt = t − toc`, wrapped to ±302400 s | `satelliteClockPolynomial` | week rollover, as for `tk` |
| 2 | `poly = af0 + af1·Δt + af2·Δt²` | `satelliteClockPolynomial` | broadcast model of bias, drift, drift rate |
| 3 | `Δtr = F·e·sqrtA·sin(Ek)`, `F = −4.442807633e-10 s/√m` | `relativisticCorrection` | periodic relativistic effect of the eccentric orbit; `Ek` from the orbit module |
| 4 | `dt_sv(L1) = poly + Δtr − TGD` | `satelliteClockOffsetL1` | single-frequency L1 C/A user; sign convention `t_gps = t_sv − dt_sv` |

`F = −2·sqrt(μ)/c²`: gravitational potential and velocity change along an eccentric orbit, which modulates the clock rate.
The mean (constant) relativistic rate offset is already compensated on board by detuning the oscillator, so only the periodic part remains.

## Decisions and rejected alternatives
- `Δtr` is computed in the clock module from `eccentricAnomaly` of the orbit module (one source of `Ek`), not recomputed with its own Kepler solver.
- Evaluating the polynomial at the *transmit* time `t_tx` is the solver's job (F3). The module takes whatever time it is given.
- The SP3 oracle compares **only the polynomial part** (decided in the F2 spec before running): IGS clocks are iono-free and exclude the periodic relativistic term and `TGD`.
- Common offset between the broadcast time scale and the IGS time scale is removed by the per-epoch median across satellites; it is a time-scale convention, not a satellite error.

## Results (BOR100POL day, 3072 satellite-epochs vs IGS rapid SP3)
Polynomial-only residual after median removal: RMS 0.218 m, max 1.229 m (thresholds 1.5 m and 3 m, fixed beforehand).
Including `Δtr` the RMS would be 5.08 m, which supports the convention that SP3 clocks exclude it.
Sample magnitudes: G08 `Δtr = −21.6 ns` (−6.5 m), `TGD = 4.66 ns` (1.4 m).

## Control questions
<details><summary>1. What is the size of the relativistic periodic term and why is it ∝ e?</summary>

Up to ~46 ns (~14 m) for `e = 0.02`: `F·e·sqrtA` ≈ 4.4e-10·0.02·5153. It comes from the velocity and potential
variation along the orbit; for a circular orbit both are constant and the term vanishes.
</details>

<details><summary>2. Why is `TGD` subtracted for L1 C/A?</summary>

The broadcast clock polynomial refers to the ionosphere-free P(L1)/P(L2) combination. The L1 C/A signal has its own
hardware delay relative to it, which `TGD` describes: `dt_L1 = dt_sv − TGD`. A dual-frequency iono-free user does not subtract it.
</details>

<details><summary>3. What if the sign of `Δtr` is wrong?</summary>

The error is `2·|Δtr|`, i.e. up to ~28 m instead of zero, and it varies with the orbit phase, so it would not average out.
In this project it would show up as a degradation against SP3 clocks of several metres (the "with Δtr" RMS of 5.08 m shows what a
double application costs).
</details>

<details><summary>4. How does a satellite clock error enter the position?</summary>

One-to-one as a pseudorange error: `c·δt = 0.3 m` per ns. A 1 µs error is 300 m on that satellite, which the LSQ spreads over the
position and receiver clock according to the geometry.
</details>

<details><summary>5. Why wrap `Δt` and why is `toc` different from `toe`?</summary>

Same reason as for `tk`: times are seconds of week. `toc` is the clock reference epoch and `toe` the orbit reference epoch;
the message carries both, and they are usually but not always equal (G08 above: both 345584).
</details>

<details><summary>6. Why compare against SP3 without `Δtr`, and what does the 0.22 m RMS mean?</summary>

IGS clock products follow the convention that the periodic relativistic term is left to the user. 0.22 m (0.7 ns) is the
quality of the broadcast clock after removing the time-scale offset, in line with typical broadcast clock accuracy.
</details>
