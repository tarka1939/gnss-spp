package pl.gnss.core

import kotlin.math.floor

const val SECONDS_PER_WEEK = 604800.0
const val SPEED_OF_LIGHT = 299792458.0 // [m/s]

/** GPS time as (week, seconds of week). RINEX epochs are already in the GPS time scale. */
data class GpsTime(val week: Int, val sow: Double) {
    /** Difference this - other in seconds (accounts for different weeks). */
    operator fun minus(o: GpsTime): Double = (week - o.week) * SECONDS_PER_WEEK + (sow - o.sow)

    /** Shifted by dt seconds, with sow renormalised into [0, 604800). */
    fun plusSeconds(dt: Double): GpsTime {
        val s = sow + dt
        val weeks = floor(s / SECONDS_PER_WEEK)
        return GpsTime(week + weeks.toInt(), s - weeks * SECONDS_PER_WEEK)
    }
}

// Days since 1970-01-01 for a proleptic Gregorian date (Howard Hinnant's days_from_civil).
private fun daysFromCivil(year: Int, month: Int, day: Int): Long {
    val y = (if (month <= 2) year - 1 else year).toLong()
    val era = (if (y >= 0) y else y - 399) / 400
    val yoe = y - era * 400
    val doy = (153L * (month + (if (month > 2) -3 else 9)) + 2) / 5 + day - 1
    val doe = yoe * 365 + yoe / 4 - yoe / 100 + doy
    return era * 146097 + doe - 719468
}

/** Calendar date/time in the GPS time scale to GPS week and seconds of week (epoch 1980-01-06). */
fun gpsTimeFromCalendar(year: Int, month: Int, day: Int, hour: Int, minute: Int, second: Double): GpsTime {
    val days = daysFromCivil(year, month, day) - 3657L // 1980-01-06 relative to 1970-01-01
    val week = floor(days / 7.0).toLong()
    val dow = days - week * 7
    return GpsTime(week.toInt(), dow * 86400.0 + hour * 3600.0 + minute * 60.0 + second)
}

/** Inverse of [gpsTimeFromCalendar]: doubleArrayOf(year, month, day, hour, minute, second). */
fun calendarFromGpsTime(t: GpsTime): DoubleArray {
    val dayOfWeek = floor(t.sow / 86400.0).toLong()
    val days = t.week * 7L + dayOfWeek + 3657L // days since 1970-01-01
    val secOfDay = t.sow - dayOfWeek * 86400.0
    // civil_from_days (Hinnant)
    val z = days + 719468
    val era = (if (z >= 0) z else z - 146096) / 146097
    val doe = z - era * 146097
    val yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365
    val doy = doe - (365 * yoe + yoe / 4 - yoe / 100)
    val mp = (5 * doy + 2) / 153
    val d = doy - (153 * mp + 2) / 5 + 1
    val m = mp + (if (mp < 10) 3 else -9)
    val y = yoe + era * 400 + (if (m <= 2) 1 else 0)
    val hour = (secOfDay / 3600.0).toInt()
    val minute = ((secOfDay - hour * 3600.0) / 60.0).toInt()
    val sec = secOfDay - hour * 3600.0 - minute * 60.0
    return doubleArrayOf(y.toDouble(), m.toDouble(), d.toDouble(), hour.toDouble(), minute.toDouble(), sec)
}
