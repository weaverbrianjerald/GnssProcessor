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
 * The quantity checked is the drift-corrected step of the applied correction of each phase
 * signal: (clock c0 plus phase bias) at this epoch less the previous one, less the same step
 * one epoch earlier.  The datum is removed with the median of that step over the unmarked
 * satellites of the same (constellation, signal).  A satellite is kept when each of its
 * signals lies within the group's own scatter of that median: @ref kMarkKeepSigmaFactor times
 * the robust sigma of the unmarked steps (1.4826 times their median absolute deviation).  The
 * bound has no fixed floor or cap; a group without a scale (fewer than @ref kMarkKeepMinSats
 * reference steps, or a zero spread) tests nothing, and its marked satellites are refused and
 * counted.
 */

#include <string>
#include <vector>

namespace GnssProcessor {

/// The bound in robust sigmas of the unmarked satellites' steps of the same (constellation,
/// signal) at the epoch.  Six is the smallest whole number whose false-trip rate on unmarked,
/// settled satellites (each tested against the others, as a marked one is) stays at or under
/// 0.5 % on every 2026 bed of card SMK: 0.15 to 0.48 % on the GPS field networks of days 143 to
/// 147 and 0.10 % on the E26 simulator network, 03:00 to 06:00 (five sigmas: up to 0.74 %).
/// The step statistic has heavy tails, so the rate is measured, not read from a normal law.
inline constexpr double kMarkKeepSigmaFactor = 6.0;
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
    double      step_m{0.0};        ///< Drift-corrected step of clock c0 plus phase bias (m); read when @c has_step.
};

/// Why a marked satellite was refused (its ambiguities are reset, as without the key).
enum class MarkKeepRefusal {
    None,           ///< Kept.
    DatumWide,      ///< At least half of the epoch's satellites (and at least 2) are marked: a datum change.
    Unsettled,      ///< A marked signal whose integer flag is not set at both epochs: the mark is about the level.
    NoHistory,      ///< No two consecutive earlier corrections for one of its signals.
    NoScale,        ///< One of its groups has no scale: fewer than the minimum unmarked steps, or zero spread.
    OverBound       ///< One of its signals departs from its group's median by more than the bound.
};

/// The decision for one marked satellite.
struct MarkKeepVerdict {
    std::string     sat;                        ///< RINEX satellite id.
    bool            keep{false};                ///< True: its ambiguities and holds are kept.
    double          residual_cyc{0.0};          ///< Largest |step - group median| / wavelength over its signals (cycles).
    double          bound_cyc{0.0};             ///< The bound met by that largest residual (cycles), 0 when none was formed.
    MarkKeepRefusal why{MarkKeepRefusal::None}; ///< The refusal when @c keep is false.
};

/**
 * @brief Keep or refuse each marked satellite of an epoch.
 *
 * The marked satellites are those with at least one marked sample.  When they number at least
 * two and at least half of the satellites in @p samples, every one is refused as a datum change.
 * Otherwise, per (constellation, signal), the median of the steps of the unmarked samples that
 * have one is the reference.  A marked satellite is kept when every marked signal of it is
 * settled and every signal of it has a step, belongs to a group with at least @p min_sats
 * reference steps and lies within the group's bound of that group's median (in wavelengths:
 * @p sigma_factor robust sigmas of the reference steps; a group with fewer than @p min_sats
 * reference steps or a zero spread has no scale and refuses its marked satellites).  A refused
 * satellite names the first refusal met, in the order of @ref MarkKeepRefusal.
 *
 * @param samples   One row per (satellite, phase signal) of the epoch, any order.
 * @param sigma_factor Robust sigmas of the reference steps in the bound, @ref kMarkKeepSigmaFactor.
 * @param min_sats     Minimum reference steps per group, @ref kMarkKeepMinSats in the engine.
 * @return One verdict per marked satellite, sorted by satellite id; empty without a mark.
 */
std::vector<MarkKeepVerdict> decideMarkKeep(const std::vector<MarkKeepSample>& samples,
                                            double sigma_factor = kMarkKeepSigmaFactor,
                                            int min_sats = kMarkKeepMinSats);

/// @brief Name of a refusal for log lines.
/// @param r The refusal.
/// @return "none", "datum_wide", "unsettled", "no_history", "no_scale" or "over_bound".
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
    long long refused_over_bound{0};   ///< ...of which: a product step over the bound.
    double    max_residual_cyc{0.0};   ///< Largest residual of a kept satellite (cycles).
    long long holds_at_keep{0};        ///< Held pairs of the integer search just before each keep, summed.
    long long released_in_window{0};   ///< Holds that left within kMarkKeepWindowEpochs after a keep.
};

} // namespace GnssProcessor
