#include "geo/geo.hpp"

#include <cmath>
#include <Eigen/Dense>

namespace gnss {

namespace {
constexpr double kPi = 3.14159265358979323846;
}

Geodetic ecefToGeodetic(const Eigen::Vector3d& r) {
  const double p = std::hypot(r.x(), r.y());
  Geodetic g;
  g.lon = std::atan2(r.y(), r.x());
  // Fixed-point iteration on latitude (Bowring-style): the height term changes only slowly,
  // 6-7 iterations reach 1e-12 rad from the spherical first guess.
  double lat = std::atan2(r.z(), p * (1.0 - kWgs84E2));
  double n = kWgs84A;
  for (int i = 0; i < 20; ++i) {
    const double s = std::sin(lat);
    n = kWgs84A / std::sqrt(1.0 - kWgs84E2 * s * s);
    const double next = std::atan2(r.z() + kWgs84E2 * n * s, p);
    const bool done = std::abs(next - lat) < 1e-13;
    lat = next;
    if (done) break;
  }
  g.lat = lat;
  const double s = std::sin(lat);
  n = kWgs84A / std::sqrt(1.0 - kWgs84E2 * s * s);
  // Height from the better-conditioned expression depending on latitude.
  g.h = (std::abs(lat) < kPi / 4) ? p / std::cos(lat) - n : r.z() / s - n * (1.0 - kWgs84E2);
  return g;
}

Eigen::Vector3d geodeticToEcef(const Geodetic& g) {
  const double s = std::sin(g.lat), c = std::cos(g.lat);
  const double n = kWgs84A / std::sqrt(1.0 - kWgs84E2 * s * s);
  return {(n + g.h) * c * std::cos(g.lon), (n + g.h) * c * std::sin(g.lon),
          (n * (1.0 - kWgs84E2) + g.h) * s};
}

Eigen::Vector3d ecefToEnu(const Eigen::Vector3d& d, const Geodetic& o) {
  const double sl = std::sin(o.lat), cl = std::cos(o.lat);
  const double so = std::sin(o.lon), co = std::cos(o.lon);
  return {-so * d.x() + co * d.y(),
          -sl * co * d.x() - sl * so * d.y() + cl * d.z(),
          cl * co * d.x() + cl * so * d.y() + sl * d.z()};
}

AzEl lineOfSightAzEl(const Eigen::Vector3d& los, const Geodetic& origin) {
  const Eigen::Vector3d enu = ecefToEnu(los, origin);
  const double horiz = std::hypot(enu.x(), enu.y());
  AzEl out;
  out.az = std::atan2(enu.x(), enu.y());
  if (out.az < 0.0) out.az += 2.0 * kPi;
  out.el = std::atan2(enu.z(), horiz);
  return out;
}

Dops computeDops(const std::vector<AzEl>& sats) {
  Dops d;
  if (sats.size() < 4) return d;
  Eigen::Matrix4d gtg = Eigen::Matrix4d::Zero();
  for (const AzEl& s : sats) {
    const Eigen::Vector4d row(std::cos(s.el) * std::sin(s.az), std::cos(s.el) * std::cos(s.az),
                              std::sin(s.el), 1.0);
    gtg += row * row.transpose();
  }
  Eigen::FullPivLU<Eigen::Matrix4d> lu(gtg);
  if (!lu.isInvertible()) return d;
  const Eigen::Matrix4d q = lu.inverse();
  d.gdop = std::sqrt(q(0, 0) + q(1, 1) + q(2, 2) + q(3, 3));
  d.pdop = std::sqrt(q(0, 0) + q(1, 1) + q(2, 2));
  d.hdop = std::sqrt(q(0, 0) + q(1, 1));
  d.vdop = std::sqrt(q(2, 2));
  d.valid = true;
  return d;
}

}  // namespace gnss
