#pragma once
/**
 * @file SsrCorrectionStore.hpp
 * @brief Singleton holding the most-recent SSR corrections per satellite.
 *
 * Sits beside @c ProductCache.  ProductCache holds static / batch products
 * (SP3 orbits, RINEX-CLK clocks, ATX antennas, BIA biases, ERP polar
 * motion).  SsrCorrectionStore holds streaming SSR overlays that the
 * realtime engine pushes from decoded RTCM 1057-1068 / 1240-1270 / 4076
 * frames.  Consumers (@c Geometry::getSatellitePV,
 * @c GnssCorrections::getSatelliteClockCorrection,
 * @c MeasurementModel) query the store and apply corrections on top of
 * the broadcast / SP3 baseline.  When the store is empty, all queries
 * return "no correction" and the caller falls through to broadcast-only.
 *
 * Threading: a single mutex protects the per-satellite map.  Real-time
 * pushes happen on the NTRIP receive thread; engine queries happen on
 * the per-epoch processing thread.  The mutex window covers a copy of
 * the @c SatRecord, so query callers do not hold the lock during the
 * subsequent RAC-to-ECEF transform.
 */

#include "rtcm/RtcmTypes.hpp"
#include "products/SignalDeclaration.hpp"   // declared signal roster
#include <Eigen/Dense>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

namespace GnssProcessor {

/**
 * @brief Per-epoch status heartbeat of the network producer (RTA-10).
 *
 * Parsed from the product file's positional @c H record
 * (@c H,week,tow,status,sigma0,n_sats_published,withheld).  The producer writes
 * the record every epoch when @c network.emit_epoch_status_record is armed,
 * fully withheld epochs included (those carry no @c E line).  The real-time
 * product-tail wiring pushes it into the consumer's @c SsrCorrectionStore, so
 * the engine can distinguish "the producer withheld this epoch" from "the
 * producer stopped".  Gating measurement usage on producer status is out of
 * scope here (RTF-9).
 */
struct NetworkProducerStatus {
    /// Producer disposition of one epoch.  @c Unknown is an unrecognized status
    /// token from a newer producer; it is surfaced and is not fatal.
    enum class State { Ok, Partial, WithheldSigma0, WithheldGate, WithheldShGate, Unknown };

    GnssTime    time{0, 0.0};          ///< Content epoch the heartbeat describes.
    State       state{State::Unknown}; ///< Epoch disposition.
    double      sigma0{0.0};           ///< Global within-epoch σ̂0 (0 = unavailable).
    int         n_sats_published{0};   ///< Satellites in the emitted epoch (0 on a withhold).
    /// Semicolon-joined withheld constellation letters (e.g. "C;R"); "-" when
    /// none; "*" on a whole-epoch withhold.
    std::string withheld{"-"};

    /// @brief Map a wire status token ("ok", "partial", "withheld_sigma0",
    /// "withheld_gate", "withheld_sh") to its @ref State.  Any other token maps
    /// to @c Unknown (a token from a newer producer; not fatal).
    /// Operator-facing semantics per state: `docs/rt_service_operations.md` §2.1.
    ///
    /// @param token Status field of the @c H record as written by the producer; compared
    ///              exactly (case-sensitive, no trimming).
    /// @return The matching @ref State, or @c Unknown for any token not listed above.
    static State parseState(const std::string& token);
    /// @brief Inverse of @ref parseState (@c Unknown → "unknown").
    ///
    /// @param s Epoch disposition to name.
    /// @return Static string literal holding the wire token of @p s; never null and never
    ///         to be freed.
    static const char* stateName(State s);
};

/**
 * @class SsrCorrectionStore
 * @brief Per-satellite "latest SSR record" cache, thread-safe.
 *
 * Records are keyed by satellite ID (e.g. "G01", "E11").  Each push
 * overwrites the previous value of that record type for that satellite.
 * Lookups are by satellite + maximum acceptable age in seconds; stale
 * records are reported as missing.
 */
class SsrCorrectionStore {
public:
    /// @brief Returns the process-wide singleton instance (used by the live real-time
    /// pipeline).  Construction is the first call.
    ///
    /// @return Reference to the single shared store; valid for the life of the process.
    static SsrCorrectionStore& getInstance();

    /// @brief Default-constructible, so a caller can own a local instance instead of
    /// the process-wide singleton.  The network product emitter's closed-loop
    /// test (and future producer/consumer store injection) uses an owned instance
    /// to stay isolated from global state: a producer does not share the store it
    /// consumes from, and unit tests do not write into the singleton.
    SsrCorrectionStore() = default;
    /** @brief Destroy the store and every record it holds. */
    ~SsrCorrectionStore() = default;

    /** @brief Deleted: the store owns a mutex and is shared by reference, never copied. */
    SsrCorrectionStore(const SsrCorrectionStore&)            = delete;
    /**
     * @brief Deleted: copy assignment is not supported (the store owns a mutex).
     * @return Not applicable; the operator cannot be called.
     */
    SsrCorrectionStore& operator=(const SsrCorrectionStore&) = delete;
    /** @brief Deleted: the store owns a mutex and is shared by reference, never moved. */
    SsrCorrectionStore(SsrCorrectionStore&&)                 = delete;
    /**
     * @brief Deleted: move assignment is not supported (the store owns a mutex).
     * @return Not applicable; the operator cannot be called.
     */
    SsrCorrectionStore& operator=(SsrCorrectionStore&&)      = delete;

    // -----------------------------------------------------------------
    // Push API.  Each method overwrites that satellite's previous record
    // of the same type and replaces the satellite's shared header.
    // @p header carries the SSR epoch and IOD-SSR shared by every
    // per-satellite record in the message.
    // -----------------------------------------------------------------
    /**
     * @brief Store the latest orbit correction of one satellite.
     * @param rec    RAC orbit correction; keyed by @c rec.sat and replaces that satellite's
     *               previous orbit record.
     * @param header Message header (SSR epoch, IOD-SSR, provider) that replaces the
     *               satellite's shared header.
     */
    void pushOrbit(const SsrOrbitCorrection& rec, const SsrHeader& header);
    /**
     * @brief Store the latest clock correction (polynomial) of one satellite.
     * @param rec    Clock polynomial; keyed by @c rec.sat and replaces that satellite's
     *               previous clock record.
     * @param header Message header (SSR epoch, IOD-SSR, provider) that replaces the
     *               satellite's shared header.
     */
    void pushClock(const SsrClockCorrection& rec, const SsrHeader& header);
    /**
     * @brief Store the latest combined orbit and clock correction of one satellite.
     * @param rec    Combined correction; keyed by @c rec.sat and replaces that satellite's
     *               previous combined record.  While fresh it takes precedence over the
     *               separate orbit and clock records in getOrbitClock().
     * @param header Message header (SSR epoch, IOD-SSR, provider) that replaces the
     *               satellite's shared header.
     */
    void pushCombined(const SsrCombinedCorrection& rec, const SsrHeader& header);
    /**
     * @brief Store the latest code biases of one satellite.
     * @param rec    Per-signal code biases (RINEX obs code to metres); keyed by @c rec.sat
     *               and replaces that satellite's previous code-bias record as a whole.
     * @param header Message header (SSR epoch, IOD-SSR, provider) that replaces the
     *               satellite's shared header.
     */
    void pushCodeBias(const SsrCodeBias& rec, const SsrHeader& header);
    /**
     * @brief Store the latest phase biases of one satellite.
     * @param rec    Per-signal phase-bias entries with the yaw metadata; keyed by @c rec.sat
     *               and replaces that satellite's previous phase-bias record as a whole.
     * @param header Message header (SSR epoch, IOD-SSR, provider) that replaces the
     *               satellite's shared header.
     */
    void pushPhaseBias(const SsrPhaseBias& rec, const SsrHeader& header);
    /**
     * @brief Store the latest User Range Accuracy value of one satellite.
     * @param rec    URA 1-sigma in metres; keyed by @c rec.sat and replaces that
     *               satellite's previous URA record.
     * @param header Message header (SSR epoch, IOD-SSR, provider) that replaces the
     *               satellite's shared header.
     */
    void pushUra(const SsrUra& rec, const SsrHeader& header);
    /// @brief Push a per-satellite slant-iono supply record.  Unlike the other push*
    /// methods this takes no @c SsrHeader: the channel is an in-process consumer
    /// supply that carries its own @c received_time for the freshness gate, and
    /// it leaves the shared @c SatRecord header alone, because @c emitToStore has
    /// already stamped that header with the real IOD-SSR / provider for the same
    /// satellite.
    ///
    /// @param rec Slant delay on GPS L1 and its per-LOS 1-sigma; keyed by @c rec.sat and
    ///            replaces that satellite's previous slant-iono record.
    void pushSlantIono(const SsrSlantIono& rec);
    /**
     * @brief Store the latest high-rate clock delta of one satellite.
     * @param rec    Additive clock delta in metres; keyed by @c rec.sat and replaces that
     *               satellite's previous high-rate record.  It applies only on top of the
     *               clock message of the same IOD-SSR that it refines (see getOrbitClock()).
     * @param header Message header (SSR epoch, IOD-SSR, provider) that replaces the
     *               satellite's shared header.
     */
    void pushHighRateClock(const SsrHighRateClock& rec, const SsrHeader& header);

