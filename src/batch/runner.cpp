#include "batch/runner.hpp"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "export/export.hpp"
#include "rinex/rinex.hpp"

namespace gnss {

namespace {
using Clock = std::chrono::steady_clock;
double since(Clock::time_point t0) { return std::chrono::duration<double>(Clock::now() - t0).count(); }
}  // namespace

RunSummary runFile(const RunOptions& opt) {
  RunSummary sum;
  try {
    auto t0 = Clock::now();
    const ObsFile obs = readObsFile(opt.obsPath, opt.galileo);
    const NavFile nav = readNavFile(opt.navPath, opt.galileo);
    sum.readSec = since(t0);
    const Eigen::Vector3d x0 = opt.startZero ? Eigen::Vector3d::Zero() : obs.approxPosition;

    // Solve first, write afterwards, so that the two phases can be timed separately.
    t0 = Clock::now();
    std::vector<EpochSolution> sols;
    sols.reserve(obs.epochs.size());
    for (const ObsEpoch& ep : obs.epochs) sols.push_back(solveEpoch(ep, nav, x0, opt.solver));
    sum.solveSec = since(t0);

    t0 = Clock::now();
    std::ofstream csv(opt.outPath);
    std::ofstream skipped(opt.outPath + ".skipped.csv");
    if (!csv || !skipped) throw std::runtime_error("cannot open output files for " + opt.outPath);
    csv.precision(6);
    csv << std::fixed;
    csv << "week,tow,x,y,z,clk_m,lat_deg,lon_deg,h,nsat,gdop,pdop,hdop,vdop,res_rms,iters,ngps,ngal,isb_m\n";
    skipped << "week,tow,reason\n";
    constexpr double kRad2Deg = 180.0 / 3.14159265358979323846;
    std::vector<EpochSolution> kept;
    for (std::size_t i = 0; i < sols.size(); ++i) {
      const EpochSolution& s = sols[i];
      const GpsTime& t = obs.epochs[i].time;
      if (!s.ok) {
        ++sum.skipped;
        skipped << t.week << ',' << t.sow << ',' << s.reason << '\n';
        continue;
      }
      ++sum.solved;
      if (!opt.jsonPath.empty()) kept.push_back(s);
      csv << t.week << ',' << t.sow << ',' << s.position.x() << ',' << s.position.y() << ',' << s.position.z() << ','
          << s.clockBias << ',' << s.llh.lat * kRad2Deg << ',' << s.llh.lon * kRad2Deg << ',' << s.llh.h << ','
          << s.numSats << ',' << s.dop.gdop << ',' << s.dop.pdop << ',' << s.dop.hdop << ',' << s.dop.vdop << ','
          << s.residualRms << ',' << s.maxPassIterations << ',' << s.numGps << ',' << s.numGalileo << ','
          << s.isbGalileo << '\n';
    }
    if (!opt.jsonPath.empty()) {
      std::ofstream js(opt.jsonPath);
      if (!js) throw std::runtime_error("cannot open " + opt.jsonPath);
      js << exportSatellitesJson(obs.approxPosition, kept, opt.jsonStride);
    }
    sum.writeSec = since(t0);
    sum.epochs = static_cast<int>(obs.epochs.size());
    sum.ok = true;
  } catch (const std::exception& e) {
    sum.error = e.what();
  }
  return sum;
}

std::vector<RunOptions> readJobFile(const std::string& path) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("cannot open job file " + path);
  std::vector<RunOptions> jobs;
  std::string line;
  for (int no = 1; std::getline(in, line); ++no) {
    const auto b = line.find_first_not_of(" \t\r");
    if (b == std::string::npos || line[b] == '#') continue;
    std::istringstream ss(line);
    RunOptions o;
    std::string flag;
    if (!(ss >> o.obsPath >> o.navPath >> o.outPath))
      throw std::runtime_error(path + ":" + std::to_string(no) + ": expected 'OBS NAV OUT [galileo]'");
    const std::string where = path + ":" + std::to_string(no) + ": ";
    while (ss >> flag) {
      if (flag == "galileo") {
        o.galileo = true;
      } else if (flag.rfind("mask=", 0) == 0) {
        char* end = nullptr;
        const std::string v = flag.substr(5);
        o.solver.elevationMaskDeg = std::strtod(v.c_str(), &end);
        if (v.empty() || *end != '\0') throw std::runtime_error(where + "bad mask value '" + v + "'");
      } else {
        throw std::runtime_error(where + "unknown option '" + flag + "'");
      }
    }
    jobs.push_back(o);
  }
  return jobs;
}

}  // namespace gnss
