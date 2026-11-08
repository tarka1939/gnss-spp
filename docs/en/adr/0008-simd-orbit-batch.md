# ADR-0008: SIMD batch orbit propagation with GCC/Clang vector extensions

Status: accepted (2026-11-08)

## Context
E5 asks for NEON/SIMD acceleration of orbit propagation. This machine is x86-64 (AVX2), CI is x86-64, and the author's target may be ARM (NEON). Options: (a) intrinsics per ISA, (b) a SIMD library (xsimd, std::experimental::simd, Highway), (c) compiler vector extensions, (d) rely on auto-vectorisation of the scalar code.

## Decision
(c): `v4d = double __attribute__((vector_size(32)))` in `src/orbit/orbit_simd.cpp`, one source for AVX2, SSE2 and NEON.
- (a) needs two code paths, and the NEON one could not be run or tested here. Rejected.
- (b) adds a dependency (and `std::experimental::simd` is not in MSVC/libc++); the code is small enough to not need it. Rejected.
- (d) does not work: the scalar code calls libm `sin`/`cos`/`atan2`, which the compiler cannot vectorise without a vector math library (`libmvec` is glibc only).
The batch code therefore brings its own `sincos` (reduction + Taylor) and avoids `atan2`; accuracy is tested against the scalar reference at 1e-6 m (observed far below that is not claimed, only the threshold is tested).
AVX2 is an opt-in CMake option for that one file (`-DGNSS_AVX2=ON`), without runtime CPU dispatch; the default build stays portable (SSE2 baseline, where the batch is only 1.27x faster than scalar). A runtime-dispatched build would be the next step if AVX2 were to be the default.

## Consequences
- The scalar `satellitePositionEcef` remains the reference and fallback (e >= 0.1 satellites).
- Fixed Kepler iteration count is valid for e < 0.1 (GPS/Galileo e < 0.03); documented in the header, tested by the fallback case.
- NEON is untested; ARM64 would use the same code through the vector extensions (FMA contraction there changes rounding at the 1e-16 level, covered by the tolerance). Flagged.
- Results and the honest miss of the baseline expectation: docs/en/specs/E5.md.