    /**
     * @brief Aggregated orbit + clock correction for one satellite.
     *
     * Built on demand by merging the satellite's most recent orbit
     * (or combined) record with its most recent clock record.  When a
     * combined record is present and not stale, it wins over separate
     * orbit + clock messages.
     */
    struct OrbitClockCorrection {
        Eigen::Vector3d delta_rac{Eigen::Vector3d::Zero()};      ///< Radial / along-track / cross-track delta (m).
        Eigen::Vector3d delta_rac_dot{Eigen::Vector3d::Zero()};  ///< RAC velocity delta (m/s).
        double          c0{0.0};                                  ///< Clock C0 (m).
        double          c1{0.0};                                  ///< Clock C1 (m/s).
        double          c2{0.0};                                  ///< Clock C2 (m/s^2).
        double          hr_clock{0.0};                            ///< High-rate clock delta (m) of the high-rate message that refines the merged clock message (same IOD-SSR, epoch inside its update interval); 0 otherwise.
        GnssTime        epoch_time{0, 0.0};                       ///< Reference time t0 of the clock correction (@ref GnssProcessor::ssrReferenceTime "ssrReferenceTime": SSR epoch plus half the update interval); dt base for applyClockToBias.
        GnssTime        orbit_epoch_time{0, 0.0};                 ///< Reference time t0 of the orbit correction (@ref ssrReferenceTime); dt base for applyOrbitToPosition (equals epoch_time for a combined record).
        int             iode{-1};                                 ///< Broadcast IODE the orbit applies to; -1 = unknown, which keeps iodeMatches() permissive. A standalone clock subtype carries no orbit IODE and leaves this at -1 (see getOrbitClock; RT0-1).
        /// Broadcast IODE the clock C0 is referenced to (IGS-SSR matching
        /// convention).  Distinct from @c iode, the orbit anchor.  A standard SSR
        /// clock carries no independent IODE, so this inherits the paired orbit's
        /// @c iode, which reproduces the earlier gate that keyed the clock on
        /// @c iode exactly.  The @c brdc_rts network producer stamps its own value
        /// (SsrClockCorrection.iode ≥ 0), which then takes precedence.
        /// -1 = unknown (permissive).  GnssCorrections gates clock application on
        /// @c iodeMatches(brdc_iode, clock_iode); orbit application stays on @c iode.
        /// (RTF-2)
        int             clock_iode{-1};
        /// Orbit coherence echo carried from the winning clock / combined record:
        /// the IOD-SSR and content epoch of the RTS orbit the clock was estimated
        /// against.  Default -1 / {0,0} = not stamped.  Read by the consumer
        /// echo check (@ref checkOrbitEcho).  (RTF-2)
        int             orbit_iod_ssr{-1};
        /// SSR content epoch of that same orbit (the other half of the echo; compared
        /// against the applied orbit's reference time under the armed skew budget).
        /// {0, 0} = not stamped.
        GnssTime        orbit_epoch{0, 0.0};
        /// IOD-SSR of the orbit record merged into this correction
        /// (@c SsrOrbitCorrection.iod_ssr / @c SsrCombinedCorrection.iod_ssr), i.e.
        /// the identity of the applied orbit.  @c orbit_iod_ssr is instead the
        /// producer's echo of the orbit it estimated against, carried on the clock
        /// record; the consumer echo check compares the two.  -1 = no orbit part
        /// merged.  For a combined record both fields hold the same value by
        /// construction (the message guarantees orbit/clock coherence).
        /// (RTF-2)
        int             applied_orbit_iod_ssr{-1};
        bool            has_orbit{false};                         ///< True if orbit fields are valid.
        bool            has_clock{false};                         ///< True if clock fields are valid.
        /// Formal 1σ (m) of the combined code correction for this satellite (clock +
        /// code bias at a reference signal, cross-covariance included), carried from
        /// the separate clock record.  0 when a combined record wins, for decoded
        /// streams, and when the producer's @c network.emit_combined_sigma is off.
        /// The consumer folds it (age-inflated) into a code row's variance under
        /// @c closed_loop.consume_combined_sigma.  Meaningful only when @c has_clock.
        /// (M4, contract v2)
        double          combined_code_sigma_m{0.0};
        /// Correlation of this satellite's combined code and combined phase
        /// corrections (0 = absent), carried from the separate clock record like
        /// @c combined_code_sigma_m.  Held for a future correlated-measurement
        /// consumer; the present diagonal-R consumer does not apply it.
        /// (M4, contract v2)
        double          code_phase_corr{0.0};
        /// Satellite reference point of the orbit part (@c APC for legacy-SSR
        /// decodes, @c CoM for IGS-SSR 4076 / network products), copied from the
        /// winning orbit/combined record.  Meaningful only when @c has_orbit; stays
        /// at the @c CoM default otherwise.  Read by @c Geometry at the
        /// orbit-overlay apply sites so that @c PppModel can skip its satellite-PCO
        /// term under @c realtime.honor_ssr_reference_point, which keeps the PCO
        /// from being applied twice.  (RTB-5(b))
        SsrReferencePoint orbit_reference_point{SsrReferencePoint::CoM};
    };

    /**
     * @brief Look up the merged orbit+clock correction for a satellite.
     *
     * A separate clock record that was computed against its stream's orbit
     * correction (@c SsrClockCorrection::needs_orbit_correction, every RTCM and
     * IGS-SSR clock) is merged only together with a fresh orbit record of the same
     * IOD-SSR; until that orbit arrives (after a correction outage, at start-up)
     * the clock is withheld, so the satellite is never modelled with a corrected
     * clock on the uncorrected broadcast orbit.  Network clock records apply on
     * their own.
     *
     * @param sat        Satellite ID (e.g. "G01").
     * @param query_time Reference time of the query, used for the staleness check.
     * @param max_age_s  Maximum acceptable age (query_time - record received_time)
     *                   in seconds.  Defaults to 60 s, a typical IGS-RTS update
     *                   interval.  A record more than @p max_age_s in the future of
     *                   @p query_time is also treated as stale.
     * @return Populated correction, or @c std::nullopt if there is no record
     *         for this satellite or none of its orbit, clock and combined
     *         records is fresh.
     */
    std::optional<OrbitClockCorrection> getOrbitClock(
        const std::string& sat,
        const GnssTime&    query_time,
        double             max_age_s = 60.0) const;

