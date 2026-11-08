// F1 tests: GPS time conversion, RINEX 3 observation and navigation parsing.
// Reference counts come from scripts/rinex_stats.py, which shares no code with the C++ parser.
#include <array>
#include <filesystem>
#include <sstream>
#include <string>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/time.hpp"
#include "rinex/rinex.hpp"

using Catch::Approx;
using namespace gnss;

namespace {

const std::string kSlice = std::string(GNSS_TEST_DATA_DIR) + "/BOR100POL_2026288_first40ep_MO.rnx";
const std::string kNav = std::string(GNSS_TEST_DATA_DIR) + "/BOR100POL_2026288_GN.rnx";
const std::string kFullObs =
    std::string(GNSS_FULL_DATA_DIR) + "/BOR100POL_R_20262880000_01D_30S_MO.rnx";
const std::string kFullNav = std::string(GNSS_FULL_DATA_DIR) + "/BOR100POL_R_20262880000_01D_GN.rnx";

std::string hdr(const std::string& content, const std::string& label) {
  std::string s = content;
  s.resize(60, ' ');
  return s + label + "\n";
}

std::string syntheticObsHeader(const std::string& version = "     3.02") {
  return hdr(version + "           OBSERVATION DATA    M", "RINEX VERSION / TYPE") +
         hdr("     1234.0000     5678.0000     9012.0000", "APPROX POSITION XYZ") +  // 3 x F14.4
         hdr("    30.000", "INTERVAL") + hdr("G    2 C1C L1C", "SYS / # / OBS TYPES") +
         hdr("", "END OF HEADER");
}

}  // namespace

TEST_CASE("GPS time from calendar", "[time]") {
  const auto t0 = gpsTimeFromCalendar(1980, 1, 6, 0, 0, 0.0);
  REQUIRE(t0.week == 0);
  REQUIRE(t0.sow == 0.0);

  const auto t1 = gpsTimeFromCalendar(2026, 10, 15, 0, 0, 0.0);  // Thursday
  REQUIRE(t1.week == 2440);
  REQUIRE(t1.sow == 345600.0);

  const auto t2 = gpsTimeFromCalendar(2026, 10, 14, 23, 59, 44.0);  // toc of the first G08 record
  REQUIRE(t2.week == 2440);
  REQUIRE(t2.sow == 345584.0);

  const auto sunday = gpsTimeFromCalendar(2026, 10, 18, 0, 0, 0.0);  // week rollover
  REQUIRE(sunday.week == 2441);
  REQUIRE(sunday.sow == 0.0);
  REQUIRE(sunday - t1 == 3 * 86400.0);
}

TEST_CASE("obs parser: real 40-epoch slice of BOR100POL 2026 DOY 288", "[rinex][oracle]") {
  const ObsFile obs = readObsFile(kSlice);
  REQUIRE(obs.version == Approx(3.02));
  REQUIRE(obs.interval == Approx(30.0));
  REQUIRE(obs.approxPosition.x() == Approx(3738358.5958));
  REQUIRE(obs.approxPosition.z() == Approx(5021815.7483));
  REQUIRE(obs.skippedEventEpochs == 0);
  REQUIRE(obs.epochs.size() == 40);

  // GPS satellites per epoch, counted independently by scripts/rinex_stats.py
  const std::array<int, 40> expected = {11, 11, 11, 11, 11, 11, 11, 10, 10, 10, 10, 10, 10, 10,
                                        10, 10, 10, 10, 11, 11, 11, 11, 11, 11, 10, 10, 10, 10,
                                        10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10};
  for (size_t i = 0; i < expected.size(); ++i) {
    INFO("epoch " << i);
    REQUIRE(static_cast<int>(obs.epochs[i].sats.size()) == expected[i]);
  }

  const auto& e0 = obs.epochs[0];
  REQUIRE(e0.time.week == 2440);
  REQUIRE(e0.time.sow == 345600.0);
  REQUIRE(obs.epochs[1].time.sow == 345630.0);
  // G08 C1C in the first epoch, copied from the file
  bool found = false;
  for (const auto& s : e0.sats) {
    if (s.prn == 8) {
      REQUIRE(s.c1c == Approx(21334316.188).margin(1e-3));
      found = true;
    }
  }
  REQUIRE(found);
}

