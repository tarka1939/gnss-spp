package pl.gnss.core

/**
 * GPS LNAV (IS-GPS-200) subframe 1-3 decoding.
 *
 * A subframe is 10 words of 30 bits (24 data bits + 6 parity bits), passed as Ints holding the 30 bits in the
 * least significant positions (D1 = bit 29 ... D30 = bit 0). Parity follows IS-GPS-200 Table 20-XIV; words
 * are transmitted inverted when the previous word ended with D30* = 1.
 *
 * Validated by an encoder written from the same tables (self-consistency only), NOT against real receiver data.
 */
object Lnav {
    const val PI_GPS = 3.1415926535898 // value fixed by IS-GPS-200 for the semi-circle scaling

    // Masks over v = D29*(bit 31) D30*(bit 30) d1..d24 (bits 29..6); parity bit D(25+k) = parity(v & MASKS[k]).
    private val MASKS = intArrayOf(0xBB1F3480.toInt(), 0x5D8F9A40, 0xAEC7CD00.toInt(), 0x5763E680, 0x6BB1F340, 0x8B7A89C0.toInt())

    /** The six parity bits (D25..D30 as a 6-bit number, D25 the MSB) for source data bits [d] given D29* and D30*. */
    fun parity(d: Int, d29: Int, d30: Int): Int {
        val v = (d29 shl 31) or (d30 shl 30) or ((d and 0xFFFFFF) shl 6)
        var p = 0
        for (k in 0 until 6) p = (p shl 1) or (Integer.bitCount(v and MASKS[k]) and 1)
        return p
    }

    /** Builds a transmitted 30-bit word from source data bits, chaining the D29* and D30* of the previous word. */
    fun encodeWord(d: Int, prev: Int): Int {
        val d29 = (prev shr 1) and 1
        val d30 = prev and 1
        val data = if (d30 == 1) d.inv() and 0xFFFFFF else d and 0xFFFFFF
        return (data shl 6) or parity(d, d29, d30)
    }

    /**
     * Checks the parity of all 10 words and returns the 10 source-data words (24 bits each), or null if any
     * parity check fails. [prevLastWord] is word 10 of the previous subframe (D29*, D30*); 0 if unknown, which is
     * correct for a subframe start because words 2 and 10 end in "00".
     */
    fun decodeSubframeData(words: IntArray, prevLastWord: Int = 0): IntArray? {
        if (words.size != 10) return null
        val out = IntArray(10)
        var prev = prevLastWord
        for (i in 0 until 10) {
            val w = words[i] and 0x3FFFFFFF
            val d29 = (prev shr 1) and 1
            val d30 = prev and 1
            val data = (w shr 6) and 0xFFFFFF
            val src = if (d30 == 1) data.inv() and 0xFFFFFF else data
            if (parity(src, d29, d30) != (w and 0x3F)) return null
            out[i] = src
            prev = w
        }
        return out
    }

    /** Android delivers each 30-bit word in 4 bytes; assumed big-endian with the word in the low 30 bits (unverified). */
    fun wordsFromBytes(bytes: ByteArray): IntArray? {
        if (bytes.size < 40) return null
        return IntArray(10) { i ->
            var w = 0
            for (k in 0 until 4) w = (w shl 8) or (bytes[4 * i + k].toInt() and 0xFF)
            w and 0x3FFFFFFF
        }
    }
}

/** Source data of a parity-checked subframe with bit accessors in IS-GPS-200 numbering. */
class LnavSubframe(private val data: IntArray) {
    /** Unsigned [len]-bit field starting at bit [bit] (1..24) of [word] (1..10); runs on into the next word. */
    fun u(word: Int, bit: Int, len: Int): Long {
        var v = 0L
        var pos = 24 * (word - 1) + (bit - 1)
        repeat(len) {
            val w = pos / 24
            val b = pos % 24
            v = (v shl 1) or ((data[w] shr (23 - b)) and 1).toLong()
            pos++
        }
        return v
    }

    fun s(word: Int, bit: Int, len: Int): Long {
        val v = u(word, bit, len)
        return if ((v shr (len - 1)) and 1L == 1L) v - (1L shl len) else v
    }

    /** Time of week count of the NEXT subframe, in seconds (HOW bits 1-17, 6 s units). */
    val nextTow: Int get() = (u(2, 1, 17) * 6).toInt()
    val id: Int get() = u(2, 20, 3).toInt()
}

/**
 * Collects subframes 1-3 per satellite and emits an [Ephemeris] when a consistent set (IODE of 2 and 3 equal
 * to the 8 LSB of the IODC) is available. [referenceWeek] resolves the 10-bit week number.
 */
