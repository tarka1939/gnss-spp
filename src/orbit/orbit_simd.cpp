#include "orbit/orbit_simd.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

// The vector types appear only in internal (inlined) helpers, never in an exported signature, so the
// "AVX vector return without AVX enabled changes the ABI" note is irrelevant here.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic ignored "-Wpsabi"
#endif

namespace gnss {

namespace {

// Four doubles per vector. GCC/Clang lower this to AVX2, SSE2 pairs or NEON pairs depending on the target.
using v4d = double __attribute__((vector_size(32)));
using v4i = long long __attribute__((vector_size(32)));

inline v4d splat(double x) { return v4d{x, x, x, x}; }

/// sin and cos of x for |x| up to a few hundred radians.
/// Range reduction x = k * pi/2 + r with a two-part pi/2 (fdlibm constants), |r| <= pi/4, then Taylor
/// polynomials (truncation error below 1e-17 on that interval) and a quadrant selection.
inline void sincosv(v4d x, v4d& s, v4d& c) {
  const v4d magic = splat(6755399441055744.0);  // 1.5 * 2^52: adding and subtracting rounds to an integer
  const v4d kd = (x * splat(0.63661977236758134308) + magic) - magic;
  v4d r = x - kd * splat(1.57079632673412561417e+00);  // 33-bit constant: k * pio2_1 is exact
  r = r - kd * splat(6.07710050650619224932e-11);
  const v4d r2 = r * r;

  // sin: r * (1 + r2 (S1 + r2 (S2 + ...))), S_n = (-1)^n / (2n+1)!, n = 1..8
  v4d sp = splat(1.0 / 355687428096000.0);                     // 1/17!
  sp = splat(-1.0 / 1307674368000.0) + r2 * sp;                // -1/15!
  sp = splat(1.0 / 6227020800.0) + r2 * sp;                    //  1/13!
  sp = splat(-1.0 / 39916800.0) + r2 * sp;                     // -1/11!
  sp = splat(1.0 / 362880.0) + r2 * sp;                        //  1/9!
  sp = splat(-1.0 / 5040.0) + r2 * sp;                         // -1/7!
  sp = splat(1.0 / 120.0) + r2 * sp;                           //  1/5!
  sp = splat(-1.0 / 6.0) + r2 * sp;                            // -1/3!
  const v4d s0 = r + r * r2 * sp;
  // cos: 1 + r2 (C1 + r2 (C2 + ...)), C_n = (-1)^n / (2n)!, n = 1..8
  v4d cp = splat(1.0 / 20922789888000.0);                      // 1/16!
  cp = splat(-1.0 / 87178291200.0) + r2 * cp;                  // -1/14!
  cp = splat(1.0 / 479001600.0) + r2 * cp;                     //  1/12!
  cp = splat(-1.0 / 3628800.0) + r2 * cp;                      // -1/10!
  cp = splat(1.0 / 40320.0) + r2 * cp;                         //  1/8!
  cp = splat(-1.0 / 720.0) + r2 * cp;                          // -1/6!
  cp = splat(1.0 / 24.0) + r2 * cp;                            //  1/4!
  cp = splat(-0.5) + r2 * cp;                                  // -1/2!
  const v4d c0 = splat(1.0) + r2 * cp;

  const v4i q = __builtin_convertvector(kd, v4i);
  const v4i one = {1, 1, 1, 1}, two = {2, 2, 2, 2};
  const v4i swap = (q & one) != 0;                    // odd quadrant: sin <-> cos
  const v4i negS = (q & two) != 0;                    // quadrants 2, 3
  const v4i negC = ((q + one) & two) != 0;            // quadrants 1, 2
  const v4d sb = swap ? c0 : s0;
  const v4d cb = swap ? s0 : c0;
  s = negS ? -sb : sb;
  c = negC ? -cb : cb;
}

/// Per-lane inputs prepared by the scalar side (square roots, week wrap, mean anomaly).
struct Lane {
  double Mk, e, sq, A, tk, omega, Cuc, Cus, Crc, Crs, Cic, Cis, i0, iDot, Omega0, OmegaDot, toe;
};

constexpr double kMaxVectorEccentricity = 0.1;
constexpr int kKeplerSteps = 3;  // Newton from E0 = M + e reaches machine precision in 3 steps for e < 0.1

void kernel(const Lane* l, Eigen::Vector3d* out) {
  auto get = [&](double Lane::*m) { return v4d{l[0].*m, l[1].*m, l[2].*m, l[3].*m}; };
  const v4d Mk = get(&Lane::Mk), e = get(&Lane::e), sq = get(&Lane::sq), A = get(&Lane::A), tk = get(&Lane::tk);

  // Newton from E0 = M + e: the error shrinks roughly 3e-1 -> 5e-4 -> 2e-8 -> 1e-17 for e = 0.1 (less for
  // GPS/Galileo, e < 0.03). The last step's sin/cos are not recomputed but updated from the previous
  // ones by the Taylor expansion in dE (dE <= ~1e-8, third-order remainder < 1e-24).
  v4d Ek = Mk + e, sE, cE, dE = splat(0.0);
  for (int it = 0; it < kKeplerSteps; ++it) {
    sincosv(Ek, sE, cE);
    dE = (Mk - Ek + e * sE) / (splat(1.0) - e * cE);
    Ek = Ek + dE;
  }
  {
    const v4d half = splat(0.5) * dE * dE;
    const v4d s1 = sE + cE * dE - sE * half, c1 = cE - sE * dE - cE * half;
    sE = s1;
    cE = c1;
  }

  // True anomaly v from sin/cos directly (no atan2): the common positive factor 1/(1 - e cosE) is kept.
  const v4d denom = splat(1.0) - e * cE;
  const v4d sinv = sq * sE / denom, cosv = (cE - e) / denom;
  v4d sw, cw;
  sincosv(get(&Lane::omega), sw, cw);
  const v4d sinphi = sinv * cw + cosv * sw, cosphi = cosv * cw - sinv * sw;  // phi = v + omega
  const v4d s2 = splat(2.0) * sinphi * cosphi, c2 = cosphi * cosphi - sinphi * sinphi;

  const v4d duk = get(&Lane::Cus) * s2 + get(&Lane::Cuc) * c2;
  const v4d drk = get(&Lane::Crs) * s2 + get(&Lane::Crc) * c2;
  const v4d dik = get(&Lane::Cis) * s2 + get(&Lane::Cic) * c2;

  v4d sd, cd;
  sincosv(duk, sd, cd);
  const v4d sinu = sinphi * cd + cosphi * sd, cosu = cosphi * cd - sinphi * sd;  // u = phi + duk
  const v4d rk = A * denom + drk;
  const v4d xp = rk * cosu, yp = rk * sinu;

  const v4d ik = get(&Lane::i0) + dik + get(&Lane::iDot) * tk;
  const v4d kOm = splat(kOmegaEDot);
  const v4d Omegak = get(&Lane::Omega0) + (get(&Lane::OmegaDot) - kOm) * tk - kOm * get(&Lane::toe);
  v4d sO, cO, sI, cI;
  sincosv(Omegak, sO, cO);
  sincosv(ik, sI, cI);

  const v4d X = xp * cO - yp * cI * sO, Y = xp * sO + yp * cI * cO, Z = yp * sI;
  for (int k = 0; k < 4; ++k) out[k] = Eigen::Vector3d(X[k], Y[k], Z[k]);
}

Lane prepare(const GpsEphemeris& eph, double t) {
  const double A = eph.sqrtA * eph.sqrtA;
  const double n0 = std::sqrt(gravitationalParameter(eph.sys) / (A * A * A));
  const double tk = wrapWeek(t - eph.toe);
  Lane l;
  l.Mk = eph.M0 + (n0 + eph.deltaN) * tk;
  l.e = eph.e;
  l.sq = std::sqrt(1.0 - eph.e * eph.e);
  l.A = A;
  l.tk = tk;
  l.omega = eph.omega;
  l.Cuc = eph.Cuc;
  l.Cus = eph.Cus;
  l.Crc = eph.Crc;
  l.Crs = eph.Crs;
  l.Cic = eph.Cic;
  l.Cis = eph.Cis;
  l.i0 = eph.i0;
  l.iDot = eph.iDot;
  l.Omega0 = eph.Omega0;
  l.OmegaDot = eph.OmegaDot;
  l.toe = eph.toe;
  return l;
}

}  // namespace

std::vector<Eigen::Vector3d> satellitePositionsEcef(const std::vector<GpsEphemeris>& eph,
                                                    const std::vector<double>& t) {
  if (eph.size() != t.size()) throw std::invalid_argument("satellitePositionsEcef: size mismatch");
  const std::size_t n = eph.size();
  std::vector<Eigen::Vector3d> out(n);
  Lane lanes[4];
  Eigen::Vector3d res[4];
  for (std::size_t i = 0; i < n; i += 4) {
    const std::size_t m = std::min<std::size_t>(4, n - i);
    for (std::size_t k = 0; k < 4; ++k) {
      const std::size_t j = i + std::min(k, m - 1);  // pad a partial block with its last satellite
      lanes[k] = prepare(eph[j], t[j]);
    }
    kernel(lanes, res);
    for (std::size_t k = 0; k < m; ++k) out[i + k] = res[k];
  }
  for (std::size_t i = 0; i < n; ++i)
    if (eph[i].e >= kMaxVectorEccentricity) out[i] = satellitePositionEcef(eph[i], t[i]);
  return out;
}

}  // namespace gnss
