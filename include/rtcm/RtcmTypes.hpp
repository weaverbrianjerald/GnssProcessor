#pragma once
/**
 * @file RtcmTypes.hpp
 * @brief Decoded message types for RTCM 3.x and IGS-SSR streams.
 *
 * The post-decode representations.  A decoder takes a framed RTCM payload
 * and produces values from these structs (or a vector of them when the
 * message carries per-satellite data).
 *
 * The SSR types map both legacy RTCM SSR (1057-1068 and 1240-1270, per-system
 * message blocks) and IGS-SSR 4076 (one message type with per-system sub-types
 * 1..7: orbit, clock, combined orbit-clock, high-rate clock, code bias, phase
 * bias, URA) into one set of internal structs.  System and signal are carried
 * in the per-satellite records, not in the message type.
 */

#include "common/GnssTypes.hpp"
#include "math/TimeUtils.hpp"
#include <Eigen/Dense>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace GnssProcessor {

/**
 * @brief Header fields shared by all SSR messages.
 *
 * Carries the SSR epoch time, the update-interval indicator, the IOD-SSR
 * counter (which binds the orbit, clock and bias messages of one solution
 * together), and the provider and solution identifiers.
 */
struct SsrHeader {
    GnssTime epoch_time{0, 0.0};        ///< SSR epoch time (GPS time scale).
    int      update_interval_index{0};  ///< 4-bit update-interval indicator (DF391 / IDF004); seconds via @ref ssrUpdateIntervalSeconds.
    bool     multi_message{false};      ///< More SSR sub-messages follow for this epoch.
    int      iod_ssr{0};                ///< 4-bit IOD-SSR (DF413).
    int      provider_id{0};            ///< 16-bit provider identifier (DF414).
    int      solution_id{0};            ///< 4-bit solution identifier (DF415).
    int      dispersive_bias_consistency{0}; ///< Phase-bias messages only: 1-bit dispersive-bias consistency indicator, read once per message after the solution id (0 for every other body).
    int      mw_consistency{0};              ///< Phase-bias messages only: 1-bit Melbourne-Wübbena consistency indicator, read once per message after the dispersive-bias indicator (0 for every other body).
    System   system{System::Unknown};   ///< GNSS system this header applies to.
};

/**
 * @brief Seconds of an SSR update-interval indicator (RTCM DF391, IGS-SSR IDF004).
 *
 * The 16 indicators of IGS SSR Format v1.00 Table 7 (IDF004), the same table as
 * RTCM 10403.3 DF391: 1, 2, 5, 10, 15, 30, 60, 120, 240, 300, 600, 900, 1800,
 * 3600, 7200 and 10800 s.  The update interval is not the transmission rate: it
 * names the interval, aligned to 00:00:00 GPS time, whose parameters belong
 * together, and the parameters stay valid for at least that long.
 *
 * @param index The 4-bit indicator as decoded.
 * @return The update interval in seconds; 0 for an index outside 0..15.
 */
inline double ssrUpdateIntervalSeconds(int index) {
    constexpr double kSeconds[16] = {1, 2, 5, 10, 15, 30, 60, 120, 240, 300,
                                     600, 900, 1800, 3600, 7200, 10800};
    return (index >= 0 && index < 16) ? kSeconds[index] : 0.0;
}

/**
 * @brief Reference time t0 of an SSR orbit or clock correction.
 *
 * IGS SSR Format v1.00 sec. 4: the reference time of the correction terms is the
 * SSR epoch time plus half the update interval, except for indicator 0 (1 s),
 * which uses the epoch time itself.  The orbit rates and the clock polynomial are
 * evaluated at dt = t - t0.  An interval of 1 s or less, including the 0 that
 * in-process network records carry (they declare no interval), leaves t0 at the
 * epoch.
 *
 * @param epoch_time        SSR epoch time from the message header.
 * @param update_interval_s Update interval of the message (@ref GnssProcessor::ssrUpdateIntervalSeconds "ssrUpdateIntervalSeconds").
 * @return t0 on the GPS time scale.
 */
