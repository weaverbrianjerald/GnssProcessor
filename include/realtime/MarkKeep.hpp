#pragma once
/**
 * @file MarkKeep.hpp
 * @brief The user's check of a single-satellite mark of the network: keep the satellite's
 *        ambiguities when its products did not step (card SMK, key
 *        @c network.closed_loop.mark_keep_unstepped).
 *
 * The network marks one satellite discontinuous for reasons of its own (for example the gross
 * line-of-sight screen's emit mark, when one station's line of sight leaves the satellite's
 * contributor set).  The mark steps the satellite's phase counters, and a user resets that
 * satellite's ambiguities.  When the products did not move at the mark, the reset discards
 * phase information the mark does not concern; a float user with biased code then re-seeds the
 * satellite from its code, its position moves, and its post-fit phase test resets the
 * satellites that disagree with the moved position one by one (2026 day 146, WUH2, 05:13:30).
 *
 * This file holds the decision only, as a plain value function tested without an engine.  The
 * engine seam (@c RealTimeEngine::keepUnsteppedMarks_, RealTimeEngineSsrBreaks.cpp) gathers one
 * @ref MarkKeepSample per (satellite, phase signal) of every observed satellite, calls
 * @ref decideMarkKeep, and for a kept satellite consumes its phase counter steps so the reset
 * path does not see them; a refused satellite is reset by the reset path, as without the key.
 *
 * The quantity checked is the drift-corrected step of the correction of each phase
 * signal: (clock c0 plus phase bias) at this epoch less the previous one, less the same step
 * one epoch earlier.  The phase row applies the bias less the clock: with
 * @c network.closed_loop.keep_tests_applied_correction that difference is checked in place of the
 * sum (AppliedCorrection.hpp).  The datum is removed with the median of that step over the unmarked
 * satellites of the same (constellation, signal).  A satellite is kept when each of its
 * signals lies within the group's own scatter of that median: k times the robust sigma of the
 * unmarked steps (1.4826 times their median absolute deviation), with k computed from the stated
 * false-refusal probability @ref kMarkKeepFalseRefusal and the size of the group
 * (@ref markKeepMultiplier), so a receiver or a day never seen gets the same test.  The bound has
 * no fixed floor or cap; a group without a scale (fewer than @ref kMarkKeepMinSats reference
 * steps, or a zero spread) tests nothing, and its marked satellites are refused and counted; a
 * bound of half a cycle or more cannot tell a whole-cycle step from none, and refuses too.
 */

#include <string>
#include <vector>

