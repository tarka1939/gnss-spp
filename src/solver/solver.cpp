#include "solver/solver.hpp"

#include <algorithm>
#include <cmath>
#include <Eigen/Dense>

#include "clock/clock.hpp"
#include "corrections/corrections.hpp"
#include "orbit/orbit.hpp"

namespace gnss {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg2Rad = kPi / 180.0;

/// A candidate satellite for one epoch: its observation and the ephemeris chosen for it.
struct Candidate {
  int prn = 0;
  double pseudorange = 0.0;
  const GpsEphemeris* eph = nullptr;
  // Filled at each iteration.
  Eigen::Vector3d satPos{0, 0, 0};  // ECEF at reception frame (Sagnac applied if enabled)
  double dtSv = 0.0;                // [s]
  double rho = 0.0;
  AzEl azel;
  double ion = 0.0, trop = 0.0, sigma = 1.0;
  bool aboveMask = true;
};

/// Standard deviation of the pseudorange. RtklibLike reproduces the variance terms of RTKLIB pntpos.c:
///   code/phase error ratio model 0.09 (1 + 1/sin el), code bias 0.3^2, (0.5 * iono)^2,
///   Saastamoinen model error (0.3 / (sin el + 0.1))^2.
double sigmaOf(Weighting w, double el, double ion) {
  if (w == Weighting::Equal) return 1.0;
  const double s = std::max(std::sin(el), 0.05);  // guards a satellite exactly at the horizon (mask 0)
  const double var = 0.09 * (1.0 + 1.0 / s) + 0.09 + (0.5 * ion) * (0.5 * ion) + std::pow(0.3 / (s + 0.1), 2);
  return std::sqrt(var);
}

/// Satellite position (rotated into the reception-epoch frame), satellite clock for one pseudorange.
/// The time tag minus P/c is the satellite-clock time of transmission; subtracting dt_sv gives GPS time.
/// The receiver clock bias is contained in P and cancels, so it is not needed here.
void satelliteState(Candidate& c, const GpsTime& tag, const Eigen::Vector3d& rcv, bool sagnac) {
  const GpsTime tSv = addSeconds(tag, -c.pseudorange / kSpeedOfLight);
  double dts = satelliteClockOffsetL1(*c.eph, tSv.sow);
  GpsTime tTx = addSeconds(tSv, -dts);
  dts = satelliteClockOffsetL1(*c.eph, tTx.sow);  // evaluate the clock at the transmission time itself
  tTx = addSeconds(tSv, -dts);
  c.dtSv = dts;
  Eigen::Vector3d pos = satellitePositionEcef(*c.eph, tTx.sow);
  if (sagnac) {
    const double tau = (pos - rcv).norm() / kSpeedOfLight;
    pos = sagnacRotate(pos, tau);
  }
  c.satPos = pos;
}


}  // namespace