inline GnssTime ssrReferenceTime(const GnssTime& epoch_time, double update_interval_s) {
    if (update_interval_s <= 1.0) return epoch_time;
    GnssTime t0 = epoch_time;
    t0.tow += 0.5 * update_interval_s;
    constexpr double kSecondsInWeek = static_cast<double>(TimeUtils::SECONDS_IN_WEEK);
    if (t0.tow >= kSecondsInWeek) {
        t0.tow  -= kSecondsInWeek;
        t0.week += 1;
    }
    return t0;
}

/**
 * @brief Satellite reference point an SSR orbit correction is expressed for.
 *
 * The two SSR dialects differ in the point the corrected orbit refers to:
 *   - Legacy RTCM SSR (1057/1060, 1240-series, …) corrects the broadcast
 *     orbit to the satellite antenna phase center (APC): RTCM 10403.3
 *     sec. 3.5.12, "the reference point … is the antenna phase centre".
 *   - IGS-SSR (RTCM 4076) corrects it to the center of mass (CoM), per IGS
 *     SSR Format v1.00 sec. 4.  This matches the SP3/CLK convention, so the
 *     user model still applies the satellite PCO (ATX z-offset) itself.
 *
 * @c PppModel applies the satellite PCO unconditionally, which is correct for
 * SP3 (CoM) and 4076 (CoM) orbits.  With an APC-referenced legacy-SSR orbit
 * in effect, that PCO term counts the z-offset twice (0.6-2.6 m along the
 * LOS); the tag lets the model skip it (see
 * @c realtime.honor_ssr_reference_point).  The default is @c CoM, so every
 * existing construction (network products, tests) is unchanged.
 */
enum class SsrReferencePoint {
    CoM,  ///< Corrected orbit points at the satellite center of mass (IGS-SSR 4076, SP3 convention).
    APC   ///< Corrected orbit points at the satellite antenna phase center (legacy RTCM SSR).
};

/**
 * @brief Per-satellite orbit correction in radial / along-track / cross-track frame.
 *
 * Corrections are deltas relative to the broadcast ephemeris identified
 * by @c iode.  Apply by transforming @c delta_rac into ECEF using the
 * satellite's instantaneous orbit frame (radial = position unit vector,
 * along = velocity unit vector projected onto plane normal to radial,
 * cross = radial × along) and subtracting from the broadcast position.
 */
struct SsrOrbitCorrection {
    std::string     sat;                ///< Satellite identifier (e.g. "G01", "E11").
    int             iode{-1};           ///< Issue of Data, Ephemeris (DF071), in the IGS-SSR matching convention; -1 = unknown, for which iodeMatches() is permissive.  Decoders always set it explicitly, so the default affects only unstamped test and product constructions (RTF-2/RT0-1 sibling).
    Eigen::Vector3d delta_rac{Eigen::Vector3d::Zero()};      ///< Radial/Along/Cross delta (meters).
    Eigen::Vector3d delta_rac_dot{Eigen::Vector3d::Zero()};  ///< Time derivatives (meters/sec).
    GnssTime        received_time{0, 0.0};                   ///< When the correction was received (host clock on the GPS time scale; staleness gate).
    GnssTime        epoch_time{0, 0.0};                      ///< SSR epoch time from the message header.  The dt base of delta_rac_dot is the reference time @ref GnssProcessor::ssrReferenceTime "ssrReferenceTime(epoch_time, update_interval_s)".
    double          update_interval_s{0.0};                  ///< Update interval of the message (s); 0 = none declared (in-process network records), so the reference time is the epoch.
    int             iod_ssr{0};                              ///< Provider IOD-SSR at receive time.
    /// Satellite reference point of the corrected orbit: @c APC for legacy
    /// 1057/1240-series decodes, @c CoM for IGS-SSR 4076.  The default @c CoM
    /// leaves every non-decoder construction (network products, tests)
    /// unchanged.  Consumed via @c SsrCorrectionStore::OrbitClockCorrection.
    /// (RTB-5)
    SsrReferencePoint reference_point{SsrReferencePoint::CoM};
};

/**
 * @brief Per-satellite clock correction (polynomial in time-from-epoch).
 *
 * The clock correction in meters at time @p t is:
 *     dC(t) = c0 + c1·dt + c2·dt²,  dt = t - t0,
 *     t0 = ssrReferenceTime(epoch_time, update_interval_s)
 * Apply by adding to the broadcast clock bias (also in meters).
 */
