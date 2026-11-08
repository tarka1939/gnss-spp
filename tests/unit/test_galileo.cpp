// E2: Galileo E1 parsing, orbit/clock against RTKLIB eph2pos, and the multi-system solver.
// Golden values (RTKLIB master 71db0ff eph2pos for the E02 I/NAV record, toe 343800) come from a C harness
// (out/harness/g.c, not committed); see docs/en/specs/E2.md.
#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <fstream>
#include <sstream>

#include "clock/clock.hpp"
#include "corrections/corrections.hpp"
#include "orbit/orbit.hpp"
#include "rinex/rinex.hpp"
#include "solver/solver.hpp"

using Catch::Approx;
using namespace gnss;

namespace {

const std::string kData = GNSS_TEST_DATA_DIR;
const Eigen::Vector3d kRef(3738358.0880, 1148174.0515, 5021815.9589);

struct Fx {
  ObsFile obs = readObsFile(kData + "/BOR100POL_2026288_first40ep_MO.rnx", true);
  NavFile nav = [] {
    NavFile n = readNavFile(kData + "/BRDC00IGS_2026288_GPS.rnx");
    const NavFile g = readNavFile(kData + "/BRDC00IGS_2026288_GAL.rnx", true);
    n.ephemerides.insert(n.ephemerides.end(), g.ephemerides.begin(), g.ephemerides.end());
    return n;
  }();
};
const Fx& fx() {
  static const Fx f;
  return f;
}

const GpsEphemeris& e02() {
  static const GpsEphemeris* p = [] {
    for (const auto& e : fx().nav.ephemerides)
      if (e.sys == System::Galileo && e.prn == 2 && e.toe == 343800.0 && (e.dataSource & 1)) return &e;
    return static_cast<const GpsEphemeris*>(nullptr);
  }();
  REQUIRE(p != nullptr);
  return *p;
}

// Forward model, independent of the solver: P = rho(Sagnac) + c (dt_r [+ isb]) - c dt_sv.
ObsEpoch simulate(const ObsEpoch& like, const Eigen::Vector3d& truth, double clkM, double isbM) {
  ObsEpoch out;
  out.time = addSeconds(like.time, clkM / kSpeedOfLight);
  for (const SatObs& s : like.sats) {
    const GpsEphemeris* eph = selectEphemeris(fx().nav.ephemerides, s.sys, s.prn, like.time);
    if (!eph) continue;  // e.g. E14 is flagged unhealthy in this fixture: no usable record, so no observation
    double tau = 0.075, dts = 0.0;
    Eigen::Vector3d sat;
    for (int i = 0; i < 6; ++i) {
      const GpsTime tTx = addSeconds(like.time, -tau);
      dts = satelliteClockOffsetL1(*eph, tTx.sow);
      sat = sagnacRotate(satellitePositionEcef(*eph, tTx.sow), tau);
      tau = (sat - truth).norm() / kSpeedOfLight;
    }
    const double bias = clkM + (s.sys == System::Galileo ? isbM : 0.0);
    out.sats.push_back({s.prn, (sat - truth).norm() + bias - kSpeedOfLight * dts, s.sys});
  }
  return out;
}

}  // namespace

TEST_CASE("galileo: nav parser reads I/NAV and F/NAV records only when asked", "[galileo][rinex]") {
  const NavFile gpsOnly = readNavFile(kData + "/BRDC00IGS_2026288_GAL.rnx");
  CHECK(gpsOnly.ephemerides.empty());  // default: GPS only, E records are skipped

  const NavFile g = readNavFile(kData + "/BRDC00IGS_2026288_GAL.rnx", true);
  CHECK(g.ephemerides.size() == 508);
  for (const auto& e : g.ephemerides) CHECK(e.sys == System::Galileo);

  const GpsEphemeris& e = e02();
  CHECK(e.week == 2440);
  CHECK(e.dataSource == 517);
  CHECK(e.af0 == Approx(7.588049629703e-05).epsilon(1e-14));
  CHECK(e.sqrtA == Approx(5.440628229141e+03).epsilon(1e-14));
  CHECK(e.tgd == Approx(-2.793967723846e-09).epsilon(1e-12));   // BGD(E1,E5a)
  CHECK(e.tgd2 == Approx(-3.725290298462e-09).epsilon(1e-12));  // BGD(E1,E5b)
  CHECK(e.health == 0);
}

TEST_CASE("galileo: obs parser reads E C1X when asked", "[galileo][rinex]") {
  const ObsFile gpsOnly = readObsFile(kData + "/BOR100POL_2026288_first40ep_MO.rnx");
  for (const auto& ep : gpsOnly.epochs)
    for (const auto& s : ep.sats) CHECK(s.sys == System::Gps);

  std::size_t nGal = 0;
  for (const auto& ep : fx().obs.epochs)
    for (const auto& s : ep.sats) nGal += (s.sys == System::Galileo) ? 1 : 0;
  CHECK(nGal == 401);  // independent count: scripts/make_galileo_slice.py
  for (std::size_t i = 0; i < gpsOnly.epochs.size(); ++i) {  // GPS part is unchanged
    std::size_t g = 0;
    for (const auto& s : fx().obs.epochs[i].sats) g += (s.sys == System::Gps) ? 1 : 0;
    CHECK(g == gpsOnly.epochs[i].sats.size());
  }
}