EpochSolution solveEpoch(const ObsEpoch& epoch, const NavFile& nav, const Eigen::Vector3d& x0,
                         const SolverOptions& opt) {
  EpochSolution out;
  out.time = epoch.time;

  // Candidates: observations with a usable ephemeris. The ephemeris is chosen at the reception epoch;
  // the difference to the transmission time (~0.08 s) is irrelevant for the choice.
  std::vector<Candidate> cands;
  int noEph = 0;
  for (const SatObs& s : epoch.sats) {
    const GpsEphemeris* eph = selectEphemeris(nav.ephemerides, s.prn, epoch.time, opt.maxEphemerisAge);
    if (!eph) {
      ++noEph;
      continue;
    }
    Candidate c;
    c.prn = s.prn;
    c.pseudorange = s.c1c;
    c.eph = eph;
    cands.push_back(c);
  }
  if (cands.size() < 4) {
    out.reason = "fewer than 4 satellites with an ephemeris (" + std::to_string(cands.size()) + ", " +
                 std::to_string(noEph) + " without ephemeris)";
    return out;
  }

  Eigen::Vector3d pos = x0;
  double clk = 0.0;  // c * dt_r [m]
  std::vector<bool> use(cands.size(), true);
  const double mask = opt.elevationMaskDeg * kDeg2Rad;

  for (int revision = 0; revision <= opt.maxSetRevisions; ++revision) {
    // ---- one Gauss-Newton pass on the current satellite set ----
    int passIter = 0;
    bool converged = false;
    Eigen::Vector4d dx = Eigen::Vector4d::Zero();
    for (; passIter < opt.maxIterations; ++passIter) {
      const Geodetic llh = ecefToGeodetic(pos);
      const bool nearEarth = pos.norm() > 6.2e6 && llh.h > -1e5 && llh.h < 1e5;

      // Satellite geometry at the current iterate. Once the iterate is near the Earth, satellites below the
      // mask are left out of this iteration: the Saastamoinen mapping 1/sin(el) explodes close to the
      // horizon and would otherwise make the iteration oscillate.
      std::vector<int> idx;
      for (std::size_t i = 0; i < cands.size(); ++i) {
        if (!use[i]) continue;
        Candidate& c = cands[i];
        satelliteState(c, epoch.time, pos, opt.useSagnac);
        c.azel = nearEarth ? lineOfSightAzEl(c.satPos - pos, llh) : AzEl{0.0, kPi / 2};
        if (nearEarth && c.azel.el < mask) continue;
        idx.push_back(static_cast<int>(i));
      }
      const int n = static_cast<int>(idx.size());
      if (n < 4) {
        out.reason = "fewer than 4 satellites above the " + std::to_string(opt.elevationMaskDeg) +
                     " deg elevation mask (" + std::to_string(n) + ")";
        out.iterations += passIter;
        return out;
      }

      Eigen::MatrixXd G(n, 4);
      Eigen::VectorXd v(n), w(n);
      for (int r = 0; r < n; ++r) {
        Candidate& c = cands[static_cast<std::size_t>(idx[static_cast<std::size_t>(r)])];
        const Eigen::Vector3d d = c.satPos - pos;
        c.rho = d.norm();
        c.ion = c.trop = 0.0;
        if (nearEarth) {
          if (opt.useKlobuchar && nav.klobuchar.valid)
            c.ion = klobucharDelay(nav.klobuchar, llh.lat, llh.lon, c.azel.az, c.azel.el, epoch.time.sow);
          if (opt.useTroposphere) c.trop = saastamoinenDelay(llh.lat, llh.h, c.azel.el, opt.relHumidity);
        }
        c.sigma = sigmaOf(opt.weighting, c.azel.el, c.ion);
        // Corrected pseudorange minus modelled range: P + c dt_sv - I - T - rho - c dt_r.
        v(r) = c.pseudorange + kSpeedOfLight * c.dtSv - c.ion - c.trop - c.rho - clk;
        const Eigen::Vector3d e = d / c.rho;
        G(r, 0) = -e.x();
        G(r, 1) = -e.y();
        G(r, 2) = -e.z();
        G(r, 3) = 1.0;
        w(r) = 1.0 / (c.sigma * c.sigma);
      }
      // Weighted normal equations (G^T W G) dx = G^T W v.
      const Eigen::Matrix4d N = G.transpose() * w.asDiagonal() * G;
      Eigen::FullPivLU<Eigen::Matrix4d> lu(N);
      if (!lu.isInvertible()) {
        out.reason = "singular geometry";
        out.iterations += passIter;
        return out;
      }
      dx = lu.solve(G.transpose() * w.asDiagonal() * v);
      pos += dx.head<3>();
      clk += dx(3);
      if (dx.head<3>().norm() < opt.convergence && std::abs(dx(3)) < opt.convergence) {
        converged = true;
        ++passIter;
        break;
      }
    }
    out.iterations += passIter;
    out.maxPassIterations = std::max(out.maxPassIterations, passIter);
    if (!converged) {
      out.reason = "no convergence in " + std::to_string(opt.maxIterations) + " iterations";
      return out;
    }

    // ---- elevation mask at the converged position ----
    const Geodetic llh = ecefToGeodetic(pos);
    bool changed = false;
    int remaining = 0;
    for (std::size_t i = 0; i < cands.size(); ++i) {
      if (!use[i]) continue;
      Candidate& c = cands[i];
      satelliteState(c, epoch.time, pos, opt.useSagnac);
      c.azel = lineOfSightAzEl(c.satPos - pos, llh);
      if (c.azel.el < mask) {
        use[i] = false;
        changed = true;
      } else {
        ++remaining;
      }
    }
    if (remaining < 4) {
      out.reason = "fewer than 4 satellites above the " + std::to_string(opt.elevationMaskDeg) +
                   " deg elevation mask (" + std::to_string(remaining) + ")";
      return out;
    }
    if (!changed) break;
    if (revision == opt.maxSetRevisions) {
      out.reason = "satellite set did not settle";
      return out;
    }
  }

  // ---- final quantities at the converged position, with the converged satellite set ----
  const Geodetic llh = ecefToGeodetic(pos);
  std::vector<AzEl> azels;
  double sumSq = 0.0;
  for (std::size_t i = 0; i < cands.size(); ++i) {
    if (!use[i]) continue;
    Candidate& c = cands[i];
    satelliteState(c, epoch.time, pos, opt.useSagnac);
    const Eigen::Vector3d d = c.satPos - pos;
    c.rho = d.norm();
    c.azel = lineOfSightAzEl(d, llh);
    c.ion = (opt.useKlobuchar && nav.klobuchar.valid)
                ? klobucharDelay(nav.klobuchar, llh.lat, llh.lon, c.azel.az, c.azel.el, epoch.time.sow)
                : 0.0;
    c.trop = opt.useTroposphere ? saastamoinenDelay(llh.lat, llh.h, c.azel.el, opt.relHumidity) : 0.0;
    c.sigma = sigmaOf(opt.weighting, c.azel.el, c.ion);
    SatInfo si;
    si.prn = c.prn;
    si.azel = c.azel;
    si.residual = c.pseudorange + kSpeedOfLight * c.dtSv - c.ion - c.trop - c.rho - clk;
    si.sigma = c.sigma;
    si.ionoDelay = c.ion;
    si.tropoDelay = c.trop;
    si.satClock = c.dtSv;
    sumSq += si.residual * si.residual;
    out.sats.push_back(si);
    azels.push_back(c.azel);
  }
  out.ok = true;
  out.position = pos;
  out.llh = llh;
  out.clockBias = clk;
  out.numSats = static_cast<int>(out.sats.size());
  out.dop = computeDops(azels);
  out.residualRms = std::sqrt(sumSq / out.numSats);
  return out;
}

}  // namespace gnss