    /**
     * @brief Look up the code bias for a (sat, signal) pair.
     * @param sat            Satellite ID (e.g. "G01").
     * @param rinex_obs_code RINEX 3 observation code of the receiver's signal (e.g. "C1C",
     *                       "C5Q"); matched exactly, with a same-band sibling code accepted
     *                       only when the band fallback is armed (setCodeBiasBandFallback()).
     * @return Bias in meters, or 0.0 if absent.
     */
    double getCodeBias(const std::string& sat, const std::string& rinex_obs_code) const;

    /**
     * @brief Test whether the stream supplies a code bias for a (sat, signal).
     *
     * Presence check mirroring @c getCodeBias's lookup: true if the satellite has
     * a code-bias record whose @c bias_per_signal map contains the exact RINEX obs
     * code, or, with the band fallback armed (@ref setCodeBiasBandFallback), a
     * same-band sibling code.  A present-but-zero entry counts as covered: the
     * provider's bias set defines that signal's datum frame regardless of the
     * numeric value, so an estimator does not also estimate it.  Distinct from
     * @c getCodeBias != 0.0, which cannot tell a genuine-zero bias from an
     * absent signal.
     *
     * Used by @c MeasurementModel to suppress redundant per-(sat, signal)
     * sat-bias state allocation for signals the live stream already corrects.
     * It agrees with @c getCodeBias, so a covered signal is never both
     * estimated and SSR-corrected on the same row.
     *
     * @param sat            Satellite ID (e.g. "G01").
     * @param rinex_obs_code Exact RINEX obs code (e.g. "C1C", "C5Q").
     * @return true if the stream carries a code bias for this pair.
     */
    bool hasCodeBias(const std::string& sat, const std::string& rinex_obs_code) const;

    /**
     * @brief Look up the phase bias entry for a (sat, signal) pair.
     *
     * The match is exact on the RINEX obs code: a same-band sibling code is never
     * substituted for a phase bias (it would break the integer property); the near miss
     * is only counted (see biasAttributeMismatchCounts()).  This overload applies no
     * age gate.
     *
     * @param sat            Satellite ID (e.g. "G01").
     * @param rinex_obs_code Exact RINEX 3 phase observation code (e.g. "L1C", "L5Q").
     * @return The entry (bias in meters with its integer and discontinuity indicators), or
     *         @c std::nullopt when the satellite has no phase-bias record or the record
     *         has no entry for this code.
     */
    std::optional<SsrPhaseBiasEntry> getPhaseBias(
        const std::string& sat, const std::string& rinex_obs_code) const;

    /**
     * @brief Look up the network code-bias discontinuity counter for a (sat,
     *        signal) pair.
     *
     * Returns @c std::nullopt when the stream carries no code bias for the pair
     * or carries one without a discontinuity counter (every RTCM/IGS-SSR-decoded
     * code bias; the wire format has no such field).  A value is present only
     * for biases emitted by the network producer (@c NetworkProductEmitter) with
     * @c network.estimate_sat_code_bias on.  The consumer uses an increment of
     * this counter to re-inflate the affected receiver code-bias state when the
     * producer's code-bias datum re-references, the analog of the phase-bias
     * discontinuity → ambiguity reset.
     *
     * @param sat            Satellite ID (e.g. "G01").
     * @param rinex_obs_code Exact RINEX obs code (e.g. "C1C", "C5Q").
     * @return The counter, or @c std::nullopt if untracked.
     */
    std::optional<int> getCodeBiasDiscontinuity(
        const std::string& sat, const std::string& rinex_obs_code) const;

    /**
     * @brief Look up the network clock-discontinuity counter for a satellite.
     *
     * Returns @c std::nullopt when the satellite has no clock record; otherwise the
     * record's @c disc_counter, which is 0 for every RTCM/IGS-SSR-decoded clock (the
     * wire format has no such field) and for network products emitted with
     * @c network.emit_clock_disc off.  A non-zero, incrementing value is produced
     * only by @c NetworkProductEmitter (A2) when the producer's per-constellation
     * clock datum re-references (a clock-pivot handover).  The consumer uses an
     * increment to note the re-reference (the clock analog of the phase-bias
     * discontinuity → ambiguity reset).
     *
     * @param sat Satellite ID (e.g. "G01").
     * @return The counter, or @c std::nullopt if the satellite has no clock record.
     */
    std::optional<int> getClockDiscontinuity(const std::string& sat) const;

    /**
     * @brief The satellite's clock record as pushed, for a reader that has to compare two of them (the user's 1 s carry).
     * @param sat Satellite ID (e.g. "G01").
     * @return The record; @c std::nullopt without one, or when a combined or a high-rate record also has a part in the
     *         satellite's clock (@ref getOrbitClock), so that this record alone is not what a user applies.
     */
    std::optional<SsrClockCorrection> getClockRecord(const std::string& sat) const;

    /**
     * @brief The wander term of the satellite's clock record (SsrClockCorrection::wander_m, the C-record
     *        @c wnd= token of @c network.emit_wander_term).
     * @param sat Satellite ID (e.g. "G01").
     * @return The token (m); 0 when the satellite has no clock record or its record carries none.
     */
    double getClockWander(const std::string& sat) const;

    /**
     * @brief Put the wander term on the satellite's clock record (the producer, after its emission:
     *        NetworkProductEmitter::stampWanderTerm).  No clock record: nothing happens.
     * @param sat      Satellite ID.
     * @param wander_m The token (m).
     */
    void setClockWander(const std::string& sat, double wander_m);

    /**
     * @brief Look up the per-satellite URA (User Range Accuracy) 1σ in meters (B1).
     *
     * Returns the pushed @c SsrUra::ura_m when a URA record is present and fresh
     * (within @p max_age_s of @p query_time), else @c std::nullopt.  Populated by
     * the network producer with @c network.emit_ura on (EWMA(σ̂0) × formal clock σ);
     * the consumer folds it into the measurement variance on rows using that
     * satellite's corrections.  Uses the same staleness gate as @c getOrbitClock.
     *
     * @param sat        Satellite ID (e.g. "G01").
     * @param query_time Reference time of the query, used for the staleness check (an unset
     *                   time, week 0 and tow 0, skips the age test).
     * @param max_age_s  Maximum acceptable age (query_time - record received_time) in
     *                   seconds; default 60 s.  A record more than @p max_age_s in the
     *                   future of @p query_time is also treated as stale.
     * @return The URA 1-sigma in meters, or @c std::nullopt when the satellite has no URA
     *         record or the record is stale.
     */
    std::optional<double> getUra(const std::string& sat, const GnssTime& query_time,
                                 double max_age_s = 60.0) const;

    /**
     * @brief Look up the per-satellite undifferenced slant-iono supply record.
     *
     * Returns the pushed @c SsrSlantIono (slant delay on GPS L1 + per-LOS 1σ)
     * when a record is present and fresh (within @p max_age_s of @p query_time),
     * else @c std::nullopt.  Populated by the network producer for a closed-loop
     * consumer (@c closed_loop.consume_network_iono on) by evaluating the
     * co-estimated SH-VTEC field at the consumer's pierce points; the consumer
     * folds it into a tight ionosphere-weighted (BLUP) pseudo-observation on its
     * per-satellite slant-iono state.  Uses the same staleness gate as
     * @c getUra.  The whole struct is returned (not a bare value) because the
     * consumer needs both @c iono_m and @c sigma_m.
     *
     * @param sat        Satellite ID (e.g. "G01").
     * @param query_time Reference time of the query, used for the staleness check (an unset
     *                   time, week 0 and tow 0, skips the age test).
     * @param max_age_s  Maximum acceptable age (query_time - record received_time) in
     *                   seconds; default 60 s.  A record more than @p max_age_s in the
     *                   future of @p query_time is also treated as stale.
     * @return The record (slant delay in meters on GPS L1 and its per-LOS 1-sigma), or
     *         @c std::nullopt when the satellite has none or it is stale.
     */
    std::optional<SsrSlantIono> getSlantIono(const std::string& sat,
                                             const GnssTime& query_time,
                                             double max_age_s = 60.0) const;

