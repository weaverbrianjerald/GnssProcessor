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
 * This file holds the decision, as a plain value function tested without an engine, and the run
 * state the engine keeps for it (MarkKeepState).  The engine seam
 * (@c RealTimeEngine::keepUnsteppedMarks_, RealTimeEngineKeepHolds.cpp) gathers one
 * @ref MarkKeepSample per (satellite, phase signal) of every observed satellite, calls
 * @ref decideMarkKeep, and for a kept satellite consumes its phase counter steps so the reset path
 * does not see them; a refused satellite is reset by the reset path, as without the key.
 *
 * The quantity checked is the drift-corrected step of the correction of each phase
 * signal: (clock c0 plus phase bias) at this epoch less the previous one, less the same step
 * one epoch earlier.  The phase row applies the bias less the clock: with
 * @c network.closed_loop.keep_test_form "applied" that difference is checked in place of the
 * sum (AppliedCorrection.hpp).  The datum is removed with the median of that step over the unmarked
 * satellites of the same (constellation, signal).  A satellite is kept when each of its
 * signals lies within the group's own scatter of that median: k times the robust sigma of the
 * unmarked steps (1.4826 times their median absolute deviation), with k computed from the stated
 * false-refusal probability @ref kMarkKeepFalseRefusal and the size of the group
 * (@ref markKeepMultiplier), so a receiver or a day never seen gets the same test.  The bound has
 * no fixed floor or cap; a group without a scale (fewer than @ref kMarkKeepMinSats reference
 * steps, or a zero spread) tests nothing, and its marked satellites are refused and counted; a
 * bound of half a cycle or more cannot tell a whole-cycle step from none, and refuses too.
 *
 * Under @c network.closed_loop.keep_test_form "applied_iono_free" a satellite with two phase
 * signals is tested on two numbers instead (@ref decideMarkKeepIonoFree).  A step of the applied
 * correction that looks like ionosphere is taken up by the user's own slant ionosphere state in one
 * epoch, so what can harm the user is (1) the step of the ionosphere-free combination, and (2) the
 * wide-lane step, which a step of the geometry-free part leaves between the satellite's phase and its
 * unmoved code:
 *   1. the ionosphere-free step x = a1 s1 + a2 s2 (a1 = f1^2 / (f1^2 - f2^2), a2 = 1 - a1) against
 *      the median and robust sigma of the same x over the unmarked satellites with the same signal
 *      pair, with the multiplier of one tested quantity; no power at half a narrow-lane cycle
 *      (lambda_NL = c / (f1 + f2)).  It is refused only when it is also over a floor for harm:
 *      @ref kMarkKeepFloorSigmas times the sigma of the satellite's ionosphere-free phase row in the
 *      user's own stochastic model at that epoch (@ref MarkKeepSample::phase_sigma_m), because a
 *      step below the row's own noise is put back by the next fix at the old integer anyway;
 *   2. the wide-lane step (s1 - m1) / lambda1 - (s2 - m2) / lambda2, with m1 and m2 the medians of
 *      the unmarked satellites per signal, against @ref kMarkKeepWideLaneLineCyc.
 * A third phase signal j is tested on its residual after the pair's clock and ionosphere parts,
 * s_j - (c + mu_j g) with mu_j = f1^2 / f_j^2, g the pair's ionosphere part and c its clock part,
 * against its own group, its own floor and half its own wavelength; the probability is split over
 * the pair and the extra signals.  A satellite with one phase signal is tested per signal, as
 * @ref decideMarkKeep.
 */

#include <array>
#include <map>
#include <string>
#include <utility>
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
/// The wide-lane line of the ionosphere-free form (cycles): the fraction of a wide-lane cycle at
/// which the user's hold release calls a held wide lane contradicted (its reference value of
/// estimation.ambiguity_resolution.hold_release_cyc).  A step of the geometry-free part moves the
/// satellite's wide lane by that much against its unmoved code; past half a cycle the next fix of a
/// kept satellite takes the wrong wide-lane integer.  A constant, not the key: the key's default 0
/// would refuse every step.
inline constexpr double kMarkKeepWideLaneLineCyc = 0.25;
/// The floor for harm of the ionosphere-free form, in sigmas of the satellite's ionosphere-free
/// phase row in the user's own stochastic model: a step over its bound is refused only when it is
/// also over this many sigmas.  Half a sigma keeps the most the floor permits nearly level over
/// elevation, because the user's weights make a low satellite's step matter less in proportion to
/// its sigma (gates/ge_port_2026-12-06/KEEP_TEST_IF_SPEC.md section 7).
inline constexpr double kMarkKeepFloorSigmas = 0.5;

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
    double      phase_sigma_m{0.0}; ///< Sigma of the signal's phase row in the user's stochastic model at this epoch (m),
                                    ///< elevation included; 0 when unknown (no floor).  Read by @ref decideMarkKeepIonoFree only.
};

