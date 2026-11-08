// Orbit spike: broadcast ephemeris G08 vs IGS rapid SP3.
//
// Provenance (BOR100POL, 2026-10-15, DOY 288, GPS week 2440):
//  - ephemeris: first record of BOR100POL_R_20262880000_01D_GN.rnx (G08, toc 2026-10-14 23:59:44, IODE 14)
//  - reference: IGS0OPSRAP_20262880000_01D_15M_ORB.SP3 (rapid product; final was not yet available), PG08
//
// Tolerance, fixed BEFORE the comparison: 5 m (3D). Reasoning: broadcast orbit error is typically ~1 m,
// rapid SP3 is ~cm, and SP3 gives the centre of mass while the broadcast ephemeris refers to the antenna
// phase centre (offset up to ~1-2 m along the body z axis). F2 will tighten this with per-satellite stats.
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "orbit/orbit.hpp"

using gnss::GpsEphemeris;

namespace {

GpsEphemeris g08() {
  GpsEphemeris e;
  e.prn = 8;
  e.week = 2440;
  e.toe = 345584.0;
  e.sqrtA = 5153.79216385;
  e.e = 0.0119896034012;
  e.i0 = 0.940608200816;
  e.Omega0 = -2.04902208471;
  e.omega = 0.555052319883;
  e.M0 = 0.892653077624;
  e.deltaN = 5.03020952842e-09;
  e.OmegaDot = -8.40999316712e-09;
  e.iDot = -1.3536278126e-10;
  e.Cuc = 5.91948628426e-06;
  e.Cus = 6.62915408611e-06;
  e.Crc = 239.46875;
  e.Crs = 107.84375;
  e.Cic = -2.79396772385e-08;
  e.Cis = 1.37835741043e-07;
  return e;
}

struct Ref {
  double sow;
  double x, y, z;
};

constexpr std::array<Ref, 8> kSp3G08 = {{
    {345600.0, 11805785.03, -10329544.972, 21189881.361},
    {346500.0, 13194308.19, -8268662.859, 21317972.176},
    {347400.0, 14673844.043, -6286748.422, 21072517.263},
    {348300.0, 16213103.18, -4420417.596, 20459372.978},
    {349200.0, 17775887.139, -2700060.429, 19490820.937},
    {350100.0, 19322445.506, -1148892.648, 18185236.435},
    {351000.0, 20810964.208, 217691.562, 16566655.642},
    {351900.0, 22199123.662, 1392448.733, 14664256.882},
}};

}  // namespace

TEST_CASE("wrapWeek maps differences into +-302400 s", "[orbit]") {
  REQUIRE(gnss::wrapWeek(0.0) == 0.0);
  REQUIRE(gnss::wrapWeek(302401.0) == Catch::Approx(-302399.0));
  REQUIRE(gnss::wrapWeek(-302401.0) == Catch::Approx(302399.0));
  REQUIRE(gnss::wrapWeek(100.0) == 100.0);
}

TEST_CASE("Kepler solver satisfies Kepler's equation", "[orbit]") {
  for (double M : {-3.0, -0.5, 0.0, 0.7, 2.9}) {
    for (double e : {0.0, 0.01, 0.03}) {
      const double E = gnss::solveKepler(M, e);
      REQUIRE(E - e * std::sin(E) == Catch::Approx(M).margin(1e-11));
    }
  }
}

TEST_CASE("G08 broadcast orbit agrees with IGS rapid SP3 within 5 m", "[orbit][oracle]") {
  const auto eph = g08();
  for (const auto& r : kSp3G08) {
    const Eigen::Vector3d p = gnss::satellitePositionEcef(eph, r.sow);
    const Eigen::Vector3d ref(r.x, r.y, r.z);
    const double err = (p - ref).norm();
    INFO("sow=" << r.sow << " 3D error [m]=" << err);
    REQUIRE(err < 5.0);
    // Sanity: GPS orbit radius ~26560 km
    REQUIRE(p.norm() == Catch::Approx(26.56e6).margin(0.2e6));
  }
}
