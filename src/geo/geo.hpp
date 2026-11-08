#pragma once

#include <vector>

#include <Eigen/Core>

namespace gnss {

/// WGS84 ellipsoid.
inline constexpr double kWgs84A = 6378137.0;                  // [m] semi-major axis
inline constexpr double kWgs84F = 1.0 / 298.257223563;        // flattening
inline constexpr double kWgs84E2 = kWgs84F * (2.0 - kWgs84F);  // first eccentricity squared

/// Geodetic coordinates: latitude and longitude in radians, ellipsoidal height in metres.
struct Geodetic {
  double lat = 0.0;
  double lon = 0.0;
  double h = 0.0;
};

/// Azimuth (clockwise from north, [0, 2 pi)) and elevation ([-pi/2, pi/2]) in radians.
struct AzEl {
  double az = 0.0;
  double el = 0.0;
};

/// Dilution of precision from the receiver-to-satellite geometry.
struct Dops {
  double gdop = 0.0, pdop = 0.0, hdop = 0.0, vdop = 0.0;
  bool valid = false;  // false if fewer than 4 satellites or a singular geometry
};

/// ECEF -> geodetic on WGS84 (iterative, converges to < 1e-12 rad). Valid everywhere except the
/// Earth's centre; the origin returns lat = 0, lon = 0, h = -a (a harmless value for a start point).
Geodetic ecefToGeodetic(const Eigen::Vector3d& ecef);

/// Geodetic -> ECEF on WGS84 (closed form).
Eigen::Vector3d geodeticToEcef(const Geodetic& g);

/// Rotate an ECEF difference vector into the local East-North-Up frame at `origin`.
Eigen::Vector3d ecefToEnu(const Eigen::Vector3d& deltaEcef, const Geodetic& origin);

/// Azimuth and elevation of an ECEF line-of-sight vector seen from `origin` (need not be a unit vector).
AzEl lineOfSightAzEl(const Eigen::Vector3d& losEcef, const Geodetic& origin);

/// DOP from satellite azimuths/elevations: Q = (G^T G)^-1 with G rows
/// [cos(el) sin(az), cos(el) cos(az), sin(el), 1] (local ENU + clock), so HDOP and VDOP are meaningful.
Dops computeDops(const std::vector<AzEl>& sats);

}  // namespace gnss
