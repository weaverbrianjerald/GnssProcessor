#pragma once

/**
 * @file ConsumerSatTrace.hpp
 * @brief Per-satellite readout of the closed-loop PPP-RTK consumer: one
 *        POD row per (satellite, raw phase signal) per consumer epoch, plus its CSV
 *        schema.
 *
 * Purpose.  `logs/closed_loop_trace.csv` carries position, `n_sats` and the AR
 * columns only.  Without per-satellite consumer content, a float re-convergence
 * cannot be separated from the slant-iono half of the RF-0b applied pair, and an
 * undeclared wire step cannot be seen reaching the consumer; this row supplies
 * that content.  See
 * `docs/record/refound/EV6_hour6_decouple_event_2026-09-15.md` §9 item 1.
 *
 * Data flow.  @ref GnssProcessor::RealTimeEngine collects one epoch of rows at the
 * tail of @c processEpoch (seam @c traceConsumerSat_ in RealTimeEngineSsrDiag.cpp,
 * the consumer-side observability seam of the real-time engine's decision tree)
 * and keeps them in a member buffer.  The network producer's emit/store seam
 * (@c networkEmitStore) reads that buffer after @c consumer->processEpoch and
 * passes it to @c NetworkRunTraces::writeConsumerSatRows, which owns the stream.
 * @c closed_loop_trace.csv uses the same ownership split.
 *
 * Measure-only.  The filter reads nothing back from this row.  Rows are collected
 * only when @c network.trace_consumer_sat is armed, so an unarmed run does not
 * allocate, does not record an event and does not open a file.
 */

#include "common/GnssTypes.hpp"   // System

#include <map>
#include <string>
#include <vector>

namespace GnssProcessor {

/// CSV header of `logs/closed_loop_sat_trace.csv`.  Kept beside the
/// row struct and the formatter so the three stay in step.
///
/// Column groups, in order:
///  - identity: `week,tow,sat,sig,code_sig,elev_deg,n_sig`
///  - applied wire corrections (m), as the consumer's own gated reads return them
///    this epoch: `clk_m` (satellite clock; blank when the SSR clock overlay
///    supplied nothing), `cb_m` (satellite code bias on `code_sig`), `pb_m`
///    (satellite phase bias on `sig`)
///  - the producer's declaration counters as the consumer sees them in the store:
///    `clk_disc,cb_disc,pb_disc` (blank when the channel carries none)
///  - the consumer's reactions to those declarations this epoch:
///    `ev_pb,ev_cb,ev_clk`, each `none` or the action names passed to
///    @c RealTimeEngine::noteConsumerSatEvent_ for that key, semicolon-joined when
///    a key took more than one.  `ev_pb` reads the `<sat>|<sig>` key, `ev_cb` the
///    `<sat>|<code_sig>` key and `ev_clk` the `<sat>|CLK` key.  The names include
///    reset_disc, reset_flip, carry_disc, carry_flip, translate_disc,
///    translate_undeclared, translate_refused, reset_<refusal> (reset_first_sight,
///    reset_basis, reset_bssd, reset_unknown_key), reset_hold_gen, reset_gen,
///    reinflate_disc, reinflate_flip, reinflate_isb, reinflate_isb_skipped,
///    flip_to_fresh, flip_to_stale, refloat_level, dhh_refused (card DHH)
///    and mark_kept (card SMK: a single-satellite mark without a product step).
///  - pre-fit innovations (m): `innov_code_m,innov_phase_m`
///  - post-fit residuals (m): `res_code_m,res_phase_m`
///  - consumer state: `amb_m,amb_var` (ambiguity state `<sat>_<sig>`),
///    `iono_m,iono_var` (per-satellite slant iono state `<sat>`)
///  - the between-satellite code row of a differenced (BSSD) consumer, written under its non-pivot satellite:
///    `sd_pivot` (the pivot it is differenced against), `sd_innov_code_m` (pre-fit innovation of the row
///    `<sat>-<pivot>` on `code_sig`, m), `sd_res_code_m` (its post-fit residual, m) and `sd_sigma_code_m` (the root of
///    the row's measurement variance, m); then the phase row `<sat>-<pivot>` on `sig`: `sd_innov_phase_m`,
///    `sd_res_phase_m`, `sd_sigma_phase_m`.  A between-satellite value mixes the two satellites' errors; it is never
///    written into the undifferenced innovation and residual columns, which stay blank for a differenced consumer.
///
/// A blank field means the consumer had no such quantity this epoch and is kept
/// distinct from zero: an absent phase bias and a zero phase bias are different
/// wires, and telling them apart is what the trace is for.
inline constexpr const char* kConsumerSatTraceHeader =
    "week,tow,sat,sig,code_sig,elev_deg,n_sig,"
    "clk_m,cb_m,pb_m,"
    "clk_disc,cb_disc,pb_disc,"
    "ev_pb,ev_cb,ev_clk,"
    "innov_code_m,innov_phase_m,"
    "res_code_m,res_phase_m,"
    "amb_m,amb_var,iono_m,iono_var,"
    "sd_pivot,sd_innov_code_m,sd_res_code_m,sd_sigma_code_m,"
    "sd_innov_phase_m,sd_res_phase_m,sd_sigma_phase_m\n";

/**
 * @brief One row of `closed_loop_sat_trace.csv`: a satellite × raw phase signal
 *        of the consumer's solution at one epoch.
 *
 * One row per (sat, signal), rather than one per satellite with keyed signal
 * columns, because that matches the consumer's state layout exactly: the ambiguity
 * state key is `<sat>_<sig>` (StateKeySchema::makeAmbiguityKey), the satellite
 * phase bias and code bias are per-signal in the SSR store, and the post-fit
 * residual rows in @c EpochMeasurement are labelled (satellite_ids,
 * signal_types) = (sat, RINEX code).  The per-satellite quantities (clock, slant
 * iono with key `<sat>` from StateKeySchema::makeIonosphereKey, elevation) repeat
 * across a satellite's rows, and @c n_sig gives the number of those rows.
 *
 * @c code_sig is the code signal paired with @c sig by band and attribute
 * (L1W→C1W, L2W→C2W).  The RF-0b pair the consumer must apply together is the
 * code bias on that signal and the slant iono, so the two share a row.
 *
 * Not included: the gain-weighted position effect of a row.  It needs the Kalman
 * gain K = P⁻HᵀS⁻¹, and neither K nor the prior P⁻ of the committed update
 * survives @c processEpoch (only the posterior does).  Reconstructing it would take
 * an O(m³) re-solve per epoch against a covariance that is no longer the one the
 * update used, which is neither cheap nor exact.  The pre-fit innovation
 * (@c innov_phase_m / @c innov_code_m) is both, and the row carries it instead.
 */
struct ConsumerSatRow {
    std::string sat;        ///< RINEX satellite id, e.g. "G23".
    std::string sig;        ///< Raw phase signal code, e.g. "L1W" (never an IF combo).
    std::string code_sig;   ///< Band+attribute-paired code signal, e.g. "C1W"; empty when the epoch carries none.
    double      elev_deg{ 0.0 };  ///< Satellite elevation (deg) from the consumer's own modeled obs.
    int         n_sig{ 0 };       ///< Raw phase signals this satellite contributes this epoch.

