# ADR-0003: Positioning method

Status: accepted (2026-11-08); revisit if the course instructor requires a specific ("vector") method.

## Context
The instructor did not constrain language or method. Options for computing a position from pseudoranges:

| Option | Pros | Cons |
|---|---|---|
| Iterative least squares (Gauss-Newton) on linearised pseudorange equations | Standard in receivers and RTKLIB; weighting is easy; DOP follows from `(GᵀG)⁻¹`; natural extension to extra unknowns (ISB) | Needs an initial guess (converges from the Earth's centre in a few iterations) |
| Closed-form (Bancroft) | No initial guess | No natural weighting/DOP; extension to multi-system is awkward; used best as an initial guess only |
| Kalman filter (EKF) | Uses dynamics, smoother | Needs a motion model; static SPP validation gets harder to explain; overkill for MVP |

## Decision
Iterative least squares with 4 unknowns (x, y, z, c·dt_r), state vector sized by the number of GNSS systems
so that Galileo (ISB) fits later. Convergence criterion `|Δx| < 1e-4 m`, max 10 iterations. Start from (0,0,0);
a test checks that starting from `APPROX POSITION XYZ` gives the same result.

## Consequences
The solver is isolated in `src/solver/`, so another method can be added without touching parser, orbit or corrections.
