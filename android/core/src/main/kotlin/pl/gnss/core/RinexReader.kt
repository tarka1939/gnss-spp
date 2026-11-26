package pl.gnss.core

import java.io.BufferedReader
import java.io.Reader
import kotlin.math.roundToInt

class RinexException(msg: String) : RuntimeException(msg)

class ObsFile(
    val version: Double,
    val approxPosition: Vec3?,
    val interval: Double?,
    val epochs: List<ObsEpoch>,
    val skippedEventEpochs: Int,
)

private const val LABEL_COL = 60

private fun label(line: String) = if (line.length > LABEL_COL) line.substring(LABEL_COL).trim() else ""

private fun field(line: String, pos: Int, len: Int): String =
    if (pos >= line.length) "" else line.substring(pos, minOf(line.length, pos + len))

/** Fortran-style real ("D" or "E" exponent); a blank field is 0.0. */
internal fun parseReal(raw: String, lineNo: Int): Double {
    val s = raw.trim().replace('D', 'E').replace('d', 'e')
    if (s.isEmpty()) return 0.0
    return s.toDoubleOrNull() ?: throw RinexException("RINEX parse error at line $lineNo: invalid number '${raw.trim()}'")
}

private fun checkVersion(line: String, type: Char, lineNo: Int): Double {
    val v = parseReal(field(line, 0, 9), lineNo)
    if (v < 3.0 || v >= 4.0) throw RinexException("line $lineNo: unsupported RINEX version ${field(line, 0, 9).trim()} (3.x required)")
    if (line.length <= 20 || line[20] != type) throw RinexException("line $lineNo: not a RINEX file of type '$type'")
    return v
}

/** Reads GPS C1C (and Galileo C1X/C1C when [galileo]) plus D1C/S1C/L1C from a RINEX 3 observation file. */
fun readObs(reader: Reader, galileo: Boolean = false): ObsFile {
    val br = reader as? BufferedReader ?: BufferedReader(reader)
    var lineNo = 0
    var version = 0.0
    var approx: Vec3? = null
    var interval: Double? = null
    var sawVersion = false
    var endOfHeader = false
    val types = HashMap<Char, MutableList<String>>()
    var currentSys = ' '
    while (true) {
        val line = br.readLine() ?: break
        lineNo++
        when (label(line)) {
            "RINEX VERSION / TYPE" -> { version = checkVersion(line, 'O', lineNo); sawVersion = true }
            "SYS / # / OBS TYPES" -> {
                if (line[0] != ' ') currentSys = line[0]
                types.getOrPut(currentSys) { ArrayList() }
                    .addAll(field(line, 7, 53).trim().split(Regex("\\s+")).filter { it.isNotEmpty() })
            }
            "APPROX POSITION XYZ" -> approx = Vec3(
                parseReal(field(line, 0, 14), lineNo), parseReal(field(line, 14, 14), lineNo), parseReal(field(line, 28, 14), lineNo),
            )
            "INTERVAL" -> interval = parseReal(field(line, 0, 10), lineNo)
            "END OF HEADER" -> { endOfHeader = true }
        }
        if (endOfHeader) break
    }
    if (!sawVersion) throw RinexException("missing RINEX VERSION / TYPE")
    if (!endOfHeader) throw RinexException("missing END OF HEADER")

    class Cols(val c: Int, val d: Int, val s: Int, val l: Int)
    fun cols(sys: Char, codeCandidates: List<String>): Cols? {
        val t = types[sys] ?: return null
        val name = codeCandidates.firstOrNull { it in t } ?: return null
        fun pos(prefix: Char) = t.indexOf(prefix + name.substring(1)).let { if (it < 0) -1 else 3 + 16 * it }
        return Cols(pos('C'), pos('D'), pos('S'), pos('L'))
    }
    val gpsCols = cols('G', listOf("C1C"))
        ?: throw RinexException("GPS observation type C1C not defined in header")
    val galCols = if (galileo) cols('E', listOf("C1X", "C1C")) else null

    val epochs = ArrayList<ObsEpoch>()
    var skipped = 0
    while (true) {
        val line = br.readLine() ?: break
        lineNo++
        if (line.isBlank()) continue
        if (line[0] != '>') throw RinexException("line $lineNo: expected epoch line starting with '>'")
        val p = line.substring(1).trim().split(Regex("\\s+"))
        if (p.size < 8) throw RinexException("line $lineNo: malformed epoch line")
        val flag = p[6].toInt()
        val nsat = p[7].toInt()
        val body = ArrayList<String>(nsat)
        repeat(nsat) {
            body.add(br.readLine() ?: throw RinexException("unexpected end of file inside an epoch"))
            lineNo++
        }
        if (flag != 0) { skipped++; continue }
        val time = gpsTimeFromCalendar(p[0].toInt(), p[1].toInt(), p[2].toInt(), p[3].toInt(), p[4].toInt(), p[5].toDouble())
        val sats = ArrayList<SatObs>()
        for (s in body) {
            if (s.length < 3) continue
            val gps = s[0] == 'G'
            val c = if (gps) gpsCols else if (s[0] == 'E') galCols else null
            if (c == null) continue
            fun value(pos: Int): Double? {
                if (pos < 0) return null
                val f = field(s, pos, 14).trim()
                if (f.isEmpty()) return null
                return parseReal(f, lineNo)
            }
            val pr = value(c.c) ?: continue
            if (pr <= 0.0) continue
            val prn = s.substring(1, 3).trim().toInt()
            sats.add(
                SatObs(if (gps) GnssSystem.GPS else GnssSystem.GALILEO, prn, pr, value(c.d), value(c.s), value(c.l)),
            )
        }
        epochs.add(ObsEpoch(time, sats))
    }
    return ObsFile(version, approx, interval, epochs, skipped)
}

