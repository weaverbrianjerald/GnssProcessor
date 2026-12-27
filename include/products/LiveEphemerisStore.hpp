#pragma once
/**
 * @file LiveEphemerisStore.hpp
 * @brief Singleton holding the most-recent broadcast ephemeris per satellite.
 *
 * The live-stream analogue of the SP3-backed orbit path in @c ProductCache.
 * The real-time engine pushes broadcast ephemeris decoded from RTCM
 * 1019/1020/1042/1044/1046 messages (and the receiver's own nav, see
 * @c insert); under @c network.apriori_source = @c brdc_rts the network
 * epoch loop (ApplicationNetwork.cpp) feeds staged broadcast nav records as
 * the epochs reach them.  In other post-processing runs the store is empty.
 * @c Geometry::getSatellitePV consults this store as a fallback when the
 * loaded SP3 cannot describe the query epoch.  The computed broadcast
 * position/velocity is then corrected by the SSR orbit/clock overlay in
 * @c SsrCorrectionStore, gated by the IODE this store reports: the
 * broadcast-plus-SSR baseline that PPP-RTK expects.
 *
 * The store is a separate singleton, not part of @c ProductCache, because
 * ProductCache is a load-once, atomically populated batch cache (SP3 / CLK /
 * ATX / BIA).  Broadcast ephemeris arrives continuously and is mutated from
 * the stream thread, so it has its own mutex-guarded, per-satellite
 * container, with the same design as @c SsrCorrectionStore.
 *
 * Threading: a single mutex protects the per-satellite map.  Stream pushes
 * happen on the receive thread; @c computeSatellitePV runs on the per-epoch
 * processing thread.  The lock window covers only a copy of the record;
 * the Kepler / PZ-90 integration runs outside the lock.
 */

#include "products/BroadcastEphemerisTypes.hpp"
#include <Eigen/Dense>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

namespace GnssProcessor {

/**
 * @class LiveEphemerisStore
 * @brief Per-satellite "latest broadcast ephemeris" cache, thread-safe.
 *
 * Holds a current and a previous record per satellite.  An accepted
 * @c insert replaces the current record; when its IODE differs from the
 * current one, the current record is first kept as the previous one, so an
 * IODE transition does not lose the orbit valid just before the cutover.
 * The queries use the retained version whose SSR-convention IODE matches
 * the caller's @c ssr_iode when one does, and otherwise the retained record
 * whose reference epoch (toe) is closest to the query time.
 */
class LiveEphemerisStore {
public:
    /**
     * @brief Returns the singleton instance, constructed on the first call.
     * @return Reference to the one process-wide store; never null, valid for the program lifetime.
     */
    static LiveEphemerisStore& getInstance();

    /** @brief Deleted: the singleton is not copy-constructible. */
    LiveEphemerisStore(const LiveEphemerisStore&)            = delete;
    /**
     * @brief Deleted: the singleton is not copy-assignable.
     * @return Not applicable (the operation does not exist).
     */
    LiveEphemerisStore& operator=(const LiveEphemerisStore&) = delete;
    /** @brief Deleted: the singleton is not move-constructible. */
    LiveEphemerisStore(LiveEphemerisStore&&)                 = delete;
    /**
     * @brief Deleted: the singleton is not move-assignable.
     * @return Not applicable (the operation does not exist).
     */
    LiveEphemerisStore& operator=(LiveEphemerisStore&&)      = delete;

    /// Computed satellite state from a broadcast ephemeris.
    struct SatelliteState {
        Eigen::Vector3d position{Eigen::Vector3d::Zero()};  ///< ECEF position [m].
        Eigen::Vector3d velocity{Eigen::Vector3d::Zero()};  ///< ECEF velocity [m/s].
        int             iode{-1};                            ///< IODE in the IGS-SSR matching convention (see ssrMatchIode), for the SSR orbit-overlay gate.
    };

