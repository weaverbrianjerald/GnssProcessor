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
 * This file holds the decision, as a plain value function, so it is tested without an engine, and
 * the run state the engine keeps for it (DatumHoldState).  The engine seam
 * (@c RealTimeEngine::reactToDatumChange_, RealTimeEngineKeepHolds.cpp) gathers one
 * @ref DatumHoldSample per (satellite, phase signal) of the stepped satellites, calls
 * @ref decideDatumHold and resets the ambiguities of a satellite the decision refuses.
 *
 * The quantity checked is the drift-corrected step of the correction of each
 * phase signal, (clock c0 plus phase bias) at this epoch less the previous one, less the
 * same step one epoch earlier.  The phase row applies the bias less the clock: under
 * @c network.closed_loop.keep_test_form "applied" or "applied_iono_free" that difference is checked
 * in place of the sum, per signal under both (AppliedCorrection.hpp).  Its median over the stepped satellites of a
 * (constellation, signal) is the common step; a satellite is kept when every one of its
 * signals lies within @ref kDatumHoldBoundM of that median.
 *
 * The step needs two earlier corrections.  Over two equal intervals it is formed as built.  Over
 * unequal ones (the first updates after a skip of the waiting user's queue, or after a product
 * epoch that did not come) the drift of the interval before is scaled by the ratio of the two
 * intervals, and the step carries the extra uncertainty of that extrapolation
 * (@ref datumHoldExtraSigmaM, a model fitted to the network's products).  The residual bound of
 * such a step grows by @ref kDatumHoldDriftSigmas times that uncertainty.  Where that multiple
 * passes @ref kDatumHoldBoundM itself, the step cannot be tested and the satellite is refused, as
 * before, under its own name (drift_over_line).
 */

#include <array>
#include <map>
#include <string>
#include <utility>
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
/// White noise of one correction value (m), the first term of @ref datumHoldExtraSigmaM's model.
/// Fitted on 2026-12-17 to the spread of the step against its group median, over intervals of 30 to
/// 1800 s, on the network's products of days 316 and 318 of 2026 (the dense Oregon network, 30 s
/// epochs; robust sigma 1.0 mm at 30 s, 7.8 mm at 270 s, 18.3 mm at 630 s).
inline constexpr double kDatumHoldWhiteM = 0.000565;
/// Random walk of the correction's drift (m^2/s^3), the second term of the model; fitted with
/// @ref kDatumHoldWhiteM.
inline constexpr double kDatumHoldDriftQ = 3.96e-13;
/// The interval (s) of the two equal intervals at which @ref kDatumHoldBoundM was set: the network's
/// epoch.  The extra uncertainty of a step is counted against a step over two such intervals.
inline constexpr double kDatumHoldBoundIntervalS = 30.0;
/// Multiple of a step's extra uncertainty that widens its bound.  A step whose multiple passes
/// @ref kDatumHoldBoundM is not tested (refusal drift_over_line): with a step of 30 s before it,
/// past about 350 s.
inline constexpr double kDatumHoldDriftSigmas = 3.0;

/// One (satellite, phase signal) of a satellite whose clock counter stepped this epoch while
/// none of its phase counters did.
struct DatumHoldSample {
    std::string sat;               ///< RINEX satellite id, e.g. "G10".
    char        constellation{'G'};///< RINEX constellation letter.
    std::string signal;            ///< RINEX phase signal, e.g. "L1C".
    bool        has_step{false};   ///< False: no two consecutive earlier corrections for this key.
    double      step_m{0.0};       ///< Drift-corrected step of the correction (@c keepTestCorrectionM) (m); read when @c has_step.
    double      extra_sigma_m{0.0};///< The step's extra uncertainty over unequal intervals (@ref datumHoldExtraSigmaM) (m); 0 over equal ones.
    double      dt1_s{0.0};        ///< The interval of this update (s), when @c has_step.
    double      dt2_s{0.0};        ///< The interval before it (s), when @c has_step.
};

/// Why a satellite was refused (its ambiguities are reset, as today).
enum class DatumHoldRefusal { None, NoHistory, OverBound, FewSatellites, DriftOverLine };

/// The decision for one satellite.
struct DatumHoldVerdict {
    std::string      sat;                         ///< RINEX satellite id.
    bool             keep{false};                 ///< True: its holds and states are kept.
    double           residual_m{0.0};             ///< Largest |step - group median| over its signals (m).
    DatumHoldRefusal why{DatumHoldRefusal::None}; ///< The refusal when @c keep is false.
    double           extra_sigma_m{0.0};          ///< Largest extra uncertainty of its steps (m).
    double           dt1_s{0.0};                  ///< The interval of this update of the step with that uncertainty (s).
    double           dt2_s{0.0};                  ///< The interval before it (s).
};

/**
 * @brief The standard deviation (m) a drift-corrected step gains over two unequal intervals,
 *        against two equal intervals of @ref kDatumHoldBoundIntervalS.
 *
 * The step is (v1 - v0) - (v0 - v_1) dt1 / dt2.  With white noise s_w (@ref kDatumHoldWhiteM) on
 * every value and a random walk q (@ref kDatumHoldDriftQ) of the drift, its variance is
 *     s_w^2 (1 + (1 + r)^2 + r^2) + (q / 3) (dt1^3 + dt1^2 dt2),   r = dt1 / dt2;
 * the extra variance is this less its value at dt1 = dt2 = kDatumHoldBoundIntervalS, and 0 when
 * that is negative (a short interval after a long one: the drift of the long one is the better).
 *
 * @param dt1_s The interval of this update (s).
 * @param dt2_s The interval before it (s).
 * @return The extra standard deviation (m); 0 when either interval is not positive.
 */
double datumHoldExtraSigmaM(double dt1_s, double dt2_s);

/**
 * @brief Keep or refuse each satellite of a datum change.
 *
 * Per (constellation, signal) the median of the tested steps is the common step; a step is tested
 * when @p drift_sigmas times its extra uncertainty stays within @p bound_m.  A satellite is kept
 * when every one of its samples has a tested step that lies within its bound of its group's median
 * and every group it belongs to has at least @p min_sats tested steps.  A step's bound is @p bound_m
 * over equal intervals and hypot(@p bound_m, @p drift_sigmas x its extra uncertainty) over unequal
 * ones.  A refused satellite names the first refusal met over its samples; each sample is tested
 * for no_history, drift_over_line, few_satellites and over_bound, in that order.
 *
 * @param samples      One row per (satellite, phase signal), any order.
 * @param bound_m      Residual bound (m), @ref kDatumHoldBoundM in the engine.
 * @param min_sats     Minimum tested steps per group, @ref kDatumHoldMinSats in the engine.
 * @param drift_sigmas Multiple of a step's extra uncertainty, @ref kDatumHoldDriftSigmas in the engine.
 * @return One verdict per satellite, sorted by satellite id.
 */
std::vector<DatumHoldVerdict> decideDatumHold(const std::vector<DatumHoldSample>& samples,
                                              double bound_m = kDatumHoldBoundM,
                                              int min_sats = kDatumHoldMinSats,
                                              double drift_sigmas = kDatumHoldDriftSigmas);

/// @brief Name of a refusal for log lines and the satellite trace.
/// @param r The refusal.
/// @return "none", "no_history", "over_bound", "few_satellites" or "drift_over_line".
const char* datumHoldRefusalName(DatumHoldRefusal r);

/// Run-end counters of the keep-holds reaction (both edges of invariant #7).
struct DatumHoldCounters {
    long long changes_met{0};          ///< Epochs with at least one satellite of a datum change.
    long long sats_kept{0};            ///< Satellites kept (states and holds untouched).
    long long sats_refused{0};         ///< Satellites refused (ambiguities reset).
    long long refused_no_history{0};   ///< ...of which: no two earlier corrections.
    long long refused_over_bound{0};   ///< ...of which: residual over the bound.
    long long refused_few{0};          ///< ...of which: too few satellites in a group.
    long long refused_drift_over_line{0}; ///< ...of which: a step over unequal intervals whose drift is too uncertain to test.
    double    max_residual_m{0.0};     ///< Largest residual of a kept satellite (m).
    long long holds_at_change{0};      ///< Held pairs of the integer search just before each change, summed.
    long long released_in_window{0};   ///< Holds that left within kDatumHoldWindowEpochs after a change.
    long long held_at_window_end{0};   ///< Held pairs at the end of each window, summed.
};

/// Run state of the reaction; touched only when it is armed.
struct DatumHoldState {
    DatumHoldCounters counters{};                ///< Run-end counters.
    std::map<std::string, int> last_clk_ctr;     ///< "sat" -> last clock discontinuity counter seen.
    std::map<std::string, int> last_pb_ctr;      ///< "sat|signal" -> last phase discontinuity counter seen.
    /// "sat|signal" -> the last two corrections (product time s, keepTestCorrectionM), newest first.
    std::map<std::string, std::array<std::pair<double, double>, 2>> hist;
    std::map<std::string, int> hist_n;           ///< "sat|signal" -> records in hist (0 to 2).
    std::map<std::string, int> hist_rec;         ///< "sat|signal" -> the broadcast record hist is read in (-1: none).
    int  window_left{ 0 };                       ///< Epochs left in the re-validation window.
    bool inert_logged{ false };                  ///< The undifferenced-user notice was logged.
};

} // namespace GnssProcessor
