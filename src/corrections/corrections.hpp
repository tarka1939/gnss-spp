#pragma once

#include <Eigen/Core>

#include "rinex/rinex.hpp"

namespace gnss {

/// Klobuchar single-frequency ionospheric delay on L1 [m] (IS-GPS-200 20.3.3.5.2.5).
/// `lat`, `lon`: receiver geodetic position [rad]; `az`, `el`: satellite azimuth/elevation [rad];
/// `sowGps`: GPS time of week of the signal reception [s]. Coefficients from the nav header (GPSA/GPSB).
double klobucharDelay(const KlobucharParams& p, double lat, double lon, double az, double el, double sowGps);

/// Saastamoinen tropospheric slant delay [m] on a standard atmosphere (same formulation as RTKLIB:
/// p = 1013.25 (1 - 2.2557e-5 h)^5.2568, T = 15 - 6.5e-3 h + 273.16, Magnus water vapour pressure scaled by
/// relative humidity, mapping 1/cos(z)). `lat` [rad], `h` ellipsoidal height [m], `el` [rad].
/// Returns 0 for a satellite at or below the horizon or a receiver outside -100 .. 10000 m.
double saastamoinenDelay(double lat, double h, double el, double relHumidity = 0.7);

/// Sagnac correction: rotate the satellite position, given in the ECEF frame at the transmission
/// epoch, into the ECEF frame at the reception epoch (the Earth turns by Omega_e * tau meanwhile).
Eigen::Vector3d sagnacRotate(const Eigen::Vector3d& satEcef, double travelTime);

}  // namespace gnss
