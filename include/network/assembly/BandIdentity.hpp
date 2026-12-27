#pragma once
/**
 * @file BandIdentity.hpp
 * @brief The check of a station's band identity at the network's input: does each band carry the frequency its
 *        columns name?
 *
 * ### Problem addressed
 *
 * A receiver, or the software that writes its file, can put another band's measurements in a band's columns.  The
 * network then models them with the wrong frequency.  The error is a slow one (the slant ionosphere's factor is
 * wrong), so no slip detector and no residual test sees it soon, while it enters the corrections of every satellite
 * the station tracks.  A network station did this on 2026 days 154 and 155, with Galileo E6 in the E5a columns.
 *
 * ### The judgement
 *
 * A carrier's Doppler is proportional to its frequency.  For a satellite on two bands the ratio of the Dopplers is
 * therefore the ratio of the frequencies, whatever the satellite, the receiver and their clocks do:
 * @ref bandIdentityResidual is the difference of the two ratios.  The bands are those the station's model has chosen
 * (@c PppModel::latchedCanonicalPhaseOnBandDigit): the lowest is the reference, each other one is judged against it.
 *
 * This is the Doppler trigger (@c network.band_identity.doppler, on by default).  A second trigger reads a third
 * carrier, for the many stations without a second-band Doppler (network/assembly/BandIdentityThird.hpp;
 * @c third_band, off by default).
 *
 * A line of sight fails above @c network.band_identity.doppler_bound.  It is not judged when a Doppler is missing or
 * zero, or when the reference's is under @c min_doppler_hz.  An epoch fails for the constellation when any line of
 * sight fails; it is clean when @ref kBandIdentityCleanSats or more are judged and none fails.
 *
 * ### The response
 *
 * Under @c response @c park the constellation leaves the network at that station once its run of failing epochs is
 * @c fail_span_s old, or at once when the third-band trigger fires, and returns once its run of clean epochs is
 * @c return_span_s old (@ref bandIdentityStep).  At the
 * parking edge everything the station carries for the constellation is erased, its held integers included.  The time
 * reference (GPS) is never parked alone: without it the station's clock and its other constellations' offsets are one
 * unknown, so a failing time reference parks the whole station.  The offset the station's position has learned
 * (@c network.station_position_prior) crosses that park: it belongs to the station, not to the measurements that left.
 * The position comes back at the coordinate it had, held plus learned, at a sigma of at most its birth sigma.
 *
 * ### Where it acts
 *
 * After the other admissions and before the epoch is formed, on their contract: a withheld record is absent for
 * everything downstream, exactly as if the RINEX record were missing.  This seam alone goes on reading it, which is
 * how a parked constellation comes back.  The held-out consumer is not touched: the seam walks the producer roster.
 *
 * ### Both edges are events
 *
 * @c ADMISSION rows: @c band_identity_fail and @c band_identity_pass where a satellite starts and stops failing (with
 * @c trace), @c band_identity_third_fire and @c band_identity_third_pass where the third-band trigger starts and stops
 * firing at a station (no row of either pair while the constellation or the whole station is parked),
 * @c band_identity_park and @c band_identity_return.  The run-end
 * report names the stations that failed, and counts those that could not be judged.
 *
 * ### Byte-identity when off
 *
 * With neither key on, the seam returns the caller's own epoch on its first statement, and the parser keeps no
 * Doppler.  Not fingerprinted.
 */

#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "common/GnssTypes.hpp"      // System
#include "network/assembly/BandIdentityThird.hpp"   // BandIdentityThird, ThirdBandTally

namespace GnssProcessor {

    struct NetworkBandIdentityConfig;   // config/BandIdentityConfig.hpp
    struct NetworkRun;                  // network/driver/Run.hpp
    struct NetworkRunEndView;           // network/runend/RunEnd.hpp
    struct RinexObservation;            // rinex/RinexParser.hpp
    struct SyncedEpoch;                 // rinex/MultiRinexSync.hpp
    namespace net { struct BandIdentityMemo; }   // network/state/Entities.hpp

    /// The satellites of a constellation that must be judged, none failing, for an epoch to count as clean.
    inline constexpr int kBandIdentityCleanSats = 3;

    /**
     * @brief How far one line of sight's ratio of Dopplers is from the ratio of the two frequencies.
     *
     * Pure: D2 / D1 - F2 / F1, with the Dopplers of the two signals (the phase codes with D for L) and the nominal
     * frequencies of their bands.
     *
     * @param obs            One satellite's record of the epoch.
     * @param ref_phase      The reference band's phase signal ("L1C").
     * @param phase          The judged band's phase signal ("L5Q").
     * @param min_doppler_hz The smallest reference Doppler that is judged (Hz).
     * @return The difference of the ratios; none when a Doppler is missing, zero or not finite, when the reference's is
     *         under the floor, or when a frequency is unknown.
     */
    std::optional<double> bandIdentityResidual(const RinexObservation& obs, const std::string& ref_phase,
                                               const std::string& phase, double min_doppler_hz);

