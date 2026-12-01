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
 * signals lies within @ref kMarkKeepBoundCycles of its wavelength of that median.
 */

#include <string>
#include <vector>

namespace GnssProcessor {

/// Residual bound, in cycles of the signal's wavelength: 0.05 cycle (9.5 mm on GPS L1,
/// 12.2 mm on L2).  Three times the 99th percentile of the drift-corrected clock step of
/// unmarked satellites on the 2026 GPS networks (1.2 to 3.1 mm), and a fifth of the network's
/// own value-jump threshold for a phase bias (0.25 cycle, @c disc_threshold_frac_cycles).
inline constexpr double kMarkKeepBoundCycles = 0.05;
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
    FewSatellites,  ///< Fewer than the minimum unmarked steps in one of its groups.
    OverBound       ///< One of its signals departs from its group's median by more than the bound.
};

/// The decision for one marked satellite.
struct MarkKeepVerdict {
    std::string     sat;                        ///< RINEX satellite id.
    bool            keep{false};                ///< True: its ambiguities and holds are kept.
    double          residual_cyc{0.0};          ///< Largest |step - group median| / wavelength over its signals (cycles).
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
 * reference steps and lies within @p bound_cyc wavelengths of that group's median.  A refused
 * satellite names the first refusal met, in the order of @ref MarkKeepRefusal.
 *
 * @param samples   One row per (satellite, phase signal) of the epoch, any order.
 * @param bound_cyc Residual bound in cycles, @ref kMarkKeepBoundCycles in the engine.
 * @param min_sats  Minimum reference steps per group, @ref kMarkKeepMinSats in the engine.
 * @return One verdict per marked satellite, sorted by satellite id; empty without a mark.
 */
std::vector<MarkKeepVerdict> decideMarkKeep(const std::vector<MarkKeepSample>& samples,
                                            double bound_cyc = kMarkKeepBoundCycles,
                                            int min_sats = kMarkKeepMinSats);

/// @brief Name of a refusal for log lines.
/// @param r The refusal.
/// @return "none", "datum_wide", "unsettled", "no_history", "few_satellites" or "over_bound".
const char* markKeepRefusalName(MarkKeepRefusal r);

/// Run-end counters of the keep reaction (both edges of invariant #7).
struct MarkKeepCounters {
    long long epochs_marked{0};        ///< Epochs with at least one marked satellite in view.
    long long sats_kept{0};            ///< Marked satellites kept (states and holds untouched).
    long long sats_refused{0};         ///< Marked satellites refused (reset by the reset path).
    long long refused_datum_wide{0};   ///< ...of which: a datum change.
    long long refused_unsettled{0};    ///< ...of which: an unsettled or settling signal.
    long long refused_no_history{0};   ///< ...of which: no two earlier corrections.
    long long refused_few{0};          ///< ...of which: too few reference satellites.
    long long refused_over_bound{0};   ///< ...of which: a product step over the bound.
    double    max_residual_cyc{0.0};   ///< Largest residual of a kept satellite (cycles).
    long long holds_at_keep{0};        ///< Held pairs of the integer search just before each keep, summed.
    long long released_in_window{0};   ///< Holds that left within kMarkKeepWindowEpochs after a keep.
};

} // namespace GnssProcessor
