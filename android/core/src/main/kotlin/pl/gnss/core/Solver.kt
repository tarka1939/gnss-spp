package pl.gnss.core

import kotlin.math.abs
import kotlin.math.max
import kotlin.math.pow
import kotlin.math.sin
import kotlin.math.sqrt

/** One pseudorange (L1 C/A or Galileo E1) of one satellite at one epoch. */
data class SatObs(
    val sys: GnssSystem,
    val prn: Int,
    val c1c: Double,                 // pseudorange [m]
    val d1c: Double? = null,         // Doppler [Hz]
    val s1c: Double? = null,         // C/N0 [dB-Hz]
    val l1c: Double? = null,         // carrier phase [cycles]
)

data class ObsEpoch(val time: GpsTime, val sats: List<SatObs>)

/** Navigation data: broadcast ephemerides plus optional Klobuchar coefficients. */
class NavData(val ephemerides: List<Ephemeris>, val klobuchar: Klobuchar? = null)

enum class Weighting { EQUAL, RTKLIB_LIKE }

data class SolverOptions(
    val elevationMaskDeg: Double = 10.0,
    val useKlobuchar: Boolean = true,
    val useTroposphere: Boolean = true,
    val useSagnac: Boolean = true,
    val weighting: Weighting = Weighting.RTKLIB_LIKE,
    val relHumidity: Double = 0.7,
    val maxIterations: Int = 10,
    val convergence: Double = 1e-4,
    val maxSetRevisions: Int = 5,
    val maxEphemerisAge: Double = 7200.0,
)

data class SatInfo(
    val sys: GnssSystem, val prn: Int, val position: Vec3, val azel: AzEl,
    val residual: Double, val sigma: Double, val ionoDelay: Double, val tropoDelay: Double, val satClock: Double,
)

data class EpochSolution(
    val ok: Boolean,
    val reason: String = "",
    val time: GpsTime,
    val position: Vec3 = Vec3.ZERO,
    val llh: Geodetic = Geodetic(0.0, 0.0, 0.0),
    val clockBias: Double = 0.0, // c * receiver clock offset [m]
    val numSats: Int = 0, val numGps: Int = 0, val numGalileo: Int = 0,
    val isbGalileo: Double = 0.0,
    val iterations: Int = 0,
    val dop: Dops = Dops(),
    val residualRms: Double = 0.0,
    val sats: List<SatInfo> = emptyList(),
)

private class Candidate(val obs: SatObs, val eph: Ephemeris) {
    var satPos = Vec3.ZERO
    var dtSv = 0.0
    var rho = 0.0
    var azel = AzEl(0.0, 0.0)
    var ion = 0.0
    var trop = 0.0
    var sigma = 1.0
}

private fun sigmaOf(w: Weighting, el: Double, ion: Double): Double {
    if (w == Weighting.EQUAL) return 1.0
    val s = max(sin(el), 0.05)
    val v = 0.09 * (1.0 + 1.0 / s) + 0.09 + (0.5 * ion).pow(2) + (0.3 / (s + 0.1)).pow(2)
    return sqrt(v)
}

/** Satellite position (in the reception-epoch frame) and clock; tSv = tag - P/c, clock evaluated at tTx. */
private fun satelliteState(c: Candidate, tag: GpsTime, rcv: Vec3, sagnac: Boolean) {
    val tSv = tag.plusSeconds(-c.obs.c1c / SPEED_OF_LIGHT)
    var dts = satelliteClockOffsetL1(c.eph, tSv.sow)
    var tTx = tSv.plusSeconds(-dts)
    dts = satelliteClockOffsetL1(c.eph, tTx.sow)
    tTx = tSv.plusSeconds(-dts)
    c.dtSv = dts
    var pos = satellitePositionEcef(c.eph, tTx.sow)
    if (sagnac) pos = sagnacRotate(pos, (pos - rcv).norm() / SPEED_OF_LIGHT)
    c.satPos = pos
}

private fun fail(time: GpsTime, reason: String, its: Int = 0) = EpochSolution(false, reason, time, iterations = its)