class LnavAssembler {
    private class Partial(
        var sf1: LnavSubframe? = null, var sf2: LnavSubframe? = null, var sf3: LnavSubframe? = null,
    )

    private val state = HashMap<Int, Partial>()

    /** Klobuchar coefficients from subframe 4 page 18, once received (same for all satellites). */
    var klobuchar: Klobuchar? = null
        private set

    /** Adds one subframe (30-bit words) of GPS satellite [prn]; returns a new ephemeris when one completes. */
    fun addSubframe(prn: Int, words: IntArray, referenceWeek: Int): Ephemeris? {
        val data = Lnav.decodeSubframeData(words) ?: return null
        val sf = LnavSubframe(data)
        val p = state.getOrPut(prn) { Partial() }
        when (sf.id) {
            1 -> p.sf1 = sf
            2 -> p.sf2 = sf
            3 -> p.sf3 = sf
            4 -> { decodeIonosphere(sf); return null }
            else -> return null
        }
        val a = p.sf1 ?: return null
        val b = p.sf2 ?: return null
        val c = p.sf3 ?: return null
        val iodc = ((a.u(3, 23, 2) shl 8) or a.u(8, 1, 8)).toInt()
        val iode2 = b.u(3, 1, 8).toInt()
        val iode3 = c.u(10, 1, 8).toInt()
        if (iode2 != iode3 || iode2 != (iodc and 0xFF)) return null
        val eph = build(prn, a, b, c, iodc, iode2, referenceWeek)
        state.remove(prn)
        return eph
    }

    /** Subframe 4 page 18 (SV ID 56): alpha0-3 and beta0-3 (IS-GPS-200 Figure 20-1 sheet 8, Table 20-X). */
    private fun decodeIonosphere(sf: LnavSubframe) {
        if (sf.u(3, 3, 6) != 56L) return
        val alpha = doubleArrayOf(
            sf.s(3, 9, 8) * pow2(-30), sf.s(3, 17, 8) * pow2(-27), sf.s(4, 1, 8) * pow2(-24), sf.s(4, 9, 8) * pow2(-24),
        )
        val beta = doubleArrayOf(
            sf.s(4, 17, 8) * pow2(11), sf.s(5, 1, 8) * pow2(14), sf.s(5, 9, 8) * pow2(16), sf.s(5, 17, 8) * pow2(16),
        )
        klobuchar = Klobuchar(alpha, beta)
    }

    private fun build(prn: Int, a: LnavSubframe, b: LnavSubframe, c: LnavSubframe, iodc: Int, iode: Int, refWeek: Int): Ephemeris {
        val pi = Lnav.PI_GPS
        val wn10 = a.u(3, 1, 10).toInt()
        val week = wn10 + 1024 * Math.round((refWeek - wn10) / 1024.0).toInt()
        val toc = a.u(8, 9, 16) * 16.0
        val toe = b.u(10, 1, 16) * 16.0
        return Ephemeris(
            sys = GnssSystem.GPS, prn = prn, week = week, toe = toe,
            toc = GpsTime(week, toc),
            af0 = a.s(10, 1, 22) * pow2(-31), af1 = a.s(9, 9, 16) * pow2(-43), af2 = a.s(9, 1, 8) * pow2(-55),
            tgd = a.s(7, 17, 8) * pow2(-31),
            health = a.u(3, 17, 6).toInt(), iodc = iodc, iode = iode,
            ttx = (a.nextTow - 6).toDouble(),
            sqrtA = b.u(8, 17, 32) * pow2(-19), e = b.u(6, 17, 32) * pow2(-33),
            i0 = c.s(5, 17, 32) * pow2(-31) * pi, omega0 = c.s(3, 17, 32) * pow2(-31) * pi,
            omega = c.s(7, 17, 32) * pow2(-31) * pi, m0 = b.s(4, 17, 32) * pow2(-31) * pi,
            deltaN = b.s(4, 1, 16) * pow2(-43) * pi, omegaDot = c.s(9, 1, 24) * pow2(-43) * pi,
            iDot = c.s(10, 9, 14) * pow2(-43) * pi,
            cuc = b.s(6, 1, 16) * pow2(-29), cus = b.s(8, 1, 16) * pow2(-29),
            crc = c.s(7, 1, 16) * pow2(-5), crs = b.s(3, 9, 16) * pow2(-5),
            cic = c.s(3, 1, 16) * pow2(-29), cis = c.s(5, 1, 16) * pow2(-29),
        )
    }

    private fun pow2(n: Int) = Math.scalb(1.0, n)
}
