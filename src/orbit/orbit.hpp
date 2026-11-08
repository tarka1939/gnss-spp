#pragma once

#include <vector>

#include <Eigen/Core>

#include "common/time.hpp"

namespace gnss {

/// GPS constants from IS-GPS-200 (do not mix with Galileo, which has a different mu).
inline constexpr double kMuGps = 3.986005e14;           // [m^3/s^2] WGS84 gravitational parameter
inline constexpr double kOmegaEDot = 7.2921151467e-5;   // [rad/s]   Earth rotation rate
inline constexpr double kSecondsPerWeek = 604800.0;
/// Galileo OS SIS ICD gravitational parameter (differs from GPS); the Earth rotation rate is the same.
inline constexpr double kMuGalileo = 3.986004418e14;  // [m^3/s^2]

/// Satellite system of an ephemeris or observation.
enum class System { Gps, Galileo };

/// Broadcast ephemeris of one satellite: GPS LNAV or Galileo I/NAV / F/NAV. Both use the same Keplerian\n/// parameterisation (IS-GPS-200 Table 20-III, Galileo OS SIS ICD 5.1.1); field names follow the RINEX 3 nav record.
/// (The type keeps its historical name GpsEphemeris.)
struct GpsEphemeris {
  System sys = System::Gps;
  int prn = 0;
  int week = 0;      // GPS week number
  double toe = 0.0;  // reference time of ephemeris, seconds of GPS week

  // Clock and status fields (used by the clock module and ephemeris selection).
  GpsTime toc;            // clock reference epoch (from the record's first line)
  double af0 = 0.0, af1 = 0.0, af2 = 0.0;  // [s], [s/s], [s/s^2]
  double tgd = 0.0;       // [s] GPS: TGD; Galileo: BGD(E1,E5a)
  double tgd2 = 0.0;      // [s] Galileo only: BGD(E1,E5b)
  int dataSource = 0;     // Galileo only: RINEX data source bits (bit 0 = I/NAV E1-B, bit 1 = F/NAV E5a-I, bit 2 = I/NAV E5b-I)
  int health = 0;         // SV health, 0 = healthy
  int iode = 0, iodc = 0;
  double ttx = 0.0;       // transmission time of message, seconds of GPS week

  double sqrtA = 0.0;       // [m^1/2]
  double e = 0.0;           // eccentricity
  double i0 = 0.0;          // [rad] inclination at toe
  double Omega0 = 0.0;      // [rad] longitude of ascending node at weekly epoch
  double omega = 0.0;       // [rad] argument of perigee
  double M0 = 0.0;          // [rad] mean anomaly at toe
  double deltaN = 0.0;      // [rad/s]
  double OmegaDot = 0.0;    // [rad/s]
  double iDot = 0.0;        // [rad/s]
  double Cuc = 0.0, Cus = 0.0;  // [rad]
  double Crc = 0.0, Crs = 0.0;  // [m]
  double Cic = 0.0, Cis = 0.0;  // [rad]
};

/// Gravitational parameter of the satellite's system.
double gravitationalParameter(System sys) noexcept;

/// Healthy per the broadcast health field: GPS health == 0; Galileo E1-B data validity and signal health bits (health & 7) == 0.
bool isHealthy(const GpsEphemeris& eph) noexcept;

/// Wrap a time difference into [-302400, 302400] s (IS-GPS-200 Table 20-IV, tk).
double wrapWeek(double dt) noexcept;

/// Solve Kepler's equation Mk = Ek - e sin(Ek) by Newton iteration until |dE| < 1e-12.
double solveKepler(double Mk, double e);

/// Eccentric anomaly Ek at GPS time-of-week `t` (Table 20-IV steps: A, n0, tk, n, Mk, Kepler).
/// Shared by the position and the relativistic clock correction.
double eccentricAnomaly(const GpsEphemeris& eph, double t);

/// Choose the ephemeris for `prn` at time `t`: healthy (health == 0) record whose `toe` is closest
/// to `t`, at most `maxAge` seconds away (default 2 h, the nominal LNAV fit interval start).
/// Returns nullptr if none qualifies. The returned pointer refers into `all`.
const GpsEphemeris* selectEphemeris(const std::vector<GpsEphemeris>& all, int prn, const GpsTime& t,
                                    double maxAge = 7200.0);

/// Same for a given system. Galileo records are restricted to I/NAV records containing E1-B (dataSource bit 0).
const GpsEphemeris* selectEphemeris(const std::vector<GpsEphemeris>& all, System sys, int prn, const GpsTime& t,
                                    double maxAge = 7200.0);

/// Satellite antenna phase centre position in ECEF (WGS84) at GPS time-of-week `t` [s],
/// computed from the broadcast ephemeris per IS-GPS-200 Table 20-IV.
Eigen::Vector3d satellitePositionEcef(const GpsEphemeris& eph, double t);

}  // namespace gnss
