package pl.gnss.core

import kotlin.math.abs
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.exp
import kotlin.math.floor
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.pow
import kotlin.math.sin
import kotlin.math.sqrt

const val WGS84_A = 6378137.0
const val WGS84_F = 1.0 / 298.257223563
const val WGS84_E2 = WGS84_F * (2.0 - WGS84_F)

data class Geodetic(val lat: Double, val lon: Double, val h: Double)
data class AzEl(val az: Double, val el: Double)
data class Dops(
    val gdop: Double = 0.0, val pdop: Double = 0.0, val hdop: Double = 0.0, val vdop: Double = 0.0,
    val valid: Boolean = false,
)

fun ecefToGeodetic(r: Vec3): Geodetic {
    val p = hypot(r.x, r.y)
    val lon = atan2(r.y, r.x)
    var lat = atan2(r.z, p * (1.0 - WGS84_E2))
    for (i in 0 until 20) {
        val s = sin(lat)
        val n = WGS84_A / sqrt(1.0 - WGS84_E2 * s * s)
        val next = atan2(r.z + WGS84_E2 * n * s, p)
        val done = abs(next - lat) < 1e-13
        lat = next
        if (done) break
    }
    val s = sin(lat)
    val n = WGS84_A / sqrt(1.0 - WGS84_E2 * s * s)
    val h = if (abs(lat) < Math.PI / 4) p / cos(lat) - n else r.z / s - n * (1.0 - WGS84_E2)
    return Geodetic(lat, lon, h)
}

fun geodeticToEcef(g: Geodetic): Vec3 {
    val s = sin(g.lat)
    val c = cos(g.lat)
    val n = WGS84_A / sqrt(1.0 - WGS84_E2 * s * s)
    return Vec3((n + g.h) * c * cos(g.lon), (n + g.h) * c * sin(g.lon), (n * (1.0 - WGS84_E2) + g.h) * s)
}

fun ecefToEnu(d: Vec3, o: Geodetic): Vec3 {
    val sl = sin(o.lat)
    val cl = cos(o.lat)
    val so = sin(o.lon)
    val co = cos(o.lon)
    return Vec3(
        -so * d.x + co * d.y,
        -sl * co * d.x - sl * so * d.y + cl * d.z,
        cl * co * d.x + cl * so * d.y + sl * d.z,
    )
}

fun lineOfSightAzEl(los: Vec3, origin: Geodetic): AzEl {
    val enu = ecefToEnu(los, origin)
    var az = atan2(enu.x, enu.y)
    if (az < 0.0) az += 2.0 * Math.PI
    return AzEl(az, atan2(enu.z, hypot(enu.x, enu.y)))
}

/** Q = (G^T G)^-1 with rows [cos el sin az, cos el cos az, sin el, 1]. */
fun computeDops(sats: List<AzEl>): Dops {
    if (sats.size < 4) return Dops()
    val gtg = Array(4) { DoubleArray(4) }
    for (s in sats) {
        val row = doubleArrayOf(cos(s.el) * sin(s.az), cos(s.el) * cos(s.az), sin(s.el), 1.0)
        for (i in 0 until 4) for (j in 0 until 4) gtg[i][j] += row[i] * row[j]
    }
    val q = Linear.invert(gtg) ?: return Dops()
    return Dops(
        sqrt(q[0][0] + q[1][1] + q[2][2] + q[3][3]), sqrt(q[0][0] + q[1][1] + q[2][2]),
        sqrt(q[0][0] + q[1][1]), sqrt(q[2][2]), true,
    )
}

// ---- corrections ----
class Klobuchar(val alpha: DoubleArray, val beta: DoubleArray)

/** Klobuchar L1 ionospheric delay [m] (IS-GPS-200 20.3.3.5.2.5). Angles in rad, sowGps in s. */
fun klobucharDelay(p: Klobuchar, lat: Double, lon: Double, az: Double, el: Double, sowGps: Double): Double {
    val pi = Math.PI
    val e = el / pi
    val phiU = lat / pi
    val lamU = lon / pi
    val psi = 0.0137 / (e + 0.11) - 0.022
    val phiI = (phiU + psi * cos(az)).coerceIn(-0.416, 0.416)
    val lamI = lamU + psi * sin(az) / cos(phiI * pi)
    val phiM = phiI + 0.064 * cos((lamI - 1.617) * pi)
    var t = 43200.0 * lamI + sowGps
    t -= floor(t / 86400.0) * 86400.0
    val f = 1.0 + 16.0 * (0.53 - e).pow(3.0)
    var amp = p.alpha[0] + phiM * (p.alpha[1] + phiM * (p.alpha[2] + phiM * p.alpha[3]))
    var per = p.beta[0] + phiM * (p.beta[1] + phiM * (p.beta[2] + phiM * p.beta[3]))
    if (amp < 0.0) amp = 0.0
    if (per < 72000.0) per = 72000.0
    val x = 2.0 * pi * (t - 50400.0) / per
    val delay = if (abs(x) < 1.57) 5e-9 + amp * (1.0 - x * x / 2.0 + x * x * x * x / 24.0) else 5e-9
    return SPEED_OF_LIGHT * f * delay
}

/** Saastamoinen slant delay [m], same formulation as RTKLIB (see the C++ documentation). */
fun saastamoinenDelay(lat: Double, h: Double, el: Double, relHumidity: Double = 0.7): Double {
    if (h < -100.0 || h > 1e4 || el <= 0.0) return 0.0
    val hgt = max(h, 0.0)
    val pres = 1013.25 * (1.0 - 2.2557e-5 * hgt).pow(5.2568)
    val temp = 15.0 - 6.5e-3 * hgt + 273.16
    val e = 6.108 * relHumidity * exp((17.15 * temp - 4684.0) / (temp - 38.45))
    val z = Math.PI / 2.0 - el
    val hydro = 0.0022768 * pres / (1.0 - 0.00266 * cos(2.0 * lat) - 0.00028 * hgt / 1e3) / cos(z)
    val wet = 0.002277 * (1255.0 / temp + 0.05) * e / cos(z)
    return hydro + wet
}

/** Rotate the satellite position from the ECEF frame at transmission into the frame at reception. */
fun sagnacRotate(s: Vec3, tau: Double): Vec3 {
    val th = OMEGA_E_DOT * tau
    val c = cos(th)
    val sn = sin(th)
    return Vec3(c * s.x + sn * s.y, -sn * s.x + c * s.y, s.z)
}