    // --- Age-gated overloads (A5).  Each rejects a code/phase-bias record whose
    // received_time is older than @p max_age_s relative to @p query_time, with the
    // same staleness gate as getOrbitClock.  Without the gate, a run of
    // gate-withheld network epochs would feed arbitrarily stale biases with no
    // signal.  The no-time overloads above are retained and never gate, so their
    // callers are unchanged. -----------------------------------------------------
    /**
     * @brief Age-gated code-bias lookup for a (sat, signal) pair.
     * @param sat            Satellite ID (e.g. "G01").
     * @param rinex_obs_code RINEX 3 observation code of the receiver's signal (e.g. "C1C",
     *                       "C5Q"); the band fallback applies as in the no-time overload.
     * @param query_time     Reference time of the query (an unset time, week 0 and tow 0,
     *                       skips the age test).
     * @param max_age_s      Maximum acceptable age of the code-bias record in seconds.
     * @return Bias in meters, or 0.0 when the satellite has no code-bias record, the record
     *         is stale, or the signal is absent.
     */
    double getCodeBias(const std::string& sat, const std::string& rinex_obs_code,
                       const GnssTime& query_time, double max_age_s) const;
    /**
     * @brief Age-gated phase-bias lookup for a (sat, signal) pair.
     * @param sat            Satellite ID (e.g. "G01").
     * @param rinex_obs_code Exact RINEX 3 phase observation code (e.g. "L1C"); phase never
     *                       falls back to a sibling code.
     * @param query_time     Reference time of the query (an unset time, week 0 and tow 0,
     *                       skips the age test).
     * @param max_age_s      Maximum acceptable age of the phase-bias record in seconds.
     * @return The entry, or @c std::nullopt when the satellite has no phase-bias record,
     *         the record is stale, or it has no entry for this code.
     */
    std::optional<SsrPhaseBiasEntry> getPhaseBias(
        const std::string& sat, const std::string& rinex_obs_code,
        const GnssTime& query_time, double max_age_s) const;
    /**
     * @brief Age-gated lookup of the network code-bias discontinuity counter.
     * @param sat            Satellite ID (e.g. "G01").
     * @param rinex_obs_code Exact RINEX 3 observation code (e.g. "C1C", "C5Q").
     * @param query_time     Reference time of the query (an unset time, week 0 and tow 0,
     *                       skips the age test).
     * @param max_age_s      Maximum acceptable age of the code-bias record in seconds.
     * @return The counter, or @c std::nullopt when it is untracked (see the no-time
     *         overload) or the record is stale.
     */
    std::optional<int> getCodeBiasDiscontinuity(
        const std::string& sat, const std::string& rinex_obs_code,
        const GnssTime& query_time, double max_age_s) const;
    /// @brief Age-gated presence check: like the no-time @c hasCodeBias (present-but-zero
    /// counts as covered), but false once the record is stale, so coverage agrees
    /// with what the aged @c getCodeBias applies.
    ///
    /// @param sat            Satellite ID (e.g. "G01").
    /// @param rinex_obs_code RINEX 3 observation code of the receiver's signal (e.g. "C1C").
    /// @param query_time     Reference time of the query (an unset time, week 0 and tow 0,
    ///                       skips the age test).
    /// @param max_age_s      Maximum acceptable age of the code-bias record in seconds.
    /// @return True when a fresh code-bias record covers the signal (exactly, or through a
    ///         same-band sibling with the band fallback armed); false otherwise.
    bool hasCodeBias(const std::string& sat, const std::string& rinex_obs_code,
                     const GnssTime& query_time, double max_age_s) const;

    /// @brief Whether the stream carries a phase bias for exactly this (sat, signal): true where @ref getPhaseBias
    /// returns an entry.  Counts no attribute mismatch, so it can be asked for signals the receiver tracks and does
    /// not use.
    ///
    /// @param sat            Satellite ID (e.g. "G01").
    /// @param rinex_obs_code Exact RINEX 3 phase observation code (e.g. "L1C").
    /// @return True when the satellite's phase-bias record has an entry for this code.
    bool hasPhaseBias(const std::string& sat, const std::string& rinex_obs_code) const;

    /// @brief Age-gated presence check: like the no-time @c hasPhaseBias, but false once the record is stale.
    ///
    /// @param sat            Satellite ID (e.g. "G01").
    /// @param rinex_obs_code Exact RINEX 3 phase observation code (e.g. "L1C").
    /// @param query_time     Reference time of the query (an unset time, week 0 and tow 0,
    ///                       skips the age test).
    /// @param max_age_s      Maximum acceptable age of the phase-bias record in seconds.
    /// @return True when a fresh phase-bias record has an entry for this code.
    bool hasPhaseBias(const std::string& sat, const std::string& rinex_obs_code,
                      const GnssTime& query_time, double max_age_s) const;

    /// @brief SSR reference epoch of the most recent record pushed for @p sat
    /// (from the message header), or @c std::nullopt if none.
    ///
    /// @param sat Satellite ID (e.g. "G01").
    /// @return The header epoch on the GPS time scale, or @c std::nullopt when the
    ///         satellite has no record or its header was never set.
    std::optional<GnssTime> getSsrEpoch(const std::string& sat) const;

    /// @brief Received-time of the most recent phase-bias record pushed for @p sat (the
    /// record-level stamp that @c getPhaseBias's freshness gate uses), or
    /// @c std::nullopt if none.  @c SsrPhaseBiasEntry itself carries no timestamp;
    /// this exposes the enclosing record's @c received_time so a consumer trace can
    /// age the phase bias the same way the apply path does.  (L10)
    ///
    /// @param sat Satellite ID (e.g. "G01").
    /// @return The record's @c received_time (host clock on the GPS time scale), or
    ///         @c std::nullopt when the satellite has no phase-bias record.
    std::optional<GnssTime> getPhaseBiasTime(const std::string& sat) const;

    /// @brief Freshest SSR content epoch across all satellites in the store.
    ///
    /// Returns the maximum message header epoch_time held for any satellite, or
    /// @c std::nullopt when the store is empty / no header has been set.  Unlike
    /// @c getSsrEpoch (per-satellite) this is the stream-wide "newest correction
    /// content received" signal.  The real-time obs↔SSR sync uses it to bound how
    /// far ahead of the corrections the obs stream may run: an obs epoch newer
    /// than (newestSsrEpoch + ssr_max_age) has no usable SSR for any satellite and
    /// is held until the stream advances (see RealTimeEngine obs↔SSR sync).
    ///
    /// @return The newest header epoch on the GPS time scale, or @c std::nullopt when no
    ///         satellite has a header epoch.
    std::optional<GnssTime> newestSsrEpoch() const;

    /// @brief IOD-SSR of the most recent record pushed for @p sat, or -1 if none.
    ///
    /// @param sat Satellite ID (e.g. "G01").
    /// @return The IOD-SSR of the satellite's shared header, or -1 when the satellite has
    ///         no record.
    int getSsrIod(const std::string& sat) const;

