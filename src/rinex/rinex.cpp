#include "rinex/rinex.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <istream>
#include <sstream>
#include <stdexcept>

namespace gnss {

namespace {

// Column layout: RINEX 3 header lines carry the label from column 61 (0-based index 60).
constexpr size_t kLabelCol = 60;

[[noreturn]] void fail(size_t lineNo, const std::string& msg) {
  throw std::runtime_error("RINEX parse error at line " + std::to_string(lineNo) + ": " + msg);
}

std::string trim(const std::string& s) {
  const auto b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return "";
  const auto e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

std::string label(const std::string& line) {
  return line.size() > kLabelCol ? trim(line.substr(kLabelCol)) : "";
}

// Safe substr: returns "" when pos is beyond the end (RINEX writers may trim trailing blanks).
std::string field(const std::string& line, size_t pos, size_t len) {
  return pos < line.size() ? line.substr(pos, len) : std::string();
}

// Parse a Fortran-style real ("D" or "E" exponent). A blank field is 0.0.
double parseReal(const std::string& raw, size_t lineNo) {
  std::string s = trim(raw);
  if (s.empty()) return 0.0;
  std::replace(s.begin(), s.end(), 'D', 'E');
  std::replace(s.begin(), s.end(), 'd', 'e');
  char* end = nullptr;
  const double v = std::strtod(s.c_str(), &end);
  if (end == s.c_str() || *end != '\0') fail(lineNo, "invalid number '" + trim(raw) + "'");
  return v;
}

void checkVersion(const std::string& line, char expectedType, double& version, size_t lineNo) {
  version = parseReal(field(line, 0, 9), lineNo);
  if (version < 3.0 || version >= 4.0) {
    fail(lineNo, "unsupported RINEX version " + trim(field(line, 0, 9)) + " (3.x required)");
  }
  if (line.size() <= 20 || line[20] != expectedType) {
    fail(lineNo, std::string("not a RINEX file of type '") + expectedType + "'");
  }
}

}  // namespace

ObsFile readObs(std::istream& in, bool galileo) {
  ObsFile out;
  std::string line;
  size_t lineNo = 0;

  // ---- header ----
  bool sawVersion = false, endOfHeader = false;
  std::vector<std::string> gpsTypes, galTypes;
  char currentSys = ' ';
  while (std::getline(in, line)) {
    ++lineNo;
    const std::string lab = label(line);
    if (lab == "RINEX VERSION / TYPE") {
      checkVersion(line, 'O', out.version, lineNo);
      sawVersion = true;
    } else if (lab == "SYS / # / OBS TYPES") {
      if (line[0] != ' ') currentSys = line[0];  // continuation lines start with a blank
      if (currentSys == 'G' || currentSys == 'E') {
        std::istringstream ss(field(line, 7, 53));
        auto& types = currentSys == 'G' ? gpsTypes : galTypes;
        for (std::string t; ss >> t;) types.push_back(t);
      }
    } else if (lab == "APPROX POSITION XYZ") {
      out.approxPosition = {parseReal(field(line, 0, 14), lineNo), parseReal(field(line, 14, 14), lineNo),
                            parseReal(field(line, 28, 14), lineNo)};
    } else if (lab == "INTERVAL") {
      out.interval = parseReal(field(line, 0, 10), lineNo);
    } else if (lab == "END OF HEADER") {
      endOfHeader = true;
      break;
    }
  }
  if (!sawVersion) fail(lineNo, "missing RINEX VERSION / TYPE");
  if (!endOfHeader) fail(lineNo, "missing END OF HEADER");
  const auto it = std::find(gpsTypes.begin(), gpsTypes.end(), "C1C");
  if (it == gpsTypes.end()) fail(lineNo, "GPS observation type C1C not defined in header");
  // Each observation occupies 16 characters (F14.3 + LLI + SSI) after the 3-character satellite id.
  const size_t c1cPos = 3 + 16 * static_cast<size_t>(it - gpsTypes.begin());
  // Galileo E1: C1X (B+C) preferred, else C1C; without either, Galileo yields no observations.
  long galPos = -1;
  if (galileo) {
    auto g = std::find(galTypes.begin(), galTypes.end(), "C1X");
    if (g == galTypes.end()) g = std::find(galTypes.begin(), galTypes.end(), "C1C");
    if (g != galTypes.end()) galPos = 3 + 16 * static_cast<long>(g - galTypes.begin());
  }

  // ---- epochs ----
  while (std::getline(in, line)) {
    ++lineNo;
    if (trim(line).empty()) continue;
    if (line[0] != '>') fail(lineNo, "expected epoch line starting with '>'");

    int y, mo, d, h, mi, flag, nsat;
    double sec;
    if (std::sscanf(line.c_str() + 1, "%d %d %d %d %d %lf %d %d", &y, &mo, &d, &h, &mi, &sec, &flag,
                    &nsat) != 8 ||
        nsat < 0) {
      fail(lineNo, "malformed epoch line");
    }

    std::vector<std::string> body;
    body.reserve(static_cast<size_t>(nsat));
    for (int i = 0; i < nsat; ++i) {
      if (!std::getline(in, line)) fail(lineNo, "unexpected end of file inside an epoch");
      ++lineNo;
      body.push_back(line);
    }
    if (flag != 0) {  // power failure / event: the following lines are not observations
      ++out.skippedEventEpochs;
      continue;
    }

    ObsEpoch ep;
    ep.time = gpsTimeFromCalendar(y, mo, d, h, mi, sec);
    for (const auto& s : body) {
      if (s.size() < 3) continue;
      const bool gps = s[0] == 'G';
      if (!gps && !(galileo && s[0] == 'E' && galPos >= 0)) continue;
      const std::string f = trim(field(s, gps ? c1cPos : static_cast<size_t>(galPos), 14));
      if (f.empty()) continue;  // observation missing
      const double v = parseReal(f, lineNo);
      if (v <= 0.0) continue;  // RINEX writes 0 for "no observation" in some receivers
      ep.sats.push_back({std::atoi(s.substr(1, 2).c_str()), v, gps ? System::Gps : System::Galileo});
    }
    out.epochs.push_back(std::move(ep));
  }
  return out;
}

ObsFile readObsFile(const std::string& path, bool galileo) {
  std::ifstream f(path);
  if (!f) throw std::runtime_error("cannot open " + path);
  return readObs(f, galileo);
}

NavFile readNav(std::istream& in, bool galileo) {
  NavFile out;
  std::string line;
  size_t lineNo = 0;

  // ---- header ----
  bool sawVersion = false, endOfHeader = false;
  while (std::getline(in, line)) {
    ++lineNo;
    const std::string lab = label(line);
    if (lab == "RINEX VERSION / TYPE") {
      checkVersion(line, 'N', out.version, lineNo);
      sawVersion = true;
    } else if (lab == "IONOSPHERIC CORR") {
      const std::string kind = line.substr(0, 4);
      if (kind == "GPSA" || kind == "GPSB") {
        auto& arr = (kind == "GPSA") ? out.klobuchar.alpha : out.klobuchar.beta;
        for (size_t k = 0; k < 4; ++k) arr[k] = parseReal(field(line, 5 + 12 * k, 12), lineNo);
        if (kind == "GPSB") out.klobuchar.valid = true;
      }
    } else if (lab == "END OF HEADER") {
      endOfHeader = true;
      break;
    }
  }
  if (!sawVersion) fail(lineNo, "missing RINEX VERSION / TYPE");
  if (!endOfHeader) fail(lineNo, "missing END OF HEADER");

  // ---- records ----
  // A record starts with a satellite id in column 1; continuation lines start with a blank.
  // Records of other systems are skipped simply because their lines do not start with 'G' (or 'E' if requested).
  while (std::getline(in, line)) {
    ++lineNo;
    if (line.empty() || !(line[0] == 'G' || (galileo && line[0] == 'E'))) continue;
    const bool isGal = line[0] == 'E';
    const size_t recordLine = lineNo;

    std::array<std::string, 8> l;
    l[0] = line;
    for (size_t i = 1; i < 8; ++i) {
      if (!std::getline(in, l[i])) fail(recordLine, "truncated GPS record");
      ++lineNo;
    }
    // Field j (0..3) of broadcast-orbit lines 1..7 starts at column 4 + 19*j.
    auto v = [&](size_t row, size_t j) { return parseReal(field(l[row], 4 + 19 * j, 19), recordLine + row); };

    GpsEphemeris e;
    e.sys = isGal ? System::Galileo : System::Gps;
    e.prn = std::atoi(l[0].substr(1, 2).c_str());  // "G 8" and "G08" both occur
    int y, mo, d, h, mi, s;
    if (std::sscanf(field(l[0], 4, 19).c_str(), "%d %d %d %d %d %d", &y, &mo, &d, &h, &mi, &s) != 6) {
      fail(recordLine, "malformed time of clock");
    }
    e.toc = gpsTimeFromCalendar(y, mo, d, h, mi, s);
    e.af0 = parseReal(field(l[0], 23, 19), recordLine);
    e.af1 = parseReal(field(l[0], 42, 19), recordLine);
    e.af2 = parseReal(field(l[0], 61, 19), recordLine);

    e.iode = static_cast<int>(std::lround(v(1, 0)));
    e.Crs = v(1, 1);
    e.deltaN = v(1, 2);
    e.M0 = v(1, 3);

    e.Cuc = v(2, 0);
    e.e = v(2, 1);
    e.Cus = v(2, 2);
    e.sqrtA = v(2, 3);

    e.toe = v(3, 0);
    e.Cic = v(3, 1);
    e.Omega0 = v(3, 2);
    e.Cis = v(3, 3);

    e.i0 = v(4, 0);
    e.Crc = v(4, 1);
    e.omega = v(4, 2);
    e.OmegaDot = v(4, 3);

    e.iDot = v(5, 0);
    e.week = static_cast<int>(std::lround(v(5, 2)));

    e.health = static_cast<int>(std::lround(v(6, 1)));
    e.tgd = v(6, 2);  // GPS TGD / Galileo BGD(E1,E5a)
    if (isGal) {
      e.tgd2 = v(6, 3);  // BGD(E1,E5b)
      e.dataSource = static_cast<int>(std::lround(v(5, 1)));
    } else {
      e.iodc = static_cast<int>(std::lround(v(6, 3)));
    }

    e.ttx = v(7, 0);
    out.ephemerides.push_back(e);
  }
  return out;
}

NavFile readNavFile(const std::string& path, bool galileo) {
  std::ifstream f(path);
  if (!f) throw std::runtime_error("cannot open " + path);
  return readNav(f, galileo);
}

}  // namespace gnss