/** Weighted Gauss-Newton single-point solution, a port of the C++ `solveEpoch` (same steps and thresholds). */
fun solveEpoch(epoch: ObsEpoch, nav: NavData, x0: Vec3 = Vec3.ZERO, opt: SolverOptions = SolverOptions()): EpochSolution {
    val cands = ArrayList<Candidate>()
    var noEph = 0
    for (s in epoch.sats) {
        val eph = selectEphemeris(nav.ephemerides, s.sys, s.prn, epoch.time, opt.maxEphemerisAge)
        if (eph == null) noEph++ else cands.add(Candidate(s, eph))
    }
    if (cands.size < 4) return fail(epoch.time, "fewer than 4 satellites with an ephemeris (${cands.size}, $noEph without)")

    var pos = x0
    var clk = 0.0
    var isb = 0.0
    var galUsed = false
    var totalIts = 0
    val use = BooleanArray(cands.size) { true }
    val mask = Math.toRadians(opt.elevationMaskDeg)
    val klob = nav.klobuchar

    for (revision in 0..opt.maxSetRevisions) {
        var passIter = 0
        var converged = false
        while (passIter < opt.maxIterations) {
            val llh = ecefToGeodetic(pos)
            val nearEarth = pos.norm() > 6.2e6 && llh.h > -1e5 && llh.h < 1e5
            var idx = ArrayList<Int>()
            for (i in cands.indices) {
                if (!use[i]) continue
                val c = cands[i]
                satelliteState(c, epoch.time, pos, opt.useSagnac)
                c.azel = if (nearEarth) lineOfSightAzEl(c.satPos - pos, llh) else AzEl(0.0, Math.PI / 2)
                if (nearEarth && c.azel.el < mask) continue
                idx.add(i)
            }
            val nGal = idx.count { cands[it].obs.sys == GnssSystem.GALILEO }
            galUsed = nGal >= 2 && idx.size >= 5
            if (!galUsed && nGal > 0) idx = ArrayList(idx.filter { cands[it].obs.sys != GnssSystem.GALILEO })
            val n = idx.size
            val m = if (galUsed) 5 else 4
            if (n < 4) {
                return fail(epoch.time, "fewer than 4 satellites above the ${opt.elevationMaskDeg} deg mask ($n)", totalIts + passIter)
            }
            val g = Array(n) { DoubleArray(m) }
            val v = DoubleArray(n)
            val w = DoubleArray(n)
            for (r in 0 until n) {
                val c = cands[idx[r]]
                val d = c.satPos - pos
                c.rho = d.norm()
                c.ion = 0.0
                c.trop = 0.0
                if (nearEarth) {
                    if (opt.useKlobuchar && klob != null) {
                        c.ion = klobucharDelay(klob, llh.lat, llh.lon, c.azel.az, c.azel.el, epoch.time.sow)
                    }
                    if (opt.useTroposphere) c.trop = saastamoinenDelay(llh.lat, llh.h, c.azel.el, opt.relHumidity)
                }
                c.sigma = sigmaOf(opt.weighting, c.azel.el, c.ion)
                val gal = galUsed && c.obs.sys == GnssSystem.GALILEO
                v[r] = c.obs.c1c + SPEED_OF_LIGHT * c.dtSv - c.ion - c.trop - c.rho - clk - (if (gal) isb else 0.0)
                val e = d / c.rho
                g[r][0] = -e.x; g[r][1] = -e.y; g[r][2] = -e.z; g[r][3] = 1.0
                if (gal) g[r][4] = 1.0
                w[r] = 1.0 / (c.sigma * c.sigma)
            }
            val nm = Array(m) { DoubleArray(m) }
            val rhs = DoubleArray(m)
            for (r in 0 until n) for (i in 0 until m) {
                rhs[i] += g[r][i] * w[r] * v[r]
                for (j in 0 until m) nm[i][j] += g[r][i] * w[r] * g[r][j]
            }
            val dx = Linear.solve(nm, rhs) ?: return fail(epoch.time, "singular geometry", totalIts + passIter)
            pos = Vec3(pos.x + dx[0], pos.y + dx[1], pos.z + dx[2])
            clk += dx[3]
            if (galUsed) isb += dx[4]
            passIter++
            if (Vec3(dx[0], dx[1], dx[2]).norm() < opt.convergence && abs(dx[3]) < opt.convergence &&
                (!galUsed || abs(dx[4]) < opt.convergence)
            ) {
                converged = true
                break
            }
        }
        totalIts += passIter
        if (!converged) return fail(epoch.time, "no convergence in ${opt.maxIterations} iterations", totalIts)

        val llh = ecefToGeodetic(pos)
        var changed = false
        var remaining = 0
        for (i in cands.indices) {
            if (!use[i]) continue
            val c = cands[i]
            satelliteState(c, epoch.time, pos, opt.useSagnac)
            c.azel = lineOfSightAzEl(c.satPos - pos, llh)
            if (c.azel.el < mask) {
                use[i] = false; changed = true
            } else remaining++
        }
        if (remaining < 4) return fail(epoch.time, "fewer than 4 satellites above the ${opt.elevationMaskDeg} deg mask ($remaining)", totalIts)
        if (!changed) break
        if (revision == opt.maxSetRevisions) return fail(epoch.time, "satellite set did not settle", totalIts)
    }

    val llh = ecefToGeodetic(pos)
    val sats = ArrayList<SatInfo>()
    val azels = ArrayList<AzEl>()
    var sumSq = 0.0
    for (i in cands.indices) {
        if (!use[i]) continue
        val c = cands[i]
        if (!galUsed && c.obs.sys == GnssSystem.GALILEO) continue
        satelliteState(c, epoch.time, pos, opt.useSagnac)
        val d = c.satPos - pos
        c.rho = d.norm()
        c.azel = lineOfSightAzEl(d, llh)
        c.ion = if (opt.useKlobuchar && klob != null) {
            klobucharDelay(klob, llh.lat, llh.lon, c.azel.az, c.azel.el, epoch.time.sow)
        } else 0.0
        c.trop = if (opt.useTroposphere) saastamoinenDelay(llh.lat, llh.h, c.azel.el, opt.relHumidity) else 0.0
        c.sigma = sigmaOf(opt.weighting, c.azel.el, c.ion)
        val res = c.obs.c1c + SPEED_OF_LIGHT * c.dtSv - c.ion - c.trop - c.rho - clk -
            (if (c.obs.sys == GnssSystem.GALILEO) isb else 0.0)
        sumSq += res * res
        sats.add(SatInfo(c.obs.sys, c.obs.prn, c.satPos, c.azel, res, c.sigma, c.ion, c.trop, c.dtSv))
        azels.add(c.azel)
    }
    val nGps = sats.count { it.sys == GnssSystem.GPS }
    return EpochSolution(
        ok = true, time = epoch.time, position = pos, llh = llh, clockBias = clk,
        numSats = sats.size, numGps = nGps, numGalileo = sats.size - nGps,
        isbGalileo = if (galUsed) isb else 0.0, iterations = totalIts,
        dop = computeDops(azels), residualRms = sqrt(sumSq / sats.size), sats = sats,
    )
}
