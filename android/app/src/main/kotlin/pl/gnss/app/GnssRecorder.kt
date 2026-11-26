package pl.gnss.app

import android.annotation.SuppressLint
import android.content.Context
import android.location.GnssClock
import android.location.GnssMeasurement
import android.location.GnssMeasurementsEvent
import android.location.GnssNavigationMessage
import android.location.GnssStatus
import android.location.Location
import android.location.LocationListener
import android.location.LocationManager
import android.location.OnNmeaMessageListener
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.HandlerThread
import pl.gnss.core.AdrState
import pl.gnss.core.Ephemeris
import pl.gnss.core.EpochSolution
import pl.gnss.core.GnssSystem
import pl.gnss.core.Geodetic
import pl.gnss.core.Klobuchar
import pl.gnss.core.LnavAssembler
import pl.gnss.core.Lnav
import pl.gnss.core.NavData
import pl.gnss.core.ObsEpoch
import pl.gnss.core.RawClock
import pl.gnss.core.RawGnss
import pl.gnss.core.RawMeasurement
import pl.gnss.core.RinexWriter
import pl.gnss.core.Vec3
import pl.gnss.core.geodeticToEcef
import pl.gnss.core.solveEpoch
import java.io.BufferedWriter
import java.io.File
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.concurrent.Executor

/**
 * Registers all GNSS listeners, logs the raw data, turns it into RINEX observations and (from the LNAV
 * subframes) ephemerides, and computes a live single-point solution with the shared `core` module.
 * All callbacks run on one background thread; [status] and [exportRinex] may be called from any thread.
 */
@SuppressLint("MissingPermission")
class GnssRecorder(private val context: Context) {
    private val lm = context.getSystemService(Context.LOCATION_SERVICE) as LocationManager
    private val thread = HandlerThread("gnss-recorder").also { it.start() }
    private val handler = Handler(thread.looper)
    private val executor = Executor { handler.post(it) }

    private val lock = Any()
    private var log: BufferedWriter? = null
    private var logFile: File? = null
    private var running = false

    // ---- data (guarded by lock) ----
    private val epochs = ArrayList<ObsEpoch>()
    private val ephemerides = LinkedHashMap<String, Ephemeris>()
    private val assembler = LnavAssembler()
    private var lastSolution: EpochSolution? = null
    private var lastLocation: Location? = null
    private var lastStatus: List<String> = emptyList()
    private var nMeasEvents = 0
    private var nNoFullBias = 0
    private var nNav = 0
    private var nNavParityFail = 0
    private var nNmea = 0
    private val rejected = HashMap<String, Int>()

    private val stamp get() = SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(Date())
    val outputDir: File get() = context.getExternalFilesDir(null) ?: context.filesDir

    private fun write(line: String) {
        log?.apply { write(line); newLine() }
    }

    // ---- listeners ----
    private val measurementsCallback = object : GnssMeasurementsEvent.Callback() {
        override fun onGnssMeasurementsReceived(event: GnssMeasurementsEvent) {
            val c: GnssClock = event.clock
            val raw = RawClock(
                c.timeNanos,
                if (c.hasFullBiasNanos()) c.fullBiasNanos else null,
                if (c.hasBiasNanos()) c.biasNanos else 0.0,
            )
            val ms = event.measurements.map { it.toRaw() }
            synchronized(lock) {
                nMeasEvents++
                for (m in event.measurements) {
                    write(
                        "Raw,${c.timeNanos},${raw.fullBiasNanos ?: ""},${raw.biasNanos},${m.timeOffsetNanos}," +
                            "${m.constellationType},${m.svid},${m.state},${m.receivedSvTimeNanos},${m.cn0DbHz}," +
                            "${m.pseudorangeRateMetersPerSecond},${if (m.hasCarrierFrequencyHz()) m.carrierFrequencyHz else ""}," +
                            "${m.accumulatedDeltaRangeMeters},${m.accumulatedDeltaRangeState}",
                    )
                }
                if (raw.fullBiasNanos == null) nNoFullBias++
                val r = RawGnss.toObsEpoch(raw, ms)
                r.rejected.forEach { (k, v) -> rejected[k] = (rejected[k] ?: 0) + v }
                val epoch = r.epoch ?: return
                epochs.add(epoch)
                solveLive(epoch)
            }
        }
    }

