#pragma once
/**
 * @file DatumHold.hpp
 * @brief The user's check of a datum change of the network: keep or reset each satellite
 *        (card DHH, key @c network.closed_loop.datum_change_keep_holds).
 *
 * A clock-pivot handover of the network re-expresses one constellation's clocks by a
 * common step (the S-transform) and leaves its phase biases where they were.  Under
 * @c network.datum_change_mark_scope "clock" the stream steps only the clock counters of
 * that constellation, so a satellite whose clock counter stepped while none of its phase
 * counters did is a satellite of a datum change.  A between-satellite differenced user can
 * keep its holds on such a satellite when the step of the correction it applies is common:
 * the step cancels in every between-satellite difference and the receiver clock absorbs it.
 *
 * This file holds the decision only, as a plain value function, so it is tested without an
 * engine.  The engine seam (@c RealTimeEngine::reactToDatumChange_, RealTimeEngineSsrBreaks.cpp)
 * gathers one @ref DatumHoldSample per (satellite, phase signal) of the stepped satellites,
 * calls @ref decideDatumHold and resets the ambiguities of a satellite the decision refuses.
 *
 * The quantity checked is the drift-corrected step of the correction of each
 * phase signal, (clock c0 plus phase bias) at this epoch less the previous one, less the
 * same step one epoch earlier.  The phase row applies the bias less the clock: under
 * @c network.closed_loop.keep_test_form "applied" or "applied_iono_free" that difference is checked
 * in place of the sum, per signal under both (AppliedCorrection.hpp).  Its median over the stepped satellites of a
 * (constellation, signal) is the common step; a satellite is kept when every one of its
 * signals lies within @ref kDatumHoldBoundM of that median.
 */

#include <string>
#include <vector>

namespace GnssProcessor {

/// Residual bound (m): the bound of the network's purity check
/// (@c NetworkProductEmitter::kDatumScopeCommonBoundM): 2.6 times the largest datum-epoch
/// residual measured (11.5 mm) and below a quarter cycle of the shortest wavelength used.
inline constexpr double kDatumHoldBoundM = 0.03;
/// Minimum number of satellites with a drift-corrected step for the median of a
/// (constellation, signal) group; fewer refuses the whole group.
inline constexpr int kDatumHoldMinSats = 4;
/// Epochs after a datum change in which the hold release rule's releases are counted as
/// re-validation releases (the re-coupling edge).
inline constexpr int kDatumHoldWindowEpochs = 20;

/// One (satellite, phase signal) of a satellite whose clock counter stepped this epoch while
/// none of its phase counters did.
struct DatumHoldSample {
    std::string sat;               ///< RINEX satellite id, e.g. "G10".
    char        constellation{'G'};///< RINEX constellation letter.
    std::string signal;            ///< RINEX phase signal, e.g. "L1C".
    bool        has_step{false};   ///< False: no two consecutive earlier corrections for this key.
    double      step_m{0.0};       ///< Drift-corrected step of the correction (@c keepTestCorrectionM) (m); read when @c has_step.
};

/// Why a satellite was refused (its ambiguities are reset, as today).
enum class DatumHoldRefusal { None, NoHistory, OverBound, FewSatellites };

/// The decision for one satellite.
struct DatumHoldVerdict {
    std::string      sat;                         ///< RINEX satellite id.
    bool             keep{false};                 ///< True: its holds and states are kept.
    double           residual_m{0.0};             ///< Largest |step - group median| over its signals (m).
    DatumHoldRefusal why{DatumHoldRefusal::None}; ///< The refusal when @c keep is false.
};

/**
 * @brief Keep or refuse each satellite of a datum change.
 *
 * Per (constellation, signal) the median of the steps of the samples that have one is the
 * common step.  A satellite is kept when every one of its samples has a step and lies within
 * @p bound_m of its group's median and every group it belongs to has at least @p min_sats
 * steps.  A refused satellite names the first refusal met over its samples.
 *
 * @param samples  One row per (satellite, phase signal), any order.
 * @param bound_m  Residual bound (m), @ref kDatumHoldBoundM in the engine.
 * @param min_sats Minimum steps per group, @ref kDatumHoldMinSats in the engine.
 * @return One verdict per satellite, sorted by satellite id.
 */
std::vector<DatumHoldVerdict> decideDatumHold(const std::vector<DatumHoldSample>& samples,
                                              double bound_m = kDatumHoldBoundM,
                                              int min_sats = kDatumHoldMinSats);

/// @brief Name of a refusal for log lines and the satellite trace.
/// @param r The refusal.
/// @return "none", "no_history", "over_bound" or "few_satellites".
const char* datumHoldRefusalName(DatumHoldRefusal r);

/// Run-end counters of the keep-holds reaction (both edges of invariant #7).
struct DatumHoldCounters {
    long long changes_met{0};          ///< Epochs with at least one satellite of a datum change.
    long long sats_kept{0};            ///< Satellites kept (states and holds untouched).
    long long sats_refused{0};         ///< Satellites refused (ambiguities reset).
    long long refused_no_history{0};   ///< ...of which: no two earlier corrections.
    long long refused_over_bound{0};   ///< ...of which: residual over the bound.
    long long refused_few{0};          ///< ...of which: too few satellites in a group.
    double    max_residual_m{0.0};     ///< Largest residual of a kept satellite (m).
    long long holds_at_change{0};      ///< Held pairs of the integer search just before each change, summed.
    long long released_in_window{0};   ///< Holds that left within kDatumHoldWindowEpochs after a change.
    long long held_at_window_end{0};   ///< Held pairs at the end of each window, summed.
};

} // namespace GnssProcessor
