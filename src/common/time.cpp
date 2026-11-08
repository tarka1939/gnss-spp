#include "common/time.hpp"

#include <cmath>

namespace gnss {

namespace {

// Days since 1970-01-01 for a proleptic Gregorian date (Howard Hinnant's days_from_civil).
long daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  const long era = (y >= 0 ? y : y - 399) / 400;
  const long yoe = y - era * 400;
  const long doy = (153L * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

}  // namespace

GpsTime gpsTimeFromCalendar(int year, int month, int day, int hour, int minute, double second) {
  constexpr long kGpsEpochDays = 3657;  // 1980-01-06 relative to 1970-01-01
  const long days = daysFromCivil(year, month, day) - kGpsEpochDays;
  const long week = static_cast<long>(std::floor(static_cast<double>(days) / 7.0));
  const long dow = days - week * 7;
  GpsTime t;
  t.week = static_cast<int>(week);
  t.sow = static_cast<double>(dow) * 86400.0 + hour * 3600.0 + minute * 60.0 + second;
  return t;
}

double operator-(const GpsTime& a, const GpsTime& b) noexcept {
  return static_cast<double>(a.week - b.week) * 604800.0 + (a.sow - b.sow);
}

GpsTime addSeconds(const GpsTime& t, double dt) noexcept {
  GpsTime r{t.week, t.sow + dt};
  const double weeks = std::floor(r.sow / 604800.0);
  r.week += static_cast<int>(weeks);
  r.sow -= weeks * 604800.0;
  return r;
}

}  // namespace gnss
