// F2 oracle tests: broadcast orbit and clock vs IGS rapid SP3 over the whole day of BOR100POL 2026 DOY 288.
// Thresholds are defined in docs/en/specs/F2.md and were fixed BEFORE this comparison was run.
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <map>
#include <numeric>
#include <sstream>
#include <vector>

#include <Eigen/Geometry>  // Vector3d::cross
#include <catch2/catch_approx.hpp>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include "clock/clock.hpp"
#include "orbit/orbit.hpp"
#include "rinex/rinex.hpp"
#include "sp3.hpp"

using namespace gnss;
using Catch::Approx;

namespace {
// Station GN file: only ephemerides decoded by the receiver. Used for the hand-calculation tests (G08 first record).
const std::string kStationNav = std::string(GNSS_TEST_DATA_DIR) + "/BOR100POL_2026288_GN.rnx";
// IGS combined broadcast ephemerides, GPS records: complete over the day (all 32 satellites). Oracle comparisons.
const std::string kNav = std::string(GNSS_TEST_DATA_DIR) + "/BRDC00IGS_2026288_GPS.rnx";
const std::string kSp3 = std::string(GNSS_TEST_DATA_DIR) + "/IGS0OPSRAP_2026288_ORB.sp3";

double rms(const std::vector<double>& v) {
  double s = 0;
  for (double x : v) s += x * x;
  return v.empty() ? 0.0 : std::sqrt(s / static_cast<double>(v.size()));
}

double median(std::vector<double> v) {
  std::sort(v.begin(), v.end());
  const size_t n = v.size();
  return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}
}  // namespace

TEST_CASE("Delta t_r matches an independent hand calculation (G08)", "[clock]") {
  const NavFile nav = readNavFile(kStationNav);
  const GpsEphemeris& e = nav.ephemerides.front();  // G08, toe 345584
  // F*e*sqrtA*sin(Ek) at t=345600 evaluated independently in Python (Ek = 0.9044112239447121)
  REQUIRE(relativisticCorrection(e, 345600.0) == Approx(-2.1579713033803225e-08).epsilon(1e-9));
  // af0 + af1*16 s
  REQUIRE(satelliteClockPolynomial(e, 345600.0) == Approx(0.00031801062323204906).epsilon(1e-12));
  REQUIRE(satelliteClockOffsetL1(e, 345600.0) ==
          Approx(satelliteClockPolynomial(e, 345600.0) + relativisticCorrection(e, 345600.0) - e.tgd));
}

TEST_CASE("|Delta t_r| < 50 ns for all GPS records of the day", "[clock]") {
  const NavFile nav = readNavFile(kNav);
  for (const auto& e : nav.ephemerides) {
    INFO("G" << e.prn << " toe " << e.toe);
    REQUIRE(std::abs(relativisticCorrection(e, e.toe)) < 50e-9);
  }
}

TEST_CASE("ephemeris selection", "[orbit]") {
  const NavFile nav = readNavFile(kNav);
  const GpsTime t{2440, 345600.0};
  const GpsEphemeris* e = selectEphemeris(nav.ephemerides, 8, t);
  REQUIRE(e != nullptr);
  REQUIRE(e->prn == 8);
  REQUIRE(std::abs(t - GpsTime{e->week, e->toe}) <= 7200.0);
  // no satellite 99
  REQUIRE(selectEphemeris(nav.ephemerides, 99, t) == nullptr);
  // far outside the data (a week later)
  REQUIRE(selectEphemeris(nav.ephemerides, 8, GpsTime{2441, 345600.0}) == nullptr);
  // unhealthy records are never chosen
  std::vector<GpsEphemeris> sick = nav.ephemerides;
  for (auto& r : sick) r.health = 1;
  REQUIRE(selectEphemeris(sick, 8, t) == nullptr);
}

