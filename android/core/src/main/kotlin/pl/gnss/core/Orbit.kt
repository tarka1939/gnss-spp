package pl.gnss.core

import kotlin.math.abs
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.sin
import kotlin.math.sqrt

const val MU_GPS = 3.986005e14          // [m^3/s^2] IS-GPS-200
const val MU_GALILEO = 3.986004418e14   // [m^3/s^2] Galileo OS SIS ICD
const val OMEGA_E_DOT = 7.2921151467e-5 // [rad/s]

enum class GnssSystem(val rinexLetter: Char) { GPS('G'), GALILEO('E') }

/** Broadcast ephemeris (GPS LNAV or Galileo I/NAV); field names follow the RINEX 3 nav record. */
data class Ephemeris(
    val sys: GnssSystem = GnssSystem.GPS,
    val prn: Int = 0,
    val week: Int = 0,
    val toe: Double = 0.0,
    val toc: GpsTime = GpsTime(0, 0.0),
    val af0: Double = 0.0, val af1: Double = 0.0, val af2: Double = 0.0,
    val tgd: Double = 0.0,   // GPS TGD / Galileo BGD(E1,E5a)
    val tgd2: Double = 0.0,  // Galileo BGD(E1,E5b)
    val dataSource: Int = 0,
    val health: Int = 0,
    val iode: Int = 0, val iodc: Int = 0,
    val ttx: Double = 0.0,
    val sqrtA: Double = 0.0, val e: Double = 0.0,
    val i0: Double = 0.0, val omega0: Double = 0.0, val omega: Double = 0.0, val m0: Double = 0.0,
    val deltaN: Double = 0.0, val omegaDot: Double = 0.0, val iDot: Double = 0.0,
    val cuc: Double = 0.0, val cus: Double = 0.0,
    val crc: Double = 0.0, val crs: Double = 0.0,
    val cic: Double = 0.0, val cis: Double = 0.0,
)

fun gravitationalParameter(sys: GnssSystem) = if (sys == GnssSystem.GALILEO) MU_GALILEO else MU_GPS

fun isHealthy(e: Ephemeris) = if (e.sys == GnssSystem.GALILEO) (e.health and 7) == 0 else e.health == 0

/** Wrap a time difference into [-302400, 302400] s. */
fun wrapWeek(dt: Double): Double {
    val half = SECONDS_PER_WEEK / 2.0
    var d = dt
    if (d > half) d -= SECONDS_PER_WEEK
    if (d < -half) d += SECONDS_PER_WEEK
    return d
}

fun solveKepler(mk: Double, e: Double): Double {
    var ek = mk
    repeat(30) {
        val dE = (mk - ek + e * sin(ek)) / (1.0 - e * cos(ek))
        ek += dE
        if (abs(dE) < 1e-12) return ek
    }
    throw IllegalStateException("Kepler equation did not converge")
}

fun eccentricAnomaly(eph: Ephemeris, t: Double): Double {
    val a = eph.sqrtA * eph.sqrtA
    val n0 = sqrt(gravitationalParameter(eph.sys) / (a * a * a))
    val tk = wrapWeek(t - eph.toe)
    val n = n0 + eph.deltaN
    return solveKepler(eph.m0 + n * tk, eph.e)
}

/** Healthy record of the system/PRN with `toe` closest to `t`, at most maxAge seconds away; null if none. */
fun selectEphemeris(all: List<Ephemeris>, sys: GnssSystem, prn: Int, t: GpsTime, maxAge: Double = 7200.0): Ephemeris? {
    var best: Ephemeris? = null
    var bestAge = maxAge
    for (e in all) {
        if (e.sys != sys || e.prn != prn || !isHealthy(e)) continue
        if (sys == GnssSystem.GALILEO && (e.dataSource and 1) == 0) continue
        val age = abs(t - GpsTime(e.week, e.toe))
        if (age <= bestAge) {
            best = e; bestAge = age
        }
    }
    return best
}

/** Satellite antenna phase centre in ECEF (WGS84) at GPS time-of-week t, IS-GPS-200 Table 20-IV. */
fun satellitePositionEcef(eph: Ephemeris, t: Double): Vec3 {
    val a = eph.sqrtA * eph.sqrtA
    val tk = wrapWeek(t - eph.toe)
    val ek = eccentricAnomaly(eph, t)
    val sinE = sin(ek)
    val cosE = cos(ek)
    val vk = atan2(sqrt(1.0 - eph.e * eph.e) * sinE, cosE - eph.e)
    val phik = vk + eph.omega
    val s2 = sin(2.0 * phik)
    val c2 = cos(2.0 * phik)
    val duk = eph.cus * s2 + eph.cuc * c2
    val drk = eph.crs * s2 + eph.crc * c2
    val dik = eph.cis * s2 + eph.cic * c2
    val uk = phik + duk
    val rk = a * (1.0 - eph.e * cosE) + drk
    val ik = eph.i0 + dik + eph.iDot * tk
    val xp = rk * cos(uk)
    val yp = rk * sin(uk)
    val omegak = eph.omega0 + (eph.omegaDot - OMEGA_E_DOT) * tk - OMEGA_E_DOT * eph.toe
    val cosO = cos(omegak)
    val sinO = sin(omegak)
    val cosI = cos(ik)
    val sinI = sin(ik)
    return Vec3(xp * cosO - yp * cosI * sinO, xp * sinO + yp * cosI * cosO, yp * sinI)
}

// ---- satellite clock ----
const val REL_F_GPS = -4.442807633e-10
const val REL_F_GALILEO = -4.442807309e-10

fun satelliteClockPolynomial(eph: Ephemeris, t: Double): Double {
    val dt = wrapWeek(t - eph.toc.sow)
    return eph.af0 + eph.af1 * dt + eph.af2 * dt * dt
}

fun relativisticCorrection(eph: Ephemeris, t: Double): Double {
    val f = if (eph.sys == GnssSystem.GALILEO) REL_F_GALILEO else REL_F_GPS
    return f * eph.e * eph.sqrtA * sin(eccentricAnomaly(eph, t))
}

/** dt_sv = polynomial + relativistic - TGD (single-frequency L1 C/A or Galileo E1 I/NAV); t_gps = t_sv - dt_sv. */
fun satelliteClockOffsetL1(eph: Ephemeris, t: Double): Double =
    satelliteClockPolynomial(eph, t) + relativisticCorrection(eph, t) -
        (if (eph.sys == GnssSystem.GALILEO) eph.tgd2 else eph.tgd)
