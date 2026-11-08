#pragma once

#include <array>
#include <iosfwd>
#include <string>
#include <vector>

#include <Eigen/Core>

#include "common/time.hpp"
#include "orbit/orbit.hpp"

namespace gnss {

/// One GPS C1C (L1 C/A pseudorange) observation.
struct SatObs {
  int prn = 0;
  double c1c = 0.0;  // [m]
};

struct ObsEpoch {
  GpsTime time;
  std::vector<SatObs> sats;  // GPS satellites with a valid C1C only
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
ObsFile readObs(std::istream& in);
ObsFile readObsFile(const std::string& path);

/// Parse a RINEX 3.x navigation file; keeps GPS records only (other systems are skipped).
NavFile readNav(std::istream& in);
NavFile readNavFile(const std::string& path);

}  // namespace gnss