struct SsrClockCorrection {
    std::string sat;                    ///< Satellite identifier.
    double      c0{0.0};                ///< Polynomial offset (meters).
    double      c1{0.0};                ///< Polynomial drift (m/s).
    double      c2{0.0};                ///< Polynomial drift rate (m/s^2).
    GnssTime    received_time{0, 0.0};  ///< Host-clock receive time on the GPS time scale (staleness gate).
    GnssTime    epoch_time{0, 0.0};     ///< SSR epoch time from the message header; the polynomial's dt base is @ref GnssProcessor::ssrReferenceTime "ssrReferenceTime(epoch_time, update_interval_s)".
    double      update_interval_s{0.0}; ///< Update interval of the message (s); 0 = none declared (in-process network records), so the reference time is the epoch.
    int         iod_ssr{0};             ///< IOD-SSR of the message header (DF413), which binds this clock to the orbit and bias messages of the same solution.
    /// True when the clock was computed against the orbit correction of its own SSR
    /// solution, as every RTCM and IGS-SSR clock message is (IGS SSR Format v1.00
    /// sec. 4: orbit and clock corrections of one IOD-SSR belong together).  Such a
    /// clock applies only together with a fresh orbit correction of the same
    /// IOD-SSR (@c SsrCorrectionStore::getOrbitClock): on the uncorrected broadcast
    /// orbit it leaves the orbit correction out of the range while counting the
    /// satellite as corrected.  The SSR decoder sets it.  False for a clock that is
    /// defined against the orbit the user already holds (the network producer's
    /// records, which carry no orbit correction), which applies on its own.
    bool        needs_orbit_correction{false};
    /// Network clock discontinuity counter, an internal extension populated only
    /// by @c NetworkProductEmitter.  It is 0 for RTCM/IGS-SSR-decoded clocks (the
    /// wire standard has no such field) and whenever the network producer's
    /// clock-disc channel (@c network.emit_clock_disc) is off.  It increments
    /// when the producer's per-constellation clock datum re-references (a
    /// clock-pivot handover in this satellite's constellation).  Not serialized:
    /// replay recomputes it deterministically from the per-epoch datum-change
    /// signal, as for the phase and code disc counters.  The consumer records the
    /// re-reference and, if it carries a stiff receiver-clock state, re-inflates
    /// it; this is the clock analog of the phase-bias ambiguity reset.
    int         disc_counter{0};
    /// Broadcast ephemeris version (IODE, in the IGS-SSR matching convention) that
    /// the producer's C0 baseline refers to.  -1 = unknown: the RTCM/IGS-SSR wire
    /// clock message carries no IODE, so decoded clocks leave this at -1 and
    /// @c getOrbitClock gates on the paired orbit's IODE instead (byte-identical
    /// to the behaviour without this field).  Only the network producer in
    /// @c brdc_rts mode stamps it >= 0 (C0 is then a delta against
    /// broadcast(IODE)); the consumer then gates clock application on
    /// @c iodeMatches(brdc_iode, iode) instead of the orbit anchor.  (RTF-2)
    int         iode{-1};
    /// Orbit coherence echo: the IOD-SSR of the RTS orbit correction this clock
    /// was estimated against.  Broadcast radial-orbit error is absorbed 1:1 into
    /// the estimated clock, so the consumer checks that it applies the same orbit
    /// update the producer used (echo check).  -1 = not stamped (standard
    /// SSR, or not brdc_rts).  (RTF-2)
    int         orbit_iod_ssr{-1};
    /// SSR content epoch of that referenced RTS orbit correction (the other
    /// operand of the consumer's orbit/clock age-skew budget).  {0,0} = not
    /// stamped.  (RTF-2)
    GnssTime    orbit_epoch{0, 0.0};
    /// Formal 1σ (m) of the combined code correction for this satellite (clock
    /// plus code bias at a reference signal), from the network shared covariance
    /// (EWMA(σ̂0)×√Var(clk+cb), cross-covariance included).  An internal
    /// extension populated only by @c NetworkProductEmitter and carried on the
    /// C-record @c sigcc= wire token; 0 for every RTCM/IGS-SSR-decoded clock and
    /// when @c network.emit_combined_sigma is off.  During reconvergence after a
    /// satellite rises, the individual clock and bias σ are cm-level while this
    /// combined σ is mm-level (the components are strongly correlated), so a
    /// consumer that weights by it, rather than by the RSS of the individual σ,
    /// keeps using a fresh satellite's products instead of deweighting them by
    /// 10–100× (Zhang 2021 / Psychas 2024b).  (M4, contract v2)
    double      combined_code_sigma_m{0.0};
    /// Correlation ρ (dimensionless, [-1,1]) between this satellite's combined
    /// code and combined phase corrections at the reference signal.  Both share
    /// the clock term, so ρ is typically 0.6–0.9 (Psychas Fig. 5).  0 for decoded
    /// clocks and when the channel is off; C-record @c rho= wire token.  Carried
    /// for a future correlated-measurement (full-R) consumer; the present
    /// diagonal-R consumer does not apply it (it has no off-diagonal slot).
    /// (M4, contract v2)
    double      code_phase_corr{0.0};
    /// The satellite's wander term (m): the rms of the 30 s step of the level a user reads through the
    /// ionosphere-free phase (clock less the ionosphere-free combination of the phase biases), over the
    /// producer's trailing 30 minutes, the constellation's median taken out (products/WanderTerm.hpp).  An
    /// internal extension populated only by @c NetworkProductEmitter and carried on the C-record @c wnd= token;
    /// 0 for every RTCM/IGS-SSR-decoded clock and when @c network.emit_wander_term is off.  Read only by the
    /// 1 s user's carry (@c network.closed_loop.carry.wander_term).
    double      wander_m{0.0};
    /// The epoch of the network solve that the biases sent with this clock belong to, when the clock was solved
    /// between two solves (the E line's @c solve= token, @c NetworkSolutionEpoch::solve_time); {0,0} = the record's
    /// own epoch.  An internal extension like the ones above.  Read only by the 1 s user's carry
    /// (@c network.closed_loop.carry.clock_each_second).
    GnssTime    solve_time{0, 0.0};
};

