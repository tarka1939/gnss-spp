#pragma once

#include "orbit/orbit.hpp"

namespace gnss {

/// Relativistic constant F = -2 sqrt(mu) / c^2 [s / sqrt(m)] (IS-GPS-200, 20.3.3.3.3.1).
inline constexpr double kRelativisticF = -4.442807633e-10;
/// Galileo: F = -2 sqrt(mu_GAL) / c^2 (OS SIS ICD 5.1.4).
inline constexpr double kRelativisticFGalileo = -4.442807309e-10;
inline constexpr double kSpeedOfLight = 299792458.0;  // [m/s]

/// Polynomial part of the satellite clock: af0 + af1*dt + af2*dt^2, dt = t - toc wrapped to +-302400 s.
/// `t` is GPS time-of-week of the clock evaluation epoch.
double satelliteClockPolynomial(const GpsEphemeris& eph, double t);

/// Periodic relativistic correction dtr = F * e * sqrtA * sin(Ek) [s].
double relativisticCorrection(const GpsEphemeris& eph, double t);

/// Full satellite clock offset for a single-frequency L1 C/A (GPS) or E1 (Galileo I/NAV) user [s]:
///   dt_sv = polynomial + dtr - TGD      (IS-GPS-200 20.3.3.3.3.1 and 20.3.3.3.3.2)
/// For Galileo the group delay is BGD(E1,E5b), the one belonging to the I/NAV clock (E1/E5b iono-free).
/// The sign convention is t_gps = t_sv - dt_sv.
double satelliteClockOffsetL1(const GpsEphemeris& eph, double t);

}  // namespace gnss