    private fun GnssMeasurement.toRaw() = RawMeasurement(
        constellation = constellationType,
        svid = svid,
        timeOffsetNanos = timeOffsetNanos,
        receivedSvTimeNanos = receivedSvTimeNanos,
        state = state,
        cn0DbHz = cn0DbHz,
        pseudorangeRateMps = pseudorangeRateMetersPerSecond,
        carrierFrequencyHz = if (hasCarrierFrequencyHz()) carrierFrequencyHz.toDouble() else null,
        accumulatedDeltaRangeMeters = accumulatedDeltaRangeMeters,
        accumulatedDeltaRangeState = accumulatedDeltaRangeState and (AdrState.VALID or AdrState.RESET or AdrState.CYCLE_SLIP),
    )

    private val navCallback = object : GnssNavigationMessage.Callback() {
        override fun onGnssNavigationMessageReceived(m: GnssNavigationMessage) {
            synchronized(lock) {
                nNav++
                val hex = m.data.joinToString("") { "%02x".format(it) }
                write("Nav,${System.currentTimeMillis()},${m.type},${m.svid},${m.messageId},${m.submessageId},${m.status},$hex")
                if (m.type != GnssNavigationMessage.TYPE_GPS_L1CA) return
                val words = Lnav.wordsFromBytes(m.data) ?: return
                val before = assembler.klobuchar
                val eph = assembler.addSubframe(m.svid, words, currentGpsWeek())
                if (eph == null && m.messageId in 1..3 && !paritySeemsOk(words)) nNavParityFail++
                if (eph != null) ephemerides["G${eph.prn}/${eph.iode}/${eph.toe}"] = eph
                if (before == null && assembler.klobuchar != null) write("Info,Klobuchar decoded")
            }
        }
    }

    private fun paritySeemsOk(words: IntArray) = Lnav.decodeSubframeData(words) != null

    private val statusCallback = object : GnssStatus.Callback() {
        override fun onSatelliteStatusChanged(s: GnssStatus) {
            val rows = (0 until s.satelliteCount).map { i ->
                val sys = when (s.getConstellationType(i)) {
                    GnssStatus.CONSTELLATION_GPS -> "G"
                    GnssStatus.CONSTELLATION_GALILEO -> "E"
                    GnssStatus.CONSTELLATION_GLONASS -> "R"
                    GnssStatus.CONSTELLATION_BEIDOU -> "C"
                    GnssStatus.CONSTELLATION_QZSS -> "J"
                    GnssStatus.CONSTELLATION_SBAS -> "S"
                    else -> "?"
                }
                "%s%02d  cn0 %4.1f  el %3.0f  az %3.0f%s".format(
                    sys, s.getSvid(i), s.getCn0DbHz(i), s.getElevationDegrees(i), s.getAzimuthDegrees(i),
                    if (s.usedInFix(i)) "  fix" else "",
                )
            }
            synchronized(lock) { lastStatus = rows }
        }
    }

    private val locationListener = object : LocationListener {
        override fun onLocationChanged(l: Location) {
            synchronized(lock) {
                lastLocation = l
                write("Fix,${l.provider},${l.time},${l.latitude},${l.longitude},${l.altitude},${l.accuracy}")
            }
        }

        @Deprecated("Required below API 29")
        override fun onStatusChanged(provider: String?, status: Int, extras: Bundle?) {}
        override fun onProviderEnabled(provider: String) {}
        override fun onProviderDisabled(provider: String) {}
    }

    private val nmeaListener = OnNmeaMessageListener { message, timestamp ->
        synchronized(lock) {
            nNmea++
            write("Nmea,$timestamp,${message.trim()}")
        }
    }

    // ---- control ----
    @Suppress("DEPRECATION")
    fun start() {
        if (running) return
        synchronized(lock) {
            logFile = File(outputDir, "gnss_raw_$stamp.csv")
            log = logFile!!.bufferedWriter()
            write("# gnss-spp-android raw log; Raw,TimeNanos,FullBiasNanos,BiasNanos,TimeOffsetNanos,Constellation,Svid,State,ReceivedSvTimeNanos,Cn0,PrRate,CarrierFreq,ADR,ADRState")
            write("# Nav,unixMs,type,svid,messageId,submessageId,status,hexData | Fix,provider,unixMs,lat,lon,alt,acc | Nmea,ts,sentence")
            epochs.clear(); ephemerides.clear(); lastSolution = null
        }
        if (Build.VERSION.SDK_INT >= 30) {
            lm.registerGnssMeasurementsCallback(executor, measurementsCallback)
            lm.registerGnssNavigationMessageCallback(executor, navCallback)
            lm.registerGnssStatusCallback(executor, statusCallback)
            lm.addNmeaListener(executor, nmeaListener)
        } else {
            lm.registerGnssMeasurementsCallback(measurementsCallback, handler)
            lm.registerGnssNavigationMessageCallback(navCallback, handler)
            lm.registerGnssStatusCallback(statusCallback, handler)
            lm.addNmeaListener(nmeaListener, handler)
        }
        lm.requestLocationUpdates(LocationManager.GPS_PROVIDER, 1000L, 0f, locationListener, thread.looper)
        running = true
    }

