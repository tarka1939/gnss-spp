// Tests for src/solver: forward-simulated pseudoranges (exact recovery) and the real BOR100POL slice
// against RTKLIB (single point positioning, same models, thresholds fixed in docs/en/specs/F3.md).
#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>

#include "clock/clock.hpp"
#include "common/time.hpp"
#include "corrections/corrections.hpp"
#include "orbit/orbit.hpp"
#include "rinex/rinex.hpp"
#include "solver/solver.hpp"

using Catch::Approx;
using namespace gnss;

namespace {

const std::string kData = GNSS_TEST_DATA_DIR;
// IGS20 SINEX position of BOR1 propagated to 2026-10-15 (oracle/reference_BOR1_2026288.json).
const Eigen::Vector3d kRef(3738358.0880, 1148174.0515, 5021815.9589);

struct Fixture {
  ObsFile obs = readObsFile(kData + "/BOR100POL_2026288_first40ep_MO.rnx");
  NavFile nav = readNavFile(kData + "/BRDC00IGS_2026288_GPS.rnx");
};

const Fixture& fx() {
  static const Fixture f;
  return f;
}

// Forward model, written independently of the solver: P = rho(Sagnac) + c dt_r - c dt_sv.
// `tag` is the receiver time tag (GPS time + receiver clock offset `clk` seconds).
ObsEpoch simulate(const ObsEpoch& like, const Eigen::Vector3d& truth, double clk) {
  ObsEpoch out;
  out.time = addSeconds(like.time, clk);  // time tag on the receiver clock
  const GpsTime tRxGps = like.time;
  for (const SatObs& s : like.sats) {
    const GpsEphemeris* eph = selectEphemeris(fx().nav.ephemerides, s.prn, tRxGps);
    REQUIRE(eph != nullptr);
    double tau = 0.075;
    double dts = 0.0;
    Eigen::Vector3d sat;
    for (int i = 0; i < 6; ++i) {
      const GpsTime tTx = addSeconds(tRxGps, -tau);
      dts = satelliteClockOffsetL1(*eph, tTx.sow);
      sat = sagnacRotate(satellitePositionEcef(*eph, tTx.sow), tau);
      tau = (sat - truth).norm() / kSpeedOfLight;
    }
    out.sats.push_back({s.prn, (sat - truth).norm() + kSpeedOfLight * (clk - dts)});
  }
  return out;
}

SolverOptions geometricOnly() {
  SolverOptions o;
  o.useKlobuchar = false;
  o.useTroposphere = false;
  o.weighting = Weighting::Equal;
  return o;
}

}  // namespace

TEST_CASE("addSeconds renormalises across the week boundary", "[time]") {
  const GpsTime a = addSeconds({2440, 604799.5}, 1.0);
  CHECK(a.week == 2441);
  CHECK(a.sow == Approx(0.5).margin(1e-9));
  const GpsTime b = addSeconds({2440, 0.25}, -0.5);
  CHECK(b.week == 2439);
  CHECK(b.sow == Approx(604799.75).margin(1e-6));
  const GpsTime c = addSeconds({2440, 100.0}, 5.0);
  CHECK(c.week == 2440);
  CHECK(c.sow == Approx(105.0));
}

TEST_CASE("solver recovers a simulated position and a 1 ms receiver clock offset", "[solver]") {
  const ObsEpoch& e0 = fx().obs.epochs.front();
  const double clk = 1.0e-3;  // 299.8 km of clock bias: the time-tag handling must absorb it
  const ObsEpoch sim = simulate(e0, kRef, clk);

  const EpochSolution a = solveEpoch(sim, fx().nav, Eigen::Vector3d::Zero(), geometricOnly());
  REQUIRE(a.ok);
  CHECK((a.position - kRef).norm() < 1e-3);
  CHECK(a.clockBias == Approx(kSpeedOfLight * clk).margin(1e-3));
  CHECK(a.numSats >= 4);
  CHECK(a.maxPassIterations <= 10);
  CHECK(a.residualRms < 1e-3);

  const EpochSolution b = solveEpoch(sim, fx().nav, fx().obs.approxPosition, geometricOnly());
  REQUIRE(b.ok);
  CHECK((b.position - a.position).norm() < 1e-3);  // F3 criterion: start point does not matter
}

TEST_CASE("ignoring the Sagnac rotation biases the position by metres", "[solver]") {
  const ObsEpoch sim = simulate(fx().obs.epochs.front(), kRef, 0.0);
  SolverOptions o = geometricOnly();
  o.useSagnac = false;
  const EpochSolution s = solveEpoch(sim, fx().nav, kRef, o);
  REQUIRE(s.ok);
  CHECK((s.position - kRef).norm() > 1.0);
  CHECK((s.position - kRef).norm() < 60.0);
}

TEST_CASE("solver reports why an epoch has no solution", "[solver]") {
  ObsEpoch few = simulate(fx().obs.epochs.front(), kRef, 0.0);
  few.sats.resize(3);
  const EpochSolution s = solveEpoch(few, fx().nav, kRef, geometricOnly());
  CHECK_FALSE(s.ok);
  CHECK_FALSE(s.reason.empty());

  // An elevation mask of 85 deg removes (nearly) everything.
  SolverOptions o = geometricOnly();
  o.elevationMaskDeg = 85.0;
  const EpochSolution m = solveEpoch(simulate(fx().obs.epochs.front(), kRef, 0.0), fx().nav, kRef, o);
  CHECK_FALSE(m.ok);
  CHECK_FALSE(m.reason.empty());
}