namespace GnssProcessor {

/// The stated probability that a marked satellite whose products did not step is refused (and
/// reset, as without the key).  The bound's multiplier is computed from it and from the size of
/// the reference group at each test (@ref markKeepMultiplier); nothing in it is fitted to data.
inline constexpr double kMarkKeepFalseRefusal = 0.005;
/// The largest bound a test may have, in cycles: at half a cycle the test cannot tell a
/// whole-cycle step from none, so a satellite whose bound reaches it is refused (no power).
inline constexpr double kMarkKeepMaxBoundCycles = 0.5;
/// Minimum number of unmarked satellites with a drift-corrected step in a (constellation,
/// signal) group for its median; fewer refuses the marked satellites of that group.
inline constexpr int kMarkKeepMinSats = 4;
/// Epochs after a kept mark in which the hold release rule's releases are counted as
/// re-validation releases (the re-coupling edge).
inline constexpr int kMarkKeepWindowEpochs = 20;

/// One (satellite, phase signal) of an observed satellite at this epoch.
struct MarkKeepSample {
    std::string sat;                ///< RINEX satellite id, e.g. "G06".
    char        constellation{'G'}; ///< RINEX constellation letter.
    std::string signal;             ///< RINEX phase signal, e.g. "L1C".
    double      wavelength_m{0.0};  ///< Carrier wavelength of the signal (m).
    bool        marked{false};      ///< Its phase counter stepped this epoch.
    bool        settled{false};     ///< Its integer flag was set at this epoch and at the previous one.
    bool        has_step{false};    ///< False: no two consecutive earlier corrections for this key.
    double      step_m{0.0};        ///< Drift-corrected step of the correction (@c keepTestCorrectionM) (m); read when @c has_step.
};

/// Why a marked satellite was refused (its ambiguities are reset, as without the key).
enum class MarkKeepRefusal {
    None,           ///< Kept.
    DatumWide,      ///< At least half of the epoch's satellites (and at least 2) are marked: a datum change.
    Unsettled,      ///< A marked signal whose integer flag is not set at both epochs: the mark is about the level.
    NoHistory,      ///< No two consecutive earlier corrections for one of its signals.
    NoScale,        ///< One of its groups has no scale: fewer than the minimum unmarked steps, or zero spread.
    NoPower,        ///< One of its bounds reaches half a cycle: the test cannot tell a whole-cycle step from none.
    OverBound       ///< One of its signals departs from its group's median by more than the bound.
};

/// The decision for one marked satellite.
struct MarkKeepVerdict {
    std::string     sat;                        ///< RINEX satellite id.
    bool            keep{false};                ///< True: its ambiguities and holds are kept.
    double          residual_cyc{0.0};          ///< Largest |step - group median| / wavelength over its signals (cycles).
    double          bound_cyc{0.0};             ///< The bound met by that largest residual (cycles), 0 when none was formed.
    double          multiplier{0.0};            ///< The multiplier k of that bound (robust sigmas).
    int             n_ref{0};                   ///< The reference group size of that bound.
    MarkKeepRefusal why{MarkKeepRefusal::None}; ///< The refusal when @c keep is false.
};

/**
 * @brief The upper quantile of Student's t distribution: the t with P(T > t) = @p p for
 *        @p nu degrees of freedom (any positive real).
 *
 * Bisection on the tail 0.5 I_{nu/(nu+t^2)}(nu/2, 1/2), the regularized incomplete beta function
 * evaluated by its continued fraction.
 *
 * @param p  Upper-tail probability, in (0, 0.5].
 * @param nu Degrees of freedom, > 0.
 * @return t >= 0; 0 for @p p >= 0.5, +inf for @p p <= 0 or @p nu <= 0.
 */
double studentUpperQuantile(double p, double nu);

/**
 * @brief The multiplier of the mark-keep bound for a reference group of @p n_ref steps and a
 *        satellite tested on @p n_tested signals.
 *
 * Under a normal law for the steps, the statistic (x - median) / s, with median and s (1.4826
 * times the median absolute deviation) taken from n_ref independent steps and x one more, is
 * close to Student's t with nu = n_ref / (2 x 1.3604) degrees of freedom (1.3604 / n is the
 * asymptotic variance of s / sigma, so nu is the chi-square equivalent of the robust scale),
 * times sqrt(1 + pi / (2 n_ref)) for the median's own variance.  The probability @p alpha is per
 * satellite and is split over its tested signals (Bonferroni, valid whatever their correlation):
 *
 *     k = t_{alpha / (2 n_tested)}(nu) * sqrt(1 + pi / (2 n_ref)).
 *
 * At alpha 0.005 and two signals: 18.06 for 6 steps, 9.02 for 9, 6.14 for 13 (card SMK
 * section 7).
 *
 * @param n_ref    Reference steps in the group, >= 2.
 * @param n_tested Signals the satellite is tested on, >= 1.
 * @param alpha    False-refusal probability per satellite, in (0, 1).
 * @return k > 0.
 */
double markKeepMultiplier(int n_ref, int n_tested, double alpha);

/**
 * @brief Keep or refuse each marked satellite of an epoch.
 *
 * The marked satellites are those with at least one marked sample.  When they number at least
 * two and at least half of the satellites in @p samples, every one is refused as a datum change.
 * Otherwise, per (constellation, signal), the median of the steps of the unmarked samples that
 * have one is the reference.  A marked satellite is kept when every marked signal of it is
 * settled and every signal of it has a step, belongs to a group with at least @p min_sats
 * reference steps and lies within the group's bound of that group's median (in wavelengths:
 * @ref markKeepMultiplier (group size, the satellite's tested signals, @p alpha) robust sigmas of
 * the reference steps; a group with fewer than @p min_sats reference steps or a zero spread has
 * no scale and refuses its marked satellites; a bound of @ref kMarkKeepMaxBoundCycles or more
 * refuses as no power).  A refused satellite names the first refusal met, in the order of
 * @ref MarkKeepRefusal.
 *
 * @param samples   One row per (satellite, phase signal) of the epoch, any order.
 * @param alpha     False-refusal probability per marked satellite, @ref kMarkKeepFalseRefusal.
 * @param min_sats  Minimum reference steps per group, @ref kMarkKeepMinSats in the engine.
 * @return One verdict per marked satellite, sorted by satellite id; empty without a mark.
 */
std::vector<MarkKeepVerdict> decideMarkKeep(const std::vector<MarkKeepSample>& samples,
                                            double alpha = kMarkKeepFalseRefusal,
                                            int min_sats = kMarkKeepMinSats);

/// @brief Name of a refusal for log lines.
/// @param r The refusal.
/// @return "none", "datum_wide", "unsettled", "no_history", "no_scale", "no_power" or "over_bound".
const char* markKeepRefusalName(MarkKeepRefusal r);

/// Run-end counters of the keep reaction (both edges of invariant #7).
struct MarkKeepCounters {
    long long epochs_marked{0};        ///< Epochs with at least one marked satellite in view.
    long long sats_kept{0};            ///< Marked satellites kept (states and holds untouched).
    long long sats_refused{0};         ///< Marked satellites refused (reset by the reset path).
    long long refused_datum_wide{0};   ///< ...of which: a datum change.
    long long refused_unsettled{0};    ///< ...of which: an unsettled or settling signal.
    long long refused_no_history{0};   ///< ...of which: no two earlier corrections.
    long long refused_no_scale{0};     ///< ...of which: no scale in a group (no test).
    long long refused_no_power{0};     ///< ...of which: a bound of half a cycle or more (no test).
    long long refused_over_bound{0};   ///< ...of which: a product step over the bound.
    double    max_residual_cyc{0.0};   ///< Largest residual of a kept satellite (cycles).
    long long holds_at_keep{0};        ///< Held pairs of the integer search just before each keep, summed.
    long long released_in_window{0};   ///< Holds that left within kMarkKeepWindowEpochs after a keep.
};

} // namespace GnssProcessor
