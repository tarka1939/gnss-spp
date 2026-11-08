#include "corrections/corrections.hpp"

#include <algorithm>
#include <cmath>

#include "clock/clock.hpp"
#include "orbit/orbit.hpp"

namespace gnss {

namespace {
constexpr double kPi = 3.14159265358979323846;
}

double klobucharDelay(const KlobucharParams& p, double lat, double lon, double az, double el, double sowGps) {
  // All angles in semicircles (1 semicircle = pi rad) as in the ICD.
  const double E = el / kPi;
  const double phiU = lat / kPi;
  const double lamU = lon / kPi;

  const double psi = 0.0137 / (E + 0.11) - 0.022;  // earth-centred angle to the ionospheric pierce point
  double phiI = phiU + psi * std::cos(az);
  phiI = std::clamp(phiI, -0.416, 0.416);
  const double lamI = lamU + psi * std::sin(az) / std::cos(phiI * kPi);
  const double phiM = phiI + 0.064 * std::cos((lamI - 1.617) * kPi);  // geomagnetic latitude

  double t = 43200.0 * lamI + sowGps;  // local time at the pierce point
  t -= std::floor(t / 86400.0) * 86400.0;

  const double F = 1.0 + 16.0 * std::pow(0.53 - E, 3.0);  // obliquity (slant) factor

  double amp = p.alpha[0] + phiM * (p.alpha[1] + phiM * (p.alpha[2] + phiM * p.alpha[3]));
  double per = p.beta[0] + phiM * (p.beta[1] + phiM * (p.beta[2] + phiM * p.beta[3]));
  if (amp < 0.0) amp = 0.0;
  if (per < 72000.0) per = 72000.0;

  const double x = 2.0 * kPi * (t - 50400.0) / per;
  const double delay = std::abs(x) < 1.57 ? 5e-9 + amp * (1.0 - x * x / 2.0 + x * x * x * x / 24.0) : 5e-9;
  return kSpeedOfLight * F * delay;
}

double saastamoinenDelay(double lat, double h, double el, double relHumidity) {
  if (h < -100.0 || h > 1e4 || el <= 0.0) return 0.0;
  const double hgt = std::max(h, 0.0);
  const double pres = 1013.25 * std::pow(1.0 - 2.2557e-5 * hgt, 5.2568);  // [hPa]
  const double temp = 15.0 - 6.5e-3 * hgt + 273.16;                       // [K]
  const double e = 6.108 * relHumidity * std::exp((17.15 * temp - 4684.0) / (temp - 38.45));
  const double z = kPi / 2.0 - el;
  const double hydro = 0.0022768 * pres / (1.0 - 0.00266 * std::cos(2.0 * lat) - 0.00028 * hgt / 1e3) / std::cos(z);
  const double wet = 0.002277 * (1255.0 / temp + 0.05) * e / std::cos(z);
  return hydro + wet;
}

Eigen::Vector3d sagnacRotate(const Eigen::Vector3d& s, double tau) {
  const double th = kOmegaEDot * tau;
  const double c = std::cos(th), sn = std::sin(th);
  return {c * s.x() + sn * s.y(), -sn * s.x() + c * s.y(), s.z()};
}

}  // namespace gnss
