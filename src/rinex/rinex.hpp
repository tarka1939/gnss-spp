#pragma once

#include <array>
#include <iosfwd>
#include <string>
#include <vector>

#include <Eigen/Core>

#include "common/time.hpp"
#include "orbit/orbit.hpp"

namespace gnss {

/// One L1/E1 code pseudorange: GPS C1C (L1 C/A) or Galileo C1X (E1 B+C).
struct SatObs {
  int prn = 0;
  double c1c = 0.0;  // [m]
  System sys = System::Gps;
};

struct ObsEpoch {
  GpsTime time;
  std::vector<SatObs> sats;  // satellites with a valid L1/E1 code observation
};

struct ObsFile {
  double version = 0.0;
  double interval = 0.0;                       // [s], 0 if absent in the header
  Eigen::Vector3d approxPosition{0, 0, 0};     // header APPROX POSITION XYZ (NOT a truth reference)
  std::vector<ObsEpoch> epochs;                // epochs with event flag 0
  int skippedEventEpochs = 0;                  // epochs with flag != 0 (not used)
};

/// Klobuchar ionospheric coefficients from the nav header (GPSA = alpha, GPSB = beta).
struct KlobucharParams {
  std::array<double, 4> alpha{};  // [s, s/semicircle, s/semicircle^2, s/semicircle^3]
  std::array<double, 4> beta{};   // [s, s/semicircle, ...] in the units of IS-GPS-200 Table 20-X
  bool valid = false;
};

struct NavFile {
  double version = 0.0;
  KlobucharParams klobuchar;
  std::vector<GpsEphemeris> ephemerides;  // GPS records only, in file order
};

/// Parse a RINEX 3.x observation file; keeps GPS C1C only. Throws std::runtime_error with a line
/// number on malformed input (unsupported version, missing C1C definition, bad epoch line).
/// With galileo true, Galileo E1 (C1X, else C1C) observations are kept as well.
ObsFile readObs(std::istream& in, bool galileo = false);
ObsFile readObsFile(const std::string& path, bool galileo = false);

/// Parse a RINEX 3.x navigation file; keeps GPS records only (other systems are skipped).
/// With galileo true, Galileo records are kept as well (GpsEphemeris::sys == Galileo).
NavFile readNav(std::istream& in, bool galileo = false);
NavFile readNavFile(const std::string& path, bool galileo = false);

}  // namespace gnss
