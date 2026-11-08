#pragma once

#include <vector>

#include <Eigen/Core>

#include "orbit/orbit.hpp"

namespace gnss {

/// Batch version of satellitePositionEcef: position of ephemeris `eph[i]` at GPS time-of-week `t[i]`
/// for all i, computed four satellites at a time with portable SIMD (GCC/Clang vector extensions).
/// Agrees with the scalar reference to well below 1 micrometre (tests/unit/test_orbit_simd.cpp).
/// Satellites with eccentricity >= 0.1 (outside the validity of the fixed Kepler iteration) are
/// computed by the scalar code. Throws std::invalid_argument if the two vectors differ in size.
/// Design and limits: docs/en/adr/0008-simd-orbit-batch.md.
std::vector<Eigen::Vector3d> satellitePositionsEcef(const std::vector<GpsEphemeris>& eph,
                                                    const std::vector<double>& t);

}  // namespace gnss
