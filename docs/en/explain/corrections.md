# Corrections and geometry: Klobuchar, Saastamoinen, Sagnac, ECEF/ENU

Code: [src/corrections/corrections.cpp](../../../src/corrections/corrections.cpp), [src/geo/geo.cpp](../../../src/geo/geo.cpp).
Sources: IS-GPS-200 20.3.3.5.2.5 (Klobuchar), Saastamoinen (1972) in the form used by RTKLIB `tropmodel`, WGS84.
All numerical values were cross-checked against RTKLIB functions (`ionmodel`, `tropmodel`, `ecef2pos`, `satazel`, `dops`), see `tests/unit/test_geo_corrections.cpp`.

## Idea
Each pseudorange `P = ρ + c·dt_r − c·dt_sv + I + T + ε`. Satellite clock, ionosphere `I` and troposphere `T` must be removed or modelled; `ρ` is the geometric range,
which must be computed in a frame where Earth rotation during signal travel is accounted for.

## Equations
### Klobuchar (L1 ionosphere), function `klobucharDelay`
| # | Equation | Meaning |
|---|---|---|
| 1 | `ψ = 0.0137/(E + 0.11) − 0.022` | earth-centred angle between user and pierce point of the thin shell at 350 km, `E` in semicircles |
| 2 | `φ_I = φ_u + ψ cos A` (clamped to ±0.416), `λ_I = λ_u + ψ sin A / cos φ_I` | pierce point |
| 3 | `φ_m = φ_I + 0.064 cos(λ_I − 1.617)` | geomagnetic latitude |
| 4 | `t = 43200 λ_I + t_gps` mod 86400 | local time at the pierce point |
| 5 | `F = 1 + 16 (0.53 − E)³` | obliquity (slant) factor |
| 6 | `AMP = Σ α_n φ_m^n` (≥ 0), `PER = Σ β_n φ_m^n` (≥ 72000) | amplitude and period of the half-cosine |
| 7 | `x = 2π(t − 50400)/PER`; `δ = F·(5e-9 + AMP(1 − x²/2 + x⁴/24))` if `|x| < 1.57`, else `F·5e-9` | delay in seconds; multiplied by `c` |

The model removes about 50 % of the ionospheric delay (RMS). The night value is a constant 5 ns (1.5 m) times `F`.

### Saastamoinen (troposphere), function `saastamoinenDelay`
Standard atmosphere: `p = 1013.25 (1 − 2.2557e-5 h)^5.2568` hPa, `T = 15 − 6.5e-3 h + 273.16` K, vapour pressure `e = 6.108 · RH · exp((17.15 T − 4684)/(T − 38.45))` hPa, `RH = 0.7`.
`T_slant = [0.0022768 p / (1 − 0.00266 cos 2φ − 0.00028 h/1000) + 0.002277 (1255/T + 0.05) e] / sin(el)`.
Hydrostatic part ≈ 2.3 m at the zenith, wet part ≈ 0.1 m (standard atmosphere, not measured weather).
The `1/sin(el)` mapping is crude below ~10° (reason for the 10° mask) and diverges at the horizon.

### Sagnac, function `sagnacRotate`
The ECEF frame rotates with Ω̇e = 7.2921151467e-5 rad/s. During the travel time `τ ≈ 0.07 s` the Earth turns by `θ = Ω̇e τ ≈ 5e-6 rad`, so the satellite, fixed in the ECEF frame of
the transmission epoch, must be rotated into the ECEF frame of the reception epoch: `x' = x cos θ + y sin θ`, `y' = −x sin θ + y cos θ`. Effect up to ~30 m on the range.
`τ` is the geometric range over `c`, recomputed at each iteration.

### Geodetic and local frames (`geo`)
- ECEF → geodetic: fixed-point iteration `φ = atan2(z + e² N sin φ, p)` with `N = a/√(1 − e² sin²φ)`, `h = p/cos φ − N` (or `z/sin φ − N(1 − e²)` near the poles).
- ENU rotation matrix from `(φ, λ)`; azimuth `A = atan2(E, N)`, elevation `el = atan2(U, √(E² + N²))`.

## Decisions and rejected alternatives
- Klobuchar parameters come from the header of the nav file (`GPSA`, `GPSB`); GPS time of week of reception is used for `t`.
- Saastamoinen with fixed standard atmosphere and RH 0.7 (same as RTKLIB) instead of measured weather; the project has no meteorological data for BOR1.
- Rejected: Niell/GMF mapping functions (more accurate; the 10° mask keeps the simple mapping acceptable, can be an extension).
- Sagnac applied as a rotation of the satellite position (not RTKLIB's first-order range term `Ω̇e (x_s y_r − y_s x_r)/c`); the two agree to ~mm.

## Results
Reproduces RTKLIB to 1e-9 m (Klobuchar, Saastamoinen) and 1e-11 rad (geodetic angles) on the test vectors. Test-vector magnitudes: Klobuchar 1.5 m (night, zenith) to 6.8 m (afternoon, 11.5° elevation, example coefficients);
Saastamoinen 2.39 m at 86° elevation, 12.0 m at 11.5° at BOR1 (h = 124 m).

## Control questions
<details><summary>1. Why is the Klobuchar delay never below 5 ns·F even at night, and what is the 1.57 limit?</summary>

The ICD models the diurnal curve as a half-cosine only for `|x| < π/2` (1.57 is the truncated value); outside it, the curve is replaced by the constant night floor of 5 ns.
The cosine is approximated by its Taylor expansion up to x⁴ since the argument is small inside the window.
</details>

<details><summary>2. Why can the ionosphere not be corrected for a single-frequency receiver by simple subtraction, and what does Klobuchar fix?</summary>

The delay depends on the electron content (varies by day, place, solar activity) and is ∝ 1/f². Dual-frequency receivers measure it. A single-frequency receiver can only use a
coarse model driven by 8 coefficients broadcast per day, which removes about half the error.
</details>

<details><summary>3. What sign has the Sagnac correction and what happens if the rotation direction is wrong?</summary>

The satellite is rotated by −Ω̇e τ about z (east-turning Earth → the satellite appears shifted west in the reception frame). Wrong sign doubles the error instead of removing it:
tens of metres on the range, a position error of several metres (the F5 ablation and `tests/unit/test_solver.cpp` show 1..60 m when Sagnac is skipped).
</details>

<details><summary>4. Why do atmospheric delays grow with decreasing elevation and why is the model limited by the elevation mask?</summary>

The ray crosses the atmosphere obliquely; the path length scales roughly as `1/sin(el)` for the troposphere and by the factor `F` for the ionosphere. Simple mapping functions are inaccurate near
the horizon and multipath is stronger, so the 10° mask trades geometry for error size.
</details>

<details><summary>5. What is the difference between geodetic and geocentric latitude and why does the ENU frame need the geodetic one?</summary>

The ellipsoid normal (local "up") does not pass through the Earth's centre except at the poles and the equator; the geodetic latitude is the angle of the normal, which defines the local vertical for ENU and for height.
</details>

<details><summary>6. How was the Saastamoinen function validated without having true weather data?</summary>

Against RTKLIB's `tropmodel` on the same inputs, and by physical checks (zenith ≈ 2.3 m, `1/sin(el)` scaling, decrease with height). That proves the implementation, not the model's accuracy.
</details>