    /**
     * @brief Record the network producer's solution-generation id (RTA-3).
     *
     * A store-wide (not per-satellite) epoch-header field, set by
     * @c NetworkProductEmitter::emitToStore when the producer stamps a generation
     * id (@c network.emit_generation_id).  Unlike the per-record IOD-SSR (a
     * per-epoch increment) this is a per-run marker: it distinguishes one datum
     * realization from another across producer restarts.  0 is reserved for
     * "unset" and is ignored by @c getGenerationId.
     *
     * @param id Generation id stamped by the producer; 0 marks the store as having none.
     */
    void setGenerationId(uint32_t id);

    /**
     * @brief The network solution-generation id, if one was ever set (RTA-3).
     *
     * Returns @c std::nullopt when no producer stamped a generation id (live RTCM
     * streams and network products written before RTA-3; the wire format has no
     * such field), so a consumer gating on presence never reacts to legacy
     * content.  A change of a present value between epochs means the producer
     * restarted and re-realized its whole datum (every phase-bias lump and
     * code-bias level at once, with no per-signal counter continuity).  A consumer
     * treats it as a global datum break: reset all network-corrected ambiguities
     * and re-inflate the receiver code-bias states.
     *
     * @return The generation id, or @c std::nullopt when none was set (or it is 0).
     */
    std::optional<uint32_t> getGenerationId() const;

    /// One satellite's DECLARED code-level steps, accumulated since the store
    /// began or was cleared: the clock level of the C record's lvl= token and, per code
    /// signal, a code-bias column's own step of the B record's lvl= token.  A consumer
    /// differences two readings, the pattern of the discontinuity counters.
    struct DeclaredLevelSteps {
        double clock_m{0.0};                    ///< sum of the declared clock-level steps (m)
        std::map<std::string, double> bias_m;   ///< code signal -> sum of its declared steps (m)
        long long n{0};                         ///< emissions that declared a step
    };

    /**
     * @brief Add one emission's declared code-level steps of a satellite.
     * @param sat          Satellite id.
     * @param clock_step_m The C record's lvl= step (m); 0 when none.
     * @param bias_steps_m The B records' lvl= steps per code signal (m).
     */
    void addDeclaredLevelSteps(const std::string& sat, double clock_step_m,
                               const std::map<std::string, double>& bias_steps_m);

    /**
     * @brief A satellite's accumulated declared code-level steps.
     * @param sat Satellite id.
     * @return The totals, or std::nullopt when the satellite never declared a step.
     */
    std::optional<DeclaredLevelSteps> getDeclaredLevelSteps(const std::string& sat) const;

    /**
     * @brief Record the network producer's latest epoch-status heartbeat (RTA-10).
     *
     * Store-wide (not per-satellite), pushed by the real-time product-tail wiring
     * (@c ApplicationRealtime) for every @c H record the tail consumes, including
     * heartbeats of fully withheld epochs, which complete no product record.  The
     * engine reads it via @ref getProducerStatus to log status transitions.
     *
     * @param status The heartbeat; replaces the previously stored one.
     */
    void setProducerStatus(const NetworkProducerStatus& status);

    /**
     * @brief The latest producer epoch-status heartbeat, if any was pushed (RTA-10).
     *
     * @c std::nullopt when no producer heartbeat has been seen (live RTCM streams,
     * products written before RTA-10, or @c network.emit_epoch_status_record off),
     * so a consumer gating on presence never reacts to legacy content.
     *
     * @return Copy of the latest heartbeat, or @c std::nullopt when none has been pushed
     *         since construction or the last clear().
     */
    std::optional<NetworkProducerStatus> getProducerStatus() const;

    /**
     * @brief Record the producer's declared signal roster.
     *
     * Store-wide (not per-satellite), pushed by the in-process producer at each
     * emit and by the file reader's @c replay for every @c N declaration block
     * it parses.  A declaration replaces the previous one wholesale, which is
     * the producer's own semantics: the block names the whole roster.
     *
     * Configuration-like rather than data-like, so it survives @ref clear for
     * the same reason @ref setOrbitEchoMaxSkew does: it describes what the
     * producer carries, not what it sent at one epoch.
     *
     * @param decl The producer's whole declared roster; replaces the previous declaration.
     */
    void setDeclaredRoster(const NetworkSignalDeclaration& decl);

    /**
     * @brief The declared signal roster, if one was seen.
     *
     * @c present is false (the default) on every wire written before the declaration existed, on
     * every live RTCM stream and for every producer that did not arm
     * @c network.ledger_emit, so a consumer gating on presence infers nothing from
     * a legacy stream.  Returned by value: the store is shared and mutex-guarded,
     * and the caller reads the roster per epoch rather than per row.
     *
     * @return Copy of the declared roster; its @c present flag is false until a producer
     *         has declared one.
     */
    NetworkSignalDeclaration declaredRoster() const;

    /**
     * @brief Set the combined-correction age-scaling coefficient (M4, contract v2).
     *
     * Store-wide (not per-satellite), the producer's @c network.combined_sigma_agek
     * advertised on the product S-line.  A consumer inflates a network-corrected
     * row's combined variance as σc²·(1 + agek·Δt_age²) (correction content age
     * Δt_age in s).  Set by the file-tail wiring when it parses an S contract
     * carrying an @c agek= token (or by an in-process producer driver from config).
     * 0 (the default) ⇒ no age inflation.  Survives @ref clear (configuration, not
     * data), like @ref setOrbitEchoMaxSkew.
     *
     * @param agek Age-scaling coefficient in 1/s^2 (the variance factor is
     *             1 + agek * dt_age^2 with the content age dt_age in seconds); 0 = no age
     *             inflation.
     */
    void setCombinedSigmaAgeCoeff(double agek);

    /// @brief The combined-correction age-scaling coefficient (0 = none).  (M4, contract v2)
    ///
    /// @return The coefficient last set, in 1/s^2; 0 when none was set.
    double combinedSigmaAgeCoeff() const;

    /// @brief True iff no records have been pushed.
    ///
    /// @return True when the store holds no satellite record (also after clear()).
    bool isEmpty() const;

    /// @brief Number of satellites with at least one SSR record.
    ///
    /// @return Count of distinct satellites for which any record or header was pushed.
    std::size_t size() const;

    /**
     * @brief Compact per-constellation census of cached records, for diagnostics.
     *
     * Returns a string like @c "G[o8 c8 cb8 pb8] E[o4 c4 cb4 pb4] C[o4 c4 cb0 pb4]"
     * where each constellation letter is followed by the count of satellites
     * carrying an orbit (or combined), a clock (or combined), a code bias, and a
     * phase bias record respectively.  Used by the realtime startup gate to
     * localise an SSR problem to decode/store (counts are zero) or to application
     * (counts are non-zero but clocks still do not apply, which points at IODE
     * matching).
     *
     * @return The census string, constellations in letter order; the literal
     *         @c "(empty)" when the store holds no satellite.
     */
    std::string censusSummary() const;

