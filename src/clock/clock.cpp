#include "clock/clock.hpp"

#include <cmath>

namespace gnss {

double satelliteClockPolynomial(const GpsEphemeris& eph, double t) {
  const double dt = wrapWeek(t - eph.toc.sow);  // t - toc
  return eph.af0 + eph.af1 * dt + eph.af2 * dt * dt;
}

double relativisticCorrection(const GpsEphemeris& eph, double t) {
  return kRelativisticF * eph.e * eph.sqrtA * std::sin(eccentricAnomaly(eph, t));
}

double satelliteClockOffsetL1(const GpsEphemeris& eph, double t) {
  return satelliteClockPolynomial(eph, t) + relativisticCorrection(eph, t) - eph.tgd;
}

}  // namespace gnss
