package pl.gnss.core

import kotlin.math.abs
import kotlin.math.floor

/** Android `GnssMeasurement.STATE_*` bits used here (values from the Android documentation). */
object MeasState {
    const val CODE_LOCK = 1
    const val TOW_DECODED = 8
    const val GAL_E1BC_CODE_LOCK = 1 shl 10
    const val GAL_E1B_PAGE_SYNC = 1 shl 12
    const val TOW_KNOWN = 1 shl 14
}

/** Android `GnssMeasurement.ADR_STATE_*` bits. */
object AdrState {
    const val VALID = 1
    const val RESET = 2
    const val CYCLE_SLIP = 4
}

/** Android `GnssStatus.CONSTELLATION_*` values for the systems used here. */
object Constellation {
    const val GPS = 1
    const val GALILEO = 6
}

/** The `GnssClock` fields needed for the pseudorange; [fullBiasNanos] is null when the device does not report it. */
data class RawClock(val timeNanos: Long, val fullBiasNanos: Long?, val biasNanos: Double = 0.0)

/** The `GnssMeasurement` fields needed for the pseudorange, as plain numbers. */
data class RawMeasurement(
    val constellation: Int,
    val svid: Int,
    val timeOffsetNanos: Double,
    val receivedSvTimeNanos: Long,
    val state: Int,
    val cn0DbHz: Double,
    val pseudorangeRateMps: Double,
    val carrierFrequencyHz: Double?,          // null when not reported (then L1/E1 is assumed)
    val accumulatedDeltaRangeMeters: Double = 0.0,
    val accumulatedDeltaRangeState: Int = 0,
)

class RawEpochResult(val epoch: ObsEpoch?, val accepted: Int, val rejected: Map<String, Int>)

object RawGnss {
    const val L1_HZ = 1575.42e6
    private const val NANOS_PER_WEEK = 604800_000_000_000L
    private const val MIN_TRAVEL_S = 0.02 // GNSS signal travel time ranges from ~65 ms (zenith) to ~100 ms
    private const val MAX_TRAVEL_S = 0.5

    /**
     * Converts the raw measurements of one `GnssMeasurementsEvent` to a RINEX-style L1/E1 observation epoch.
     *
     * tRx = TimeNanos + TimeOffsetNanos - (FullBiasNanos + BiasNanos) is the receive time in the GPS time scale;
     * the pseudorange is (tRx - tTx) * c with tTx = ReceivedSvTimeNanos, both taken modulo one GPS week. The
     * receiver clock error is left in the pseudorange (it is estimated by the solver). Each pseudorange is moved
     * to the common epoch (the clock time) using the pseudorange rate.
     *
     * Only L1/E1 (1575.42 MHz) is accepted; GPS needs code lock and a known time of week, Galileo needs E1BC
     * code lock and a known/decoded time of week. The Galileo handling follows the Android documentation but
     * was not verified on a device.
     */
    fun toObsEpoch(clock: RawClock, ms: List<RawMeasurement>): RawEpochResult {
        val full = clock.fullBiasNanos ?: return RawEpochResult(null, 0, mapOf("no FullBiasNanos" to ms.size))
        val rejected = HashMap<String, Int>()
        fun reject(why: String) { rejected[why] = (rejected[why] ?: 0) + 1 }

        val base = clock.timeNanos - full                    // GPS time [ns since 1980-01-06] without sub-ns terms
        val frac = -clock.biasNanos                          // [ns]
        val week = floorDiv(base, NANOS_PER_WEEK)
        val towEpochNs = (base - week * NANOS_PER_WEEK).toDouble() + frac
        val epochTime = GpsTime(week.toInt(), 0.0).plusSeconds(towEpochNs * 1e-9)

        val sats = ArrayList<SatObs>()
        for (m in ms) {
            val sys = when (m.constellation) {
                Constellation.GPS -> GnssSystem.GPS
                Constellation.GALILEO -> GnssSystem.GALILEO
                else -> { reject("constellation"); continue }
            }
            val f = m.carrierFrequencyHz
            if (f != null && abs(f - L1_HZ) > 5e6) { reject("not L1/E1"); continue }
            val towOk = (m.state and (MeasState.TOW_DECODED or MeasState.TOW_KNOWN)) != 0
            val stateOk = when (sys) {
                GnssSystem.GPS -> (m.state and MeasState.CODE_LOCK) != 0 && towOk
                GnssSystem.GALILEO -> (m.state and MeasState.GAL_E1BC_CODE_LOCK) != 0 && towOk
            }
            if (!stateOk) { reject("state"); continue }

            // tRx of this measurement in ns of week, relative to the week of the clock.
            val diffInt = (base - week * NANOS_PER_WEEK) - m.receivedSvTimeNanos          // exact, Long
            val off = m.timeOffsetNanos + frac                                              // [ns], small
            var travelNs = diffInt.toDouble() + off
            val wk = NANOS_PER_WEEK.toDouble()
            travelNs -= floor(travelNs / wk) * wk                                           // week rollover
            val travel = travelNs * 1e-9
            if (travel < MIN_TRAVEL_S || travel > MAX_TRAVEL_S) { reject("travel time"); continue }
            val lambda = SPEED_OF_LIGHT / (f ?: L1_HZ)
            // Move from the measurement time (clock + timeOffset) back to the epoch time.
            val pr = travel * SPEED_OF_LIGHT - m.pseudorangeRateMps * m.timeOffsetNanos * 1e-9
            val adrOk = (m.accumulatedDeltaRangeState and AdrState.VALID) != 0 &&
                (m.accumulatedDeltaRangeState and (AdrState.RESET or AdrState.CYCLE_SLIP)) == 0
            sats.add(
                SatObs(
                    sys, m.svid, pr,
                    d1c = -m.pseudorangeRateMps / lambda,
                    s1c = m.cn0DbHz,
                    l1c = if (adrOk) m.accumulatedDeltaRangeMeters / lambda else null,
                ),
            )
        }
        val epoch = if (sats.isEmpty()) null else ObsEpoch(epochTime, sats)
        return RawEpochResult(epoch, sats.size, rejected)
    }

    private fun floorDiv(a: Long, b: Long) = Math.floorDiv(a, b)
}
