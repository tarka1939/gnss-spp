package pl.gnss.core

import java.io.File
import kotlin.math.abs
import kotlin.math.roundToLong
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** T7: LNAV decoder against an encoder written in the test from the same ICD tables (self-consistency only). */
class LnavTest {
    private val pi = Lnav.PI_GPS

    private class Bits {
        val d = IntArray(10)
        fun put(word: Int, bit: Int, len: Int, value: Long) {
            var pos = 24 * (word - 1) + (bit - 1)
            for (k in len - 1 downTo 0) {
                val b = ((value shr k) and 1L).toInt()
                val w = pos / 24
                val i = pos % 24
                d[w] = (d[w] and (1 shl (23 - i)).inv()) or (b shl (23 - i))
                pos++
            }
        }
    }

    private fun q(v: Double, lsb: Double) = (v / lsb).roundToLong()
    private fun p2(n: Int) = Math.scalb(1.0, n)

    /** Words 1 and 2 get TLM/HOW content; the t bits of words 2 and 10 force D29 = D30 = 0 (IS-GPS-200 20.3.3.2). */
    private fun finish(b: Bits, id: Int, tow: Int): IntArray {
        b.put(1, 1, 8, 0x8B)
        b.put(2, 1, 17, (tow / 6).toLong())
        b.put(2, 20, 3, id.toLong())
        val out = IntArray(10)
        var prev = 0
        for (i in 0 until 10) {
            var word = -1
            val tries = if (i == 1 || i == 9) 4 else 1
            for (t in 0 until tries) {
                if (i == 1 || i == 9) b.put(i + 1, 23, 2, t.toLong())
                word = Lnav.encodeWord(b.d[i], prev)
                if (i != 1 && i != 9 || (word and 3) == 0) break
            }
            out[i] = word
            prev = word
        }
        return out
    }

    private fun encode(e: Ephemeris, tow: Int): List<IntArray> {
        val s1 = Bits().apply {
            put(3, 1, 10, (e.week % 1024).toLong()); put(3, 17, 6, e.health.toLong()); put(3, 23, 2, (e.iodc shr 8).toLong())
            put(7, 17, 8, q(e.tgd, p2(-31)) and 0xFF); put(8, 1, 8, (e.iodc and 0xFF).toLong()); put(8, 9, 16, q(e.toc.sow, 16.0))
            put(9, 1, 8, q(e.af2, p2(-55)) and 0xFF); put(9, 9, 16, q(e.af1, p2(-43)) and 0xFFFF); put(10, 1, 22, q(e.af0, p2(-31)) and 0x3FFFFF)
        }
        val s2 = Bits().apply {
            put(3, 1, 8, e.iode.toLong()); put(3, 9, 16, q(e.crs, p2(-5)) and 0xFFFF)
            put(4, 1, 16, q(e.deltaN, p2(-43) * pi) and 0xFFFF); put(4, 17, 32, q(e.m0, p2(-31) * pi) and 0xFFFFFFFFL)
            put(6, 1, 16, q(e.cuc, p2(-29)) and 0xFFFF); put(6, 17, 32, q(e.e, p2(-33)))
            put(8, 1, 16, q(e.cus, p2(-29)) and 0xFFFF); put(8, 17, 32, q(e.sqrtA, p2(-19)))
            put(10, 1, 16, q(e.toe, 16.0))
        }
        val s3 = Bits().apply {
            put(3, 1, 16, q(e.cic, p2(-29)) and 0xFFFF); put(3, 17, 32, q(e.omega0, p2(-31) * pi) and 0xFFFFFFFFL)
            put(5, 1, 16, q(e.cis, p2(-29)) and 0xFFFF); put(5, 17, 32, q(e.i0, p2(-31) * pi) and 0xFFFFFFFFL)
            put(7, 1, 16, q(e.crc, p2(-5)) and 0xFFFF); put(7, 17, 32, q(e.omega, p2(-31) * pi) and 0xFFFFFFFFL)
            put(9, 1, 24, q(e.omegaDot, p2(-43) * pi) and 0xFFFFFF)
            put(10, 1, 8, e.iode.toLong()); put(10, 9, 14, q(e.iDot, p2(-43) * pi) and 0x3FFF)
        }
        return listOf(finish(s1, 1, tow + 6), finish(s2, 2, tow + 12), finish(s3, 3, tow + 18))
    }

    private val source: Ephemeris by lazy {
        val nav = File(testData, "BOR100POL_2026288_GN.rnx").reader().use { readNav(it) }
        nav.ephemerides.first { it.sys == GnssSystem.GPS && it.iodc <= 255 && it.health == 0 }
    }

