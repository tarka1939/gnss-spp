// Unit tests for src/geo and src/corrections.
// Golden values marked "RTKLIB" were produced by calling RTKLIB master (71db0ff) ecef2pos, satazel, dops,
// ionmodel and tropmodel from a small C harness (out/harness/h.c, not committed); see docs/en/specs/F3.md.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

#include "common/time.hpp"
#include "corrections/corrections.hpp"
#include "geo/geo.hpp"

using Catch::Approx;
using namespace gnss;

namespace {
constexpr double kPi = 3.14159265358979323846;
}

TEST_CASE("ECEF -> geodetic matches RTKLIB ecef2pos", "[geo]") {
  const Geodetic bor = ecefToGeodetic({3738358.0880, 1148174.0515, 5021815.9589});
  CHECK(bor.lat == Approx(0.912405067618).margin(1e-11));
  CHECK(bor.lon == Approx(0.297988140274).margin(1e-11));
  CHECK(bor.h == Approx(124.358010773).margin(1e-5));

  // Southern hemisphere, western longitude, below the ellipsoid.
  const Geodetic g = ecefToGeodetic({-2694685.473, -4293642.366, 3857878.924});
  CHECK(g.lat == Approx(0.653772001206).margin(1e-11));
  CHECK(g.lon == Approx(-2.131262372789).margin(1e-11));
  CHECK(g.h == Approx(-31.455705164).margin(1e-5));
}

TEST_CASE("geodetic <-> ECEF round trip, including poles and equator", "[geo]") {
  const double lats[] = {-kPi / 2, -1.2, -0.3, 0.0, 0.5, 0.9124, 1.5, kPi / 2};
  const double lons[] = {-3.1, -1.0, 0.0, 0.3, 2.0, 3.1};
  const double hs[] = {-100.0, 0.0, 124.358, 5000.0, 20000.0};
  for (double lat : lats)
    for (double lon : lons)
      for (double h : hs) {
        const Eigen::Vector3d p = geodeticToEcef({lat, lon, h});
        const Geodetic back = ecefToGeodetic(p);
        CHECK(back.lat == Approx(lat).margin(1e-11));
        CHECK(back.h == Approx(h).margin(1e-6));
        if (std::abs(lat) < kPi / 2 - 1e-9) CHECK(std::cos(back.lon - lon) == Approx(1.0).margin(1e-12));
      }
}

TEST_CASE("geodetic -> ECEF known points", "[geo]") {
  // Equator at the prime meridian: x = a.
  CHECK(geodeticToEcef({0.0, 0.0, 0.0}).x() == Approx(6378137.0).margin(1e-9));
  // North pole: z = b = a (1 - f).
  const double b = 6378137.0 * (1.0 - 1.0 / 298.257223563);
  CHECK(geodeticToEcef({kPi / 2, 0.0, 0.0}).z() == Approx(b).margin(1e-6));
}

TEST_CASE("line of sight azimuth/elevation matches RTKLIB satazel", "[geo]") {
  const Eigen::Vector3d rcv(3738358.0880, 1148174.0515, 5021815.9589);
  Eigen::Vector3d los(0.3, -0.5, 0.8);
  los.normalize();
  const AzEl ae = lineOfSightAzEl(los, ecefToGeodetic(rcv));
  CHECK(ae.az == Approx(5.302092886666).margin(1e-11));
  CHECK(ae.el == Approx(0.812083190935).margin(1e-11));
}

TEST_CASE("ENU axes: local up is elevation +90 deg, east is azimuth 90 deg", "[geo]") {
  const Geodetic g{0.9, 0.3, 100.0};
  const Eigen::Vector3d up(std::cos(g.lat) * std::cos(g.lon), std::cos(g.lat) * std::sin(g.lon), std::sin(g.lat));
  CHECK(lineOfSightAzEl(up, g).el == Approx(kPi / 2).margin(1e-12));
  const Eigen::Vector3d east(-std::sin(g.lon), std::cos(g.lon), 0.0);
  const AzEl ae = lineOfSightAzEl(east, g);
  CHECK(ae.az == Approx(kPi / 2).margin(1e-12));
  CHECK(ae.el == Approx(0.0).margin(1e-12));
  const Eigen::Vector3d enu = ecefToEnu(3.0 * east + 4.0 * up, g);
  CHECK(enu.x() == Approx(3.0).margin(1e-9));
  CHECK(enu.y() == Approx(0.0).margin(1e-9));
  CHECK(enu.z() == Approx(4.0).margin(1e-9));
}

TEST_CASE("DOP matches RTKLIB dops for a four-satellite geometry", "[geo]") {
  const std::vector<AzEl> sats = {{0.0, 0.3}, {1.5, 0.5}, {3.0, 1.0}, {4.5, 0.7}};
  const Dops d = computeDops(sats);
  REQUIRE(d.valid);
  CHECK(d.gdop == Approx(12.451536096335).margin(1e-9));
  CHECK(d.pdop == Approx(10.862701931596).margin(1e-9));
  CHECK(d.hdop == Approx(3.790688300209).margin(1e-9));
  CHECK(d.vdop == Approx(10.179831799463).margin(1e-9));
  CHECK(d.pdop * d.pdop == Approx(d.hdop * d.hdop + d.vdop * d.vdop).margin(1e-9));
}