    /**
     * @brief Insert / overwrite a satellite's broadcast ephemeris.
     *
     * Source priority, then freshest toe.  @p from_igs marks whether the record
     * came from a dedicated IGS broadcast-nav stream (RTCM, default) or the
     * receiver's own decoded/assembled nav (e.g. SBF).  The IGS stream takes
     * priority: the IGS-RTS SSR delta is computed against IGS broadcast
     * ephemeris, and even at the same IODE the receiver's fit parameters differ,
     * which makes the SSR overlay inconsistent.  While the current record is from
     * IGS, a receiver record is therefore ignored unless its toe is at least
     * 1800 s (the GLONASS nominal toe step) newer, which means the IGS feed has
     * stalled on that satellite.  A receiver record is also accepted as a
     * gap-fill when no record is held.  After the source check, an incoming
     * record whose toe is more than 1 s older than the current one is rejected;
     * an equal toe (within 1 s) or newer toe replaces it.  An IODE change keeps
     * the replaced record as "previous", so an SSR delta can re-reference across
     * a cutover.  The default @c true keeps single-source callers
     * (post-processing, tests, the all-RTCM IGS-station config, the network
     * path) on plain freshest-toe behaviour.
     *
     * @param eph      Decoded broadcast record (GPS / Galileo / BeiDou / QZSS / GLONASS); the store
     *                 keeps a copy.  A record with an empty satellite id or an unknown system is
     *                 ignored.
     * @param from_igs True (default) when the record came from a dedicated IGS broadcast-nav
     *                 stream, false when it is the receiver's own decoded nav.
     */
    void insert(const BroadcastEphemeris& eph, bool from_igs = true);

    /**
     * @brief Insert a record in transmission order.
     *
     * The transmission order is authoritative: the record replaces the current one
     * whatever its toe, and an IODE change keeps the replaced record as "previous", as
     * @ref insert does.  @ref insert's freshest-toe rule would reject a new upload whose
     * toe is 16 s earlier than the held record's (43 GPS records on DOY 129, each the
     * record the transmission-time selection stamps), so a consumer pinned to that IODE
     * would find no record.  The source-priority gate does not apply (one source).
     *
     * @param eph The record (GPS / Galileo / BeiDou / QZSS).
     */
    void insertTransmitted(const BroadcastEphemeris& eph);

    /**
     * @brief Compute the satellite ECEF position + velocity at @p time.
     * @param sat  Satellite identifier (e.g. "G01").
     * @param time Query epoch (GPS time scale).
     * @param ssr_iode SSR-convention IODE of the orbit correction to be applied;
     *         the retained version with this IODE is used when held.  -1 (default)
     *         selects the record whose toe is closest to @p time.
     * @return The computed state, or @c std::nullopt when no ephemeris is held
     *         for @p sat, when the selected record's |time − toe| exceeds the
     *         per-system fit-window limit, or when the Keplerian model yields no
     *         usable position (caller then falls through to "no orbit").
     *
     * For the Keplerian constellations the velocity is a central finite
     * difference of the position model (±0.5 s), accurate to well under the
     * SSR-correction floor and reused for the RAC orbit-frame basis.  GLONASS
     * velocity comes from the PZ-90 integration.
     */
    std::optional<SatelliteState> computeSatellitePV(
        const std::string& sat, const GnssTime& time, int ssr_iode = -1) const;

    /// Broadcast satellite-clock evaluated from the polynomial elements.
    struct SatelliteClock {
        double bias{0.0};  ///< SV clock bias [s]: af0+af1·dt+af2·dt² (GLONASS −τ+γ·dt).
        int    iode{-1};   ///< IODE in the IGS-SSR matching convention (see ssrMatchIode), for the SSR clock-delta IODE gate.
    };

