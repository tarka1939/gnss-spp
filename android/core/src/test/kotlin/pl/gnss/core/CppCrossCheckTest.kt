package pl.gnss.core

import java.io.File
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

/**
 * T4: RINEX written by Kotlin is read and solved by the C++ gnss_spp; the positions must equal the C++
 * solution of the original file to <= 1 mm. Skipped when the C++ binary has not been built.
 */
class CppCrossCheckTest {
    @Test
    fun cppSolvesKotlinWrittenRinex() {
        val exe = System.getProperty("gnss.cppexe").orEmpty()
        if (exe.isEmpty()) {
            println("T4 skipped: C++ gnss_spp not built")
            return
        }
        val out = File(System.getProperty("gnss.outdir")).apply { mkdirs() }
        val obs = File(testData, "BOR100POL_2026288_first40ep_MO.rnx").reader().use { readObs(it) }
        val nav = File(testData, "BOR100POL_2026288_GN.rnx").reader().use { readNav(it) }
        val obsFile = File(out, "kt_MO.rnx").apply { writeText(RinexWriter.writeObs(obs.epochs, obs.approxPosition, "BOR1", obs.interval)) }
        val navFile = File(out, "kt_GN.rnx").apply { writeText(RinexWriter.writeNav(nav)) }
        val csv = File(out, "kt_solution.csv")
        val pb = ProcessBuilder(exe, "--obs", obsFile.path, "--nav", navFile.path, "--out", csv.path)
            .redirectErrorStream(true)
        val msys = File("C:/msys64/ucrt64/bin")
        if (msys.isDirectory) pb.environment()["PATH"] = msys.path + File.pathSeparator + System.getenv("PATH")
        val p = pb.start()
        val log = p.inputStream.bufferedReader().readText()
        assertEquals(0, p.waitFor(), "gnss_spp failed: $log")

        val ref = File(testData, "BOR100POL_2026288_first40ep_cpp_ref.csv").readLines().drop(1).filter { it.isNotBlank() }
        val got = csv.readLines().drop(1).filter { it.isNotBlank() }
        assertEquals(ref.size, got.size)
        var maxD = 0.0
        for ((r, g) in ref.zip(got)) {
            val a = r.split(',')
            val b = g.split(',')
            val d = Vec3(a[2].toDouble() - b[2].toDouble(), a[3].toDouble() - b[3].toDouble(), a[4].toDouble() - b[4].toDouble()).norm()
            maxD = maxOf(maxD, d)
        }
        println("T4 max position diff = $maxD m")
        assertTrue(maxD <= 1e-3)
    }
}
