#include "export/export.hpp"

#include <cstdio>
#include <sstream>

namespace gnss {

namespace {

constexpr double kRad2Deg = 180.0 / 3.14159265358979323846;

std::string num(double v, const char* fmt) {
  char buf[48];
  std::snprintf(buf, sizeof buf, fmt, v);
  return buf;
}

std::string vec(const Eigen::Vector3d& p, const char* fmt) {
  return "[" + num(p.x(), fmt) + "," + num(p.y(), fmt) + "," + num(p.z(), fmt) + "]";
}

}  // namespace

std::string exportSatellitesJson(const Eigen::Vector3d& receiver, const std::vector<EpochSolution>& solutions,
                                 int stride) {
  if (stride < 1) stride = 1;
  std::ostringstream o;
  o << "{\"receiver\":" << vec(receiver, "%.3f") << ",\"epochs\":[";
  long solved = 0;
  bool first = true;
  for (const EpochSolution& s : solutions) {
    if (!s.ok) continue;
    if ((solved++) % stride != 0) continue;
    if (!first) o << ",";
    first = false;
    o << "{\"t\":" << num(s.time.sow, "%.3f") << ",\"week\":" << s.time.week << ",\"pos\":" << vec(s.position, "%.3f")
      << ",\"clk\":" << num(s.clockBias, "%.3f") << ",\"dop\":[" << num(s.dop.gdop, "%.2f") << ","
      << num(s.dop.pdop, "%.2f") << "," << num(s.dop.hdop, "%.2f") << "," << num(s.dop.vdop, "%.2f")
      << "],\"sats\":[";
    for (std::size_t i = 0; i < s.sats.size(); ++i) {
      const SatInfo& si = s.sats[i];
      char id[8];
      std::snprintf(id, sizeof id, "%c%02d", si.sys == System::Galileo ? 'E' : 'G', si.prn);
      if (i) o << ",";
      o << "{\"id\":\"" << id << "\",\"p\":" << vec(si.position, "%.1f") << ",\"az\":"
        << num(si.azel.az * kRad2Deg, "%.2f") << ",\"el\":" << num(si.azel.el * kRad2Deg, "%.2f")
        << ",\"res\":" << num(si.residual, "%.2f") << "}";
    }
    o << "]}";
  }
  o << "]}";
  return o.str();
}

}  // namespace gnss