TEST_CASE("elevation mask: every used satellite is above the mask", "[solver]") {
  const ObsEpoch sim = simulate(fx().obs.epochs.front(), kRef, 0.0);
  SolverOptions o = geometricOnly();
  o.elevationMaskDeg = 30.0;
  const EpochSolution s = solveEpoch(sim, fx().nav, kRef, o);
  REQUIRE(s.ok);
  for (const SatInfo& si : s.sats) CHECK(si.azel.el >= 30.0 * 3.14159265358979323846 / 180.0);
  const EpochSolution all = solveEpoch(sim, fx().nav, kRef, geometricOnly());
  REQUIRE(all.ok);
  CHECK(s.numSats < all.numSats);
}

TEST_CASE("satellites without an ephemeris are skipped, not fatal", "[solver]") {
  ObsEpoch sim = simulate(fx().obs.epochs.front(), kRef, 0.0);
  sim.sats.push_back({99, 22000000.0});  // PRN with no ephemeris
  const EpochSolution s = solveEpoch(sim, fx().nav, kRef, geometricOnly());
  REQUIRE(s.ok);
  CHECK((s.position - kRef).norm() < 1e-3);
}

TEST_CASE("DOP of a solved epoch is consistent with its satellites", "[solver]") {
  const EpochSolution s = solveEpoch(simulate(fx().obs.epochs.front(), kRef, 0.0), fx().nav, kRef, geometricOnly());
  REQUIRE(s.ok);
  REQUIRE(s.dop.valid);
  std::vector<AzEl> v;
  for (const SatInfo& si : s.sats) v.push_back(si.azel);
  CHECK(s.dop.pdop == Approx(computeDops(v).pdop).epsilon(1e-12));
  CHECK(s.dop.gdop >= s.dop.pdop);
  CHECK(s.dop.pdop >= s.dop.hdop);
}

TEST_CASE("real BOR100POL slice agrees with RTKLIB per epoch", "[solver][oracle]") {
  // RTKLIB solution of the same 40 epochs, rows: week tow x y z Q ns ...
  std::ifstream in(kData + "/RTKLIB_BOR100POL_2026288_first40ep.pos");
  REQUIRE(in);
  std::vector<Eigen::Vector3d> rtk;
  std::vector<double> tow;
  for (std::string line; std::getline(in, line);) {
    std::istringstream ss(line);
    int wk = 0;
    double t = 0, x = 0, y = 0, z = 0;
    if (ss >> wk >> t >> x >> y >> z) {
      tow.push_back(t);
      rtk.emplace_back(x, y, z);
    }
  }
  REQUIRE(rtk.size() == 40);
  REQUIRE(fx().obs.epochs.size() >= 40);

  std::vector<double> diff, horizontal;
  const Geodetic g = ecefToGeodetic(kRef);
  for (std::size_t i = 0; i < 40; ++i) {
    const ObsEpoch& ep = fx().obs.epochs[i];
    REQUIRE(ep.time.sow == Approx(tow[i]).margin(1e-6));
    const EpochSolution s = solveEpoch(ep, fx().nav, fx().obs.approxPosition);
    REQUIRE(s.ok);
    const EpochSolution z = solveEpoch(ep, fx().nav, Eigen::Vector3d::Zero());
    REQUIRE(z.ok);
    CHECK((s.position - z.position).norm() < 1e-3);  // both start points
    CHECK(z.maxPassIterations <= 10);
    diff.push_back((s.position - rtk[i]).norm());
    const Eigen::Vector3d enu = ecefToEnu(s.position - kRef, g);
    horizontal.push_back(std::hypot(enu.x(), enu.y()));
  }
  std::sort(diff.begin(), diff.end());
  CHECK(diff[37] < 1.5);   // 95th percentile of 40 epochs (index 37 = 38th value)
  CHECK(diff.back() < 5.0);
  // Sanity against the IGS reference: horizontal error of one-point SPP is metres, not tens of metres.
  CHECK(*std::max_element(horizontal.begin(), horizontal.end()) < 6.0);
}

TEST_CASE("full day: every epoch is solved from (0,0,0) within 10 iterations (skipped when data/ is absent)", "[solver][oracle]") {
  const std::string dir = GNSS_FULL_DATA_DIR;
  const std::string obsPath = dir + "/BOR100POL_R_20262880000_01D_30S_MO.rnx";
  if (!std::ifstream(obsPath)) SKIP("full-day data not downloaded (run scripts/fetch_data.py)");
  const ObsFile obs = readObsFile(obsPath);
  const NavFile nav = readNavFile(dir + "/BRDC00IGS_R_20262880000_01D_MN.rnx");
  REQUIRE(obs.epochs.size() == 2880);
  int failed = 0, maxIter = 0;
  for (const ObsEpoch& ep : obs.epochs) {
    const EpochSolution s = solveEpoch(ep, nav, Eigen::Vector3d::Zero());
    if (!s.ok) {
      ++failed;
      UNSCOPED_INFO("tow " << ep.time.sow << ": " << s.reason);
      continue;
    }
    maxIter = std::max(maxIter, s.maxPassIterations);
    // Regression: epochs 350370, 403590, 412290, 417660 once oscillated because a satellite near the
    // horizon got a huge Saastamoinen delay before the elevation mask was applied.
    CHECK((s.position - kRef).norm() < 15.0);
  }
  CHECK(failed == 0);
  CHECK(maxIter <= 10);
}