TEST_CASE("obs parser: edge cases on synthetic input", "[rinex]") {
  SECTION("blank, zero and trimmed C1C are skipped; non-GPS ignored") {
    std::string s = syntheticObsHeader();
    s += "> 2026 10 15 00 00  0.0000000  0  5\n";
    s += "G05  20000000.123 7  100.000 7\n";           // valid
    s += "G06                 7  100.000 7\n";           // blank C1C
    s += "G07           0.000  \n";                      // zero = missing
    s += "G08\n";                                        // line trimmed completely
    s += "R01  21000000.000 7\n";                        // other system
    std::istringstream in(s);
    const ObsFile obs = readObs(in);
    REQUIRE(obs.epochs.size() == 1);
    REQUIRE(obs.epochs[0].sats.size() == 1);
    REQUIRE(obs.epochs[0].sats[0].prn == 5);
    REQUIRE(obs.epochs[0].sats[0].c1c == Approx(20000000.123));
  }
  SECTION("event epochs (flag != 0) are skipped and counted") {
    std::string s = syntheticObsHeader();
    s += "> 2026 10 15 00 00  0.0000000  4  1\n";
    s += "COMMENT line of the event\n";
    s += "> 2026 10 15 00 00 30.0000000  0  1\n";
    s += "G05  20000000.123 7  100.000 7\n";
    std::istringstream in(s);
    const ObsFile obs = readObs(in);
    REQUIRE(obs.skippedEventEpochs == 1);
    REQUIRE(obs.epochs.size() == 1);
    REQUIRE(obs.epochs[0].time.sow == 345630.0);
  }
  SECTION("unsupported version throws") {
    std::istringstream in(syntheticObsHeader("     2.11"));
    REQUIRE_THROWS_AS(readObs(in), std::runtime_error);
  }
  SECTION("missing C1C definition throws") {
    std::string s = hdr("     3.02           OBSERVATION DATA    M", "RINEX VERSION / TYPE") +
                    hdr("G    1 C2W", "SYS / # / OBS TYPES") + hdr("", "END OF HEADER");
    std::istringstream in(s);
    REQUIRE_THROWS_AS(readObs(in), std::runtime_error);
  }
  SECTION("malformed epoch line throws with a line number") {
    std::string s = syntheticObsHeader() + "> garbage\n";
    std::istringstream in(s);
    try {
      readObs(in);
      FAIL("expected exception");
    } catch (const std::runtime_error& e) {
      REQUIRE(std::string(e.what()).find("line") != std::string::npos);
    }
  }
  SECTION("missing END OF HEADER throws") {
    std::istringstream in(hdr("     3.02           OBSERVATION DATA    M", "RINEX VERSION / TYPE"));
    REQUIRE_THROWS_AS(readObs(in), std::runtime_error);
  }
}

TEST_CASE("nav parser: real BOR100POL GPS navigation file", "[rinex][oracle]") {
  const NavFile nav = readNavFile(kNav);
  REQUIRE(nav.version == Approx(3.02));
  REQUIRE(nav.klobuchar.valid);
  REQUIRE(nav.klobuchar.alpha[0] == Approx(0.1956e-07).epsilon(1e-3));
  REQUIRE(nav.klobuchar.alpha[2] == Approx(-0.1192e-06).epsilon(1e-3));
  REQUIRE(nav.klobuchar.beta[0] == Approx(0.1229e+06).epsilon(1e-3));
  REQUIRE(nav.klobuchar.beta[3] == Approx(0.1966e+06).epsilon(1e-3));

  // 219 GPS records over 32 PRNs, counted independently by scripts/rinex_stats.py
  // (note: PRNs below 10 are written as "G 8" in this file)
  REQUIRE(nav.ephemerides.size() == 219);

  const GpsEphemeris& e = nav.ephemerides.front();  // G08, toc 2026-10-14 23:59:44
  REQUIRE(e.prn == 8);
  REQUIRE(e.toc.week == 2440);
  REQUIRE(e.toc.sow == 345584.0);
  REQUIRE(e.af0 == Approx(0.318010803312e-03));
  REQUIRE(e.af1 == Approx(-0.112549969344e-10));
  REQUIRE(e.iode == 14);
  REQUIRE(e.Crs == Approx(107.84375));
  REQUIRE(e.deltaN == Approx(0.503020952842e-08));
  REQUIRE(e.M0 == Approx(0.892653077624));
  REQUIRE(e.Cuc == Approx(0.591948628426e-05));
  REQUIRE(e.e == Approx(0.119896034012e-01));
  REQUIRE(e.sqrtA == Approx(0.515379216385e+04));
  REQUIRE(e.toe == 345584.0);
  REQUIRE(e.Omega0 == Approx(-0.204902208471e+01));
  REQUIRE(e.i0 == Approx(0.940608200816));
  REQUIRE(e.omega == Approx(0.555052319883));
  REQUIRE(e.OmegaDot == Approx(-0.840999316712e-08));
  REQUIRE(e.iDot == Approx(-0.135362781260e-09));
  REQUIRE(e.week == 2440);
  REQUIRE(e.health == 0);
  REQUIRE(e.tgd == Approx(0.465661287308e-08));
  REQUIRE(e.iodc == 14);
  REQUIRE(e.ttx == 339168.0);

  std::array<bool, 33> seen{};
  for (const auto& r : nav.ephemerides) seen[static_cast<size_t>(r.prn)] = true;
  int distinct = 0;
  for (size_t p = 1; p <= 32; ++p) distinct += seen[p] ? 1 : 0;
  REQUIRE(distinct == 32);
}