/// Why a marked satellite was refused (its ambiguities are reset, as without the key).
enum class MarkKeepRefusal {
    None,           ///< Kept.
    DatumWide,      ///< At least half of the epoch's satellites (and at least 2) are marked: a datum change.
    Unsettled,      ///< A marked signal whose integer flag is not set at both epochs: the mark is about the level.
    NoHistory,      ///< No two consecutive earlier corrections for one of its signals.
    NoScale,        ///< One of its groups has no scale: fewer than the minimum unmarked steps, or zero spread.
    NoPower,        ///< One of its bounds reaches half a cycle: the test cannot tell a whole-cycle step from none.
    OverBound,      ///< One of its signals (ionosphere-free form: its ionosphere-free step, or an extra signal's
                    ///< residual) departs from its group's median by more than the bound (and the floor).
    WideLane        ///< Ionosphere-free form only: its wide-lane step exceeds @ref kMarkKeepWideLaneLineCyc.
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
    // Ionosphere-free form (@ref decideMarkKeepIonoFree), for a satellite tested on its signal pair;
    // there residual_cyc and bound_cyc are in narrow-lane cycles of the pair.
    bool            iono_free{false};           ///< Decided on the ionosphere-free step (false: per signal).
    double          residual_m{0.0};            ///< |ionosphere-free step - group median| (m).
    double          bound_m{0.0};               ///< Its bound, k robust sigmas of the group (m).
    double          floor_m{0.0};               ///< Its floor, kMarkKeepFloorSigmas sigmas of the row (m).
    double          wide_lane_cyc{0.0};         ///< The wide-lane step (cycles, signed).
    bool            under_floor{false};         ///< Kept although over its bound: under the floor.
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

/**
 * @brief Keep or refuse each marked satellite of an epoch on the ionosphere-free part of the
 *        applied correction (@c network.closed_loop.keep_test_form "applied_iono_free").
 *
 * The samples carry the applied correction's steps (@ref keepTestCorrectionM) and each signal's row
 * sigma.  A satellite's pair is its two phase signals of highest frequency (shortest wavelength),
 * signal 1 the higher; any further signal is an extra.  The marked satellites, the datum change, and
 * the refusals Unsettled and NoHistory are as in @ref decideMarkKeep.  A marked satellite with one
 * phase signal takes its verdict from @ref decideMarkKeep.  For one with a pair:
 *  - the reference of the pair (constellation, signal 1, signal 2) is the ionosphere-free step
 *    x = a1 s1 + a2 s2 of each unmarked satellite with that pair and both steps; fewer than
 *    @p min_sats of them, or a zero spread, is NoScale;
 *  - its bound is @ref markKeepMultiplier (group size, 1 plus its extra signals, @p alpha) robust
 *    sigmas; a bound of half a narrow-lane cycle (c / (f1 + f2) / 2) or more is NoPower;
 *  - OverBound when |x - median| exceeds the bound and the floor @ref kMarkKeepFloorSigmas times
 *    sqrt(a1^2 sigma1^2 + a2^2 sigma2^2) (sigma_i = @ref MarkKeepSample::phase_sigma_m; 0 when
 *    either is unknown); over the bound and under the floor is kept and flagged @c under_floor;
 *  - WideLane when |(s1 - m1) / lambda1 - (s2 - m2) / lambda2| exceeds
 *    @ref kMarkKeepWideLaneLineCyc, with m1 and m2 the medians of the unmarked satellites' steps of
 *    the two signals (constellation, signal);
 *  - each extra signal j: the residual r_j = s_j - s1 + kj (s1 - s2), kj = (1 - mu_j) / (1 - mu2),
 *    mu = (f1 / f)^2 (the step less the pair's clock part c = s1 - g and ionosphere part mu_j g,
 *    g = (s1 - s2) / (1 - mu2)), against the same residual of the unmarked satellites with that pair
 *    and that signal, as above, with the floor sqrt(sigma_j^2 + (kj - 1)^2 sigma1^2 + kj^2 sigma2^2)
 *    times @ref kMarkKeepFloorSigmas and no power at half its wavelength.
 * A refused satellite names the first refusal met, in the order of @ref MarkKeepRefusal.
 *
 * @param samples   One row per (satellite, phase signal) of the epoch, any order.
 * @param alpha     False-refusal probability per marked satellite, @ref kMarkKeepFalseRefusal.
 * @param min_sats  Minimum reference satellites per group, @ref kMarkKeepMinSats in the engine.
 * @return One verdict per marked satellite, sorted by satellite id; empty without a mark.  The
 *         verdict of a satellite tested on its pair has @c iono_free set, its residual and bound in
 *         metres and in narrow-lane cycles of the pair, its floor and its wide-lane step.
 */
std::vector<MarkKeepVerdict> decideMarkKeepIonoFree(const std::vector<MarkKeepSample>& samples,
                                                    double alpha = kMarkKeepFalseRefusal,
                                                    int min_sats = kMarkKeepMinSats);

/// @brief Name of a refusal for log lines.
/// @param r The refusal.
/// @return "none", "datum_wide", "unsettled", "no_history", "no_scale", "no_power", "over_bound" or "wide_lane".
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
    long long refused_wide_lane{0};    ///< ...of which: a wide-lane step over the line (ionosphere-free form only).
    long long kept_under_floor{0};     ///< Kept satellites over their bound but under the floor (ionosphere-free form only).
    double    max_residual_cyc{0.0};   ///< Largest residual of a kept satellite (cycles).
    long long holds_at_keep{0};        ///< Held pairs of the integer search just before each keep, summed.
    long long released_in_window{0};   ///< Holds that left within kMarkKeepWindowEpochs after a keep.
};

/// Run state of the reaction; touched only when it is armed.
struct MarkKeepState {
    MarkKeepCounters counters{};                 ///< Run-end counters.
    std::map<std::string, int>  last_pb_ctr;     ///< "sat|signal" -> last phase discontinuity counter seen.
    std::map<std::string, bool> last_flag;       ///< "sat|signal" -> integer flag at the last epoch seen.
    /// "sat|signal" -> the last two corrections (product time s, keepTestCorrectionM), newest first.
    std::map<std::string, std::array<std::pair<double, double>, 2>> hist;
    std::map<std::string, int> hist_n;           ///< "sat|signal" -> records in hist (0 to 2).
    std::map<std::string, int> hist_rec;         ///< "sat|signal" -> the broadcast record hist is read in (-1: none).
    int  window_left{ 0 };                       ///< Epochs left in the re-validation window.
    bool inert_logged{ false };                  ///< The inert notice was logged.
};

} // namespace GnssProcessor
