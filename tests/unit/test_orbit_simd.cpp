// E5: batch (SIMD) orbit propagation against the scalar reference (docs/en/specs/E5.md).
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

#include "orbit/orbit.hpp"
#include "orbit/orbit_simd.hpp"
#include "rinex/rinex.hpp"

using namespace gnss;

namespace {

const std::string kData = GNSS_TEST_DATA_DIR;

const std::vector<GpsEphemeris>& records() {
  static const std::vector<GpsEphemeris> r = [] {
    std::vector<GpsEphemeris> v = readNavFile(kData + "/BRDC00IGS_2026288_GPS.rnx").ephemerides;
    const auto g = readNavFile(kData + "/BRDC00IGS_2026288_GAL.rnx", true).ephemerides;
    v.insert(v.end(), g.begin(), g.end());
    return v;
  }();
  return r;
}

// (record, time) pairs: times spread over +-2 h around toe, deterministic.
void makePairs(std::size_t n, std::vector<GpsEphemeris>& eph, std::vector<double>& t) {
  const auto& rec = records();
  eph.clear();
  t.clear();
  for (std::size_t i = 0; i < n; ++i) {
    const GpsEphemeris& e = rec[(i * 7919) % rec.size()];
    const double dt = (static_cast<double>((i * 104729) % 14401) - 7200.0);
    eph.push_back(e);
    t.push_back(e.toe + dt);
  }
}

double maxDiff(const std::vector<GpsEphemeris>& eph, const std::vector<double>& t) {
  const std::vector<Eigen::Vector3d> b = satellitePositionsEcef(eph, t);
  REQUIRE(b.size() == eph.size());
  double worst = 0.0;
  for (std::size_t i = 0; i < eph.size(); ++i)
    worst = std::max(worst, (b[i] - satellitePositionEcef(eph[i], t[i])).norm());
  return worst;
}

}  // namespace

TEST_CASE("simd orbit: fixtures contain GPS and Galileo records", "[simd]") {
  std::size_t gps = 0, gal = 0;
  for (const auto& e : records()) (e.sys == System::Galileo ? gal : gps)++;
  CHECK(gps > 100);
  CHECK(gal > 100);
}

TEST_CASE("simd orbit: batch agrees with the scalar reference to 1 micrometre", "[simd]") {
  std::vector<GpsEphemeris> eph;
  std::vector<double> t;
  makePairs(12003, eph, t);  // 12003 is not a multiple of 4
  CHECK(maxDiff(eph, t) <= 1e-6);
}

TEST_CASE("simd orbit: batch sizes around the vector width", "[simd]") {
  for (std::size_t n : {0u, 1u, 3u, 4u, 5u, 4097u}) {
    std::vector<GpsEphemeris> eph;
    std::vector<double> t;
    makePairs(n, eph, t);
    CHECK(maxDiff(eph, t) <= 1e-6);
  }
}

TEST_CASE("simd orbit: time-of-week wrap and large mean anomaly", "[simd]") {
  std::vector<GpsEphemeris> eph;
  std::vector<double> t;
  const auto& rec = records();
  for (std::size_t i = 0; i < 64; ++i) {
    eph.push_back(rec[i % rec.size()]);
    // far from toe, including across the week boundary: wrapWeek must act identically.
    t.push_back(eph.back().toe + 250000.0 * ((i % 2) ? 1.0 : -1.0) + static_cast<double>(i));
  }
  CHECK(maxDiff(eph, t) <= 1e-6);
}

TEST_CASE("simd orbit: eccentric records fall back to the scalar code", "[simd]") {
  std::vector<GpsEphemeris> eph(6, records().front());
  std::vector<double> t(6, records().front().toe + 100.0);
  eph[2].e = 0.15;  // outside the fixed-iteration validity range
  eph[5].e = 0.5;
  CHECK(maxDiff(eph, t) <= 1e-6);
}

TEST_CASE("simd orbit: mismatched input sizes are rejected", "[simd]") {
  std::vector<GpsEphemeris> eph(3, records().front());
  std::vector<double> t(2, 0.0);
  CHECK_THROWS_AS(satellitePositionsEcef(eph, t), std::invalid_argument);
}