    /// The edge one epoch crossed for one constellation at a station.
    enum class BandIdentityEdge {
        None,     ///< No edge.
        Park,     ///< The constellation leaves the network from this epoch on.
        Return,   ///< It is back from this epoch on.
    };

    /**
     * @brief Advance one constellation's runs of failing and clean epochs by one epoch.
     *
     * Called only at an epoch at which the station has records of the constellation: without data both runs stand, so
     * their spans run on through a gap.
     *
     * - A failing epoch extends the failing run (or begins it) and ends the clean one.  It parks the constellation,
     *   under @c response @c park, when the run began @c fail_span_s ago or longer.
     * - An epoch judged without a failure ends the failing run.  With @ref kBandIdentityCleanSats or more judged it
     *   extends the clean run (or begins it), and a parked constellation returns when that run began
     *   @c return_span_s ago or longer; with fewer the clean run ends.
     * - An epoch with nothing judged leaves the failing run and ends the clean one.
     * - The third-band trigger: a fire ends the clean run and parks at once; a pass, or a fire that another witness
     *   cleared, makes an epoch without a failure a clean one.
     *
     * @param memo   The constellation's memory at the station.  // written
     * @param judged The satellites judged at this epoch.
     * @param failed The satellites of them that failed.
     * @param now_s  The epoch (continuous GPS seconds).
     * @param cfg    The settings.
     * @param third  What the third-band trigger says of the epoch.
     * @return The edge crossed.
     */
    BandIdentityEdge bandIdentityStep(net::BandIdentityMemo& memo, int judged, int failed, double now_s,
                                      const NetworkBandIdentityConfig& cfg,
                                      BandIdentityThird third = BandIdentityThird::Silent);

    /// One constellation at one station, over the run: the report's row.
    struct BandIdentityTally {
        long long epochs{ 0 };           ///< Epochs with records of the constellation.
        long long epochs_judged{ 0 };    ///< Of them, those at which the Doppler trigger judged a satellite.
        long long los_judged{ 0 };       ///< Lines of sight judged, summed over the epochs.
        long long los_failed{ 0 };       ///< Of them, those that failed.
        std::set<std::string> sats_failed;   ///< The satellites that failed at least once.
        double    max_abs{ 0.0 };        ///< The largest absolute difference of the ratios.
        std::string max_sat;             ///< Its satellite.
        double    first_fail_tow{ -1.0 };    ///< The first failing epoch (GPS time of week, s; -1: none).
        double    last_fail_tow{ -1.0 };     ///< The last failing epoch (GPS time of week, s; -1: none).
        double    longest_fail_s{ 0.0 };     ///< The longest unbroken run of failing epochs, first to last (s).
        long long longest_fail_epochs{ 0 };  ///< The most failing epochs of one run.
        long long parks{ 0 };            ///< Parking edges.
        long long returns{ 0 };          ///< Returning edges.
        long long epochs_parked{ 0 };    ///< Epochs at which its records were withheld.
        long long records_withheld{ 0 }; ///< Records withheld.
        long long carries_erased{ 0 };   ///< Carried entries and chain memory cells erased at its parking edges.
        long long links_released{ 0 };   ///< Held integers released at its parking edges.
        ThirdBandTally third;            ///< The third-band trigger's part.
    };

    /**
     * @brief Apply the check to this epoch's observations.
     *
     * @param run     The run (network/driver/Run.hpp).  Read: run.config, run.log, run.setup.stations.  Written:
     *                run.ctx (the counters, the station's memory and, at a parking edge, what the station carries for
     *                the constellation), run.traces (event rows).
     * @param se_in   The epoch as it reaches the seam (after the second-band admission).
     * @param scratch Caller-owned buffer that receives the pruned copy.
     * @return @p se_in itself when the check is off or nothing is withheld at this epoch (no copy is taken), otherwise
     *         @p scratch without the withheld records.
     *
     * @note @p scratch must outlive the returned reference for the whole epoch body; declare it immediately before the
     *       call.
     */
    const SyncedEpoch& networkBandIdentity(NetworkRun& run, const SyncedEpoch& se_in, SyncedEpoch& scratch);

    /**
     * @brief Run-end report: the band identity check.
     *
     * Gate: silent unless @c network.band_identity.trace or @c response is on.  For each trigger that is on, one line
     * per constellation (the stations judged, the largest difference, the count of stations that could not be judged;
     * for the third band also each station's share of judged epochs); one line per constellation that names the stations
     * the Doppler does not judge and those no trigger does; and lines for each constellation at a station that failed,
     * with its edges and the trigger that made them.
     *
     * @param v The run at its end (network/runend/RunEnd.hpp).
     * @return 0 (this report does not set the exit code).
     */
    int networkBandIdentityRunEnd(const NetworkRunEndView& v);

    /// @brief Run-scope counters of BandIdentity, a base of NetworkServiceCounters (network/state/RunContext.hpp).
    struct BandIdentityCounters {
        /// (station roster index, constellation) to its tally.  Empty unless the check runs.
        std::map<std::pair<int, System>, BandIdentityTally> bid;
    };

} // namespace GnssProcessor