    /**
     * @brief Evaluate the broadcast SV clock bias at @p time.
     * @param sat  Satellite identifier (e.g. "G01").
     * @param time Query epoch (GPS time scale).
     * @param ssr_iode SSR-convention IODE of the clock delta to be applied; the
     *         retained version with this IODE is used when held.  -1 (default)
     *         selects the record whose toe is closest to @p time.
     * @return The clock bias and originating IODE, or @c std::nullopt when no
     *         ephemeris is held for @p sat or the selected record's
     *         |time − toe| exceeds the per-system fit-window limit (caller then
     *         keeps its prior value).
     *
     * The Keplerian constellations return @c af0+af1·dt+af2·dt² with
     * @c dt = (t − toc) reduced on the satellite's native scale (BeiDou on BDT,
     * as in @c keplerPosition, so the clock and orbit scales agree); GLONASS
     * returns @c −τ_n+γ_n·(t−t_b).  The periodic relativistic term and the
     * group delay (TGD/BGD) are excluded on purpose: the relativistic term is
     * applied separately downstream, and TGD is structurally absent from the
     * ionosphere-free combination this pipeline forms.  This matches the
     * precise-CLK convention, so the broadcast value is a drop-in baseline for
     * the SSR clock delta.
     */
    std::optional<SatelliteClock> computeSatelliteClock(
        const std::string& sat, const GnssTime& time, int ssr_iode = -1) const;

    /**
     * @brief Metres of broadcast-clock discontinuity between the default-selected
     *        held ephemeris and the version @p old_iode, evaluated at @p time:
     *        @c c·(bias_new − bias_old).
     *
     * The network PPP-RTK producer (RTF-2, @c network.apriori_source =
     * @c brdc_rts) estimates each satellite clock as Δδtˢ relative to the
     * broadcast a-priori clock of the ephemeris version its geometry currently
     * uses.  When that version rolls (old IODE → new IODE), the a-priori jumps by
     * this amount while the true satellite clock is continuous, so the estimable
     * Δδtˢ is re-based by @c −(this) to keep referencing the same satellite.
     * This is the driver's deterministic eph-cutover re-level; it emits no
     * discontinuity bump because the consumer reconstructs @c brdc(new_iode)+C0.
     *
     * Uses the same pinned-version retention as @ref GnssProcessor::LiveEphemerisStore::computeSatelliteClock "computeSatelliteClock":
     * @c bias_new comes from the default selection (the held record whose toe is
     * closest to @p time, normally the newest), and @c bias_old from the record
     * whose SSR-match IODE equals @p old_iode (current or previous).  Both biases
     * are evaluated at @p time, so a non-zero @c af1/af2 is honoured.  Returns 0
     * when the default selection already carries @p old_iode.
     *
     * @param sat      Satellite id ("G01").
     * @param time     Epoch to evaluate both clock polynomials at.
     * @param old_iode The SSR-convention IODE the carried Δδtˢ is referenced to.
     * @return c·(bias_new − bias_old) in metres; @c std::nullopt when no usable
     *         ephemeris is held for @p sat (none, or outside the fit-window
     *         limit), or when @p old_iode is no longer retained (current/previous).
     *         On nullopt the caller forces a per-satellite discontinuity instead
     *         of re-leveling against an unknown baseline.
     */
    std::optional<double> ephCutoverShiftMetres(const std::string& sat,
                                                const GnssTime& time, int old_iode) const;

    /**
     * @brief The step a broadcast record change puts on a network clock estimated against the
     *        broadcast orbit and clock (@c brdc_rts), in metres: the old record's clock less the
     *        new one's, plus the new record's orbit less the old one's along the radial direction.
     *
     * Under @c brdc_rts the producer re-levels its clock by the clock difference at the cut-over
     * (@ref ephCutoverShiftMetres), and its geometry moves to the new record's orbit, whose
     * radial change the clock absorbs (a range longer by the radial change reads as a later
     * satellite clock).  A user adds the new record's clock and computes the new record's orbit,
     * so the level it reads did not move by this step.  The emitter's continuity tests re-base
     * their stored clock baselines by it (NetworkSatSolution::record_step_m).  The radial part
     * stands for the line of sight of every station (cosine of the off-nadir angle at least 0.97
     * for GPS and Galileo).  Both records must be held (current or previous) and are evaluated
     * at @p time.
     *
     * @param sat          Satellite id ("G01").
     * @param time         The emission epoch.
     * @param old_iode     The SSR-convention IODE of the satellite's previous emission.
     * @param new_iode     The SSR-convention IODE stamped at this emission.
     * @param orbit_radial Whether the orbit's radial change is part of the step: true where the orbit
     *                     follows the record (@c brdc_rts, the "brdc:" products), false where only the
     *                     clock does ("sp3+brdc:" products, whose orbit is the precise one).
     * @return The step (m); @c std::nullopt when either record is not held or the satellite
     *         has no usable record.
     */
    std::optional<double> recordStepMetres(const std::string& sat, const GnssTime& time, int old_iode,
                                           int new_iode, bool orbit_radial = true) const;

