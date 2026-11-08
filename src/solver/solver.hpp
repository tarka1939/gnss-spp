#pragma once

#include <string>
#include <vector>

#include <Eigen/Core>

#include "common/time.hpp"
#include "geo/geo.hpp"
#include "rinex/rinex.hpp"

namespace gnss {

/// Observation weighting. See ADR-0005.
enum class Weighting {
  Equal,       // all pseudoranges have the same variance
  RtklibLike,  // elevation-dependent variance, same terms as RTKLIB's single-point positioning
};

struct SolverOptions {
  double elevationMaskDeg = 10.0;
  bool useKlobuchar = true;
  bool useTroposphere = true;
  bool useSagnac = true;
  Weighting weighting = Weighting::RtklibLike;
  double relHumidity = 0.7;      // Saastamoinen
  int maxIterations = 10;        // Gauss-Newton iterations per satellite set
  double convergence = 1e-4;     // [m] stop when the position update is smaller than this
  int maxSetRevisions = 5;       // how often the satellite set may change after applying the mask
  double maxEphemerisAge = 7200.0;  // [s] passed to selectEphemeris
};

/// Per-satellite quantities of a solved epoch.
struct SatInfo {
  int prn = 0;
  System sys = System::Gps;
  Eigen::Vector3d position{0, 0, 0};  // [m] ECEF, rotated into the reception-epoch frame (Sagnac if enabled)
  AzEl azel;               // at the solution
  double residual = 0.0;   // [m] pseudorange residual after the last iteration
  double sigma = 0.0;      // [m] a-priori standard deviation used for the weight
  double ionoDelay = 0.0;  // [m]
  double tropoDelay = 0.0; // [m]
  double satClock = 0.0;   // [s] dt_sv incl. relativistic term and TGD
};

struct EpochSolution {
  bool ok = false;
  std::string reason;      // if !ok: why the epoch has no solution
  GpsTime time;
  Eigen::Vector3d position{0, 0, 0};  // ECEF [m]
  Geodetic llh;
  double clockBias = 0.0;  // c * receiver clock offset [m]
  int numSats = 0;         // satellites used
  int numGps = 0, numGalileo = 0;
  double isbGalileo = 0.0; // [m] Galileo-minus-GPS inter-system bias (0 if Galileo was not used)
  int iterations = 0;      // total Gauss-Newton iterations over all satellite-set revisions
  int maxPassIterations = 0;  // the largest number of iterations of one Gauss-Newton pass
  Dops dop;
  double residualRms = 0.0;   // [m] unweighted RMS of the final residuals
  std::vector<SatInfo> sats;  // satellites used, in observation order
};

/// Solve one epoch by iterative weighted least squares for (x, y, z, c dt_r) from C1C pseudoranges.
/// `x0` is the start point (ECEF); (0,0,0) is allowed. Atmospheric models are evaluated only once the
/// iterate is within 100 km of the Earth's surface (they are meaningless at the Earth's centre), and
/// the elevation mask is applied around the converged position; the satellite set is then re-solved.
EpochSolution solveEpoch(const ObsEpoch& epoch, const NavFile& nav, const Eigen::Vector3d& x0,
                         const SolverOptions& opt = {});

}  // namespace gnss
