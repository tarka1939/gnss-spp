#include "orbit/orbit.hpp"

#include <cmath>
#include <stdexcept>

namespace gnss {

double wrapWeek(double dt) noexcept {
  constexpr double half = kSecondsPerWeek / 2.0;
  if (dt > half) dt -= kSecondsPerWeek;
  if (dt < -half) dt += kSecondsPerWeek;
  return dt;
}

double solveKepler(double Mk, double e) {
  double Ek = Mk;  // start value; e is small (< 0.03) for GPS, Newton converges in a few steps
  for (int it = 0; it < 30; ++it) {
    const double dE = (Mk - Ek + e * std::sin(Ek)) / (1.0 - e * std::cos(Ek));
    Ek += dE;
    if (std::abs(dE) < 1e-12) return Ek;
  }
  throw std::runtime_error("Kepler equation did not converge");
}

double gravitationalParameter(System sys) noexcept { return sys == System::Galileo ? kMuGalileo : kMuGps; }

bool isHealthy(const GpsEphemeris& eph) noexcept {
  return eph.sys == System::Galileo ? (eph.health & 7) == 0 : eph.health == 0;
}

double eccentricAnomaly(const GpsEphemeris& eph, double t) {
  const double A = eph.sqrtA * eph.sqrtA;               // semi-major axis
  const double n0 = std::sqrt(gravitationalParameter(eph.sys) / (A * A * A));    // computed mean motion
  const double tk = wrapWeek(t - eph.toe);              // time from ephemeris reference epoch
  const double n = n0 + eph.deltaN;                     // corrected mean motion
  const double Mk = eph.M0 + n * tk;                    // mean anomaly
  return solveKepler(Mk, eph.e);                        // eccentric anomaly
}

const GpsEphemeris* selectEphemeris(const std::vector<GpsEphemeris>& all, System sys, int prn, const GpsTime& t,
                                    double maxAge) {
  const GpsEphemeris* best = nullptr;
  double bestAge = maxAge;
  for (const auto& e : all) {
    if (e.sys != sys || e.prn != prn || !isHealthy(e)) continue;
    if (sys == System::Galileo && (e.dataSource & 1) == 0) continue;  // F/NAV-only records: clock refers to E1/E5a
    const double age = std::abs(t - GpsTime{e.week, e.toe});
    if (age <= bestAge) {  // "<=" keeps the later record on ties (file order is chronological)
      best = &e;
      bestAge = age;
    }
  }
  return best;
}

const GpsEphemeris* selectEphemeris(const std::vector<GpsEphemeris>& all, int prn, const GpsTime& t,
                                    double maxAge) {
  return selectEphemeris(all, System::Gps, prn, t, maxAge);
}
Eigen::Vector3d satellitePositionEcef(const GpsEphemeris& eph, double t) {
  const double A = eph.sqrtA * eph.sqrtA;               // semi-major axis
  const double tk = wrapWeek(t - eph.toe);              // time from ephemeris reference epoch
  const double Ek = eccentricAnomaly(eph, t);           // eccentric anomaly (steps 1-6 of Table 20-IV)

  const double sinEk = std::sin(Ek);
  const double cosEk = std::cos(Ek);
  const double vk = std::atan2(std::sqrt(1.0 - eph.e * eph.e) * sinEk, cosEk - eph.e);  // true anomaly
  const double phik = vk + eph.omega;                   // argument of latitude

  const double s2 = std::sin(2.0 * phik);
  const double c2 = std::cos(2.0 * phik);
  const double duk = eph.Cus * s2 + eph.Cuc * c2;       // argument of latitude correction
  const double drk = eph.Crs * s2 + eph.Crc * c2;       // radius correction
  const double dik = eph.Cis * s2 + eph.Cic * c2;       // inclination correction

  const double uk = phik + duk;                         // corrected argument of latitude
  const double rk = A * (1.0 - eph.e * cosEk) + drk;    // corrected radius
  const double ik = eph.i0 + dik + eph.iDot * tk;       // corrected inclination

  const double xk_p = rk * std::cos(uk);                // position in orbital plane
  const double yk_p = rk * std::sin(uk);

  // Corrected longitude of ascending node (in the Earth-fixed frame).
  const double Omegak = eph.Omega0 + (eph.OmegaDot - kOmegaEDot) * tk - kOmegaEDot * eph.toe;

  const double cosO = std::cos(Omegak), sinO = std::sin(Omegak);
  const double cosI = std::cos(ik), sinI = std::sin(ik);
  return {xk_p * cosO - yk_p * cosI * sinO,
          xk_p * sinO + yk_p * cosI * cosO,
          yk_p * sinI};
}

}  // namespace gnss