TEST_CASE("galileo: orbit and clock match RTKLIB eph2pos", "[galileo][orbit]") {
  struct G { double t, x, y, z, dts; };
  const G golden[] = {
      {344000.0, -25101081.202079, 1749436.423336, -15578436.865043, 7.588185849614696e-05},
      {345000.0, -26475442.087633, 1309437.744517, -13155871.126865, 7.588433250877616e-05},
      {346000.0, -27634855.781363, 1041341.279351, -10531189.822980, 7.588679448218468e-05}};
  for (const G& g : golden) {
    const Eigen::Vector3d p = satellitePositionEcef(e02(), g.t);
    CHECK(p.x() == Approx(g.x).margin(2e-3));
    CHECK(p.y() == Approx(g.y).margin(2e-3));
    CHECK(p.z() == Approx(g.z).margin(2e-3));
    // RTKLIB dts = polynomial + relativistic term (no group delay).
    CHECK(satelliteClockPolynomial(e02(), g.t) + relativisticCorrection(e02(), g.t) == Approx(g.dts).margin(2e-12));
  }
  // The group delay for E1 on an I/NAV record is BGD(E1,E5b).
  CHECK(satelliteClockOffsetL1(e02(), 344000.0) ==
        Approx(satelliteClockPolynomial(e02(), 344000.0) + relativisticCorrection(e02(), 344000.0) - e02().tgd2).margin(1e-15));
}

TEST_CASE("galileo: ephemeris selection takes healthy I/NAV records of the right system", "[galileo][orbit]") {
  const GpsEphemeris* e = selectEphemeris(fx().nav.ephemerides, System::Galileo, 2, {2440, 344000.0});
  REQUIRE(e != nullptr);
  CHECK(e->sys == System::Galileo);
  CHECK((e->dataSource & 1) != 0);
  CHECK(e->prn == 2);
  // The GPS-only overload never returns a Galileo record, even for the same PRN number.
  const GpsEphemeris* g = selectEphemeris(fx().nav.ephemerides, 2, {2440, 344000.0});
  if (g) CHECK(g->sys == System::Gps);
}

TEST_CASE("galileo: solver recovers position, clock and a 25 m inter-system bias", "[galileo][solver]") {
  const ObsEpoch sim = simulate(fx().obs.epochs.front(), kRef, 1.0e-3 * kSpeedOfLight, 25.0);
  std::size_t nGal = 0;
  for (const auto& s : sim.sats) nGal += (s.sys == System::Galileo) ? 1 : 0;
  REQUIRE(nGal >= 3);
  SolverOptions o;
  o.useKlobuchar = false;
  o.useTroposphere = false;
  o.weighting = Weighting::Equal;
  const EpochSolution a = solveEpoch(sim, fx().nav, Eigen::Vector3d::Zero(), o);
  REQUIRE(a.ok);
  CHECK((a.position - kRef).norm() < 1e-3);
  CHECK(a.clockBias == Approx(1.0e-3 * kSpeedOfLight).margin(1e-3));
  CHECK(a.isbGalileo == Approx(25.0).margin(1e-3));
  CHECK(a.numGalileo >= 3);
  CHECK(a.numGps + a.numGalileo == a.numSats);
  const EpochSolution b = solveEpoch(sim, fx().nav, fx().obs.approxPosition, o);
  REQUIRE(b.ok);
  CHECK((b.position - a.position).norm() < 1e-3);
}

TEST_CASE("galileo: GPS-only observations give the same result as before", "[galileo][solver]") {
  const ObsFile gpsOnly = readObsFile(kData + "/BOR100POL_2026288_first40ep_MO.rnx");
  const EpochSolution a = solveEpoch(gpsOnly.epochs.front(), fx().nav, gpsOnly.approxPosition);
  REQUIRE(a.ok);
  CHECK(a.numGalileo == 0);
  CHECK(a.isbGalileo == 0.0);
}

TEST_CASE("galileo: real GPS+Galileo slice agrees with RTKLIB per epoch", "[galileo][solver][oracle]") {
  std::ifstream in(kData + "/RTKLIB_BOR100POL_2026288_gps_gal_first40ep.pos");
  REQUIRE(in);
  std::vector<Eigen::Vector3d> rtk;
  for (std::string line; std::getline(in, line);) {
    std::istringstream ss(line);
    int wk = 0;
    double t = 0, x = 0, y = 0, z = 0;
    if (ss >> wk >> t >> x >> y >> z) rtk.emplace_back(x, y, z);
  }
  REQUIRE(rtk.size() == 40);
  std::vector<double> diff;
  for (std::size_t i = 0; i < 40; ++i) {
    const ObsEpoch& ep = fx().obs.epochs[i];
    const EpochSolution s = solveEpoch(ep, fx().nav, fx().obs.approxPosition);
    REQUIRE(s.ok);
    CHECK(s.numGalileo >= 4);
    const EpochSolution z = solveEpoch(ep, fx().nav, Eigen::Vector3d::Zero());
    REQUIRE(z.ok);
    CHECK((s.position - z.position).norm() < 1e-3);
    CHECK(z.maxPassIterations <= 10);
    diff.push_back((s.position - rtk[i]).norm());
  }
  std::sort(diff.begin(), diff.end());
  CHECK(diff[37] < 1.5);
  CHECK(diff.back() < 5.0);
}
