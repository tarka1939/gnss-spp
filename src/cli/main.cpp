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

#include "rinex/rinex.hpp"
#include "export/export.hpp"
#include "solver/solver.hpp"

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

  try {
    const gnss::ObsFile obs = gnss::readObsFile(obsPath, galileo);
    const gnss::NavFile nav = gnss::readNavFile(navPath, galileo);
    const Eigen::Vector3d x0 = start == "zero" ? Eigen::Vector3d::Zero() : obs.approxPosition;

    std::ofstream csv(outPath);
    std::ofstream skipped(outPath + ".skipped.csv");
    if (!csv || !skipped) {
      std::cerr << "cannot open output files for " << outPath << "\n";
      return 1;
    }
    csv.precision(6);
    csv << std::fixed;
    csv << "week,tow,x,y,z,clk_m,lat_deg,lon_deg,h,nsat,gdop,pdop,hdop,vdop,res_rms,iters,ngps,ngal,isb_m\n";
    skipped << "week,tow,reason\n";

    int solved = 0, failed = 0;
    std::vector<gnss::EpochSolution> kept;  // only filled when a JSON export is requested
    for (const gnss::ObsEpoch& ep : obs.epochs) {
      const gnss::EpochSolution s = gnss::solveEpoch(ep, nav, x0, opt);
      if (!s.ok) {
        ++failed;
        skipped << ep.time.week << ',' << ep.time.sow << ',' << s.reason << '\n';
        continue;
      }
      ++solved;
      if (!jsonPath.empty()) kept.push_back(s);
      constexpr double kRad2Deg = 180.0 / 3.14159265358979323846;
      csv << ep.time.week << ',' << ep.time.sow << ',' << s.position.x() << ',' << s.position.y() << ','
          << s.position.z() << ',' << s.clockBias << ',' << s.llh.lat * kRad2Deg << ',' << s.llh.lon * kRad2Deg
          << ',' << s.llh.h << ',' << s.numSats << ',' << s.dop.gdop << ',' << s.dop.pdop << ',' << s.dop.hdop
          << ',' << s.dop.vdop << ',' << s.residualRms << ',' << s.maxPassIterations << ',' << s.numGps << ','
          << s.numGalileo << ',' << s.isbGalileo << '\n';
    }
    if (!jsonPath.empty()) {
      std::ofstream js(jsonPath);
      if (!js) {
        std::cerr << "cannot open " << jsonPath << "\n";
        return 1;
      }
      js << gnss::exportSatellitesJson(obs.approxPosition, kept, jsonStride);
    }
    std::cerr << "epochs: " << obs.epochs.size() << ", solved: " << solved << ", skipped: " << failed << "\n";
  } catch (const std::exception& e) {
    std::cerr << "error: " << e.what() << "\n";
    return 1;
  }
  return 0;
}