/**
 * @brief Combined orbit + clock correction (RTCM 1060/1066, IGS-SSR sub-type 3).
 *
 * Packed in one message so orbit and clock share a consistent IOD.
 */
struct SsrCombinedCorrection {
    std::string     sat;                ///< Satellite identifier (e.g. "G01", "E11").
    int             iode{-1};           ///< Issue of Data, Ephemeris; -1 = unknown, treated as permissive (decoders set it explicitly; RTF-2/RT0-1 sibling).
    Eigen::Vector3d delta_rac{Eigen::Vector3d::Zero()};      ///< Radial/Along/Cross orbit delta (meters).
    Eigen::Vector3d delta_rac_dot{Eigen::Vector3d::Zero()};  ///< Time derivatives of the orbit delta (meters/sec).
    double          c0{0.0};            ///< Clock polynomial offset (meters).
    double          c1{0.0};            ///< Clock polynomial drift (m/s).
    double          c2{0.0};            ///< Clock polynomial drift rate (m/s^2).
    GnssTime        received_time{0, 0.0};  ///< Host-clock receive time on the GPS time scale (staleness gate).
    GnssTime        epoch_time{0, 0.0};     ///< SSR epoch time from the message header; the shared orbit and clock dt base is @ref GnssProcessor::ssrReferenceTime "ssrReferenceTime(epoch_time, update_interval_s)".
    double          update_interval_s{0.0}; ///< Update interval of the message (s); 0 = none declared, so the reference time is the epoch.
    int             iod_ssr{0};             ///< IOD-SSR of the message header (DF413).
    /// Satellite reference point of the corrected orbit: @c APC for legacy
    /// 1060/1243-series decodes, @c CoM for IGS-SSR 4076.  The default @c CoM
    /// leaves every non-decoder construction unchanged.  The clock part does not
    /// depend on the reference point (it is a scalar range bias).  (RTB-5)
    SsrReferencePoint reference_point{SsrReferencePoint::CoM};
};

/**
 * @brief Per-satellite code biases (one entry per signal).
 *
 * Bias is in meters: the satellite bias present in the observed pseudorange, so it is
 * subtracted from the observation (added to the modelled range).  The RTCM and IGS-SSR
 * wire value is the correction added to the pseudorange, the negative of this; the
 * decoder negates it.  Signal keys are RINEX 3 observation codes (e.g. "C1C", "C2W").
 */