TEST_CASE("nav parser: skips non-GPS records of a mixed file", "[rinex]") {
  std::string s = hdr("     3.02           N: GNSS NAV DATA    M: MIXED", "RINEX VERSION / TYPE") +
                  hdr("", "END OF HEADER");
  // A GLONASS record (4 lines) followed by a Galileo record (8 lines): both must be skipped.
  s += "R01 2026 10 15 00 15 00-0.1D-03 0.0D+00 0.9D+03\n";
  s += "     0.1D+05 0.1D+01 0.0D+00 0.0D+00\n";
  s += "     0.1D+05 0.1D+01 0.0D+00 0.0D+00\n";
  s += "     0.1D+05 0.1D+01 0.0D+00 0.0D+00\n";
  s += "E05 2026 10 15 00 10 00 0.1D-03 0.0D+00 0.0D+00\n";
  for (int i = 0; i < 7; ++i) s += "     0.1D+01 0.1D+01 0.0D+00 0.0D+00\n";
  std::istringstream in(s);
  const NavFile nav = readNav(in);
  REQUIRE(nav.ephemerides.empty());
  REQUIRE_FALSE(nav.klobuchar.valid);
}

TEST_CASE("nav parser: truncated GPS record throws", "[rinex]") {
  std::string s = hdr("     3.02           N: GNSS NAV DATA    G: GPS", "RINEX VERSION / TYPE") +
                  hdr("", "END OF HEADER");
  s += "G 8 2026 10 14 23 59 44 0.318010803312D-03-0.112549969344D-10 0.000000000000D+00\n";
  s += "     0.140000000000D+02 0.107843750000D+03 0.503020952842D-08 0.892653077624D+00\n";
  std::istringstream in(s);
  REQUIRE_THROWS_AS(readNav(in), std::runtime_error);
}

TEST_CASE("full-day regression (skipped when data/ is absent)", "[rinex][regression]") {
  if (!std::filesystem::exists(kFullObs) || !std::filesystem::exists(kFullNav)) {
    SKIP("full-day data not downloaded; run scripts/fetch_data.py");
  }
  const ObsFile obs = readObsFile(kFullObs);
  // Independent counts from scripts/rinex_stats.py on the same file.
  REQUIRE(obs.epochs.size() == 2880);
  REQUIRE(obs.skippedEventEpochs == 0);
  size_t total = 0, mn = 99, mx = 0;
  for (const auto& e : obs.epochs) {
    total += e.sats.size();
    mn = std::min(mn, e.sats.size());
    mx = std::max(mx, e.sats.size());
  }
  REQUIRE(total == 31358);
  REQUIRE(mn == 8);
  REQUIRE(mx == 14);

  const NavFile nav = readNavFile(kFullNav);
  REQUIRE(nav.ephemerides.size() == 219);

  // Real mixed multi-GNSS broadcast file (GPS, GLONASS, Galileo, BeiDou, QZSS, IRNSS, SBAS records):
  // only the 452 GPS records may survive (count from scripts/rinex_stats.py).
  const std::string mixedNav = std::string(GNSS_FULL_DATA_DIR) + "/BRDC00IGS_R_20262880000_01D_MN.rnx";
  if (std::filesystem::exists(mixedNav)) {
    REQUIRE(readNavFile(mixedNav).ephemerides.size() == 452);
  }
}
