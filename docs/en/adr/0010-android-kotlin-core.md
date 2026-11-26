# ADR-0010: Android app as a pure-Kotlin core plus a thin Android module

Status: accepted (2026-11-26)

## Context
The instructor asks for a Kotlin (Android) application that receives GNSS measurements and navigation messages, logs them, computes satellite positions, converts the signal to RINEX and optionally computes a position. The C++ project already contains the orbit, clock, correction and solver code, and a RINEX parser.

## Options
| Option | Pros | Cons |
|---|---|---|
| Reuse the C++ code through JNI/NDK | One implementation | NDK + CMake + Eigen on Android; numerics testable only on a device or emulator; the app would no longer be "a Kotlin app" for the course |
| Port the algorithms to Kotlin, keep C++ as the reference | Numerics run as plain JVM unit tests on the PC; fixtures and the C++ output serve as oracle; readable for the course | Two implementations to keep in step |
| Write everything inside the Android module | Fewer modules | Untestable without a device; the Android SDK classes leak into the numerics |

## Decision
Port. `android/core` is a plain Kotlin/JVM module with no Android classes (time, orbit, clock, Klobuchar, Saastamoinen, Sagnac, weighted least squares with ISB, RINEX reader/writer, raw-measurement conversion, LNAV decoder). `android/app` is a thin Activity plus a recorder class that only translates Android objects into core types. The C++ code stays the reference: Kotlin SPP is tested against its output (T1) and RINEX files written in Kotlin are solved by the C++ binary (T4).

## Consequences
- All numerics are tested without a phone (16 tests, thresholds in specs/A1.md). What cannot be tested here: the Android listeners, `GnssMeasurement` state handling for Galileo, the byte layout of `GnssNavigationMessage.getData()` and real LNAV frames. A parity failure on real data would show up as "parity failures" in the app, not as silently wrong ephemerides.
- Two code bases must be kept in step; the T1/T4 tests catch divergence on the BOR1 slice.
- Gradle toolchain: AGP 9.1.0 (built-in Kotlin), Kotlin JVM plugin 2.2.10 for `core`, Gradle 9.3.1, JVM target 17.