struct SsrCodeBias {
    std::string                    sat;                 ///< Satellite identifier (e.g. "G01", "E11").
    std::map<std::string, double>  bias_per_signal;     ///< RINEX obs code -> meters.
    /// RINEX obs code -> network code-bias discontinuity counter.
    ///
    /// Empty for RTCM/IGS-SSR-decoded code biases: the wire standard has a
    /// per-signal discontinuity field for phase biases only, because only phase
    /// carries an integer property.  This is an internal extension, populated
    /// only by @c NetworkProductEmitter when @c network.estimate_sat_code_bias is
    /// on.  It increments when the producer's per-(constellation, signal)
    /// sum-to-zero datum re-references (a satellite for that signal rises or
    /// sets), when a satellite's ionosphere-free pin band-set changes, or on a
    /// forced (clock-pivot) datum change.  Not serialized: replay recomputes it
    /// deterministically from the per-epoch satellite-set composition, as on the
    /// phase path.
    std::map<std::string, int>     disc_per_signal;
    GnssTime                       received_time{0, 0.0};  ///< Staleness-gate time stamp: host-clock receive time on the GPS time scale for a decoded record, the solution epoch for an in-process network record.
    int                            iod_ssr{0};             ///< IOD-SSR of the message header (DF413).
};

/**
 * @brief Phase-bias entry for one (sat, signal) pair.
 *
 * For PPP-RTK ambiguity resolution the integer indicators (@c signal_integer,
 * @c wide_lane_integer) and the @c discontinuity_counter are essential: they
 * tell the rover whether the bias preserves the integer property of the
 * ambiguity and when the bias jumped (which forces an ambiguity reset).
 */
struct SsrPhaseBiasEntry {
    double bias_m{0.0};                 ///< Phase bias (meters) present in the carrier phase; subtract from the observable.  The negative of the RTCM / IGS-SSR wire value, which is added.
    bool   signal_integer{false};       ///< Bias preserves integer ambiguity (per IGS-SSR).
    int    wide_lane_integer{0};        ///< Wide-lane integer indicator (2 bits).
    int    discontinuity_counter{0};    ///< Increments on bias discontinuity (forces AR reset).
    /// 1σ formal uncertainty (m) of this phase-bias correction, from the network
    /// shared covariance (EWMA(σ̂0)×√var, gauge-exact).  The wire format has no
    /// such field, so this is an internal extension of the in-process store
    /// (closed-loop consumer only): 0 for every RTCM/IGS-SSR-decoded bias and for
    /// network products emitted with @c network.emit_phase_bias_sigma off.  With
    /// @c network.consume_phase_bias_sigma on, the consumer adds sigma_m² to the
    /// measurement variance of that phase row (the Tienstra §6.6 phase-bias block
    /// of Qŷ_B1 that the diagonal-only URA channel omits).  (B1b)
    double sigma_m{0.0};
    /// Formal 1σ (m) of the combined phase correction for this (sat, signal):
    /// clock plus phase bias, cross-covariance included.  Ionosphere is excluded:
    /// the network iono is SH-VTEC, supplied separately via @c SsrSlantIono with
    /// its own σ, and bundling it here would count it twice.  Differs from
    /// @c sigma_m (the phase-bias term alone): this is the quality of the whole
    /// satellite-side phase correction the consumer applies.  0 for decoded biases
    /// and when @c network.emit_combined_sigma is off; carried on the P-record
    /// @c sigc= wire token.  With @c closed_loop.consume_combined_sigma on, the
    /// consumer adds @c combined_sigma_m² (age-inflated) to the phase row variance
    /// in place of the RSS of URA and @c sigma_m.  That value is mm-level for a
    /// fresh satellite whose individual σ are cm-level, so a reconverging
    /// satellite is not deweighted out of the solution.  (M4, contract v2)
    double combined_sigma_m{0.0};
    /// The producer's hold generation for this (sat, signal)
    /// (@c network.emit_pb_hold).  0 = not held: @ref bias_m is a
    /// per-epoch estimate and the consumer reacts as it does without the knob, so
    /// every RTCM/IGS-SSR-decoded bias and every product from a producer without
    /// the knob reads 0 and behaves unchanged.  Nonzero = @ref bias_m is constant
    /// for the life of that generation (the producer froze it at the generation's
    /// first emitted value and kept estimating behind it), so a change of
    /// @ref discontinuity_counter carries no value step and is ignored, and a
    /// change of this field is the declaration that re-floats the ambiguity.
    /// Carried on the P-record @c gen= wire token and stamped in-process at
    /// @c NetworkProductEmitter.cpp's phase-bias entry build.
    std::uint32_t hold_generation{0};
};