    /// @brief Signed age (seconds, query − toe) of the closest-toe held
    ///        ephemeris for @p sat, or @c std::nullopt when none is held.
    ///
    /// A cheap freshness probe (no orbit integration) used by the real-time BSSD
    /// pivot selector to avoid seating a satellite whose ephemeris is much staler
    /// than its constellation peers as the pivot.  |age| is the broadcast
    /// extrapolation magnitude; smaller is a better pivot anchor.
    ///
    /// @param sat  Satellite identifier (e.g. "G01").
    /// @param time Query epoch (GPS time scale).
    /// @return Query time minus the toe of the held record closest in toe to @p time, in seconds
    ///         (positive when the record is older than the query); @c std::nullopt when no
    ///         ephemeris is held for @p sat.  No fit-window limit is applied.
    std::optional<double> toeAgeSeconds(const std::string& sat, const GnssTime& time) const;

    /**
     * @brief A record's issue of data in the IGS-SSR matching convention.
     *
     * The value the store reports as @c SatelliteClock::iode for @p eph: GPS / QZSS the
     * 8-bit IODE, Galileo the low 8 bits of IODnav, BeiDou mod(toe / 720, 240).  Exposed
     * so a caller that selects a record itself (the broadcast clock a priori) can
     * stamp the wire with the value the consumer's IODE pin compares against.
     *
     * @param eph A decoded broadcast record.
     * @return Its SSR-convention IODE (-1 when the record carries none).
     */
    static int ssrIode(const BroadcastEphemeris& eph);

    /// A held record together with the stream it came from.
    struct SelectedRecord {
        BroadcastEphemeris eph;            ///< The record, copied out of the store.
        bool               from_igs{true}; ///< True: a dedicated IGS broadcast-nav stream; false: the receiver's own nav.
    };

    /**
     * @brief The record @ref computeSatellitePV uses for @p sat at @p time, with its source.
     *
     * The same selection (the version matching @p ssr_iode when held, otherwise the
     * record whose toe is closest to @p time) and the same fit-window guard, so a
     * record the orbit query would reject is not reported.  No logging.
     *
     * @param sat      Satellite identifier (e.g. "E23").
     * @param time     Query epoch (GPS time scale).
     * @param ssr_iode SSR-convention IODE of the orbit correction to be applied, or -1.
     * @return The record and its source, or @c std::nullopt when none is held or the
     *         selected one is beyond its fit window.
     */
    std::optional<SelectedRecord> selectedRecord(const std::string& sat, const GnssTime& time,
                                                 int ssr_iode = -1) const;

    /// A record's satellite state at one epoch.
    struct RecordState {
        Eigen::Vector3d position{Eigen::Vector3d::Zero()};  ///< ECEF position [m].
        double          clock_bias_s{0.0};                  ///< Broadcast SV clock bias [s], as @ref computeSatelliteClock reports it.
    };

    /**
     * @brief Evaluate one record at @p time: position and broadcast clock bias.
     *
     * The orbit and clock models of @ref computeSatellitePV and
     * @ref computeSatelliteClock applied to a record the caller holds, with no store
     * access and no fit-window guard (see @ref withinFitWindow).
     *
     * @param eph  The record.
     * @param time Evaluation epoch (GPS time scale).
     * @return The state, or @c std::nullopt when the orbit model yields no usable position.
     */
    static std::optional<RecordState> evaluateRecord(const BroadcastEphemeris& eph,
                                                     const GnssTime& time);

    /**
     * @brief Whether @p time lies within the record's usable fit window, the limit the
     *        store's queries apply (|time − toe| at most the per-system maximum age).
     * @param eph  The record.
     * @param time Query epoch (GPS time scale).
     * @return True when the record may be evaluated at @p time.
     */
    static bool withinFitWindow(const BroadcastEphemeris& eph, const GnssTime& time);