    /**
     * @brief Per-epoch SSR coverage for a specific set of satellites.
     *
     * Unlike censusSummary(), which tallies the whole store, this counts only
     * @p sats (the satellites modeled this epoch), so the realtime engine can log
     * how many satellites in the solution have a fresh SSR orbit / clock and a
     * code / phase bias.  Every kind counts when its record is fresh within
     * @p max_age_s; a code- or phase-bias record counts only when it also holds
     * at least one bias (a stream can send bias messages with empty satellite
     * blocks).  Whether the orbit/clock also applies depends on the IODE gate
     * (see getSatelliteClockCorrection) and on the clock's pairing with its orbit
     * (see getOrbitClock), so the engine pairs this with the clock-applied
     * (cm-grade) count.
     */
    struct Coverage {
        int total      = 0;   ///< Satellites queried.
        int orbit      = 0;   ///< With a fresh SSR orbit (or combined) record.
        int clock      = 0;   ///< With a fresh SSR clock (or combined) record; a high-rate clock alone does not count.
        int code_bias  = 0;   ///< With a fresh code-bias record holding at least one bias.
        int phase_bias = 0;   ///< With a fresh phase-bias record holding at least one bias.
    };
    /**
     * @brief Count the freshly covered satellites of a given set, per record kind.
     *
     * See the @c Coverage description for what counts as covered.
     *
     * @param sats      Satellite IDs to test (e.g. the satellites modelled this epoch).
     * @param time      Reference time of the query, used for the staleness check (an unset
     *                  time, week 0 and tow 0, skips the age test).
     * @param max_age_s Maximum acceptable record age in seconds; default 60 s.
     * @return Per-kind counts; @c total is @c sats.size() and a satellite unknown to the
     *         store adds only to @c total.
     */
    Coverage coverageFor(const std::vector<std::string>& sats,
                         const GnssTime& time, double max_age_s = 60.0) const;

    /// @brief Drop every record and reset the generation id, the producer status and the
    /// mismatch counters.  Configuration set through the set* methods (band
    /// fallback, orbit-echo skew budget, combined-sigma age coefficient, declared
    /// roster) survives.
    void clear();

    /**
     * @brief Apply an orbit RAC delta to a broadcast ECEF position.
     *
     * Frame convention (RTCM 10403.3 sec. 3.5.13):
     *   e_along  = vel / |vel|
     *   e_cross  = (pos × vel) / |pos × vel|
     *   e_radial = e_along × e_cross
     *
     * The propagated delta (delta_rac + delta_rac_dot · dt) is rotated
     * into ECEF and subtracted from @p brdc_pos to yield the precise
     * position (RTCM defines delta = broadcast − precise).
     *
     * @param brdc_pos      Broadcast satellite position, ECEF [m].
     * @param brdc_vel      Broadcast satellite velocity, ECEF [m/s]; defines the along-track
     *                      axis together with @p brdc_pos.
     * @param delta_rac     Radial / along-track / cross-track delta at the reference time
     *                      t0 [m], in that component order.
     * @param delta_rac_dot Rate of @p delta_rac [m/s], same component order.
     * @param dt            Time from the correction's reference time t0 to the query
     *                      epoch [s].
     * @return The corrected satellite position, ECEF [m].  @p brdc_pos is returned
     *         unchanged when the velocity or the position-velocity cross product is
     *         degenerate (norm below 1e-3).
     */
    static Eigen::Vector3d applyOrbitToPosition(
        const Eigen::Vector3d& brdc_pos,
        const Eigen::Vector3d& brdc_vel,
        const Eigen::Vector3d& delta_rac,
        const Eigen::Vector3d& delta_rac_dot,
        double                 dt);

    /**
     * @brief Combine clock polynomial and high-rate delta into seconds.
     * @param c0       Polynomial offset [m].
     * @param c1       Polynomial drift [m/s].
     * @param c2       Polynomial drift rate [m/s^2].
     * @param hr_clock High-rate clock delta [m]; 0 when none refines this clock.
     * @param dt       Time from the clock correction's reference time t0 to the query
     *                 epoch [s].
     * @return Clock correction in seconds; the caller adds it to the broadcast
     *         clock bias.
     */
    static double applyClockToBias(double c0, double c1, double c2, double hr_clock, double dt);

    // -----------------------------------------------------------------
    // Clock staleness ladder (RTA-9(b)).
    // -----------------------------------------------------------------

    /**
     * @brief Rung of the SSR clock staleness ladder (RTA-9(b)).
     *
     * With the hold rung off (the default), the clock apply path
     * (@c GnssCorrections::getSatelliteClockCorrection) has two states: fresh
     * (age ≤ @c processing.ssr_max_age_s, applied) or rejected (broadcast-grade,
     * and wiped entirely under @c drop_broadcast_grade).  With
     * @c processing.ssr_clock_stale_hold_factor > 0 a middle rung opens: a clock
     * with an age in (max_age, hold_factor × max_age] is still applied (the
     * C0 + C1·dt polynomial extrapolates over the true dt), and the consuming
     * measurement rows are de-weighted through the URA-staleness machinery in
     * @c MeasurementModel (the ZOH q²·dt³/3 growth; see the R-inflation site
     * there).  Beyond the hold window the clock is rejected as before.
     */
    enum class ClockAgeRung {
        Fresh,      ///< age ≤ max_age: applied at full weight.
        StaleHeld,  ///< max_age < age ≤ hold_factor × max_age: applied + R-inflated (rung armed only when hold_factor > 0).
        Rejected    ///< Beyond the hold window (or far-future desync): broadcast-grade fallback.
    };

    /**
     * @brief Effective clock apply window for the staleness ladder (RTA-9(b)).
     *
     * @c hold_factor ≤ 0 (the default 0 = rung off) returns @p max_age_s
     * unchanged, which leaves the base gate byte-identical.  A positive factor
     * returns max_age × max(factor, 1): a factor below 1 would tighten the base
     * gate, so it is clamped to 1 and behaves as "no hold".
     *
     * @param max_age_s        Base clock max age (@c processing.ssr_max_age_s).
     * @param stale_hold_factor @c processing.ssr_clock_stale_hold_factor (0 = off).
     * @return The age limit to pass to @ref getOrbitClock for the clock path.
     */
    static double clockHoldWindow(double max_age_s, double stale_hold_factor) {
        if (stale_hold_factor <= 0.0) return max_age_s;
        return max_age_s * (stale_hold_factor > 1.0 ? stale_hold_factor : 1.0);
    }

    /**
     * @brief Classify a clock-record age against the staleness ladder (RTA-9(b)).
     *
     * Pure decision function, so the ladder is unit-testable independent of the
     * store / corrections plumbing.  On the future side it follows the file-local
     * @c freshEnough three-region semantics: a record more than one full window
     * in the future relative to the query is the obs↔SSR desync case and is
     * @c Rejected; a mild negative age (receipt jitter) is @c Fresh.
     *
     * @param age_s            query_time − record_time in seconds (may be negative).
     * @param max_age_s        Base clock max age (@c processing.ssr_max_age_s).
     * @param stale_hold_factor @c processing.ssr_clock_stale_hold_factor (0 = rung off).
     * @return @c Fresh / @c StaleHeld / @c Rejected.  @c StaleHeld is reachable
     *         only when the factor is > 1 (the window strictly widens).
     */
    static ClockAgeRung classifyClockAge(double age_s, double max_age_s,
                                         double stale_hold_factor) {
        const double window = clockHoldWindow(max_age_s, stale_hold_factor);
        if (age_s < -window)     return ClockAgeRung::Rejected;  // far-future desync
        if (age_s <= max_age_s)  return ClockAgeRung::Fresh;     // incl. mild negatives
        if (age_s <= window)     return ClockAgeRung::StaleHeld;
        return ClockAgeRung::Rejected;
    }

    // -----------------------------------------------------------------
    // Obs-code attribute mismatches: band fallback and counters (RTA-13).
    // -----------------------------------------------------------------

