# Orbit module: satellite position from the broadcast ephemeris

Code: [src/orbit/orbit.cpp](../../../src/orbit/orbit.cpp), header [orbit.hpp](../../../src/orbit/orbit.hpp).
Source: IS-GPS-200, Table 20-IV ("Elements of coordinate systems"); parameters in Table 20-III; RINEX 3.0x nav record layout.
Status: **spike** (one satellite, 8 epochs). The full-day, all-satellite check is F2.

## Idea
The ephemeris gives a Keplerian orbit at reference time `toe` plus harmonic corrections and drift rates. We
propagate to time `t`, compute the position in the orbital plane, then rotate into the Earth-fixed frame (ECEF),
accounting for the Earth rotating underneath the orbit.

## Derivation, step by step (function `satellitePositionEcef`)
| # | Equation | Meaning | Why |
|---|---|---|---|
| 1 | `A = (sqrtA)^2` | semi-major axis | the message transmits sqrt(A) |
| 2 | `n0 = sqrt(mu / A^3)` | Kepler mean motion | 3rd Kepler law |
| 3 | `tk = t - toe`, wrapped to ±302400 s | time since reference | `wrapWeek`; handles week rollover |
| 4 | `n = n0 + Δn` | corrected mean motion | Δn absorbs gravity-model errors |
| 5 | `Mk = M0 + n·tk` | mean anomaly | uniform angle growing with time |
| 6 | `Mk = Ek - e·sin(Ek)` | Kepler's equation | transcendental; Newton iteration to `|ΔE| < 1e-12` (`solveKepler`) |
| 7 | `vk = atan2(sqrt(1-e²)·sinEk, cosEk - e)` | true anomaly | angle seen from Earth's centre |
| 8 | `Φk = vk + ω` | argument of latitude | angle from ascending node |
| 9 | `δuk, δrk, δik` = `{Cus,Crs,Cis}·sin2Φk + {Cuc,Crc,Cic}·cos2Φk` | second-harmonic corrections | Earth's oblateness, Sun/Moon perturbations |
| 10 | `uk = Φk + δuk`, `rk = A(1 - e·cosEk) + δrk`, `ik = i0 + δik + IDOT·tk` | corrected values | |
| 11 | `x' = rk·cos uk`, `y' = rk·sin uk` | position in the orbital plane | |
| 12 | `Ωk = Ω0 + (Ω̇ - Ω̇e)·tk - Ω̇e·toe` | longitude of ascending node in ECEF | `Ω0` is referenced to the weekly epoch, so `Ω̇e·toe` is subtracted; `-Ω̇e·tk` because the ECEF frame rotates |
| 13 | `x = x'cosΩk - y'cos(ik)sinΩk`, `y = x'sinΩk + y'cos(ik)cosΩk`, `z = y'sin(ik)` | ECEF position | rotation by `ik` about x, then by `Ωk` about z |

Constants (IS-GPS-200, not interchangeable with Galileo): `mu = 3.986005e14 m³/s²`, `Ω̇e = 7.2921151467e-5 rad/s`.

## Decisions and rejected alternatives
- **Newton iteration with a convergence check** instead of a fixed number of iterations (handoff requirement). Start value `Ek = Mk` is enough because `e < 0.03`.
- **No `sincos`/SIMD tricks** in the MVP: readability and defensibility first (E5 vectorises later using this as the scalar reference).
- **No validity check on `|tk|`** inside the function; ephemeris selection (nearest `toe`, healthy, < ~2 h) belongs to the caller.
- **Oracle: IGS rapid SP3** (final product was not yet published for this date). SP3 is centre of mass, broadcast is the antenna phase centre, so a systematic offset of order 1 m is expected and is not an error.

## Spike result (G08, 2026-10-15, toe=345584, 8 epochs every 15 min)
3D difference to SP3: 1.44, 1.47, 1.51, 1.56, 1.64, 1.71, 1.68, 1.49 m. Tolerance of 5 m was fixed before the comparison
(see test header). The smooth, slowly varying difference is consistent with a systematic APC/CoM offset plus normal
broadcast-orbit error; this is an expectation, not yet demonstrated. F2 should split the error into radial/along/cross-track
components to check it.

## Control questions
<details><summary>1. Why is `tk` wrapped to ±302400 s?</summary>

`toe` and `t` are seconds of the GPS week. Near the week rollover, `t - toe` can be ±604800 s off from the true
time difference; wrapping gives the real offset (at most a few hours).
</details>

<details><summary>2. Why subtract `Ω̇e·toe` in `Ωk`?</summary>

`Ω0` is the node longitude at the start of the week (weekly epoch), not at `toe`. The ECEF node moves at `(Ω̇ - Ω̇e)`,
so to reference it to `toe` we account for `Ω̇e·toe` of Earth rotation. IS-GPS-200 writes it exactly this way.
</details>

<details><summary>3. What happens if you forget `Δn`?</summary>

Mean anomaly error `Δn·tk`. With `Δn ≈ 5e-9 rad/s` and `tk = 3600 s` this is `1.8e-5 rad`, times `A ≈ 2.66e7 m` about 480 m along-track.
</details>

<details><summary>4. Why do we need the second-harmonic corrections if the orbit is almost Keplerian?</summary>

Perturbations (Earth's oblateness J2, Sun and Moon) are not Keplerian. The corrections are tens to hundreds of metres
(`Crc = 239 m` for G08), so skipping them ruins the metre-level accuracy.
</details>

<details><summary>5. Why can 1.5 m differ from SP3 even when the code is right?</summary>

Broadcast ephemeris is a prediction (orbit error ~1 m), SP3 is a post-processed solution; SP3 refers to the
centre of mass and the broadcast ephemeris to the antenna phase centre.
</details>

<details><summary>6. Is this position valid for pseudoranges directly?</summary>

Not quite. It is the position at time `t` in ECEF as of that instant. The signal travelled ~70 ms, during which the Earth
rotated, so the solver rotates it by `Ω̇e·τ` (Sagnac) and evaluates it at transmission time (F3).
</details>
