// E4: JSON export of solver output for the 3D viewer (docs/en/specs/E4.md).
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <regex>
#include <string>

#include "export/export.hpp"
#include "rinex/rinex.hpp"
#include "solver/solver.hpp"

using namespace gnss;

namespace {

const std::string kData = GNSS_TEST_DATA_DIR;

struct Fx {
  ObsFile obs = readObsFile(kData + "/BOR100POL_2026288_first40ep_MO.rnx", true);
  NavFile nav = [] {
    NavFile n = readNavFile(kData + "/BRDC00IGS_2026288_GPS.rnx");
    const NavFile g = readNavFile(kData + "/BRDC00IGS_2026288_GAL.rnx", true);
    n.ephemerides.insert(n.ephemerides.end(), g.ephemerides.begin(), g.ephemerides.end());
    return n;
  }();
  std::vector<EpochSolution> sols = [this] {
    std::vector<EpochSolution> v;
    for (const ObsEpoch& ep : obs.epochs) v.push_back(solveEpoch(ep, nav, obs.approxPosition));
    return v;
  }();
};
const Fx& fx() {
  static const Fx f;
  return f;
}

std::size_t count(const std::string& s, const std::string& what) {
  std::size_t n = 0;
  for (auto p = s.find(what); p != std::string::npos; p = s.find(what, p + what.size())) ++n;
  return n;
}

}  // namespace

TEST_CASE("export: solved satellites carry a physical ECEF position", "[export]") {
  for (const EpochSolution& s : fx().sols) {
    REQUIRE(s.ok);
    for (const SatInfo& si : s.sats) {
      const double r = si.position.norm();
      CHECK(r > 2.5e7);
      CHECK(r < 3.0e7);
      // The line of sight from the solution reproduces the stored elevation.
      const AzEl ae = lineOfSightAzEl(si.position - s.position, s.llh);
      CHECK(std::abs(ae.el - si.azel.el) < 1e-9);
    }
  }
}

TEST_CASE("export: JSON lists exactly the used satellites with system and PRN", "[export]") {
  const EpochSolution& s = fx().sols.front();
  const std::string j = exportSatellitesJson(fx().obs.approxPosition, {s}, 1);
  CHECK(count(j, "\"id\":") == static_cast<std::size_t>(s.numSats));
  CHECK(count(j, "\"id\":\"G") == static_cast<std::size_t>(s.numGps));
  CHECK(count(j, "\"id\":\"E") == static_cast<std::size_t>(s.numGalileo));
  CHECK(std::regex_search(j, std::regex("\"id\":\"[GE][0-9]{2}\"")));
  CHECK(j.front() == '{');
  CHECK(j.back() == '}');
  CHECK(count(j, "{") == count(j, "}"));
  CHECK(count(j, "[") == count(j, "]"));
}

TEST_CASE("export: stride keeps every N-th solved epoch", "[export]") {
  const auto& sols = fx().sols;
  CHECK(count(exportSatellitesJson(fx().obs.approxPosition, sols, 1), "\"t\":") == 40);
  CHECK(count(exportSatellitesJson(fx().obs.approxPosition, sols, 10), "\"t\":") == 4);
  CHECK(count(exportSatellitesJson(fx().obs.approxPosition, sols, 7), "\"t\":") == 6);  // ceil(40 / 7)
  // Failed epochs are not exported and do not count towards the stride.
  std::vector<EpochSolution> with_bad = sols;
  with_bad[3] = EpochSolution{};
  CHECK(count(exportSatellitesJson(fx().obs.approxPosition, with_bad, 1), "\"t\":") == 39);
}