    /**
     * @brief Enable the code-domain band-wise bias fallback (RTA-13, opt-in).
     *
     * Config @c processing.ssr_bias_band_fallback (default false).  When on,
     * @ref getCodeBias accepts a same-band, different-attribute sibling code
     * bias when the exact RINEX obs code is absent (e.g. a receiver tracking C5X
     * consumes the network's C5Q bias), and @ref hasCodeBias reports the signal
     * as covered, so a covered signal is never both estimated and SSR-corrected.
     * The residual attribute delta (a small intra-band DCB) is absorbed
     * downstream by the receiver code-bias states (@c estimate_ifb, armed by the
     * network-consumer profile).
     *
     * The fallback does not apply to phase biases (@ref getPhaseBias): a
     * wrong-attribute phase bias breaks the integer property, so phase lookups
     * stay exact-match and only count the mismatch.  The per-signal
     * discontinuity counters (@ref getCodeBiasDiscontinuity) do not follow the
     * sibling either: a datum re-reference signalled only under the sibling code
     * is not replayed onto the fallback consumer, and the receiver code-bias
     * state absorbs it (documented limitation).
     *
     * Set on the owned store by the injection site (@c Application::runRealTime)
     * and on the singleton by @c RealTimeEngine::initialize.  Off by default;
     * with it off, every lookup is byte-identical.
     *
     * @param enable True to arm the fallback; false (the default) keeps exact-code lookups.
     */
    void setCodeBiasBandFallback(bool enable);

    /// @brief Whether the code-domain band-wise bias fallback is armed.  (RTA-13)
    ///
    /// @return True when the fallback is armed (see setCodeBiasBandFallback()).
    bool codeBiasBandFallback() const;

    /**
     * @brief Per-(sat, signal, domain) attribute-mismatch counters (RTA-13).
     *
     * A counter increments each time a bias lookup (@ref getCodeBias /
     * @ref getPhaseBias, both overloads) misses on the exact RINEX obs code
     * while the same satellite carries a bias for a same-band sibling code
     * (identical type letter + band digit, different tracking attribute).
     * Without the count this case is silent: a receiver tracks C5X, the network
     * emitted only C5Q, and the lookup returns bias = 0.  The count is taken
     * whether or not the fallback (@ref setCodeBiasBandFallback) resolves the
     * miss.  The age-gated overloads count only on a fresh record, and
     * @ref hasCodeBias and @ref hasPhaseBias do not count.  Keys are @c "sat|signal|domain" with
     * domain @c 'C' (code) or @c 'L' (phase), e.g. @c "G01|C5X|C".  Reset by
     * @ref clear.  @c RealTimeEngine logs a one-line summary periodically and
     * at end-of-run.
     *
     * @return Copy of the counter map (taken under the store mutex).
     */
    std::map<std::string, std::uint64_t> biasAttributeMismatchCounts() const;

    // -----------------------------------------------------------------
    // Orbit-coherence echo verification (RTF-2).
    // -----------------------------------------------------------------

    /**
     * @brief Verdict of the orbit-coherence echo check.
     *
     * A @c brdc_rts network clock is estimated against a specific RTS orbit
     * update, and broadcast radial-orbit error is absorbed 1:1 into that clock.
     * A consumer that applies a different orbit update therefore gets a
     * decimetre-to-metre range bias that residual QC does not detect
     * (conventions §2).  The producer echoes the orbit identity (IOD-SSR +
     * content epoch) on each clock record, and the consumer compares it against
     * the orbit it applies.
     */
    enum class OrbitEchoVerdict {
        NotStamped,      ///< Clock record carries no echo (standard SSR / non-brdc_rts); nothing to verify.
        Match,           ///< Applied orbit identity agrees with the echo (within the skew budget when armed).
        NoAppliedOrbit,  ///< Echo stamped, but the consumer applies no SSR orbit for this satellite (bare broadcast orbit; the producer's orbit delta is missing entirely).
        IodSsrMismatch,  ///< Applied orbit's own IOD-SSR differs from the echoed one.
        EpochSkew        ///< IOD-SSR agrees, but the applied orbit's content epoch is further from the echoed epoch than the armed budget (a different orbit update generation).
    };

    /**
     * @brief Pure classification of the orbit-coherence echo.
     *
     * @param rec        Merged correction whose clock is about to be applied
     *                   (carries the producer echo @c orbit_iod_ssr /
     *                   @c orbit_epoch).
     * @param applied    Merged correction the consumer's orbit overlay would
     *                   apply for the same satellite/epoch (from the orbit
     *                   store, @c GnssCorrections::orbitEchoStore); pass the
     *                   raw @ref getOrbitClock result.  @c nullopt or
     *                   @c !has_orbit ⇒ @c NoAppliedOrbit.
     * @param max_skew_s Orbit/clock age-skew budget (s).  The content-epoch
     *                   comparison runs only when > 0; with the budget unset
     *                   the check reduces to IOD-SSR identity + presence
     *                   (count-only diagnostics, as in RTA-13).
     * @return Verdict.  @c NotStamped whenever @c rec has no clock part or
     *         carries no echo, so every stream written before the echo check existed
     *         short-circuits to "nothing to verify".
     */
    static OrbitEchoVerdict classifyOrbitEcho(
        const OrbitClockCorrection&                rec,
        const std::optional<OrbitClockCorrection>& applied,
        double                                     max_skew_s);

    /**
     * @brief Classify and tally the orbit-coherence echo for one satellite.
     *
     * Calls @ref classifyOrbitEcho with this store's armed skew budget
     * (@ref setOrbitEchoMaxSkew) and increments the per-satellite mismatch
     * counter on any verdict other than @c Match and @c NotStamped.  The count
     * is taken whether or not the caller withholds, so the incoherence stays
     * visible in count-only mode (the RTA-13 convention).  Keys are
     * @c "sat|reason" with reason ∈ { @c noorbit, @c iod, @c skew }.
     *
     * The withhold policy stays with the caller (@c GnssCorrections drops the
     * clock only when the budget is armed > 0); this method only observes.
     *
     * @param sat     Satellite ID (counter key prefix).
     * @param rec     Merged correction whose clock is about to be applied.
     * @param applied The consumer's applied-orbit lookup for the same sat/epoch.
     * @return The verdict, so the caller decides application in one call.
     */
    OrbitEchoVerdict checkOrbitEcho(
        const std::string&                         sat,
        const OrbitClockCorrection&                rec,
        const std::optional<OrbitClockCorrection>& applied) const;

    /**
     * @brief Arm the orbit/clock age-skew budget on this store (s).
     *
     * Config @c processing.network_consumer.orbit_clock_max_skew_s (default
     * 0: the epoch-skew comparison is off and clock application is never
     * withheld; IOD-SSR identity mismatches are still counted when an echo is
     * present).  Set on the owned network-product store by the injection site
     * (@c Application::runRealTime) and on the singleton by
     * @c RealTimeEngine::initialize, as with @c setCodeBiasBandFallback.
     * Survives @ref clear (configuration, not data).
     *
     * @param max_skew_s Largest accepted difference between the applied orbit's reference
     *                   time and the clock's echoed orbit epoch [s]; 0 turns the epoch-skew
     *                   comparison (and the withhold it drives) off.
     */
    void setOrbitEchoMaxSkew(double max_skew_s);

    /// @brief The armed orbit/clock age-skew budget (s); 0 = withhold off.
    ///
    /// @return The budget last set, in seconds; 0 when none was set.
    double orbitEchoMaxSkew() const;

    /**
     * @brief Declare that this store holds a broadcast-referenced network wire (S line "brdc:<nav>",
     *        written by a network whose a priori orbit and clock are the broadcast ones, @c brdc_rts).
     *
     * On such a wire every clock record is a correction to the broadcast clock of the record it is stamped
     * with (@c clock_iode) and carries no orbit, because the network evaluated the broadcast orbit of that
     * same record.  A consumer reading the store then evaluates the orbit of the stamped record
     * (Geometry's broadcast path, through @c GnssCorrections::broadcastWireStampedIode) and leaves out a
     * satellite whose stamped record its ephemeris store does not hold (@c RealTimeEngine::dropUnheldStamped),
     * instead of using another record's orbit or the bare broadcast clock.  Set by the consumer that reads
     * the S line.  Survives @ref clear (configuration, not data).  Default false: nothing changes.
     *
     * @param on True to declare the wire.
     */
    void setBroadcastReferencedWire(bool on);