    bool   have_clk{ false }; ///< True when the SSR clock overlay supplied a correction this epoch (blank CSV field otherwise).
    double clk_m{ 0.0 };  ///< Applied satellite clock correction (m).
    bool   have_cb{ false };  ///< True when a satellite code bias was applied on @ref code_sig this epoch (blank CSV field otherwise).
    double cb_m{ 0.0 };   ///< Applied satellite code bias on @ref code_sig (m).
    bool   have_pb{ false };  ///< True when a satellite phase bias was applied on @ref sig this epoch (blank CSV field otherwise).
    double pb_m{ 0.0 };   ///< Applied satellite phase bias on @ref sig (m).

    bool   have_clk_disc{ false }; ///< True when the clock channel carries a discontinuity counter (blank CSV field otherwise).
    int clk_disc{ 0 };  ///< Producer clock discontinuity counter.
    bool   have_cb_disc{ false };  ///< True when the code-bias channel carries a discontinuity counter (blank CSV field otherwise).
    int cb_disc{ 0 };   ///< Producer code-bias discontinuity counter on @ref code_sig.
    bool   have_pb_disc{ false };  ///< True when the phase-bias channel carries a discontinuity counter (blank CSV field otherwise).
    int pb_disc{ 0 };   ///< Producer phase-bias discontinuity counter on @ref sig.

    std::string ev_pb{ "none" };   ///< Consumer reaction to the phase-bias declaration this epoch.
    std::string ev_cb{ "none" };   ///< Consumer reaction to the code-bias declaration this epoch.
    std::string ev_clk{ "none" };  ///< Consumer reaction to the clock declaration this epoch.

    bool   have_innov_code{ false };  ///< True when the epoch's update held a code row for this satellite and signal (blank CSV field otherwise).
    double innov_code_m{ 0.0 };   ///< Pre-fit innovation, code row (m).
    bool   have_innov_phase{ false }; ///< True when the epoch's update held a phase row for this satellite and signal (blank CSV field otherwise).
    double innov_phase_m{ 0.0 };  ///< Pre-fit innovation, phase row (m).
    bool   have_res_code{ false };    ///< True when a post-fit code residual exists for this row (blank CSV field otherwise).
    double res_code_m{ 0.0 };     ///< Post-fit residual, code row (m).
    bool   have_res_phase{ false };   ///< True when a post-fit phase residual exists for this row (blank CSV field otherwise).
    double res_phase_m{ 0.0 };    ///< Post-fit residual, phase row (m).

