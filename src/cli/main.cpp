// gnss_spp: single point positioning of one station-day from RINEX 3 observation + navigation files.
//
//   gnss_spp --obs OBS.rnx --nav NAV.rnx --out solution.csv [options]
//
// Writes one CSV row per solved epoch; epochs without a solution go to <out>.skipped.csv with the reason.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>

#include "batch/runner.hpp"

namespace {

void usage() {
  std::cerr << "usage: gnss_spp --obs OBS --nav NAV --out CSV [--mask DEG] [--no-iono] [--no-tropo]\n"
               "                [--no-sagnac] [--equal-weights] [--start header|zero] [--galileo]\n"
               "                [--json PATH] [--json-stride N]\n";
}

}  // namespace

int main(int argc, char** argv) {
  std::string obsPath, navPath, outPath, start = "header";
  bool galileo = false;
  std::string jsonPath;
  int jsonStride = 1;
  gnss::SolverOptions opt;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&]() -> std::string {
      if (i + 1 >= argc) {
        usage();
        std::exit(2);
      }
      return argv[++i];
    };
    if (a == "--obs") obsPath = next();
    else if (a == "--nav") navPath = next();
    else if (a == "--out") outPath = next();
    else if (a == "--mask") opt.elevationMaskDeg = std::stod(next());
    else if (a == "--no-iono") opt.useKlobuchar = false;
    else if (a == "--no-tropo") opt.useTroposphere = false;
    else if (a == "--no-sagnac") opt.useSagnac = false;
    else if (a == "--equal-weights") opt.weighting = gnss::Weighting::Equal;
    else if (a == "--galileo") galileo = true;
    else if (a == "--json") jsonPath = next();
    else if (a == "--json-stride") jsonStride = std::stoi(next());
    else if (a == "--start") start = next();
    else {
      usage();
      return 2;
    }
  }
  if (obsPath.empty() || navPath.empty() || outPath.empty() || (start != "header" && start != "zero")) {
    usage();
    return 2;
  }

  gnss::RunOptions ro;
  ro.obsPath = obsPath;
  ro.navPath = navPath;
  ro.outPath = outPath;
  ro.galileo = galileo;
  ro.startZero = start == "zero";
  ro.solver = opt;
  ro.jsonPath = jsonPath;
  ro.jsonStride = jsonStride;
  const gnss::RunSummary sum = gnss::runFile(ro);
  if (!sum.ok) {
    std::cerr << "error: " << sum.error << '\n';
    return 1;
  }
  std::cerr << "epochs: " << sum.epochs << ", solved: " << sum.solved << ", skipped: " << sum.skipped << '\n';
  return 0;
}