    /// @brief Whether this store holds a broadcast-referenced network wire (see @ref setBroadcastReferencedWire).
    /// @return The flag last set; false when never set.
    bool broadcastReferencedWire() const;

    /**
     * @brief Declare that this store's clock records correct the broadcast clock of the record they are stamped
     *        with (S line "sp3+brdc:<SP3>|<nav>|ttom", a network on the precise orbit and the broadcast clock).
     *
     * The clock half of @ref setBroadcastReferencedWire, without its orbit: the orbit stays the precise one.  A
     * consumer reading the store leaves out a satellite whose stamped record its ephemeris store does not hold
     * (@c RealTimeEngine::dropUnheldStamped), instead of keeping it on the bare broadcast clock (the clock gate
     * refuses the correction) or on the correction alone (no record held at all).  A "brdc:" wire declares both.
     * Set by the consumer that reads the S line.  Survives @ref clear (configuration, not data).  Default false:
     * nothing changes.
     *
     * @param on True to declare the wire.
     */
    void setStampedClockWire(bool on);

    /// @brief Whether this store's clock records refer to a stamped broadcast record (see @ref setStampedClockWire,
    ///        and every wire @ref setBroadcastReferencedWire declares).
    /// @return True when either declaration was made.
    bool stampedClockWire() const;

    /**
     * @brief Per-satellite orbit-echo mismatch counters.
     *
     * Keys @c "sat|reason" (reason ∈ { @c noorbit, @c iod, @c skew }); see
     * @ref checkOrbitEcho.  Reset by @ref clear.  @c RealTimeEngine logs a
     * one-line summary periodically and at end-of-run, silent when empty.
     *
     * @return Copy of the counter map (taken under the store mutex).
     */
    std::map<std::string, std::uint64_t> orbitEchoMismatchCounts() const;

    /**
     * @brief Decide whether an SSR record is safe to apply to a given broadcast ephemeris.
     *
     * SSR corrections are deltas anchored to a specific broadcast
     * ephemeris record identified by its IODE.  When the rover's
     * broadcast nav has rolled to a newer IODE before the SSR provider
     * caught up (or vice versa), applying the SSR delta would land on
     * the wrong baseline orbit/clock and degrade the result.
     *
     * The check is permissive by design when either side is
     * @c -1 ("unknown"):
     *   - SP3-derived @c OrbitData carries @c iode=-1, so post-processing
     *     paths (which are not meant to apply SSR) pass the gate without a
     *     check.  A future broadcast-nav parser would allow tightening this.
     *   - Some SSR providers omit the IODE for certain message subtypes
     *     (rare).
     *
     * @param broadcast_iode  IODE of the closest broadcast-nav sample, or -1 if unknown.
     * @param ssr_iode        IODE the SSR record was issued against, or -1 if unknown.
     * @return true if the correction may be applied; false only when
     *         both IODEs are known (>= 0) and they differ.
     */
    static bool iodeMatches(int broadcast_iode, int ssr_iode) {
        if (broadcast_iode < 0 || ssr_iode < 0) return true;
        return broadcast_iode == ssr_iode;
    }

private:
    struct SatRecord {
        std::optional<SsrOrbitCorrection>    orbit;
        std::optional<SsrClockCorrection>    clock;
        std::optional<SsrCombinedCorrection> combined;
        std::optional<SsrUra>                ura;
        std::optional<SsrSlantIono>          slant_iono;
        std::optional<SsrHighRateClock>      hrclock;
        std::optional<SsrCodeBias>           code_bias;
        std::optional<SsrPhaseBias>          phase_bias;
        SsrHeader                            header{};   ///< Header of the most recent push that carried one (epoch/IOD-SSR).
    };

    mutable std::mutex                       mutex_;
    std::unordered_map<std::string, SatRecord> by_sat_;
    uint32_t                                 generation_id_{0};  ///< Producer solution-generation id; 0 = unset.  (RTA-3)
    std::map<std::string, DeclaredLevelSteps> declared_level_steps_;  ///< Per satellite, the declared code-level step totals.
    std::optional<NetworkProducerStatus>     producer_status_;   ///< Latest producer epoch-status heartbeat; nullopt = never seen.  (RTA-10)
    /// The producer's declared signal roster (see @ref setDeclaredRoster).
    /// Configuration-like: survives clear().
    NetworkSignalDeclaration                 declared_roster_;

    /// Code-domain band-wise bias fallback (see setCodeBiasBandFallback).
    /// Default false: every lookup byte-identical.  (RTA-13)
    bool code_bias_band_fallback_{false};

    /// Per-(sat|signal|domain) attribute-mismatch counters (see
    /// biasAttributeMismatchCounts).  Written from const lookup methods under
    /// mutex_, hence mutable.  std::map keeps summary output deterministic.
    /// (RTA-13)
    mutable std::map<std::string, std::uint64_t> bias_attr_mismatch_;

    /// Orbit/clock age-skew budget (s); 0 = epoch-skew check and withhold off
    /// (see setOrbitEchoMaxSkew).  Configuration: survives clear().
    double orbit_echo_max_skew_s_{0.0};
    /// A broadcast-referenced network wire (see setBroadcastReferencedWire).  Configuration: survives clear().
    bool broadcast_referenced_wire_{false};
    /// A wire whose clock records refer to a stamped broadcast record (see setStampedClockWire).  Configuration:
    /// survives clear().
    bool stamped_clock_wire_{false};

    /// Combined-correction age-scaling coefficient (see setCombinedSigmaAgeCoeff);
    /// 0 = no age inflation.  Configuration: survives clear().  (M4, contract v2)
    double combined_sigma_age_coeff_{0.0};

    /// Per-"sat|reason" orbit-echo mismatch counters (see checkOrbitEcho).
    /// Written from the const check under mutex_, hence mutable.  std::map keeps
    /// summary output deterministic.
    mutable std::map<std::string, std::uint64_t> orbit_echo_mismatch_;

    /// Find a same-band, different-attribute sibling of @p code in a per-signal
    /// map: a key other than @p code with the same first two characters (type
    /// letter + band digit) and no '_' (combined keys are never siblings).  Returns
    /// m.end() when none.  Deterministic: std::map order.  Caller holds mutex_.
    /// (RTA-13)
    template <typename MapT>
    static typename MapT::const_iterator findBandSibling(const MapT& m,
                                                         const std::string& code) {
        if (code.size() < 2) return m.end();
        // A combined iono-free key ("C1W_C5X") does not fall back to a raw
        // single-signal sibling: its first two characters ("C1") would match
        // "C1C"/"C1W", hand a single-band code bias to a combined observable, and
        // increment the mismatch counter even with the fallback off.  Combined
        // keys return m.end(), so the lookup returns 0 / nullopt for iono-free
        // observables.  (RTA-13)
        if (code.find('_') != std::string::npos) return m.end();
        for (auto it = m.begin(); it != m.end(); ++it) {
            if (it->first != code && it->first.size() >= 2
                && it->first.find('_') == std::string::npos
                && it->first.compare(0, 2, code, 0, 2) == 0)
                return it;
        }
        return m.end();
    }

    /// Record an exact-miss-with-sibling event (caller holds mutex_).  (RTA-13)
    void countBiasAttrMismatch(const std::string& sat, const std::string& code,
                               char domain) const {
        bias_attr_mismatch_[sat + "|" + code + "|" + domain] += 1;
    }
};

} // namespace GnssProcessor