    @Test
    fun decodesWhatTheEncoderWrote() {
        val e = source.copy(iodc = source.iode and 0xFF) // LNAV: IODE = 8 LSB of IODC
        val sfs = encode(e, 345_594)
        val asm = LnavAssembler()
        assertNull(asm.addSubframe(e.prn, sfs[0], e.week))
        assertNull(asm.addSubframe(e.prn, sfs[1], e.week))
        val d = assertNotNull(asm.addSubframe(e.prn, sfs[2], e.week))
        fun near(name: String, a: Double, b: Double, lsb: Double) = assertTrue(abs(a - b) <= lsb / 2 * 1.0001 + 1e-30, "$name: $a vs $b (lsb $lsb)")
        assertEquals(e.week, d.week)
        assertEquals(e.health, d.health)
        assertEquals(e.iode, d.iode)
        near("toe", d.toe, e.toe, 16.0); near("toc", d.toc.sow, e.toc.sow, 16.0)
        near("af0", d.af0, e.af0, p2(-31)); near("af1", d.af1, e.af1, p2(-43)); near("af2", d.af2, e.af2, p2(-55))
        near("tgd", d.tgd, e.tgd, p2(-31))
        near("sqrtA", d.sqrtA, e.sqrtA, p2(-19)); near("e", d.e, e.e, p2(-33))
        near("m0", d.m0, e.m0, p2(-31) * pi); near("i0", d.i0, e.i0, p2(-31) * pi)
        near("omega0", d.omega0, e.omega0, p2(-31) * pi); near("omega", d.omega, e.omega, p2(-31) * pi)
        near("deltaN", d.deltaN, e.deltaN, p2(-43) * pi); near("omegaDot", d.omegaDot, e.omegaDot, p2(-43) * pi)
        near("iDot", d.iDot, e.iDot, p2(-43) * pi)
        near("cuc", d.cuc, e.cuc, p2(-29)); near("cus", d.cus, e.cus, p2(-29))
        near("cic", d.cic, e.cic, p2(-29)); near("cis", d.cis, e.cis, p2(-29))
        near("crc", d.crc, e.crc, p2(-5)); near("crs", d.crs, e.crs, p2(-5))
        // The resulting orbit differs from the original only by the broadcast quantisation.
        val dp = (satellitePositionEcef(d, d.toe + 600) - satellitePositionEcef(e, e.toe + 600)).norm()
        println("T7 orbit difference after quantisation = $dp m")
        assertTrue(dp < 0.5)
    }

    @Test
    fun resolvesWeekRollover() {
        val e = source.copy(iodc = source.iode and 0xFF, week = 2440 + 1024) // as if the 10-bit WN wrapped
        val asm = LnavAssembler()
        val sfs = encode(e, 100)
        asm.addSubframe(e.prn, sfs[0], 2440 + 1024 + 3); asm.addSubframe(e.prn, sfs[1], 2440 + 1024 + 3)
        assertEquals(2440 + 1024, asm.addSubframe(e.prn, sfs[2], 2440 + 1024 + 3)!!.week)
    }

    @Test
    fun everySingleBitErrorIsRejected() {
        val e = source.copy(iodc = source.iode and 0xFF)
        for (sf in encode(e, 600)) {
            assertNotNull(Lnav.decodeSubframeData(sf))
            for (w in 0 until 10) for (bit in 0 until 30) {
                val bad = sf.copyOf()
                bad[w] = bad[w] xor (1 shl bit)
                assertNull(Lnav.decodeSubframeData(bad), "flip word $w bit $bit accepted")
            }
        }
    }

    @Test
    fun inconsistentIodeIsNotEmitted() {
        val e = source.copy(iodc = source.iode and 0xFF)
        val a = encode(e, 0)
        val other = encode(e.copy(iode = (e.iode + 1) and 0xFF), 0)
        val asm = LnavAssembler()
        asm.addSubframe(e.prn, a[0], e.week); asm.addSubframe(e.prn, a[1], e.week)
        assertNull(asm.addSubframe(e.prn, other[2], e.week))
    }

    @Test
    fun decodesKlobucharFromSubframe4Page18() {
        val k = File(testData, "BOR100POL_2026288_GN.rnx").reader().use { readNav(it) }.klobuchar!!
        val b = Bits().apply {
            put(3, 1, 2, 1); put(3, 3, 6, 56)
            put(3, 9, 8, q(k.alpha[0], p2(-30)) and 0xFF); put(3, 17, 8, q(k.alpha[1], p2(-27)) and 0xFF)
            put(4, 1, 8, q(k.alpha[2], p2(-24)) and 0xFF); put(4, 9, 8, q(k.alpha[3], p2(-24)) and 0xFF)
            put(4, 17, 8, q(k.beta[0], p2(11)) and 0xFF); put(5, 1, 8, q(k.beta[1], p2(14)) and 0xFF)
            put(5, 9, 8, q(k.beta[2], p2(16)) and 0xFF); put(5, 17, 8, q(k.beta[3], p2(16)) and 0xFF)
        }
        val asm = LnavAssembler()
        assertNull(asm.addSubframe(5, finish(b, 4, 600), 2440))
        val got = assertNotNull(asm.klobuchar)
        val aLsb = doubleArrayOf(p2(-30), p2(-27), p2(-24), p2(-24))
        val bLsb = doubleArrayOf(p2(11), p2(14), p2(16), p2(16))
        for (i in 0 until 4) {
            assertTrue(abs(got.alpha[i] - k.alpha[i]) <= aLsb[i] / 2 * 1.0001, "alpha$i")
            assertTrue(abs(got.beta[i] - k.beta[i]) <= bLsb[i] / 2 * 1.0001, "beta$i")
        }
    }
}