/** Reads GPS (and Galileo when [galileo]) broadcast ephemerides and the Klobuchar header terms. */
fun readNav(reader: Reader, galileo: Boolean = false): NavData {
    val br = reader as? BufferedReader ?: BufferedReader(reader)
    var lineNo = 0
    var sawVersion = false
    var endOfHeader = false
    val alpha = DoubleArray(4)
    val beta = DoubleArray(4)
    var klobValid = false
    while (true) {
        val line = br.readLine() ?: break
        lineNo++
        when (label(line)) {
            "RINEX VERSION / TYPE" -> { checkVersion(line, 'N', lineNo); sawVersion = true }
            "IONOSPHERIC CORR" -> {
                val kind = line.substring(0, 4)
                if (kind == "GPSA" || kind == "GPSB") {
                    val arr = if (kind == "GPSA") alpha else beta
                    for (k in 0 until 4) arr[k] = parseReal(field(line, 5 + 12 * k, 12), lineNo)
                    if (kind == "GPSB") klobValid = true
                }
            }
            "END OF HEADER" -> endOfHeader = true
        }
        if (endOfHeader) break
    }
    if (!sawVersion) throw RinexException("missing RINEX VERSION / TYPE")
    if (!endOfHeader) throw RinexException("missing END OF HEADER")

    val out = ArrayList<Ephemeris>()
    while (true) {
        val first = br.readLine() ?: break
        lineNo++
        if (first.isEmpty() || !(first[0] == 'G' || (galileo && first[0] == 'E'))) continue
        val isGal = first[0] == 'E'
        val recordLine = lineNo
        val l = ArrayList<String>(8)
        l.add(first)
        repeat(7) {
            l.add(br.readLine() ?: throw RinexException("line $recordLine: truncated record"))
            lineNo++
        }
        fun v(row: Int, j: Int) = parseReal(field(l[row], 4 + 19 * j, 19), recordLine + row)
        val t = field(l[0], 4, 19).trim().split(Regex("\\s+")).map { it.toInt() }
        if (t.size != 6) throw RinexException("line $recordLine: malformed time of clock")
        out.add(
            Ephemeris(
                sys = if (isGal) GnssSystem.GALILEO else GnssSystem.GPS,
                prn = l[0].substring(1, 3).trim().toInt(),
                toc = gpsTimeFromCalendar(t[0], t[1], t[2], t[3], t[4], t[5].toDouble()),
                af0 = parseReal(field(l[0], 23, 19), recordLine),
                af1 = parseReal(field(l[0], 42, 19), recordLine),
                af2 = parseReal(field(l[0], 61, 19), recordLine),
                iode = v(1, 0).roundToInt(), crs = v(1, 1), deltaN = v(1, 2), m0 = v(1, 3),
                cuc = v(2, 0), e = v(2, 1), cus = v(2, 2), sqrtA = v(2, 3),
                toe = v(3, 0), cic = v(3, 1), omega0 = v(3, 2), cis = v(3, 3),
                i0 = v(4, 0), crc = v(4, 1), omega = v(4, 2), omegaDot = v(4, 3),
                iDot = v(5, 0), week = v(5, 2).roundToInt(),
                health = v(6, 1).roundToInt(), tgd = v(6, 2),
                tgd2 = if (isGal) v(6, 3) else 0.0,
                dataSource = if (isGal) v(5, 1).roundToInt() else 0,
                iodc = if (isGal) 0 else v(6, 3).roundToInt(),
                ttx = v(7, 0),
            ),
        )
    }
    return NavData(out, if (klobValid) Klobuchar(alpha, beta) else null)
}