TEST_CASE("DOP is invalid for fewer than four satellites", "[geo]") {
  CHECK_FALSE(computeDops({{0.0, 0.3}, {1.5, 0.5}, {3.0, 1.0}}).valid);
}

TEST_CASE("Klobuchar matches RTKLIB ionmodel", "[corrections]") {
  KlobucharParams p;
  p.alpha = {1.1176e-08, 0.0, -5.9605e-08, 0.0};
  p.beta = {90112.0, 0.0, -196608.0, 0.0};
  p.valid = true;
  const Geodetic bor = ecefToGeodetic({3738358.0880, 1148174.0515, 5021815.9589});
  struct Case { double tow, az, el, expected; };
  const Case cases[] = {
      {3600.0, 0.30, 0.20, 3.931240062019},   // night: constant 5 ns floor times slant factor
      {3600.0, 2.00, 0.50, 2.722136099995},
      {50400.0, 0.30, 0.20, 6.843127809413},
      {50400.0, 2.00, 0.50, 5.931960596663},
      {50400.0, 4.00, 0.90, 4.026032698701},
      {50400.0, 5.50, 1.50, 3.183251258629},
      {80000.0, 4.00, 0.90, 1.845316517944},
  };
  for (const auto& c : cases) {
    CAPTURE(c.tow, c.az, c.el);
    CHECK(klobucharDelay(p, bor.lat, bor.lon, c.az, c.el, c.tow) == Approx(c.expected).margin(1e-9));
  }
}

TEST_CASE("Klobuchar: night floor is 5 ns at zenith and the delay is never negative", "[corrections]") {
  KlobucharParams p;
  p.alpha = {1.1176e-08, 0.0, -5.9605e-08, 0.0};
  p.beta = {90112.0, 0.0, -196608.0, 0.0};
  p.valid = true;
  // At zenith the slant factor is 1 + 16 (0.53 - 0.5)^3 = 1.000432.
  const double night = klobucharDelay(p, 0.9, 0.3, 0.0, kPi / 2, 3600.0);
  CHECK(night == Approx(299792458.0 * 5e-9 * (1.0 + 16.0 * std::pow(0.03, 3))).margin(1e-9));
  for (double tow = 0; tow < 86400; tow += 1800) CHECK(klobucharDelay(p, 0.9, 0.3, 1.0, 0.4, tow) > 0.0);
}

TEST_CASE("Saastamoinen matches RTKLIB tropmodel", "[corrections]") {
  const Geodetic bor = ecefToGeodetic({3738358.0880, 1148174.0515, 5021815.9589});
  CHECK(saastamoinenDelay(bor.lat, bor.h, 0.20) == Approx(12.011785477616).margin(1e-9));
  CHECK(saastamoinenDelay(bor.lat, bor.h, 0.50) == Approx(4.977568340309).margin(1e-9));
  CHECK(saastamoinenDelay(bor.lat, bor.h, 0.90) == Approx(3.046459087722).margin(1e-9));
  CHECK(saastamoinenDelay(bor.lat, bor.h, 1.50) == Approx(2.392366292102).margin(1e-9));
}

TEST_CASE("Saastamoinen: zenith about 2.3 m, grows as 1/sin(el), shrinks with height", "[corrections]") {
  const double zen = saastamoinenDelay(0.9, 0.0, kPi / 2);
  CHECK(zen > 2.2);
  CHECK(zen < 2.6);
  // Model uses 1/cos(z) = 1/sin(el): the slant delay at 30 deg is exactly twice the zenith one.
  CHECK(saastamoinenDelay(0.9, 0.0, kPi / 6) == Approx(2.0 * zen).epsilon(1e-12));
  CHECK(saastamoinenDelay(0.9, 2000.0, kPi / 2) < zen);
  CHECK(saastamoinenDelay(0.9, 0.0, -0.1) == 0.0);  // below the horizon: no model value
}

TEST_CASE("Sagnac rotation", "[corrections]") {
  // Satellite on the x axis, 80 ms travel time: the Earth turns by 5.83e-6 rad, the satellite seen
  // in the reception-epoch frame moves west, i.e. to negative y by about 152 m.
  const Eigen::Vector3d sat(2.6e7, 0.0, 1.0e6);
  const Eigen::Vector3d r = sagnacRotate(sat, 0.08);
  const double theta = 7.2921151467e-5 * 0.08;
  CHECK(r.x() == Approx(2.6e7 * std::cos(theta)).margin(1e-6));
  CHECK(r.y() == Approx(-2.6e7 * std::sin(theta)).margin(1e-6));
  CHECK(r.y() == Approx(-151.66).margin(0.05));
  CHECK(r.z() == sat.z());                       // rotation about z leaves z unchanged
  CHECK(r.norm() == Approx(sat.norm()).margin(1e-6));  // pure rotation
  CHECK(sagnacRotate(sat, 0.0) == sat);
}
