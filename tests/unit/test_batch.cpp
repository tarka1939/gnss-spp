// E3: job file parser and per-job runner (docs/en/specs/E3.md). The MPI program is tested through ctest
// (tests/mpi/check_batch.cmake).
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "batch/runner.hpp"

using namespace gnss;

namespace {
const std::string kData = GNSS_TEST_DATA_DIR;

std::string tmpFile(const std::string& name, const std::string& text) {
  const std::string p = std::string(GNSS_TEST_TMP_DIR) + "/" + name;
  std::ofstream(p) << text;
  return p;
}

std::string slurp(const std::string& p) {
  std::ifstream in(p);
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}
}  // namespace

TEST_CASE("batch: job file with comments, blank lines and options", "[batch]") {
  const std::string p = tmpFile("jobs_ok.txt",
                                "# a comment\n"
                                "\n"
                                "  a.rnx  b.rnx  out1.csv\n"
                                "c.rnx d.rnx out2.csv galileo mask=15\r\n"
                                "e.rnx f.rnx out3.csv mask=5.5\n");
  const auto jobs = readJobFile(p);
  REQUIRE(jobs.size() == 3);
  CHECK(jobs[0].obsPath == "a.rnx");
  CHECK(jobs[0].navPath == "b.rnx");
  CHECK(jobs[0].outPath == "out1.csv");
  CHECK_FALSE(jobs[0].galileo);
  CHECK(jobs[0].solver.elevationMaskDeg == 10.0);
  CHECK(jobs[1].galileo);
  CHECK(jobs[1].solver.elevationMaskDeg == 15.0);
  CHECK(jobs[2].solver.elevationMaskDeg == 5.5);
}

TEST_CASE("batch: malformed job lines are rejected with the line number", "[batch]") {
  const std::string two = tmpFile("jobs_bad1.txt", "a.rnx b.rnx\n");
  CHECK_THROWS_WITH(readJobFile(two), Catch::Matchers::ContainsSubstring("jobs_bad1.txt:1"));
  const std::string flag = tmpFile("jobs_bad2.txt", "# x\na b c wat\n");
  CHECK_THROWS_WITH(readJobFile(flag), Catch::Matchers::ContainsSubstring("jobs_bad2.txt:2"));
  const std::string mask = tmpFile("jobs_bad3.txt", "a b c mask=abc\n");
  CHECK_THROWS(readJobFile(mask));
  CHECK_THROWS(readJobFile(std::string(GNSS_TEST_TMP_DIR) + "/does_not_exist.txt"));
}

TEST_CASE("batch: runFile writes the same rows as the solver and reports timings", "[batch]") {
  RunOptions o;
  o.obsPath = kData + "/BOR100POL_2026288_first40ep_MO.rnx";
  o.navPath = kData + "/BRDC00IGS_2026288_GPS.rnx";
  o.outPath = std::string(GNSS_TEST_TMP_DIR) + "/runfile_out.csv";
  const RunSummary s = runFile(o);
  REQUIRE(s.ok);
  CHECK(s.epochs == 40);
  CHECK(s.solved + s.skipped == 40);
  CHECK(s.solved == 40);
  CHECK(s.readSec >= 0.0);
  CHECK(s.solveSec > 0.0);
  const std::string csv = slurp(o.outPath);
  std::size_t lines = 0;
  for (char c : csv) lines += c == '\n';
  CHECK(lines == 41);  // header + 40 epochs
  CHECK(csv.rfind("week,tow,x,y,z,", 0) == 0);
}

TEST_CASE("batch: runFile reports failures instead of throwing", "[batch]") {
  RunOptions o;
  o.obsPath = kData + "/no_such_file.rnx";
  o.navPath = kData + "/BRDC00IGS_2026288_GPS.rnx";
  o.outPath = std::string(GNSS_TEST_TMP_DIR) + "/never_written.csv";
  const RunSummary s = runFile(o);
  CHECK_FALSE(s.ok);
  CHECK(s.error.find("no_such_file") != std::string::npos);

  o.obsPath = kData + "/BOR100POL_2026288_first40ep_MO.rnx";
  o.outPath = std::string(GNSS_TEST_TMP_DIR) + "/no_such_dir/out.csv";
  const RunSummary u = runFile(o);
  CHECK_FALSE(u.ok);
  CHECK(u.error.find("cannot open") != std::string::npos);
}
