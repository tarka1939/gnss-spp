#include <catch2/catch_test_macros.hpp>

#include "common/version.hpp"

TEST_CASE("version is reported", "[smoke]") {
  REQUIRE(gnss::version() == "0.1.0");
}