    /// @brief True iff no ephemeris has been inserted.
    /// @return True when no satellite has a held record (initially, and after @ref clear).
    bool isEmpty() const;

    /// @brief Number of satellites with at least one ephemeris.
    /// @return Count of distinct satellites held (one per satellite, whether or not a previous
    ///         record is also retained); 0 when @ref isEmpty is true.
    std::size_t size() const;

    /// Drop every record.
    void clear();

    /// @brief Snapshot of the GLONASS FDMA channel assignments currently held
    /// (satellite id "R01" → channel k, -7..+6) from the broadcast
    /// @c freq_channel of each GLONASS satellite's current record.  The real-time engine feeds this to
    /// @c PppModel so per-satellite GLONASS wavelengths resolve from the live
    /// stream rather than the hard-coded default table.  Empty when no GLONASS
    /// ephemeris is held.
    ///
    /// @return Map keyed by GLONASS satellite id (e.g. "R01") to its FDMA frequency channel
    ///         number k; a copy, so it stays valid after later inserts.  Empty when no GLONASS
    ///         ephemeris is held.
    std::map<std::string, int> glonassFreqChannels() const;

    /**
     * @brief Which Galileo navigation message the store accepts.
     *
     * The IGS merged navigation files and streams carry two Galileo messages per upload: F/NAV, whose clock
     * refers to the (E1, E5a) ionosphere-free pair, and I/NAV, whose clock refers to (E1, E5b).  The two share
     * IODnav and differ in the clock by the group delay difference (0.2 m median, up to 0.6 m, IGS files of
     * 2026 days 316 and 318).  A network whose a priori is the broadcast orbit and clock (@c brdc_rts) and the
     * users of its products must evaluate the same message, so both set the store to one source.
     */
    enum class GalileoNavSource {
        Any,   ///< Every Galileo record is accepted (the default: the freshest toe wins, an equal toe overwrites).
        FNav   ///< Only Galileo records whose data-source word marks F/NAV (bit 1, E5a-I) are accepted.
    };

    /**
     * @brief Set which Galileo navigation message @ref insert and @ref insertTransmitted accept.
     *
     * With @c FNav a Galileo record whose data-source word is absent (the RTCM decoders carry none) or does
     * not mark F/NAV is ignored and counted (@ref galileoSourceRejected).  Records already held are kept.
     * Configuration: survives @ref clear.  The default @c Any leaves the store as it was.
     *
     * @param source The accepted source.
     */
    void setGalileoSource(GalileoNavSource source);

    /// @brief The accepted Galileo navigation message (see @ref setGalileoSource).
    /// @return The source.
    GalileoNavSource galileoSource() const;

    /// @brief Galileo records ignored for their source since the last @ref setGalileoSource.
    /// @return The count.
    std::size_t galileoSourceRejected() const;

    /**
     * @brief Whether a record is a Galileo F/NAV record (data-source bit 1, E5a-I).
     * @param eph The record.
     * @return True for a Galileo record whose data-source word is present and marks F/NAV.
     */
    static bool isGalileoFnav(const BroadcastEphemeris& eph);

    /**
     * @brief The name of a source for logs and the network product's S line ("any", "fnav").
     * @param source The source.
     * @return A static string.
     */
    static const char* galileoSourceName(GalileoNavSource source);

    /**
     * @brief Keep a third, earlier record per satellite, which only an IODE match selects.
     *
     * On an IODE change the store demotes the current record to "previous"; with this setting on, the previous
     * record it replaces is kept as the earlier one instead of being dropped.  The closest-toe pick still chooses
     * between current and previous only; @c pickForSsr (the clock and orbit queries with an IODE) also finds the
     * earlier record.  For the user of a broadcast-referenced network wire whose store runs ahead of the network:
     * when two records arrive within the network's switch delay, the record the network stamps is the store's third
     * newest.  Configuration: survives @ref clear.  Off (the default) leaves the store as it was.
     *
     * @param keep True to keep the earlier record.
     */
    void setKeepEarlierRecord(bool keep);

    /// @brief Whether the store keeps a third, earlier record (see @ref setKeepEarlierRecord).
    /// @return The setting.
    bool keepEarlierRecord() const;

