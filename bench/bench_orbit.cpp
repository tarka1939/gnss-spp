// E5 benchmark: scalar loop vs SIMD batch for satellite positions (docs/en/specs/E5.md).
// Usage: bench_orbit GPS_NAV.rnx GAL_NAV.rnx [n=4096] [repeats=200]
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "orbit/orbit.hpp"
#include "orbit/orbit_simd.hpp"
#include "rinex/rinex.hpp"

using namespace gnss;
using Clock = std::chrono::steady_clock;

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: bench_orbit GPS_NAV GAL_NAV [n] [repeats]\n");
    return 2;
  }
  const std::size_t n = argc > 3 ? static_cast<std::size_t>(std::atol(argv[3])) : 4096;
  const int repeats = argc > 4 ? std::atoi(argv[4]) : 200;
  std::vector<GpsEphemeris> rec = readNavFile(argv[1]).ephemerides;
  const auto gal = readNavFile(argv[2], true).ephemerides;
  rec.insert(rec.end(), gal.begin(), gal.end());

  std::vector<GpsEphemeris> eph;
  std::vector<double> t;
  for (std::size_t i = 0; i < n; ++i) {
    eph.push_back(rec[(i * 7919) % rec.size()]);
    t.push_back(eph.back().toe + static_cast<double>((i * 104729) % 14401) - 7200.0);
  }

  double sink = 0.0;
  auto timeIt = [&](auto&& fn) {
    double best = 1e30;
    for (int r = 0; r < repeats; ++r) {  // best of repeats: least disturbed by the OS
      const auto t0 = Clock::now();
      fn();
      best = std::min(best, std::chrono::duration<double>(Clock::now() - t0).count());
    }
    return best;
  };
  const double scalar = timeIt([&] {
    for (std::size_t i = 0; i < n; ++i) sink += satellitePositionEcef(eph[i], t[i]).x();
  });
  const double batch = timeIt([&] {
    const auto p = satellitePositionsEcef(eph, t);
    sink += p[0].x();
  });
  std::printf("n=%zu  scalar %.1f ns/sat  batch %.1f ns/sat  speed-up %.2fx   (sink %.3g)\n", n,
              scalar / static_cast<double>(n) * 1e9, batch / static_cast<double>(n) * 1e9, scalar / batch, sink);
  return 0;
}
