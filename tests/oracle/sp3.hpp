#pragma once
// Minimal SP3-c/d reader for tests (GPS satellites, positions and clock). Oracle only; not part of the solver.
#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <Eigen/Core>

#include "common/time.hpp"

namespace gnss::oracle {

struct Sp3Sample {
  GpsTime time;
  int prn = 0;
  Eigen::Vector3d pos{0, 0, 0};  // [m] ECEF, centre of mass
  double clock = 0.0;            // [s], NaN-free: valid only if hasClock
  bool hasClock = false;
};

inline std::vector<Sp3Sample> readSp3(const std::string& path) {
  std::ifstream f(path);
  if (!f) throw std::runtime_error("cannot open " + path);
  std::vector<Sp3Sample> out;
  GpsTime cur;
  std::string line;
  while (std::getline(f, line)) {
    if (line.size() > 1 && line[0] == '*') {
      int y, mo, d, h, mi;
      double s;
      if (std::sscanf(line.c_str() + 1, "%d %d %d %d %d %lf", &y, &mo, &d, &h, &mi, &s) != 6)
        throw std::runtime_error("bad SP3 epoch line: " + line);
      cur = gpsTimeFromCalendar(y, mo, d, h, mi, s);
    } else if (line.size() > 4 && line[0] == 'P' && line[1] == 'G') {
      Sp3Sample s;
      s.prn = std::stoi(line.substr(2, 2));
      std::istringstream ss(line.substr(4));
      double x, y, z, c;
      if (!(ss >> x >> y >> z)) throw std::runtime_error("bad SP3 position line: " + line);
      if (x == 0.0 && y == 0.0 && z == 0.0) continue;  // SP3 convention for "no position"
      s.pos = Eigen::Vector3d(x, y, z) * 1000.0;       // km -> m
      if (ss >> c && c < 999999.0) {                    // 999999.999999 = bad/absent clock
        s.clock = c * 1e-6;                             // microseconds -> s
        s.hasClock = true;
      }
      s.time = cur;
      out.push_back(s);
    }
  }
  return out;
}

}  // namespace gnss::oracle