    bool   have_amb{ false };  ///< True when the filter holds an ambiguity state for this satellite and signal (blank CSV fields otherwise).
    double amb_m{ 0.0 };  ///< Ambiguity state value (m).
    double amb_var{ 0.0 };   ///< Ambiguity state variance (m²).
    bool   have_iono{ false }; ///< True when the filter holds a slant-iono state for this satellite (blank CSV fields otherwise).
    double iono_m{ 0.0 }; ///< Slant-iono state value (m).
    double iono_var{ 0.0 };  ///< Slant-iono state variance (m²).

    bool   have_sd_code{ false };  ///< True when the update held the between-satellite code row `<sat>-<pivot>` on @ref code_sig (blank CSV fields otherwise).
    std::string sd_pivot;          ///< The pivot of that row.
    double sd_innov_code_m{ 0.0 }; ///< Its pre-fit innovation (m).
    double sd_res_code_m{ 0.0 };   ///< Its post-fit residual (m).
    double sd_sigma_code_m{ 0.0 }; ///< The root of its measurement variance (m).
    bool   have_sd_phase{ false };  ///< True when the update held the between-satellite phase row `<sat>-<pivot>` on @ref sig (blank CSV fields otherwise).
    double sd_innov_phase_m{ 0.0 }; ///< Its pre-fit innovation (m).
    double sd_res_phase_m{ 0.0 };   ///< Its post-fit residual (m).
    double sd_sigma_phase_m{ 0.0 }; ///< The root of its measurement variance (m).

    /**
     * @brief The phase of a differenced consumer against the model at its final state of the epoch, for readers in the
     *        process: no column of the file.
     *
     * Observed minus modelled at the reported position, with the applied phase bias and the ambiguity state taken off;
     * the slant ionosphere, the receiver clock and the phase-colour state stay in it.
     */
    struct PhaseMisfit {
        bool   usable{ false };         ///< The signal's ambiguity is held to the constellation's reference satellite and the row was in the epoch's update, or the satellite is that reference.
        bool   reference{ false };      ///< The satellite is its constellation's reference.
        System system{};                ///< The constellation.
        double freq_hz{ 0.0 };          ///< The signal's carrier (Hz).
        double value_m{ 0.0 };          ///< The misfit (m).
        double var_m2{ 0.0 };           ///< The phase's stated variance (m^2).
        double colour_var_m2{ 0.0 };    ///< The phase-colour state's stationary variance (m^2; 0 without the state).
        double azim_deg{ 0.0 };         ///< Azimuth (deg).
        double mf_wet{ 0.0 };           ///< Wet mapping function.
    };
    PhaseMisfit omc;   ///< Unusable for an undifferenced consumer.
};

/**
 * @brief Format one @ref GnssProcessor::ConsumerSatRow "ConsumerSatRow" as a CSV line for @ref GnssProcessor::kConsumerSatTraceHeader "kConsumerSatTraceHeader".
 *
 * Pure (no I/O, no engine state), so the schema is unit-testable on its own
 * (tests/test_consumer_sat_trace.cpp).  Fixed precision per column group: 3 dp for
 * tow and elevation, 6 dp for every metre quantity (sub-mm, so a 0.5 mm wire step
 * is still visible), 6 significant digits for variances.  An absent quantity
 * writes an empty field.
 *
 * @param week GPS week of the consumer epoch.
 * @param tow  GPS time of week of the consumer epoch (s).
 * @param r    The row.
 * @return The CSV line, newline-terminated.
 */
std::string formatConsumerSatRow(int week, double tow, const ConsumerSatRow& r);

/// Run state of the per-satellite readout (RealTimeEngineSsrDiag.cpp).
struct ConsumerSatTraceState {
    /// Armed by RealTimeEngine::setConsumerSatTrace.  Gates both the tail harvest and the
    /// per-key event recording (noteConsumerSatEvent_), so an unarmed
    /// engine does no allocation and no map write anywhere on the epoch path.
    bool armed{ false };
    /// This epoch's harvested rows (cleared at the top of every processEpoch).
    std::vector<ConsumerSatRow> rows;
    /// This epoch's consumer reactions, "<sat>|<signal>" or "<sat>|CLK" -> the
    /// action name(s).  Filled by noteConsumerSatEvent_ from every step that acts
    /// on a satellite: the readmits, the slip tests, the datum-break seams, the
    /// innovation screen, the code-bias gap and, at the tail, the level check.
    /// Read by traceConsumerSat_, which has no column for "<sat>|LVL" (a declared
    /// level step) and "<sat>|EPH" (a broadcast-baseline jump); cleared with the
    /// row buffer.
    std::map<std::string, std::string> events;
};

} // namespace GnssProcessor