TEST_CASE("full-day orbit vs SP3 (all satellites)", "[orbit][oracle]") {
  const NavFile nav = readNavFile(kNav);
  const auto sp3 = oracle::readSp3(kSp3);
  REQUIRE(sp3.size() > 3000);  // 96 epochs x 32 satellites

  std::vector<double> e3d, eR, eA, eC;
  size_t noEphemeris = 0;
  double worst = 0;
  std::string worstWhere;
  for (const auto& s : sp3) {
    const GpsEphemeris* eph = selectEphemeris(nav.ephemerides, s.prn, s.time);
    if (!eph) {
      ++noEphemeris;
      continue;
    }
    const Eigen::Vector3d p = satellitePositionEcef(*eph, s.time.sow);
    const Eigen::Vector3d d = p - s.pos;
    e3d.push_back(d.norm());
    if (d.norm() > worst) {
      worst = d.norm();
      worstWhere = "G" + std::to_string(s.prn) + " sow=" + std::to_string(s.time.sow) +
                   " age_of_toe=" + std::to_string(s.time - GpsTime{eph->week, eph->toe}) + "s";
    }

    // Radial / along-track / cross-track decomposition from the broadcast velocity (central difference)
    const Eigen::Vector3d v =
        (satellitePositionEcef(*eph, s.time.sow + 1.0) - satellitePositionEcef(*eph, s.time.sow - 1.0)) / 2.0;
    const Eigen::Vector3d R = p.normalized();
    const Eigen::Vector3d C = p.cross(v).normalized();
    const Eigen::Vector3d A = C.cross(R);
    eR.push_back(d.dot(R));
    eA.push_back(d.dot(A));
    eC.push_back(d.dot(C));
  }

  std::ostringstream os;
  os << std::fixed << std::setprecision(3) << "orbit vs SP3 rapid: samples=" << e3d.size()
     << " missing_ephemeris=" << noEphemeris << " 3D_rms=" << rms(e3d) << " max=" << worst
     << " (" << worstWhere << ") | radial rms=" << rms(eR) << " mean=" << (eR.empty() ? 0 : std::accumulate(eR.begin(), eR.end(), 0.0) / eR.size())
     << " along rms=" << rms(eA) << " cross rms=" << rms(eC);
  WARN(os.str());

  REQUIRE(e3d.size() > 3000);
  REQUIRE(worst < 5.0);        // spec F2: per-sample 3D < 5 m
  REQUIRE(rms(e3d) < 2.5);     // spec F2: 3D RMS < 2.5 m
}

TEST_CASE("full-day satellite clock vs SP3", "[clock][oracle]") {
  const NavFile nav = readNavFile(kNav);
  const auto sp3 = oracle::readSp3(kSp3);

  // Group residuals by epoch to remove the common time-scale offset (median over satellites).
  std::map<double, std::vector<std::pair<double, double>>> byEpoch;  // sow -> {poly residual, full residual} [m]
  for (const auto& s : sp3) {
    if (!s.hasClock) continue;
    const GpsEphemeris* eph = selectEphemeris(nav.ephemerides, s.prn, s.time);
    if (!eph) continue;
    const double poly = satelliteClockPolynomial(*eph, s.time.sow);
    const double full = poly + relativisticCorrection(*eph, s.time.sow);
    byEpoch[s.time.sow + 604800.0 * s.time.week].push_back(
        {(poly - s.clock) * kSpeedOfLight, (full - s.clock) * kSpeedOfLight});
  }
  REQUIRE(byEpoch.size() >= 90);

  std::vector<double> resPoly, resFull;
  for (const auto& [t, v] : byEpoch) {
    std::vector<double> a, b;
    for (const auto& [p, f] : v) {
      a.push_back(p);
      b.push_back(f);
    }
    const double ma = median(a), mb = median(b);
    for (double x : a) resPoly.push_back(x - ma);
    for (double x : b) resFull.push_back(x - mb);
  }
  double worst = 0;
  for (double x : resPoly) worst = std::max(worst, std::abs(x));

  std::ostringstream os;
  os << std::fixed << std::setprecision(3) << "clock vs SP3 rapid [m]: samples=" << resPoly.size()
     << " polynomial-only rms=" << rms(resPoly) << " max=" << worst << " | with dtr rms=" << rms(resFull);
  WARN(os.str());

  REQUIRE(worst < 3.0);        // spec F2
  REQUIRE(rms(resPoly) < 1.5); // spec F2
}
