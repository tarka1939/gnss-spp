package pl.gnss.core

import java.util.Locale

/** Writers for RINEX 3.04 observation and GPS/Galileo navigation files (the subset this project reads). */
object RinexWriter {
    private fun f(fmt: String, vararg a: Any?) = String.format(Locale.ROOT, fmt, *a)

    private fun header(sb: StringBuilder, content: String, label: String) {
        sb.append(content.padEnd(60)).append(label).append('\n')
    }

    private val typesFor = listOf("C1C", "D1C", "S1C", "L1C")

    fun writeObs(
        epochs: List<ObsEpoch>,
        approxPosition: Vec3? = null,
        markerName: String = "ANDR",
        interval: Double? = null,
        program: String = "gnss-spp-android",
    ): String {
        val sb = StringBuilder()
        val hasGal = epochs.any { e -> e.sats.any { it.sys == GnssSystem.GALILEO } }
        header(sb, f("%9.2f%11s%-20s%-20s", 3.04, "", "OBSERVATION DATA", if (hasGal) "M: Mixed" else "G: GPS"), "RINEX VERSION / TYPE")
        header(sb, f("%-20s%-20s%-20s", program, "", "UTC"), "PGM / RUN BY / DATE")
        header(sb, markerName, "MARKER NAME")
        header(sb, "", "OBSERVER / AGENCY")
        header(sb, "", "REC # / TYPE / VERS")
        header(sb, "", "ANT # / TYPE")
        approxPosition?.let { header(sb, f("%14.4f%14.4f%14.4f", it.x, it.y, it.z), "APPROX POSITION XYZ") }
        header(sb, f("%14.4f%14.4f%14.4f", 0.0, 0.0, 0.0), "ANTENNA: DELTA H/E/N")
        val sysList = if (hasGal) listOf('G', 'E') else listOf('G')
        for (s in sysList) {
            header(sb, f("%c  %3d ", s, typesFor.size) + typesFor.joinToString(" "), "SYS / # / OBS TYPES")
        }
        interval?.let { header(sb, f("%10.3f", it), "INTERVAL") }
        if (epochs.isNotEmpty()) {
            val c = calendarFromGpsTime(epochs.first().time)
            header(sb, f("%6d%6d%6d%6d%6d%13.7f     GPS", c[0].toInt(), c[1].toInt(), c[2].toInt(), c[3].toInt(), c[4].toInt(), c[5]), "TIME OF FIRST OBS")
        }
        header(sb, "", "END OF HEADER")
        for (e in epochs) {
            val c = calendarFromGpsTime(e.time)
            sb.append(f("> %04d %02d %02d %02d %02d%11.7f  %d%3d\n", c[0].toInt(), c[1].toInt(), c[2].toInt(), c[3].toInt(), c[4].toInt(), c[5], 0, e.sats.size))
            for (s in e.sats) {
                sb.append(f("%c%02d", s.sys.rinexLetter, s.prn))
                for (v in listOf(s.c1c, s.d1c, s.s1c, s.l1c)) {
                    if (v == null) sb.append(" ".repeat(16)) else sb.append(f("%14.3f  ", v))
                }
                sb.append('\n')
            }
        }
        return sb.toString()
    }

    private fun d19(v: Double): String = f("%19.12E", v).replace('E', 'D')

    fun writeNav(nav: NavData, program: String = "gnss-spp-android"): String {
        val sb = StringBuilder()
        val hasGal = nav.ephemerides.any { it.sys == GnssSystem.GALILEO }
        header(sb, f("%9.2f%11s%-20s%-20s", 3.04, "", "N: GNSS NAV DATA", if (hasGal) "M: Mixed" else "G: GPS"), "RINEX VERSION / TYPE")
        header(sb, f("%-20s%-20s%-20s", program, "", "UTC"), "PGM / RUN BY / DATE")
        nav.klobuchar?.let { k ->
            header(sb, "GPSA " + k.alpha.joinToString("") { f("%12s", d12(it)) }, "IONOSPHERIC CORR")
            header(sb, "GPSB " + k.beta.joinToString("") { f("%12s", d12(it)) }, "IONOSPHERIC CORR")
        }
        header(sb, "", "END OF HEADER")
        for (e in nav.ephemerides) {
            val c = calendarFromGpsTime(e.toc)
            val gal = e.sys == GnssSystem.GALILEO
            sb.append(f("%c%02d %04d %02d %02d %02d %02d %02d", e.sys.rinexLetter, e.prn, c[0].toInt(), c[1].toInt(), c[2].toInt(), c[3].toInt(), c[4].toInt(), Math.round(c[5]).toInt()))
            sb.append(d19(e.af0)).append(d19(e.af1)).append(d19(e.af2)).append('\n')
            fun row(a: Double, b: Double, cc: Double, d: Double) {
                sb.append("    ").append(d19(a)).append(d19(b)).append(d19(cc)).append(d19(d)).append('\n')
            }
            row(e.iode.toDouble(), e.crs, e.deltaN, e.m0)
            row(e.cuc, e.e, e.cus, e.sqrtA)
            row(e.toe, e.cic, e.omega0, e.cis)
            row(e.i0, e.crc, e.omega, e.omegaDot)
            row(e.iDot, if (gal) e.dataSource.toDouble() else 1.0, e.week.toDouble(), 0.0)
            row(if (gal) 3.12 else 0.0, e.health.toDouble(), e.tgd, if (gal) e.tgd2 else e.iodc.toDouble())
            row(e.ttx, 0.0, 0.0, 0.0)
        }
        return sb.toString()
    }

    private fun d12(v: Double): String = f("%12.4E", v).replace('E', 'D')
}
