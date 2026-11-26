package pl.gnss.core

import java.io.File
import kotlin.math.abs
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

internal val testData = File(System.getProperty("gnss.testdata") ?: "../../tests/data")

/** T1: the Kotlin port reproduces the C++ solver on the 40-epoch BOR1 slice. */
class SppVsCppTest {
    private fun solveAll(): List<EpochSolution> {
        val obs = File(testData, "BOR100POL_2026288_first40ep_MO.rnx").reader().use { readObs(it) }
        val nav = File(testData, "BOR100POL_2026288_GN.rnx").reader().use { readNav(it) }
        val x0 = obs.approxPosition!!
        return obs.epochs.map { solveEpoch(it, nav, x0) }
    }

    @Test
    fun matchesCppReference() {
        val ref = File(testData, "BOR100POL_2026288_first40ep_cpp_ref.csv").readLines().drop(1).filter { it.isNotBlank() }
        val sol = solveAll()
        assertEquals(40, ref.size)
        assertEquals(ref.size, sol.size)
        var maxPos = 0.0
        var maxClk = 0.0
        for ((r, s) in ref.zip(sol)) {
            val f = r.split(',')
            assertTrue(s.ok, "epoch ${f[1]} not solved: ${s.reason}")
            assertEquals(f[9].toInt(), s.numSats, "nsat at tow ${f[1]}")
            val p = Vec3(f[2].toDouble(), f[3].toDouble(), f[4].toDouble())
            maxPos = maxOf(maxPos, (s.position - p).norm())
            maxClk = maxOf(maxClk, abs(s.clockBias - f[5].toDouble()))
        }
        println("T1 max position diff = $maxPos m, max clock diff = $maxClk m")
        assertTrue(maxPos <= 1e-3, "position diff $maxPos m")
        assertTrue(maxClk <= 1e-3, "clock diff $maxClk m")
    }
}
