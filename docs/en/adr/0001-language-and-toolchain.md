# ADR-0001: C++20 + CMake + Eigen + Catch2

Status: accepted (2026-11-08)

## Context
The project needs a numerically oriented implementation of GNSS SPP. Planned extensions include MPI batch
processing and NEON/SIMD vectorisation. The author knows C/C++, Python and Java. The machine had no C++
toolchain; Java is only v8.

## Decision
- C++20, built with CMake (>= 3.24) and Ninja; local compiler GCC 16 (MSYS2 UCRT64), CI uses GCC on Ubuntu.
- Eigen 3.4 for linear algebra, Catch2 v3 for tests, both fetched with `FetchContent` (pinned tags).
- Python 3 only for tooling (data download, report, plots).

## Alternatives rejected
- Java 21 + Gradle + EJML: fine for the solver, but MPI/SIMD extensions are awkward and a JDK upgrade is needed.
- Python only: quick, but weak signal for a C++-oriented junior-developer portfolio and no path to SIMD/MPI.

## Consequences
CI and local builds must stay compiler-portable (warnings enabled: `-Wall -Wextra -Wpedantic -Wconversion`).
