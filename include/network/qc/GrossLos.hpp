#pragma once
/**
 * @file GrossLos.hpp
 * @brief Gross line-of-sight screen for the PPP-RTK network producer.
 *
 * ## Coverage gap addressed
 *
 * Post-fit RAIM admits no code row.  The admission rule of @c networkPostFitRaim (Raim.cpp) is the
 * declared one of network/assembly/RowClassify.hpp: a row enters the pool of an
 * ambiguity column when its coefficient on the column exceeds 0.5 and its kind is one
 * @c raimPoolAdmitsKind admits (the observation phase rows, the coupling and block
 * carried-prior rows, and the SD-EWL constraint rows); with @c network.raim_prior_channel or
 * @c network.raim_pool_data_rows_only only the observation phase rows enter, each in its own column's pool.
 *
 * An uncombined phase row carries @f$+1@f$ on its ambiguity column; a code row
 * carries zero on every ambiguity column and is of a kind the rule does not admit.  A
 * code row therefore never enters the
 * σ̂₀ pool, never contributes to a cell's @c r_max, never appears in the
 * median-polish table, and never reaches the cross-station consensus or the
 * isolated-arc attribution.  A gross code error on one line of sight is out of
 * reach of post-fit RAIM altogether, not merely under-weighted.
 *
 * Among the tiers that visit a code row, the MDB rider reads no residual (its statistic
 * @f$\delta_0\sigma_i/\sqrt{r_i}@f$ is the largest fault that could stay hidden there), and the block-Baarda and
 * station-congruence censuses test a line of sight or a station and change no row.  Two tests inside the solve
 * act on code rows, each off by default: the within-epoch post-fit code test (@c network.raim_postfit_code)
 * and the within-epoch code pool (@c network.raim_we_code_iono).
 *
 * Field cases: without this screen, a line of sight with
 * post-fit code residuals of tens to hundreds of metres on every signal is
 * admitted, never acted on, and can grow until the whole station's solution
 * degrades.
 *
 * ## The screen
 *
 * A per (station, satellite) line-of-sight state machine over the post-fit code
 * residuals, with an event at each edge and run-end counters on every
 * denominator:
 *
 *  - **Statistic.**  @f$r_i = |v_i|\sqrt{w_i}@f$ with @f$w_i = 1/\sigma_i^2@f$:
 *    each code row is standardized by its own σ, so the bar @c
 *    NetworkConfig::gross_los_k means "this observation missed by k of its own
 *    sigmas".  The pooled robust σ̂₀ is not the denominator: while a station is
 *    degrading, the pool inflates, and a screen normalized by it would lose
 *    sensitivity when it is needed.  (The same property makes RAIM's σ̂₀ the right
 *    normalization for ambient phase misfit and the wrong one here.)
 *  - **Declaration.**  At least @ref GnssProcessor::NetworkConfig::gross_los_min_rows "NetworkConfig::gross_los_min_rows" of the
 *    LOS's own code rows over the bar in the same epoch (under
 *    @c network.gross_los_min_rows_rule = available, at least
 *    min(gross_los_min_rows, the LOS's code rows)), for @c
 *    NetworkConfig::gross_los_epochs consecutive epochs.  A gross line of sight is
 *    wrong on every code band at once (a range error, not a dispersive one); a
 *    single heavy-tailed row is one band's multipath.  Absence resets the streak:
 *    an unobserved epoch is not evidence either way, the same rule RAIM's
 *    isolated-arc persistence gate uses.
 *  - **Response (the decoupling edge).**  The LOS's carried ambiguity levels (@c ArcState::amb, its zero-q
 *    phase levels) are erased, and with them its in-block iono carry (@c LosState::iono_blk, so its slant
 *    iono is re-drawn rather than carried from a value estimated jointly with a level that is no longer
 *    trusted) and its phase-colour carry (@c LosState::pc); its ambiguities are marked pending-reseed.  RAIM's
 *    attribution responds on the same carries, but on the float vehicle it drops a level to a stated prior.
 *    Under @c network.gross_los_bound the levels and the iono carry are held at their
 *    pre-declaration values instead, the phase colour is left alone and nothing is marked pending-reseed
 *    (see @ref GnssProcessor::networkGrossLosAct "networkGrossLosAct").
 *    From the next assembly on, the LOS's code rows fold at σ × @c
 *    NetworkConfig::gross_los_deweight.  This is a cap, not a drop: the row
 *    keeps its sign and still re-anchors the float if the LOS's phase side goes
 *    away.  Phase rows are untouched; they have their own responses.
 *  - **Release (the re-coupling edge).**  The LOS's worst code row under @c
 *    NetworkConfig::gross_los_clear_sigma for @c
 *    NetworkConfig::gross_los_clear_epochs consecutive epochs lifts the deweight,
 *    with its own event.  The gap between the two bars is the hysteresis; the
 *    loader warns if it is absent.
 *  - **Expiry (the absent-satellite edge).**  A declared LOS unseen
 *    for longer than @ref GnssProcessor::NetworkConfig::gross_los_max_gap_s "NetworkConfig::gross_los_max_gap_s" expires with its own
 *    event.  The next sighting is a new arc with a new ambiguity, and the old
 *    evidence does not apply to it; without the expiry, a deweight set once would
 *    carry over to a fresh arc unnoticed.
 *
 * ## The cold-start bound (@c network.gross_los_cold_bound_m)
 *
 * The maturity horizon holds every σ-bar declaration for the first
 * @c gross_los_warmup_epochs emitted epochs, because a cold post-fit code residual
 * measures the unconverged station block.  A faulty receiver channel inside that window
 * is not that: on the field golden, BSHM00ISR tracks G07 on a faulty L1 channel (C1C
 * and L1C drift together), and once its carried ambiguity makes the line of sight
 * redundant it puts about -2.2 m per epoch into G07's clock, which the dense border
 * carry keeps.  Its post-fit code |v| is 24 m at its first
 * visible epoch, against a largest clean value of 6.7 m (field) and 4.9 m (sim) over
 * the first 120 epochs of the 2 h goldens.
 *
 *  - **Declaration.**  Inside the horizon, a line of sight whose largest post-fit code
 *    |v| (metres, @ref GnssProcessor::GrossLosVerdict::v_abs_max "GrossLosVerdict::v_abs_max") exceeds the bound is declared at
 *    once: one epoch, no row count, no persistence.  The response is the screen's own
 *    (the erase, pending-reseed and code fold above); @ref GnssProcessor::GrossLosState::cold "GrossLosState::cold" records
 *    which path declared it.  A station with more than
 *    @c gross_los_max_station_frac of its lines of sight over the bound declares none
 *    of them (a station fault, as for the σ bar), with its own event.
 *  - **The redundancy taken away.**  With the slant ionosphere free, a single-band line
 *    of sight is redundant only through its carried ambiguity (code plus phase), and the
 *    code fold weakens that sum by @f$f^2@f$.  A two-band line of sight is also redundant
 *    through its phase rows alone, which the code fold does not reach.  So while a cold
 *    declaration stands, every epoch on which the bound is exceeded again erases the
 *    carried ambiguity again: a free ambiguity absorbs its phase row exactly, whatever
 *    the number of bands.
 *  - **Release (the re-coupling edge).**  The screen's own release test.  At the release
 *    (and at an expiry) the carried ambiguity is erased once more, so the line of sight
 *    reconnects on a fresh ambiguity, not on one harvested while the fault was in its
 *    rows (the re-coupling edge re-seeds what it reconnects).
 *
 * The cold path's edges are counted apart from the σ-bar path's (@c cold_* in
 * @ref GnssProcessor::NetworkGrossLosTallies "NetworkGrossLosTallies") and reported by @ref GnssProcessor::networkGrossLosColdBoundRunEnd "networkGrossLosColdBoundRunEnd".
 * Off (bound 0, the default), nothing on this path runs and the run is byte-identical.
 *
 * ## The tested edges (@c network.gross_los_tested_edges)
 *
 * Without the key both edges of a declaration can act on evidence that does not hold: the declaring
 * epoch is solved, emitted and harvested with the gross rows at full weight (the response runs after
 * the harvest), and a release counts an epoch on which the line of sight's code cannot be tested.  On
 * 2026 day 146 (gates/gross_row_2026-12-18/GROSS_ROW_EDGES.md) PARK00AUS to E33 was declared four times
 * and released four times in ten minutes: two releases rested on an epoch with one code row whose
 * residual was 0.000, and E33's emitted clock stepped -100 mm at the declaring epoch of a 57.5 m row.
 * The key has three parts:
 *
 *  - **The declaring epoch.**  The within-epoch tier (stage 13, @ref GnssProcessor::networkWithinEpochAdapt "networkWithinEpochAdapt")
 *    asks @ref GnssProcessor::networkGrossLosDeclaringNow "networkGrossLosDeclaringNow" which lines of sight this screen would
 *    declare on the current solve, leaves every code row of each of them out of the epoch (the
 *    post-fit code test's leave-out: σ x 1000 in the replay, phase kept) and re-solves once.  The
 *    emission, the carry posterior and the harvest then read a solve without the rows.  The screen
 *    declares those lines of sight at this epoch on the verdict of the solve that held the rows
 *    (@ref GnssProcessor::GrossLosLeftOut "GrossLosLeftOut"), so the decision is taken once, and the emission's onset of each is
 *    quiet (no product step, so no mark owed).
 *  - **The release counts tested epochs only.**  A clear epoch adds to the clear streak only when the
 *    line of sight has code on two bands or more and a residual over 1 mm (@ref GnssProcessor::GrossLosVerdict::testable "GrossLosVerdict::testable");
 *    a clear reading that is not a test, and an epoch without the line of sight, neither count nor
 *    reset the streak.  A reading over the release bar resets it as before, on one band too (a residual
 *    the ionosphere did not take is evidence).  The absent-satellite expiry is unchanged.
 *  - **A hold-off that grows.**  A line of sight declared again within @ref GnssProcessor::kGrossLosRedeclareWindow_s "kGrossLosRedeclareWindow_s"
 *    of its last release needs @c gross_los_clear_epochs x 2^n tested epochs to release (n its
 *    re-declarations inside the window, at most @ref GnssProcessor::kGrossLosHoldoffMaxEpochs "kGrossLosHoldoffMaxEpochs" epochs).
 *
 * Off (the default) nothing of the three runs, no event detail changes, and the run is byte-identical.
 *
 * The epoch always emits: this is adapt-and-emit, and an epoch withhold would be
 * graded as an adaptation failure.  The per-LOS screen never drops a station or a
 * satellite.  Two optional sub-rules prune individual satellites from an
 * emission while every other satellite still emits: the satellite wire withhold
 * (@c network.gross_los_sat_wire_withhold) and the emission exclusion
 * (@c network.gross_los_emit_exclude).
 *
 * ## Contract
 *
 * Off by default.  With it off, the seam returns on entry, no state is allocated,
 * the assembly's code-scale map is never populated, and the run is
 * byte-identical.  Not fingerprinted: the knob changes
 * which rows are trusted this epoch, not what any carried state means, so a
 * snapshot written with it off stays readable with it on.
 *
 * Seam contract: a free function over the run context that owns no
 * state; the streaks, the declared set and every counter are references into
 * @c NetworkRunContext.  The response half must run after the joint solve and
 * the carry harvest, for the same reason as RAIM: erasing a carried entry
 * is the refloat, and an entry erased before the harvest would be re-stashed.  The
 * caller places that call immediately after @ref GnssProcessor::networkPostFitRaim "networkPostFitRaim" inside its
 * @c SB_RAIM bracket.  The erases are idempotent, so a second visit to a line of
 * sight that RAIM already refloated this epoch has no further effect.
 */

