#pragma once

#include <string>
#include <vector>

#include "solver/solver.hpp"

namespace gnss {

/// Everything needed to process one station-day. Shared by the CLI (`gnss_spp`) and the MPI batch
/// (`gnss_batch`), so both write byte-identical output for the same input.
struct RunOptions {
  std::string obsPath, navPath, outPath;
  bool galileo = false;
  bool startZero = false;  // false: start from the header's approximate position
  SolverOptions solver;
  std::string jsonPath;    // optional viewer export (E4)
  int jsonStride = 1;
};

struct RunSummary {
  bool ok = false;
  std::string error;       // if !ok
  int epochs = 0, solved = 0, skipped = 0;
  double readSec = 0.0;    // RINEX parsing (the I/O-bound part)
  double solveSec = 0.0;   // solver only
  double writeSec = 0.0;   // CSV and JSON output
};

/// Read, solve and write one station-day: `outPath` (solutions) and `outPath + ".skipped.csv"`.
/// Never throws: failures (missing file, parse error, unwritable output) are returned in `error`.
RunSummary runFile(const RunOptions& opt);

/// One job per non-empty, non-comment ('#') line: `OBS NAV OUT [galileo] [mask=DEG]` separated by whitespace.
/// Throws std::runtime_error if the file cannot be read or a line is malformed.
std::vector<RunOptions> readJobFile(const std::string& path);

}  // namespace gnss
