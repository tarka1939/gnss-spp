#pragma once

namespace gnss {

/// GPS time as (week, seconds of week). RINEX observation epochs are already in the GPS time scale
/// (no leap seconds), so a plain calendar -> GPS conversion is enough.
struct GpsTime {
  int week = 0;
  double sow = 0.0;
};

/// Convert a calendar date/time given in the GPS time scale to GPS week and seconds of week.
/// Epoch of GPS time: 1980-01-06 00:00:00.
GpsTime gpsTimeFromCalendar(int year, int month, int day, int hour, int minute, double second);

/// Difference a - b in seconds (accounts for different weeks).
double operator-(const GpsTime& a, const GpsTime& b) noexcept;

/// 	 shifted by dt seconds, with sow renormalised into [0, 604800).
GpsTime addSeconds(const GpsTime& t, double dt) noexcept;

}  // namespace gnss