/**
 * @brief Per-satellite phase biases (one entry per signal) plus yaw metadata.
 *
 * The yaw_angle / yaw_rate fields describe the satellite attitude state the
 * provider used when computing the phase biases; the rover needs them to
 * compensate phase wind-up consistently with the network.
 */
struct SsrPhaseBias {
    std::string sat;                          ///< Satellite identifier (e.g. "G01", "E11").
    std::map<std::string, SsrPhaseBiasEntry> bias_per_signal;  ///< RINEX phase obs code (e.g. "L1C") -> bias entry.
    int      dispersive_bias_consistency{0};  ///< 1 bit (DF490); a message-header field, copied from SsrHeader onto every record of the message.
    int      mw_consistency{0};               ///< 1 bit (DF491); a message-header field, copied from SsrHeader onto every record of the message.
    double   yaw_angle_deg{0.0};              ///< Network's modelled satellite yaw (degrees).
    double   yaw_rate_deg_per_s{0.0};         ///< Network's modelled satellite yaw rate.
    GnssTime received_time{0, 0.0};           ///< Staleness-gate time stamp: host-clock receive time on the GPS time scale for a decoded record, the solution epoch for an in-process network record.
    int      iod_ssr{0};                      ///< IOD-SSR of the message header (DF413).
};

/**
 * @brief Per-satellite User Range Accuracy (URA) value.
 *
 * Encoded in RTCM as a 6-bit index; this struct carries the decoded
 * 1-sigma value in meters.  Used as a quality / weighting hint by the
 * rover's stochastic model.
 */
struct SsrUra {
    std::string sat;                        ///< Satellite identifier (e.g. "G01", "E11").
    double      ura_m{0.0};                 ///< 1-sigma user range accuracy (meters) decoded from the 6-bit index; 0 for index 0.
    GnssTime    received_time{0, 0.0};      ///< Staleness-gate time stamp: host-clock receive time on the GPS time scale for a decoded record, the solution epoch for an in-process network record.
    int         iod_ssr{0};                 ///< IOD-SSR of the message header (DF413).
};

/**
 * @brief Per-satellite undifferenced slant ionospheric delay supplied by the
 *        network producer to a closed-loop consumer.
 *
 * The producer evaluates its co-estimated single-layer SH-VTEC field at the
 * consumer's ionospheric pierce point for each satellite, maps VTEC to slant
 * with the thin-shell obliquity, and expresses the result as a range delay on
 * GPS L1 (the reference of the consumer's per-satellite slant-iono state; see
 * @c MeasurementModel's iono Jacobian, α=(f_L1/f)²).  It is emitted
 * undifferenced per satellite: a vertical-to-slant mapping intervenes at the
 * user, so the value is not between-satellite differenced (Odijk 2016
 * Table 11).  It carries a per-LOS 1σ so the consumer can weight it as an
 * ionosphere-weighted / BLUP prior instead of treating it as exact.  Carried
 * in-process only (an owned @c SsrCorrectionStore channel); it is not part of
 * the on-disk product stream.
 */
struct SsrSlantIono {
    std::string sat;                     ///< Satellite identifier (e.g. "G01", "E11").
    double      iono_m{0.0};             ///< Slant ionospheric delay on GPS L1 (m), undifferenced.
    double      sigma_m{0.0};            ///< Per-LOS representativeness 1σ (m).
    GnssTime    received_time{0, 0.0};   ///< Time stamp that the freshness gate of this channel reads; the network producer sets it to the epoch the value was computed for.
    int         iod_ssr{0};              ///< IOD-SSR tag; the network producer leaves it 0 here (the store keeps the epoch's IOD-SSR in its header).
};

/**
 * @brief Per-satellite high-rate clock correction (RTCM 1062/1068/etc, IGS-SSR sub-type 4).
 *
 * High-rate clocks are an additive delta on top of the standard clock
 * polynomial, updated more frequently (typically 1 s vs 5-30 s).  A delta
 * refines one clock message: the one with the same IOD-SSR whose update
 * interval contains the high-rate epoch (IGS SSR Format v1.00 sec. 4 and 4.2).
 * Once a newer clock message replaces that polynomial, the delta no longer
 * applies; @c SsrCorrectionStore::getOrbitClock pairs the two.
 */