    /**
     * @brief Accept or ignore the receiver's own records (@ref insert with @c from_igs false) of every system but
     *        GLONASS.
     *
     * For the live user of a network wire that carries its stamped broadcast records (the A records,
     * @c network.emit_brdc_records): the store then holds the network's records only, inserted by
     * @ref insertTransmitted, so a receiver record of a newer upload cannot take a satellite over while the network
     * still stamps the earlier one.  GLONASS records, which no such wire carries, are still accepted.  An ignored
     * record is counted (@ref receiverRecordsIgnored).  Configuration: survives @ref clear.  True (the default)
     * leaves the store as it was.
     *
     * @param accept False to ignore the receiver's records.
     */
    void setReceiverRecords(bool accept);

    /// @brief Whether the store accepts the receiver's own records (see @ref setReceiverRecords).
    /// @return The setting.
    bool receiverRecords() const;

    /// @brief Receiver records ignored under @ref setReceiverRecords (false) since the setting was last made.
    /// @return The count.
    std::size_t receiverRecordsIgnored() const;

private:
    /// True when @p eph is a Galileo record the source setting excludes (counted).  Caller holds the mutex.
    bool rejectForSource_(const BroadcastEphemeris& eph);

    LiveEphemerisStore() = default;
    ~LiveEphemerisStore() = default;

    struct SatRecord {
        BroadcastEphemeris                current;
        std::optional<BroadcastEphemeris> previous;
        /// True when @c current came from a dedicated IGS broadcast-nav stream
        /// (priority source); false when it came from the receiver's own nav.  Used
        /// by insert() so a receiver record replaces an IGS one only when its toe
        /// is at least 1800 s newer.
        bool                              current_from_igs{true};
        /// The source of @c previous, carried over from @c current_from_igs when the
        /// current record is demoted.
        bool                              previous_from_igs{true};
        /// The record @c previous replaced, kept only while @ref setKeepEarlierRecord is on; found only by an IODE
        /// match (@c pickForSsr), never by the closest-toe pick.
        std::optional<BroadcastEphemeris> earlier;
        /// The source of @c earlier, carried over from @c previous_from_igs.
        bool                              earlier_from_igs{true};
    };

    /// Demote the current record of @p rec to previous (and, when kept, the previous to earlier).  Caller holds the
    /// mutex.
    void demote_(SatRecord& rec) const;

    /// Broadcast SV clock bias of a Keplerian or GLONASS record at @p time [s].
    static double clockBias(const BroadcastEphemeris& eph, const GnssTime& time);

    /// Pick current vs previous by reference-epoch proximity to @p time.
    static const BroadcastEphemeris& pick(const SatRecord& rec, const GnssTime& time);

    /// Pick the retained version (current or previous) whose SSR-convention IODE
    /// equals @p ssr_iode, so an SSR delta re-references to the ephemeris version
    /// it was computed for across a cutover desync.  Falls back to @c pick() when
    /// @p ssr_iode < 0 or neither held version matches (in the latter case the
    /// caller's IODE gate then drops the satellite).
    static const BroadcastEphemeris& pickForSsr(const SatRecord& rec,
                                                const GnssTime& time, int ssr_iode);

    /// Keplerian ECEF position (GPS/Galileo/BeiDou/QZSS) at @p time.
    static Eigen::Vector3d keplerPosition(const BroadcastEphemeris& eph, const GnssTime& time);

    /// GLONASS PZ-90 ECEF state (position + velocity) at @p time.
    static SatelliteState glonassState(const BroadcastEphemeris& eph, const GnssTime& time);

    mutable std::mutex                          mutex_;
    std::unordered_map<std::string, SatRecord>  by_sat_;
    GalileoNavSource                            galileo_source_{GalileoNavSource::Any};  ///< Configuration: survives clear().
    std::size_t                                 galileo_source_rejected_{0};             ///< Records ignored for their source.
    bool                                        keep_earlier_{false};                    ///< Configuration: survives clear().
    bool                                        receiver_records_{true};                 ///< Configuration: survives clear().
    std::size_t                                 receiver_records_ignored_{0};            ///< Receiver records ignored by that setting.
};

} // namespace GnssProcessor