    fun stop() {
        if (!running) return
        lm.unregisterGnssMeasurementsCallback(measurementsCallback)
        lm.unregisterGnssNavigationMessageCallback(navCallback)
        lm.unregisterGnssStatusCallback(statusCallback)
        lm.removeNmeaListener(nmeaListener)
        lm.removeUpdates(locationListener)
        running = false
        // Let queued callbacks finish before closing the file.
        handler.post { synchronized(lock) { log?.close(); log = null } }
    }

    fun shutdown() {
        stop()
        handler.post { thread.quitSafely() }
    }

    // ---- processing ----
    private fun currentGpsWeek(): Int = ((System.currentTimeMillis() / 1000.0 - 315964800.0) / 604800.0).toInt()

    private fun solveLive(epoch: ObsEpoch) {
        if (ephemerides.isEmpty()) return
        val nav = NavData(ephemerides.values.toList(), assembler.klobuchar)
        val x0 = lastSolution?.takeIf { it.ok }?.position ?: Vec3.ZERO
        val sol = try {
            solveEpoch(epoch, nav, x0)
        } catch (e: Exception) {
            return
        }
        lastSolution = sol
    }

    /** Human-readable state for the screen. */
    fun status(): String = synchronized(lock) {
        val sb = StringBuilder()
        sb.append(if (running) "RECORDING\n" else "stopped\n")
        sb.append("measurement events: $nMeasEvents  RINEX epochs: ${epochs.size}\n")
        if (nNoFullBias > 0) sb.append("events without FullBiasNanos: $nNoFullBias (device cannot give absolute time)\n")
        if (rejected.isNotEmpty()) sb.append("rejected measurements: ${rejected.entries.joinToString { "${it.key}=${it.value}" }}\n")
        sb.append("nav messages: $nNav  (parity failures: $nNavParityFail)  NMEA: $nNmea\n")
        sb.append("ephemerides decoded: ${ephemerides.values.map { it.prn }.distinct().sorted()}  Klobuchar: ${if (assembler.klobuchar != null) "yes" else "no"}\n")
        lastLocation?.let { sb.append("Android fix: %.6f %.6f h=%.1f acc=%.1f m\n".format(it.latitude, it.longitude, it.altitude, it.accuracy)) }
        val s = lastSolution
        if (s != null && s.ok) {
            sb.append("SPP (own): %.6f %.6f h=%.1f  sats %d (GPS %d, GAL %d) PDOP %.1f\n".format(
                Math.toDegrees(s.llh.lat), Math.toDegrees(s.llh.lon), s.llh.h, s.numSats, s.numGps, s.numGalileo, s.dop.pdop,
            ))
            lastLocation?.let { l ->
                val ref = geodeticToEcef(Geodetic(Math.toRadians(l.latitude), Math.toRadians(l.longitude), l.altitude))
                sb.append("  distance to the Android fix: %.1f m\n".format((s.position - ref).norm()))
            }
        } else if (s != null) sb.append("SPP: ${s.reason}\n")
        sb.append("\nsatellites (GnssStatus):\n")
        lastStatus.forEach { sb.append(it).append('\n') }
        logFile?.let { sb.append("\nlog: ${it.absolutePath}\n") }
        sb.toString()
    }

    /** Writes RINEX 3.04 observation and navigation files next to the log; returns the files written. */
    fun exportRinex(): List<File> = synchronized(lock) {
        val ts = stamp
        val approx = lastSolution?.takeIf { it.ok }?.position
            ?: lastLocation?.let { geodeticToEcef(Geodetic(Math.toRadians(it.latitude), Math.toRadians(it.longitude), it.altitude)) }
        val out = ArrayList<File>()
        if (epochs.isNotEmpty()) {
            val interval = if (epochs.size > 1) epochs[1].time - epochs[0].time else null
            File(outputDir, "ANDR_${ts}_MO.rnx").also {
                it.writeText(RinexWriter.writeObs(epochs, approx, "ANDR", interval))
                out.add(it)
            }
        }
        if (ephemerides.isNotEmpty()) {
            File(outputDir, "ANDR_${ts}_GN.rnx").also {
                it.writeText(RinexWriter.writeNav(NavData(ephemerides.values.toList(), assembler.klobuchar)))
                out.add(it)
            }
        }
        out
    }
}
