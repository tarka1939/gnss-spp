package pl.gnss.core

import java.io.File
import java.io.StringReader
import kotlin.math.abs
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

/** T3 (observation writer -> reader) and T5 (navigation writer -> reader -> orbit). */
class RinexRoundTripTest {
    private val obs by lazy { File(testData, "BOR100POL_2026288_first40ep_MO.rnx").reader().use { readObs(it, galileo = true) } }
    private val nav by lazy { File(testData, "BOR100POL_2026288_GN.rnx").reader().use { readNav(it, galileo = true) } }

    @Test
    fun calendarRoundTrip() {
        val t = gpsTimeFromCalendar(2026, 10, 15, 23, 59, 30.0)
        assertEquals(2440, t.week)
        val c = calendarFromGpsTime(t)
        assertEquals(listOf(2026.0, 10.0, 15.0, 23.0, 59.0, 30.0), c.toList())
        assertEquals(0.0, gpsTimeFromCalendar(1980, 1, 6, 0, 0, 0.0).sow)
        assertEquals(0, gpsTimeFromCalendar(1980, 1, 6, 0, 0, 0.0).week)
    }

    @Test
    fun obsRoundTrip() {
        val text = RinexWriter.writeObs(obs.epochs, obs.approxPosition, "BOR1", obs.interval)
        val back = readObs(StringReader(text), galileo = true)
        assertEquals(obs.epochs.size, back.epochs.size)
        var maxT = 0.0
        var maxP = 0.0
        for ((a, b) in obs.epochs.zip(back.epochs)) {
            maxT = maxOf(maxT, abs(a.time - b.time))
            assertEquals(a.sats.size, b.sats.size)
            for ((x, y) in a.sats.zip(b.sats)) {
                assertEquals(x.sys, y.sys)
                assertEquals(x.prn, y.prn)
                maxP = maxOf(maxP, abs(x.c1c - y.c1c))
            }
        }
        println("T3 max time diff = $maxT s, max pseudorange diff = $maxP m")
        assertTrue(maxT <= 1e-7)
        assertTrue(maxP <= 1e-3)
    }

    @Test
    fun obsOptionalObservablesRoundTrip() {
        val t = gpsTimeFromCalendar(2026, 10, 15, 0, 0, 0.5)
        val e = ObsEpoch(
            t,
            listOf(
                SatObs(GnssSystem.GPS, 5, 22345678.123, -1234.567, 41.5, 117654321.123),
                SatObs(GnssSystem.GALILEO, 12, 24345678.987, 987.654, 35.0, null),
                SatObs(GnssSystem.GPS, 7, 21000000.5),
            ),
        )
        val back = readObs(StringReader(RinexWriter.writeObs(listOf(e))), galileo = true).epochs.single()
        assertEquals(e.sats, back.sats)
        assertTrue(abs(back.time - t) <= 1e-7)
    }

    @Test
    fun navRoundTripKeepsOrbitsAndClocks() {
        val text = RinexWriter.writeNav(nav)
        val back = readNav(StringReader(text), galileo = true)
        assertEquals(nav.ephemerides.size, back.ephemerides.size)
        var maxPos = 0.0
        var maxClk = 0.0
        for ((a, b) in nav.ephemerides.zip(back.ephemerides)) {
            assertEquals(a.sys, b.sys)
            assertEquals(a.prn, b.prn)
            for (dt in listOf(0.0, 1800.0, -1800.0)) {
                maxPos = maxOf(maxPos, (satellitePositionEcef(a, a.toe + dt) - satellitePositionEcef(b, b.toe + dt)).norm())
                maxClk = maxOf(maxClk, abs(satelliteClockOffsetL1(a, a.toe + dt) - satelliteClockOffsetL1(b, b.toe + dt)))
            }
        }
        println("T5 max orbit diff = $maxPos m, max clock diff = $maxClk s")
        assertTrue(maxPos <= 1e-6)
        assertTrue(maxClk <= 1e-12)
        val k = nav.klobuchar!!
        val kb = back.klobuchar!!
        for (i in 0 until 4) {
            assertTrue(abs(k.alpha[i] - kb.alpha[i]) <= abs(k.alpha[i]) * 1e-4 + 1e-20)
            assertTrue(abs(k.beta[i] - kb.beta[i]) <= abs(k.beta[i]) * 1e-4 + 1e-20)
        }
    }
}
