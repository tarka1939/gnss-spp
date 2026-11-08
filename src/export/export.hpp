#pragma once

#include <string>
#include <vector>

#include <Eigen/Core>

#include "solver/solver.hpp"

namespace gnss {

/// Serialise solved epochs for the 3D viewer (docs/en/specs/E4.md).
/// Format: {"receiver":[x,y,z],"epochs":[{"t":tow,"week":w,"pos":[x,y,z],"clk":m,"dop":[g,p,h,v],
///          "sats":[{"id":"G08","p":[x,y,z],"az":deg,"el":deg,"res":m}, ...]}, ...]}
/// Only solved epochs are exported; of those, every `stride`-th one is kept, starting with the first.
std::string exportSatellitesJson(const Eigen::Vector3d& receiver, const std::vector<EpochSolution>& solutions,
                                 int stride = 1);

}  // namespace gnss