#include "network/qc/GrossLosTypes.hpp"  // GrossLosSample, GrossLosVerdict, GrossLosLeftOut
#include "network/solve/Estimator.hpp"   // NetworkEstimator (reconstructStation)
#include "network/driver/RunTypes.hpp"    // NetStation / StationAssembly
#include "rinex/MultiRinexSync.hpp"      // SyncedEpoch

#include <Eigen/Core>

#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace spdlog { class logger; }

namespace GnssProcessor {

struct EpochEvents;   // network/driver/Epoch.hpp

class GnssConfig;
struct NetworkRunContext;   // network/state/RunContext.hpp, included in the .cpp only
struct NetworkRunTraces;    // network/diag/RunTraces.hpp, included in the .cpp only

/**
 * @brief Run-end telemetry for the gross-LOS screen.
 *
 * The denominators matter, as for @c NetworkRaimCiTallies: they separate four
 * states that would otherwise all read as "the screen found nothing".
 *
 *  - @c epochs == 0                        → the seam never ran (call-site gate).
 *  - @c epochs > 0, @c los_screened == 0   → it ran and the census was empty (no
 *                                            code row reached it: dead wiring).
 *  - @c los_screened > 0, @c los_over == 0 → it screened real residuals and
 *                                            nothing cleared the bar (no
 *                                            opportunity, not no capability).
 *  - @c los_over > 0, @c declared == 0     → evidence existed but never persisted, a guard held it (@c suppressed_*,
 *                                            @c sat_los_suppressed) or the cold bound declared it (@c cold_declared).
 *
 * Every member stays at zero unless @c ctx.knobs.gl_on, so an unarmed run
 * allocates nothing and reports nothing.
 */
struct NetworkGrossLosTallies {
    long long epochs = 0;            ///< Seam passes with the screen armed.
    long long stations_screened = 0; ///< Station-epochs that produced at least one code row.
    long long los_screened = 0;      ///< (station, satellite) LOS-epochs screened.
    long long rows_screened = 0;     ///< Code rows visited.
    long long los_over = 0;          ///< LOS-epochs whose evidence cleared the bar.
    long long declared = 0;          ///< Declarations (decoupling edges).
    long long cleared = 0;           ///< Releases (re-coupling edges).
    long long expired = 0;           ///< Declarations retired on the absent-satellite edge.
    long long suppressed_warmup = 0; ///< LOS-epochs with complete evidence whose declaration the maturity horizon held.
    long long suppressed_station = 0;///< LOS-epochs with complete evidence whose declaration the whole-station stand-down, or a standing station-level declaration, held.
    long long standdowns = 0;        ///< Station-epochs the stand-down fired on.
    std::map<std::string, long long> standdown_by_station;  ///< Stand-down station-epochs per station name.
    // --- Satellite stand-down; all zero unless network.gross_los_sat_standdown
    long long sat_standdowns = 0;      ///< Satellite stand-down edges (decoupling).
    long long sat_released = 0;        ///< Satellite release edges (re-coupling).
    long long sat_epochs = 0;          ///< Epochs with at least one satellite stood down.
    long long sat_epoch_max = 0;       ///< Most satellites stood down at the same time.
    long long sat_los_suppressed = 0;  ///< Per-LOS declarations refused because their satellite was stood down.
    long long sat_los_released = 0;    ///< Standing per-LOS declarations released because their satellite was stood down.
    long long sat_wire_withheld = 0;   ///< Satellite-epochs actually pruned from an emission (counted at the prune, in NetworkSolPrep).
    std::map<std::string, long long> sat_standdown_by_sat;  ///< Stand-down edges per satellite.
    long long currently_gross = 0;   ///< Declared and not yet cleared, at run end.
    long long max_concurrent = 0;    ///< Largest simultaneous declared set over the run.
    long long rows_deweighted = 0;   ///< Code rows actually folded at the deweighted σ (counted in the assembly).
    long long amb_refloated = 0;     ///< Ambiguity columns a declaration or a cold-bound erase reached: erased and marked pending-reseed, or held (gross_los_bound).
    long long iono_erased = 0;       ///< Per-LOS iono carry entries erased.
    double    r_max = 0.0;           ///< Largest standardized code residual any screened LOS reached.
    double    v_abs_max_m = 0.0;     ///< Largest |v| (metres) any screened LOS reached.
    std::map<std::string, long long> declared_by_station;   ///< Declarations per station name.
    std::map<std::string, long long> declared_by_sat;       ///< Declarations per satellite.
    // --- Counters of the optional sub-rules (gross_los_min_rows_rule, gross_los_bound,
    //     gross_los_emit_exclude, gross_los_station_tier).
    //     The measure-only counters (los_over_short, folded_v_abs_max_m, the latencies) are kept
    //     whether or not the sub-rule they describe is armed, so an arm that leaves a rule
    //     off still reports the population that rule would have reached.  The hold, emission
    //     exclusion and station tier counters stay zero unless their own knob is armed.
    long long los_over_short = 0;    ///< LOS-epochs whose evidence clears the bar under the available rule while the LOS has fewer code rows than @c gross_los_min_rows, which the fixed rule cannot reach.  Counted under either rule.
    long long bound_los_epochs = 0;  ///< LOS-epochs on which a hold was re-applied over the carry (0 unless @c network.gross_los_bound).
    long long bound_amb_held = 0;    ///< Carried ambiguity entries frozen at a declaration.
    long long bound_iono_held = 0;   ///< Per-LOS iono carry entries frozen at a declaration.
    double    folded_v_abs_max_m = 0.0;  ///< Largest |v| (m) reached by a row that was actually folded at the deweight (an alarm for a runaway decoupling edge).  0 when nothing was ever folded.
    long long declare_latency_sum_ep = 0;///< Summed per-episode latency, in over-bar screened epochs, from the LOS's first over-bar epoch to its declaration.
    long long declare_latency_max_ep = 0;///< Largest such latency.
    long long emit_excluded = 0;     ///< Satellite-epochs with at least one declared line of sight (or declared station) among their contributors, counted every screened epoch the declaration stands (0 unless @c network.gross_los_emit_exclude).
    long long emit_withheld = 0;     ///< Satellite-epochs actually pruned from an emission because too few contributors remained.
    long long emit_disc_marked = 0;  ///< Satellite-epochs emitted with a per-satellite discontinuity mark instead of being withheld.
    // --- The edges-only mark (all zero unless network.gross_los_emit_edges) -----------------
    long long emit_mark_onset = 0;    ///< Marks landed at an onset (a line of sight left the contributor set).
    long long emit_mark_reseed = 0;   ///< Marks landed at a re-seed with no onset (cold refloat, release or expiry).
    long long emit_mark_standing = 0; ///< Satellite-epochs of a standing declaration emitted unmarked.
    long long emit_release_marked = 0;   ///< Satellite-epochs with a release or an expiry, the satellite marked then.
    long long emit_release_unmarked = 0; ///< The same, the satellite not marked then (an ordinary clear or expiry).
    long long emit_mark_queued_withheld = 0; ///< Edge marks at an epoch the satellite was withheld or had too few contributors: queued, landing at its next emission.
    long long emit_mark_owed_set = 0;    ///< Marks owed for the next decided epoch (a re-seed's response epoch).
    long long emit_mark_late = 0;        ///< Owed marks handed to the mark queue at a later decided epoch than their edge.
    long long sta_declared = 0;      ///< Station-level declarations.
    long long sta_released = 0;      ///< Station-level releases.
    long long sta_los_epochs = 0;    ///< Station-epochs spent under a standing station declaration.
    std::map<std::string, long long> sta_declared_by_station;  ///< Station declarations per station name.
    // --- The cold-start bound; all zero unless
    //     network.gross_los_cold_bound_m is positive.  The cold path's edges are counted
    //     here only, not in declared / cleared / expired above, so those keep describing
    //     the σ-bar path; currently_gross and max_concurrent count both paths.
    long long cold_los_screened = 0;     ///< LOS-epochs screened inside the maturity horizon (the denominator).
    long long cold_los_over = 0;         ///< LOS-epochs inside the horizon whose largest post-fit code |v| exceeded the bound.
    long long cold_declared = 0;         ///< Cold declarations (decoupling edges).
    long long cold_held_station = 0;     ///< LOS-epochs over the bound whose declaration the cold station guard held.
    long long cold_standdowns = 0;       ///< Station-epochs on which the cold station guard fired.
    long long cold_refloats = 0;         ///< Re-erases of a standing cold declaration whose bound was exceeded again.
    long long cold_refloats_after_hold = 0; ///< The subset of @ref cold_refloats taken after the maturity horizon opened.
    long long cold_released = 0;         ///< Releases of a cold declaration (re-coupling edges), each with a carry re-seed.
    long long cold_expired = 0;          ///< Expiries of a cold declaration, each with a carry re-seed.
    long long cold_amb_erased = 0;       ///< Carried ambiguities removed by the declarations, re-erases and re-seeds.
    double    cold_v_over_max_m = 0.0;   ///< Largest post-fit code |v| (m) over the bound.
    double    cold_v_under_max_m = 0.0;  ///< Largest post-fit code |v| (m) under the bound inside the horizon, on a line of sight not declared: the run's clean-population maximum, i.e. the bound's margin.
    std::map<std::string, long long> cold_declared_by_los;  ///< Cold declarations per "STATION:SAT".
    // --- The tested edges (all zero unless network.gross_los_tested_edges) -----------------
    long long te_left_out = 0;          ///< Lines of sight whose code rows the within-epoch tier left out of their declaring epoch (landed re-solves).
    long long te_resolves = 0;          ///< Landed re-solves (at most one an epoch; none if the code test had left all out).
    long long te_resolve_failed = 0;    ///< Re-solves that failed and were undone (the rows stayed in that epoch).
    long long te_budget_left = 0;       ///< Epochs on which the tier's re-solve budget was spent before this class.
    long long te_left_declared = 0;     ///< Left-out lines of sight the screen then declared (the decision taken once).
    long long te_left_not_declared = 0; ///< Left-out lines of sight a guard of the screen then held (left out for one epoch, not declared).
    long long te_declared_in_solve = 0; ///< Declarations with the rows still in the declaring epoch's solve (no left-out: the class did not run, failed, or the decision differed).
    long long te_untested_epochs = 0;   ///< Epochs of a standing declaration with a clear reading that is not a test, or without the line of sight (neither counted nor reset).
    long long te_redeclared = 0;        ///< Declarations within the re-declaration window of the line of sight's last release.
    long long te_holdoff_max_ep = 0;    ///< Largest clear requirement the hold-off set, in epochs.
};

/**
 * @brief Pure function: restore a folded code row's nominal standardized residual.
 *
 * Without this correction the response would defeat its own release test.  A
 * declared line of sight's code rows are folded at @f$\sigma \times f@f$, i.e.
 * @f$w \to w/f^2@f$, so the measured @f$|v|\sqrt{w}@f$ reads @f$f@f$ times
 * smaller than the same residual at nominal weight.  With the default
 * @f$f=100@f$, a 144 m residual declared at 125 σ reads 1.3 σ one epoch later,
 * under the 3 σ release bar.  The line of sight then alternates between declare
 * and clear every other epoch: the deweight is on half the time, and its carried
 * level is erased at every declaration.
 *
 * The undo is exact because the fold is exact and happens in one place
 * (networkSplitStation, network/assembly/StationSplit.cpp), with the factor taken from the same
 * @c NetStation::gl_code_sigma_scale map this seam reads before republishing it.
 *
 * @param r_folded @f$|v|\sqrt{w}@f$ as measured, with the fold already in @c w.
 * @param scale    The σ multiplier the assembly applied to this row (1 = none).
 * @return the statistic the row would have had at its nominal σ.
 */
double networkGrossLosUndoDeweight(double r_folded, double scale);

/**
 * @brief Pure function: adjudicate one line of sight's code rows for this epoch.
 *
 * The rule is a free function so it can be unit-tested without a network.
 *
 * Two edge cases:
 *  - **Counted as rows, not distinct signal labels.**  A row whose tag names no
 *    signal has an empty label, and a distinct-label test would under-count there.
 *    The distinct signals that were over the bar reach the event.
 *  - **@c under_clear is not `!over`.**  The release bar is far below the
 *    declaration bar, and the band between them is evidence neither to declare nor
 *    to release: a line of sight sitting there keeps its current disposition,
 *    which is what gives the hysteresis effect.  An empty row set gives
 *    @c under_clear = false for the same reason: absence is not evidence of health.
 *
 * It also fills @ref GnssProcessor::GrossLosVerdict::n_bands "n_bands" and @ref GnssProcessor::GrossLosVerdict::testable "testable", which only
 * @c network.gross_los_tested_edges reads.
 *
 * @param rows        This LOS's code rows this epoch (may be empty).
 * @param k           Declaration bar, in units of the row's own σ.
 * @param min_rows    Rows that must clear @p k together (≥ 1).
 * @param clear_sigma Release bar, same units.
 * @param min_rows_available Read the bar as @c min(min_rows, the LOS's code rows this
 *                    epoch) instead of the constant, so a line of sight with fewer rows
 *                    than the constant is reachable while one with more keeps the
 *                    multi-band corroboration
 *                    (@c network.gross_los_min_rows_rule).
 *                    @ref GnssProcessor::GrossLosVerdict::short_over "GrossLosVerdict::short_over" is filled under either rule.
 * @return The verdict.
 */
GrossLosVerdict networkGrossLosAssess(const std::vector<GrossLosSample>& rows,
                                      double k, int min_rows, double clear_sigma,
                                      bool min_rows_available = false);

/**
 * @brief The persistent per-LOS disposition carried across epochs.
 */
struct GrossLosState {
    int    over_streak{0};      ///< Consecutive epochs of declaration evidence (reset by absence).
    int    clear_streak{0};     ///< Consecutive epochs of release evidence while declared.
    bool   gross{false};        ///< Currently declared (its code rows are deweighted).
    double declared_tow{0.0};   ///< TOW of the declaration that is currently standing.
    double last_seen_s{0.0};    ///< Continuous seconds stamp of the last epoch this LOS produced a code row.
    long long n_declared{0};    ///< Declarations over the run for this LOS (an episode counter, not a flag).
    /// TOW of the epoch that opened the current over-bar streak (0 = none).
    /// The origin of the per-episode latency, so a declaration states how long the
    /// evidence stood before the response acted, not only when it acted.
    double first_over_tow{0.0};
    /// Over-bar screened epochs since @ref GnssProcessor::GrossLosState::first_over_tow "first_over_tow": the same latency in epochs.
    int    first_over_age_ep{0};
    /// The standing declaration was taken under the cold-start bound.
    /// While set, each epoch over the bound re-erases the carried ambiguity, and the
    /// release or expiry re-seeds it.  Cleared at the release and the expiry.
    bool   cold{false};
    /// The line of sight was out of its satellite's emission contributor set at its last
    /// screened epoch (@c network.gross_los_emit_edges only; written by
    /// @ref GnssProcessor::networkGrossLosEmitOnset "networkGrossLosEmitOnset").  Not carried by the station
    /// memory of a warm resume: a resumed run marks a standing declaration once, at its first
    /// epoch, which is the edge its own stream sees.
    bool   emit_out{false};
    /// Re-declarations inside @ref GnssProcessor::kGrossLosRedeclareWindow_s "kGrossLosRedeclareWindow_s" of the last release: the hold-off's
    /// exponent (@c network.gross_los_tested_edges only; @ref GnssProcessor::networkGrossLosNoteDeclare "networkGrossLosNoteDeclare").
    int    redeclare_n{0};
    /// Continuous seconds of the line of sight's last release; negative = none
    /// (@c network.gross_los_tested_edges only; @ref GnssProcessor::networkGrossLosNoteRelease "networkGrossLosNoteRelease").
    double last_release_s{-1.0};
    /// Untested epochs of the standing declaration (@c network.gross_los_tested_edges only; release event
    /// detail).  These three are not carried by the station memory of a warm resume: a resumed run starts
    /// the hold-off afresh.
    int    untested_ep{0};
};

/// A line of sight declared again within this many seconds of its last release takes a longer hold-off
/// (@c network.gross_los_tested_edges).
inline constexpr double kGrossLosRedeclareWindow_s = 1800.0;
/// The hold-off's largest clear requirement, in tested epochs.
inline constexpr int kGrossLosHoldoffMaxEpochs = 16;

/**
 * @brief Pure function: the clear requirement of a declaration under the growing hold-off.
 * @param clear_epochs @c gross_los_clear_epochs (at least 1).
 * @param redeclare_n  The line of sight's re-declarations inside the window (0 = a first declaration).
 * @return @p clear_epochs x 2^redeclare_n, at most @ref kGrossLosHoldoffMaxEpochs and never under
 *         @p clear_epochs.
 */
int networkGrossLosHoldoffClearEpochs(int clear_epochs, int redeclare_n);

/**
 * @brief Pure function: record a declaration for the hold-off.  A declaration within
 *        @ref kGrossLosRedeclareWindow_s of the last release raises @c redeclare_n by one; a later one, or a
 *        first one, sets it to 0.  @c untested_ep restarts.
 * @param s     [in/out] the line of sight's carried state.
 * @param now_s This epoch's continuous seconds (week x 604800 + TOW).
 * @return true when the declaration fell inside the window.
 */
bool networkGrossLosNoteDeclare(GrossLosState& s, double now_s);

/**
 * @brief Pure function: record a release for the hold-off (@c last_release_s = @p now_s).
 * @param s     [in/out] the line of sight's carried state.
 * @param now_s This epoch's continuous seconds.
 */
void networkGrossLosNoteRelease(GrossLosState& s, double now_s);

/**
 * @brief Pure function: advance one line of sight's emission-exclusion edge by one screened
 *        epoch (@c network.gross_los_emit_edges).
 *
 * @param s            [in/out] the line of sight's carried state; @c emit_out becomes @p excluded_now.
 * @param excluded_now The line of sight is out of its satellite's contributor set this epoch
 *                     (its declaration, or its station's, stands).
 * @return true at an onset: excluded now and not at the line of sight's last screened epoch.
 *         A standing exclusion returns false; so does a line of sight back in the set.
 */
bool networkGrossLosEmitOnset(GrossLosState& s, bool excluded_now);

/// What the emission exclusion does with one satellite that keeps enough contributors.
enum class GrossLosEmitMark {
    Mark,      ///< Emitted with the per-satellite discontinuity mark.
    Standing   ///< Emitted unmarked: a standing declaration with no edge this epoch (counted).
};

/**
 * @brief Pure function: the emission exclusion's mark decision for one satellite and epoch.
 *
 * @param edges  @c network.gross_los_emit_edges.  Off: every epoch with an excluded line of
 *               sight is marked (the original rule).
 * @param onset  At least one of the satellite's lines of sight left the contributor set this epoch.
 * @param reseed The satellite's carried ambiguity is re-seeded by the screen this epoch (the cold
 *               bound's declaration, refloat, release or expiry).
 * @return @c Mark when the key is off, or at an onset or a re-seed; @c Standing otherwise.
 */
GrossLosEmitMark networkGrossLosEmitMark(bool edges, bool onset, bool reseed);

/// One decided epoch of a satellite's mark latch (@c network.gross_los_emit_edges).
struct GrossLosMarkLatchStep {
    bool queue_now{false};   ///< Hand one mark to the product's mark queue this epoch.
    bool late{false};        ///< The mark handed now includes one owed from an earlier epoch.
    bool owed_after{false};  ///< The latch after this epoch: one more mark owed at the next decided epoch.
};

/**
 * @brief Pure function: advance one satellite's mark latch by one decided epoch.
 *
 * The product's mark queue (@c net::Disc::UraRetro, drained by @c networkSolPrep) lands a
 * queued mark at the satellite's first emission from the epoch it is queued, so a mark handed
 * to it is never lost to a withheld satellite, a pruned one or an absent one.  The latch adds
 * the one timing the queue cannot know: the screen's response (the erase of the carried
 * ambiguity) runs after the emit, so a re-seed decided at epoch e first moves the emitted
 * values at e + 1, and owes a second mark there.  An epoch that ends before the screen decides
 * (a whole-epoch withhold) does not call this, and the latch keeps its value.
 *
 * @param owed_in    A mark owed from an earlier decided epoch.
 * @param edge_now   An onset or a re-seed of the satellite decided this epoch.
 * @param reseed_now A re-seed of the satellite's carried ambiguity decided this epoch.
 * @return @c queue_now when anything is due now; @c late = @p owed_in;
 *         @c owed_after = @p reseed_now.
 */
GrossLosMarkLatchStep networkGrossLosMarkLatch(bool owed_in, bool edge_now, bool reseed_now);

/// The edge a @ref GnssProcessor::networkGrossLosStep "networkGrossLosStep" transition produced.
enum class GrossLosEdge {
    None,       ///< No edge this epoch.
    Declare,    ///< Decoupling edge: the LOS became gross.
    Clear,      ///< Re-coupling edge: the LOS was released.
    Suppressed  ///< The evidence was complete and a guard held the declaration (counted, never silent).
};

/**
 * @brief Pure function: advance one line of sight's state machine by one screened epoch.
 *
 * Called only for an epoch in which the LOS produced code rows.  The caller
 * handles absence (the streak reset and, past @c gross_los_max_gap_s, the expiry
 * edge), because "unobserved" is not a transition of this machine.
 *
 * @p allow_declare never blocks a clear.  Releasing a line of sight the data show
 * to be healthy is always safe, and a guard that also froze the release edge would
 * leave a response with no exit (the re-coupling edge failing closed).
 *
 * When @p allow_declare is false, the completed streak is held at
 * @p declare_epochs, neither discarded nor allowed to grow.  The evidence is real,
 * so discarding it would lose it, and letting it accumulate would turn the guard's
 * opening into a burst of simultaneous declarations across every line of sight
 * that waited.  With the streak held, the line of sight declares on the first
 * qualifying epoch after the guard opens and on no earlier one.
 *
 * @param s             [in/out] the LOS's carried state.
 * @param v             This epoch's verdict.
 * @param declare_epochs Consecutive over-bar epochs required (≥ 1).
 * @param clear_epochs   Consecutive under-bar epochs required (≥ 1).
 * @param tow           This epoch's TOW (stamps a declaration).
 * @param allow_declare False when a guard forbids a new declaration this epoch: the
 *                      maturity horizon (@c network.gross_los_warmup_epochs), the
 *                      whole-station stand-down (@c network.gross_los_max_station_frac),
 *                      a stood-down satellite or a standing station-level
 *                      declaration (@c network.gross_los_station_tier).
 * @param count_tested_only @c network.gross_los_tested_edges: while declared, a clear reading whose verdict is
 *                      not @ref GnssProcessor::GrossLosVerdict::testable "testable" neither counts toward the release nor resets
 *                      the clear streak (it returns @c None and adds one to @c untested_ep); a reading not
 *                      under the release bar resets the streak whatever its bands.  False (the default)
 *                      keeps the original rule.
 * @return the edge, if any; @c GrossLosEdge::Suppressed when a guard held a
 *         complete declaration (a population with its own run-end counter, so a
 *         guard is never silent).
 */
GrossLosEdge networkGrossLosStep(GrossLosState& s, const GrossLosVerdict& v,
                                 int declare_epochs, int clear_epochs, double tow,
                                 bool allow_declare = true, bool count_tested_only = false);

/// The edge a @ref GnssProcessor::networkGrossLosColdStep "networkGrossLosColdStep" transition produced.
enum class GrossLosColdEdge {
    None,     ///< The cold-start bound does not act on this line of sight this epoch.
    Declare,  ///< Decoupling edge: the line of sight is declared under the bound.
    Refloat,  ///< A standing cold declaration whose bound was exceeded again: erase its carried ambiguity again.
    Held      ///< Over the bound inside the horizon, and the cold station guard held the declaration (counted, never silent).
};

/**
 * @brief Pure function: the cold-start bound's transition for one line of sight
 *        (@c network.gross_los_cold_bound_m).
 *
 * Called for an epoch in which the line of sight produced code rows, before
 * @ref GnssProcessor::networkGrossLosStep "networkGrossLosStep".  A @c Declare edge replaces that step for the epoch; the
 * other edges leave it to run (it owns the release test of every declaration).
 *
 *  - A bound of 0 or less is off: @c None, whatever the residual.
 *  - A line of sight not declared, inside the horizon, whose largest code |v| exceeds
 *    the bound is declared at once (@c Declare: @c gross and @c cold set, both streaks
 *    reset, the episode counted), unless @p allow_declare is false (@c Held).
 *  - A line of sight declared under the bound whose largest code |v| exceeds it again
 *    gives @c Refloat, inside the horizon or after it: the re-erase belongs to the
 *    declaration, which outlives the horizon until its release.
 *  - A line of sight declared on the σ bar is never touched here.
 *
 * Equality with the bound is not over it.  An empty row set is never over (absence is
 * not evidence, the screen's rule).
 *
 * @param s             [in/out] the line of sight's carried state.
 * @param v             This epoch's verdict (@ref GnssProcessor::GrossLosVerdict::v_abs_max "GrossLosVerdict::v_abs_max" is the statistic).
 * @param bound_m       The bound, metres (0 = off).
 * @param in_hold       True while the maturity horizon has not opened.
 * @param allow_declare False when the cold station guard holds new cold declarations at
 *                      this station this epoch.
 * @param tow           This epoch's TOW (stamps a declaration).
 * @return The edge.
 */
GrossLosColdEdge networkGrossLosColdStep(GrossLosState& s, const GrossLosVerdict& v,
                                         double bound_m, bool in_hold, bool allow_declare,
                                         double tow);

/**
 * @brief Run-end readout of the cold-start bound.
 *
 * Prints nothing when @c network.gross_los_cold_bound_m is 0.  Armed, it states the
 * population screened inside the horizon, the largest residual over the bound and the
 * largest under it on an undeclared line of sight (the bound's margin on this run), both
 * edges and the re-erases with their carry counts, the station guard, and the
 * declarations by line of sight.  An armed bound that declared nothing prints an INERT
 * clause naming which of three cases it was (never screened inside the horizon, nothing
 * reached the bound, or the guard held everything), and a bound set but resolved off
 * (the screen off, or the hold on) prints a warning.
 *
 * Called once from the cold-bound section of the subsystem's run-end row
 * (networkGrossLosRunEnd), right after the screen's own section.
 *
 * @param ctx     Run context (knobs, the per-LOS states, the tallies).
 * @param config_ Live config (the configured bound and the horizon).
 * @param log     "main_log".
 */
void networkGrossLosColdBoundRunEnd(const NetworkRunContext& ctx,
                                    const GnssConfig& config_,
                                    const std::shared_ptr<spdlog::logger>& log);

/**
 * @brief Which half of the screen a call runs.
 *
 * The screen has two halves with opposite ordering constraints.  The decision
 * (assess the post-fit code rows, advance the state machine, emit both edges,
 * publish the deweight) needs only the solved epoch, and must run before the
 * emission for a declaration to reach the epoch it declares.  The response (erase
 * or hold the carried level, erase the per-LOS iono, mark pending-reseed) must run
 * after the carry harvest, or the harvest re-stashes what it removed.  With
 * @c network.gross_los_emit_exclude off, both run in one call at the post-harvest
 * site and the output is byte-identical to the unsplit screen; with it on, they
 * are split across the epoch.
 */
enum class GrossLosPhase {
    Full,    ///< (default) decide and respond in one call at the post-harvest site.
    Decide,  ///< Decide only; the declarations and releases are deferred to @ref networkGrossLosAct.
    Act      ///< Apply the deferred response of this epoch's @c Decide pass.
};

/**
 * @brief Apply the response the decision half deferred.
 *
 * Runs at the post-harvest site: at the end of a @c Full pass, or from the driver's @c Act call when
 * the seam is split.  For every line of sight declared this epoch (directly, or through a station-level
 * declaration) it applies the carry response: the erase, or the hold under @c network.gross_los_bound.
 * For every edge of the cold-start bound (declaration, re-erase, release, expiry) it erases, and sweeps
 * every other carried ambiguity of the line of sight.  For every one released or expired it drops the hold.
 * Under the hold, while any carried level is held, it re-applies the held entries (levels and iono) over
 * whatever the harvest re-stashed, which keeps the folded code row's residual a
 * measure of the fault rather than a random walk.
 *
 * Returns immediately when the screen is off.
 *
 * @param ctx      [in/out] the carry (the arc and line-of-sight tables the response reaches, the holds) and counters.
 * @param log      "main_log".
 * @param stations [in/out] @c markPendingReseed on the station parameter set at a declaration.
 * @param asm_res  Per-station assembly: the ambiguity pool the response walks.
 * @param events The epoch's events; reads the gross group's decisions, writes its releases.
 */
void networkGrossLosAct(NetworkRunContext& ctx,
                        const std::shared_ptr<spdlog::logger>& log,
                        std::vector<NetStation>& stations,
                        const std::vector<StationAssembly>& asm_res, EpochEvents& events);

struct NetworkRun;              // network/driver/Run.hpp
struct NetworkEpoch;            // network/driver/Epoch.hpp

/**
 * @brief The lines of sight this screen would declare at this epoch on the solve @p x_s
 *        (@c network.gross_los_tested_edges: the declaring epoch's leave-out).
 *
 * Called by the within-epoch tier (stage 13) on its current solve, before the emission, the carry
 * install and the harvest.  It reads the same rows as the screen (the same walk and statistic), takes
 * the same verdicts and applies the same declaration rules and guards on copies of the carried states:
 * the cold-start bound inside the maturity horizon with the cold station guard, and the σ bar with its
 * streak, the maturity horizon, the whole-station stand-down, the satellite stand-down and the station
 * tier.  It writes nothing.  A line of sight already declared is not returned: its rows are already
 * folded at the deweight.
 *
 * @param run          The run (read: ctx, config, stations, estimator).
 * @param ep           The epoch (read: the assembly's rows and the epoch time).
 * @param est_index_of Station to reduced-system index of the current solve (< 0 = absent).
 * @param x_s          The current shared solution.
 * @return One entry per line of sight that would be declared, with the verdict it would be declared on.
 *         Empty when the screen or the key is off.
 */
std::vector<GrossLosLeftOut> networkGrossLosDeclaringNow(const NetworkRun& run, const NetworkEpoch& ep,
                                                         const std::vector<int>& est_index_of,
                                                         const Eigen::VectorXd& x_s);

/**
 * @brief Run the gross-LOS screen for this epoch (the seam).
 *
 * Walks each station in the solve once, forms @f$v = y - A_s x_s - A_r x_r@f$,
 * takes the code observation rows by their contribution tags (the rule
 * @c networkPostfitSigma0 reads), bins them per satellite, and
 * drives the state machine above.
 *
 * Mutates persistent carries.  The response erases every declared LOS's carried levels
 * (@c ArcState::amb), in-block iono (@c LosState::iono_blk) and phase colour (@c LosState::pc) and marks its
 * ambiguities pending-reseed; under @c network.gross_los_bound it holds the levels and the iono instead and
 * marks nothing.  The decision rewrites the dispositions @c LosState::gross_los and @c StationState::gross_los,
 * which the next epoch's assembly reads through @c NetStation::gl_code_sigma_scale, and the satellites'
 * @c gl2_down, @c gl2_since, @c wire_prune_pending, @c gl_mark_owed and mark bit (@c Disc::UraRetro), of which
 * networkSolPrep reads the prune flag and the mark bit.
 * The response must therefore run after the carry harvest and before the epoch
 * stash tail; the caller places the @c Full or @c Act call immediately after
 * @ref GnssProcessor::networkPostFitRaim "networkPostFitRaim" inside the @c SB_RAIM bracket.  A @c Decide call runs
 * earlier, before the emission (see @ref GnssProcessor::GrossLosPhase "GrossLosPhase").
 *
 * No-op (not even a state allocation) unless @c ctx.knobs.gl_on.
 *
 * Epoch form: the run and the epoch replace explicit parameters; the definition
 * binds each in its preamble, under the name listed below.
 *
 * @param run The run (network/driver/Run.hpp). Written through non-const bindings: run.ctx (ctx),
 *            run.traces (traces), run.setup.stations (stations). Read: run.config (config_),
 *            run.log (log), run.engines.est (est).
 * @param ep The epoch (network/driver/Epoch.hpp), read only. Bindings: ep.se (se), ep.solve.x_s (x_s),
 *           ep.assembly.asm_res (asm_res), ep.assembly.est_index_of (est_index_of), ep.clock.pl_now_s (now_s),
 *           ep.events.solve.we_code_los (we_code_los), ep.events.solve.we_gross_los (we_gross_los).
 * @param phase Which half to run. @c Full runs both in one call. (Kept explicit: its
 *     argument differs between call sites.)
 *
 * The bindings:
 *   - @p ctx = run.ctx: [in/out] knobs, entity tables (streaks, declared set, the carries the response erases or
 *     holds), the post-fit code test's state (its last left-outs, its quiet-onset count) and counters.
 *   - @p config_ = run.config: Live config: the @c network.gross_los_* block.
 *   - @p log = run.log: "main_log": one line per epoch with a σ-bar declaration or clear and one per epoch with a
 *     cold-bound edge (none for a σ-bar expiry, a station edge or a satellite edge alone).
 *   - @p traces = run.traces: GROSSLOS-tier events (line-of-sight, station, satellite and emission edges).
 *   - @p se = ep.se: This epoch (week/TOW stamp).
 *   - @p stations = run.setup.stations: [in/out] names key the events; the code-scale map is republished, and
 *     @c markPendingReseed is called on the station parameter set by the erase.
 *   - @p est = run.engines.est: Estimator (reconstructStation, const).
 *   - @p x_s = ep.solve.x_s: Post-fit shared solution vector.
 *   - @p asm_res = ep.assembly.asm_res: Per-station assembly (A_s / A_r / y / w / pl_amb /
 *     qc_amb).
 *   - @p est_index_of = ep.assembly.est_index_of: Station → reduced-system index (< 0 = absent
 *     from the solve).
 *   - @p now_s = ep.clock.pl_now_s: Continuous seconds (week·604800 + TOW) for the gap edge.
 * @param events The epoch's events; written: gross.
 */
void networkGrossLosScreen(NetworkRun& run, const NetworkEpoch& ep,
                           GrossLosPhase phase, EpochEvents& events);

/**
 * @brief Republish each station's code-row σ scale from the declared set.
 *
 * The deweight actuator is the code counterpart of the phase deweight
 * @c NetStation::phase_sigma_scale, and it follows the same thread-safety
 * contract: this function runs serially, before the parallel PASS-B produce, and
 * the assembly only find-reads the map.  An empty map is the off path: the
 * assembly's guard is `if (!st.gl_code_sigma_scale.empty())`, so an unarmed run
 * keeps the exact @c cwiseInverse weights with no extra floating-point
 * operations.
 *
 * Idempotent and cheap: it rebuilds every map from @c LosState::gross_los (the
 * declared lines of sight) and @c StationState::gross_los (the declared stations,
 * one entry per satellite last screened there) in @c ctx.entities, in one pass over
 * the tracked states.
 *
 * @param ctx      Run context (reads @c entities.los, @c entities.stations and @c knobs).
 * @param stations [in/out] each station's @c gl_code_sigma_scale.
 */
void networkGrossLosPublishScales(NetworkRunContext& ctx,
                                  std::vector<NetStation>& stations);

// ---- Run-end reports ----

struct NetworkRunEndView;

/**
 * @brief Run-end report: the gross line-of-sight screen, its cold-start bound and its tested edges.
 *
 * The subsystem's one row of kNetworkRunEndReports.  Its sections, defined
 * beside it in GrossLos.cpp, print in this order, each gated on its own knob:
 *   - networkGrossLosScreenRunEnd: the gross line-of-sight screen.
 *   - networkGrossLosColdBoundRunEnd: the gross line-of-sight screen's cold-start bound.
 *   - networkGrossLosTestedEdgesRunEnd: its tested edges (@c network.gross_los_tested_edges).
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0, or the last non-zero verdict of its sections.
 */
int networkGrossLosRunEnd(const NetworkRunEndView& v);

// ---- End of the run-end reports ----

/// @brief Run-scope counters of GrossLos, a base of NetworkServiceCounters (network/state/RunContext.hpp).
struct GrossLosCounters {
    /// Run-end telemetry of the gross line-of-sight screen.  All zero unless
    /// ctx.knobs.gl_on; the denominators separate "seam never ran" from "no code row
    /// reached it" from "nothing cleared the bar" from "evidence never persisted".
    NetworkGrossLosTallies gross_los;
    long long n_cr_gross_los          = 0;  ///< level entries erased by a declaration or by a re-erase or re-seed of the cold bound.  The arc is still tracked and its next harvest re-stashes it.  Zero unless network.gross_los_screen.
    long long n_pc_erase_gross        = 0;  ///< entries erased by the gross line-of-sight erase
    /// Screened-epoch sequence number, the holdoff's clock.
    long long gl_seq{ 0 };
};

} // namespace GnssProcessor