struct SsrHighRateClock {
    std::string sat;                    ///< Satellite identifier (e.g. "G01", "E11").
    double      dc{0.0};                ///< Additive clock correction delta (meters).
    GnssTime    received_time{0, 0.0};  ///< Host-clock receive time on the GPS time scale (staleness gate).
    GnssTime    epoch_time{0, 0.0};     ///< SSR epoch time from the message header (pairs the delta with its clock message).
    double      update_interval_s{0.0}; ///< Update interval of the high-rate message (s); 0 = none declared.
    int         iod_ssr{0};             ///< IOD-SSR of the message header (DF413); matches the clock message that this delta refines.
};

/**
 * @brief A decoded RTCM 1005/1006 stationary reference station ARP.
 *
 * Seeds the reference-station coordinates for DGNSS / RTK base streams.
 * 1006 carries an antenna height in addition to the ARP.
 */
struct RtcmStationCoords {
    int             reference_station_id{0};             ///< 12-bit reference station id (DF003).
    Eigen::Vector3d arp_ecef{Eigen::Vector3d::Zero()};   ///< Antenna Reference Point ECEF (m).
    double          antenna_height{0.0};                 ///< 1006 only; 1005 leaves this 0.
    bool            has_height{false};                   ///< True for message 1006 (antenna height decoded), false for 1005.
};

/**
 * @brief A decoded RTCM 1033 receiver + antenna descriptor block (RTB-2(d)).
 *
 * Free-form metadata the reference station broadcasts about its own
 * equipment: the IGS antenna type (20-char "model + radome" convention),
 * setup id, serials, and the receiver type / firmware.  Surfaced on the
 * parser output and logged once at info; retained as storage for a future
 * SIF (station-info) cross-check.  It is not wired into the antenna model or
 * anywhere else.
 */
struct RtcmReceiverAntennaDescriptor {
    int         reference_station_id{0};  ///< DF003.
    std::string antenna_descriptor;       ///< DF030: IGS antenna type (e.g. "TRM59800.00     NONE").
    int         antenna_setup_id{0};      ///< DF031.
    std::string antenna_serial;           ///< DF033.
    std::string receiver_type;            ///< DF228: receiver type descriptor.
    std::string receiver_firmware;        ///< DF230: receiver firmware version.
    std::string receiver_serial;          ///< DF232.
};

/**
 * @brief Decoded RTCM 1230 GLONASS L1/L2 code-phase biases (RTB-2(d)).
 *
 * Per-station biases the reference receiver applies (or declares) between
 * its GLONASS code and phase observables, one per FDMA signal:
 * L1 C/A (DF423), L1 P (DF424), L2 C/A (DF425), L2 P (DF426), each in
 * meters at 0.02 m resolution.  @c fdma_signal_mask (DF422, 4 bits, MSB =
 * L1 C/A … LSB = L2 P) says which of the four fields were present in the
 * message; absent signals leave their bias at 0 with the mask bit clear.
 *
 * Surfaced on the parser output and logged once at info only.  Not wired
 * into the GLONASS inter-frequency-bias (IFB) estimation path: consuming a
 * base-receiver code-phase bias in the per-FCN-slot IFB datum is an
 * RTF-scale change (it re-references the k=0 datum the network/user IFB
 * states are built on) and needs its own change.
 */
struct RtcmGlonassBias {
    int    reference_station_id{0};   ///< DF003.
    bool   code_phase_bias_indicator{false};  ///< DF421: set when the receiver has aligned the biases.
    int    fdma_signal_mask{0};       ///< DF422 (4 bits): bit3=L1 C/A, bit2=L1 P, bit1=L2 C/A, bit0=L2 P.
    double l1_ca_bias_m{0.0};         ///< DF423 (m), valid when mask bit3 set.
    double l1_p_bias_m{0.0};          ///< DF424 (m), valid when mask bit2 set.
    double l2_ca_bias_m{0.0};         ///< DF425 (m), valid when mask bit1 set.
    double l2_p_bias_m{0.0};          ///< DF426 (m), valid when mask bit0 set.
};

} // namespace GnssProcessor
