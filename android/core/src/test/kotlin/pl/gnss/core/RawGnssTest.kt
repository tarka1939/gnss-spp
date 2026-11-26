package pl.gnss.core

import kotlin.math.abs
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** T6: raw measurement -> pseudorange on synthetic numbers where the true range is known. */
class RawGnssTest {
    private val npw = 604800_000_000_000L
    private val goodState = MeasState.CODE_LOCK or MeasState.TOW_DECODED

    /**
     * Receiver epoch T = (week, towNs); measurement taken [offNs] after T; the range at the measurement time is
     * travelNs * c (whole ns so that ReceivedSvTimeNanos is exact). Returns clock and the measurement.
     */
    private fun scenario(week: Long, towNs: Long, offNs: Double, travelNs: Long, rate: Double, state: Int = goodState, freq: Double? = RawGnss.L1_HZ, constellation: Int = Constellation.GPS): Pair<RawClock, RawMeasurement> {
        val hw = 123_456_789_012_345L
        val gpsNs = week * npw + towNs
        val bias = 0.3
        val clock = RawClock(timeNanos = hw, fullBiasNanos = hw - gpsNs, biasNanos = bias)
        // measurement time in GPS time = T + off, with T = gpsNs - bias; tTx = that - travel (mod week)
        val txExact = (towNs.toDouble() - bias + offNs) - travelNs
        val rx = Math.floorMod(Math.round(txExact), npw)
        val m = RawMeasurement(constellation, 7, offNs, rx, state, 40.0, rate, freq, 1000.0, AdrState.VALID)
        return clock to m
    }

    private fun truth(travelNs: Long, offNs: Double, rate: Double) = travelNs * 1e-9 * SPEED_OF_LIGHT - rate * offNs * 1e-9

    @Test
    fun knownRange() {
        val travel = 75_123_457L
        val (clk, m) = scenario(2440, 345_600_000_000_000L, 0.0, travel, -500.0)
        val r = RawGnss.toObsEpoch(clk, listOf(m))
        val e = assertNotNull(r.epoch)
        assertEquals(1, e.sats.size)
        // tx time rounded to whole ns: 0.3 ns of bias is not representable, so allow 0.3 m * 1.0 ns rounding
        assertTrue(abs(e.sats[0].c1c - truth(travel, 0.0, -500.0)) < 0.31, "got ${e.sats[0].c1c}")
        assertEquals(2440, e.time.week)
        assertTrue(abs(e.time.sow - (345600.0 - 0.3e-9)) < 1e-9)
    }

    @Test
    fun exactToOneMillimetreWithOffsetAndRate() {
        // choose bias 0 so that every quantity is a whole ns
        val travel = 80_000_000L
        val off = 1500.0
        val rate = -500.0
        val hw = 5_000_000_000L
        val gpsNs = 2440L * npw + 100_000_000_000L
        val clock = RawClock(hw, hw - gpsNs, 0.0)
        val rx = 100_000_000_000L + 1500L - travel
        val m = RawMeasurement(Constellation.GPS, 3, off, rx, goodState, 38.0, rate, RawGnss.L1_HZ, 12.0, AdrState.VALID)
        val e = assertNotNull(RawGnss.toObsEpoch(clock, listOf(m)).epoch)
        assertTrue(abs(e.sats[0].c1c - truth(travel, off, rate)) < 1e-3, "got ${e.sats[0].c1c}")
        val lambda = SPEED_OF_LIGHT / RawGnss.L1_HZ
        assertTrue(abs(e.sats[0].d1c!! - 500.0 / lambda) < 1e-9)
        assertTrue(abs(e.sats[0].l1c!! - 12.0 / lambda) < 1e-9)
        assertEquals(38.0, e.sats[0].s1c)
    }

    @Test
    fun weekRollover() {
        // epoch 30 ms after the week boundary, the satellite transmitted 45 ms before it (previous week)
        val travel = 75_000_000L
        val hw = 9_000_000_000L
        val gpsNs = 2441L * npw + 30_000_000L
        val clock = RawClock(hw, hw - gpsNs, 0.0)
        val rx = npw - 45_000_000L
        val m = RawMeasurement(Constellation.GPS, 9, 0.0, rx, goodState, 40.0, 0.0, RawGnss.L1_HZ)
        val e = assertNotNull(RawGnss.toObsEpoch(clock, listOf(m)).epoch)
        assertEquals(2441, e.time.week)
        assertTrue(abs(e.sats[0].c1c - travel * 1e-9 * SPEED_OF_LIGHT) < 1e-3)
    }

    @Test
    fun rejections() {
        val travel = 75_000_000L
        val base = scenario(2440, 1_000_000_000_000L, 0.0, travel, 0.0)
        val noTow = scenario(2440, 1_000_000_000_000L, 0.0, travel, 0.0, state = MeasState.CODE_LOCK).second
        val l5 = scenario(2440, 1_000_000_000_000L, 0.0, travel, 0.0, freq = 1176.45e6).second
        val glo = scenario(2440, 1_000_000_000_000L, 0.0, travel, 0.0, constellation = 3).second
        val r = RawGnss.toObsEpoch(base.first, listOf(base.second, noTow, l5, glo))
        assertEquals(1, r.accepted)
        assertEquals(1, r.rejected["state"])
        assertEquals(1, r.rejected["not L1/E1"])
        assertEquals(1, r.rejected["constellation"])
        assertNull(RawGnss.toObsEpoch(RawClock(1, null), listOf(base.second)).epoch)
        // an implausible travel time (e.g. TOW from a different second) is rejected
        val bad = base.second.copy(receivedSvTimeNanos = base.second.receivedSvTimeNanos - 700_000_000L)
        assertNull(RawGnss.toObsEpoch(base.first, listOf(bad)).epoch)
    }

    @Test
    fun galileoNeedsE1CodeLockAndTow() {
        val travel = 78_000_000L
        val ok = scenario(2440, 2_000_000_000_000L, 0.0, travel, 0.0, state = MeasState.GAL_E1BC_CODE_LOCK or MeasState.TOW_KNOWN, constellation = Constellation.GALILEO)
        val bad = scenario(2440, 2_000_000_000_000L, 0.0, travel, 0.0, state = MeasState.CODE_LOCK or MeasState.TOW_KNOWN, constellation = Constellation.GALILEO).second
        val r = RawGnss.toObsEpoch(ok.first, listOf(ok.second, bad))
        assertEquals(1, r.accepted)
        assertEquals(GnssSystem.GALILEO, r.epoch!!.sats[0].sys)
    }
}
