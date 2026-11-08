# ADR-0009: MPI batch over station-days

Status: accepted (2026-11-08)

## Context
E3 asks for many stations/days processed in parallel, with scaling and honest I/O notes. One station-day takes ~0.3 s, of which ~45 % is RINEX parsing and CSV writing.

## Options
| Option | Pros | Cons |
|---|---|---|
| Parallelise epochs inside one file (OpenMP/MPI) | Speeds up a single run | Epochs are cheap (~0.1 ms); parsing stays serial; more code in the solver |
| MPI over jobs (one station-day per job) | No communication during work; the solver is untouched; the CLI and batch share `runFile` | Parallelism limited by the number of jobs |
| Separate processes started by a script | No MPI dependency | No scaling study of an MPI program; no gathered timings |

## Decision
MPI over jobs. Static (`i mod P`) and dynamic (one-sided atomic counter on rank 0) scheduling, rank 0 gathers the per-job timings with `MPI_Reduce` into a summary CSV. Failures never stop other jobs; exit code != 0. MPI is optional in CMake. Output equals the serial CLI byte for byte (tested).

MPI is initialised with `MPI_THREAD_MULTIPLE` because rank 0 runs a helper thread in the dynamic schedule: MS-MPI has no asynchronous progress, so one-sided requests to a rank that computes are served only when it enters MPI. The helper blocks in a barrier on a duplicated communicator to keep the progress engine running. Measured effect: strong efficiency at 16 ranks 0.13 without, 0.46 with the helper (specs/E3.md). A point-to-point coordinator rank was considered and rejected because it wastes one rank.

## Consequences
- Scaling is bounded by the job count (16 here) and, at 16 ranks, by SMT/bandwidth; the I/O share (45-52 %) caps the gains.
- The helper-thread workaround is specific to implementations without asynchronous progress; with others it is harmless but unnecessary.
- CI installs OpenMPI so that the MPI test runs there too.
