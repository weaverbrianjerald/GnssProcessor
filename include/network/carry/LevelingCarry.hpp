#pragma once
/**
 * @file LevelingCarry.hpp
 * @brief The leveling carry family: the ambiguity columns and the three ambiguity-carry helpers.
 *
 * A family file of PASS B's station build: the steps of the family in
 * kStationBuildSteps / kStationCarrySteps (network/assembly/StationBuild.hpp).
 *
 * The harvest half is the family's post-solve harvest, stash and prune, called by
 * networkHarvestLocalCarries (network/carry/LocalCarryHarvest.hpp, its table of contents).
 */

#include <cstdint>
#include "network/driver/RunTypes.hpp"   // LocalCarry, AmbFoldRoute
#include <Eigen/Core>
#include <string>
#include <cstddef>
#include <vector>

namespace GnssProcessor {

struct EpochEvents;   // network/driver/Epoch.hpp

// ---- PASS B station steps, declarations ----

struct StationBuild;                       // network/assembly/StationBuild.hpp
struct StationCarryFrame;                  // network/assembly/StationBuild.hpp
enum class StationStep : std::uint8_t;     // network/assembly/StationBuild.hpp

/**
 * @brief Emits one carried ambiguity as a diagonal prior or, under conditional coupling, as a
 *        coupling row, as a function of the station's carry frame.  Called directly by the
 *        ambiguity and local-block steps.
 * @param carry The station's carry frame (network/assembly/StationBuild.hpp).
 * @param col          The ambiguity's local column in the station block (A_r), the column the
 *                     prior or the coupling row constrains.
 * @param amb_idx      The ambiguity's index in the station's linearization point @c x_lin.
 * @param lc           The carry entry (carried absolute value, coupling terms, last-seen time).
 * @param var_eff      Final prior variance of the column (m^2).  A value that is not positive
 *                     emits nothing.
 * @param gap_clamped  Clamped inter-epoch gap (s), the time step of the coupling row's time update.
 * @param sat          The ambiguity's satellite id, for the row tag (empty: untagged).
 * @param signal       The ambiguity's signal id, for the row tag (empty: untagged).
 */
void networkAmbCarryEmitRow(StationCarryFrame& carry, Eigen::Index col, int amb_idx,
                            const LocalCarry& lc, double var_eff, double gap_clamped,
                            const std::string& sat = {}, const std::string& signal = {});

/**
 * @brief Records the variance and the route a folded ambiguity took, as a function of the
 *        station's carry frame.  Called by networkAmbCarryEmitRow and by the local-block step.
 * @param carry The station's carry frame (network/assembly/StationBuild.hpp).
 * @param sat     The ambiguity's satellite id.
 * @param signal  The ambiguity's signal id.
 * @param var_eff The variance the fold actually used (m^2).
 * @param route   The route the fold took (diagonal prior, scalar coupling row or local block).  Recorded
 *                only when the amb-state trace is armed; otherwise nothing is written.
 */
void networkAmbStateNote(StationCarryFrame& carry, const std::string& sat,
                         const std::string& signal, double var_eff, AmbFoldRoute route);

/**
 * @brief Finishes a carried ambiguity's variance (the floor and the carry variance factor), as a
 *        function of the station's carry frame.  Called directly by the ambiguity and
 *        local-block steps.
 * @param carry The station's carry frame (network/assembly/StationBuild.hpp).
 * @param var_eff The carried ambiguity's variance before the floor and the factor (m^2).
 * @param sat     The satellite id, which selects the carry variance factor.
 * @return @p var_eff raised to the lock-in floor (when one is set), times the satellite's carry
 *         variance factor (exactly 1 when that path is off) (m^2).
 */
double networkAmbCarryFinishVar(const StationCarryFrame& carry, double var_eff,
                                const std::string& sat);

/**
 * @brief The leveling carry's ambiguity columns: the inline route (a diagonal prior or a
 *        coupling row) or, under the local block, the pending list.
 *
 * Step `ambiguity` of kStationCarrySteps (network/assembly/StationBuild.hpp); its kinds:
 * PriorAmbiguityCarry, CouplingScalar. It returns at once unless legacy_local_inject.
 * Records: pl_amb, relevel_free_skips, inject_stale_skips, prm_amb_*, amb_state_fold; pl_pend.
 * @param carry The station's carry frame (the build, the priors, the coupling builder, the
 *              block columns).
 */
void networkAmbiguityCarryColumns(StationCarryFrame& carry);

// ---- End of the PASS B station steps, declarations ----

// ---- Harvest half, declarations ----

struct NetworkRun;                          // network/driver/Run.hpp
struct NetworkEpoch;                        // network/driver/Epoch.hpp
struct HarvestBorder;                       // network/carry/LocalCarryHarvest.hpp
struct StationHarvestBlock;                 // network/carry/LocalCarryHarvest.hpp
struct PlAmb;                               // network/driver/RunTypes.hpp

/**
 * @brief The two-edge continuous handover's ledger: each anchor candidate's absolute ambiguity in
 *        this epoch's frame and its border-exact variance, consumed by the next epoch's election.
 *
 * Runs before the ambiguity stash (it reads each arc's first-stash variance from the previous
 * epoch's carry) and outside the warm bracket. No-op unless
 * network.phase_datum_handover_continuous.
 *
 * @param run The run: its context (carry, counters, knobs), setup (stations) and engines.
 * @param ep This epoch after the solve (the solution, the assembly, the columns and the clock are
 *           read; nothing is written).
 */
void networkHarvestHandoverLedger(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Station @p i's ambiguities: variance and regression, the monitor feeds, the post-resume
 *        census, the stash (first-stash variance, birth floor, drop walk, birth and re-level
 *        stamps, the amb-state row), the local-block row, and the cleared reseed mark.
 *
 * @param run The run: its context (carry, counters, knobs), setup (stations) and engines.
 * @param ep This epoch after the solve (the solution, the assembly, the columns and the clock are
 *           read; nothing is written).
 * @param border This harvest's shared border (column identities, datum-frame covariance, the clone
 *               and shared-history handles).
 * @param sb Station @p i's harvest layout (its block columns, segment rows, back-substituted locals
 *           and local block).
 * @param i The station index.
 */
void networkHarvestAmbiguityStation(NetworkRun& run, const NetworkEpoch& ep, HarvestBorder& border,
                                    const StationHarvestBlock& sb, std::size_t i);

/**
 * @brief One ambiguity's LS-VCE row and prior-residual "pl" row (the leveling vehicle's inject predicate
 *        reproduced), read before the stash. Measure-only unless network.carry_vce_apply is armed.
 *
 * @param run The run: its context (carry, counters, knobs), setup (stations) and engines.
 * @param ep This epoch after the solve (the solution, the assembly, the columns and the clock are
 *           read; nothing is written).
 * @param i The station index.
 * @param pa The ambiguity's assembly row.
 * @param value_abs Its absolute posterior estimate (x_lin plus the back-substituted step).
 * @param var Its posterior variance (the conditional or the diagonal harvest).
 */
void networkAmbiguityMonitorFeeds(NetworkRun& run, const NetworkEpoch& ep, std::size_t i,
                                  const PlAmb& pa, double value_abs, double var);

/**
 * @brief The ambiguity gap prune (the registry's horizon) with its retirement census, the amb-state
 *        erase rows, the roster death buffer and the prune-after-drop count.
 *
 * @param run The run: its context (carry, counters, knobs), setup (stations) and engines.
 * @param ep This epoch after the solve (the solution, the assembly, the columns and the clock are
 *           read; nothing is written).
 * @param events The epoch's events; writes harvest (the arcs the prune killed).
 */
void networkPruneAmbiguities(NetworkRun& run, const NetworkEpoch& ep, EpochEvents& events);

// ---- End of the harvest half, declarations ----

/// @brief Run-scope counters of LevelingCarry, a base of NetworkServiceCounters (network/state/RunContext.hpp).
struct LevelingCarryCounters {

    // --- Leveling-carry retirement census ---
    // Every path that removes a phase-leveling carry entry is counted at its own site,
    // so a run can attribute a fleet-scale carry loss instead of inferring it.  The gap
    // prune reads only `last_seen_s`, i.e. it selects on elapsed time and nothing else;
    // these counters separate it from the four quality-driven retirement paths that run
    // beside it.  The gap cliff is assumed to retire stressed carries usefully, and
    // these counters measure that.  Pure telemetry (no solve effect, no CSV row),
    // always on.
    // Departures: entries physically removed and not replaced this epoch.  The gap
    //     prune runs immediately after the harvest has refreshed last_seen_s for every
    //     arc it stashed, so its candidate set is disjoint from the arcs observed this
    //     epoch: it can only retire arcs that were not harvested (set satellites, absent
    //     stations, harvest failures).  It is therefore a departure counter and not the
    //     cliff, which is counted by n_cr_inject_stale (StationBuildCounters).
    long long n_cr_gap_prune          = 0;  ///< amb-carry entries dropped by the pl_max_gap_s prune (departures; selected by time)
    long long n_cr_gap_prune_epochs   = 0;  ///< epochs on which that prune removed at least one entry
    long long n_cr_gap_prune_max      = 0;  ///< largest single-epoch prune removal
    long long n_cr_gap_prune_max_week = 0;  ///< GPS week of that epoch (attribution handle)
    double    cr_gap_prune_max_tow    = 0.0;///< TOW (s) of that epoch; joins directly to the `tow` column of every trace CSV
    long long n_cr_gap_prune_max_fleet= 0;  ///< carry size immediately before that removal
    long long n_amb_birth_floored     = 0;  ///< birth stashes whose var_birth was raised by network.amb_float_birth_var_m2 above the arc's own first-stash variance: the on-path telemetry of the floor (0 under an armed floor means every arc was already born looser than it).
    /// |value change| (m) absorbed by the first fold after a drop, one entry per drop
    /// that restarted the age clock.  Measured at the harvest from the
    /// carry's value before and after that fold, so it is the size of the correction
    /// the drop's restored prior let through in one epoch.  With a stiff restored prior
    /// the first fold absorbs little and the value then walks for tens of epochs; with
    /// a stated floor the correction lands at once.  Read at run end as max and median.
    std::vector<double> amb_walk_fold1_m;
    /// The same at the second fold after the drop, i.e. the residual walk itself.
    /// A stiff restored prior is still moving here; a floored one has settled.
    std::vector<double> amb_walk_fold2_m;
    // Observability of the coupling carry: run-total volume, as harvest-side
    // stash counts (non-empty regression, empty regression degraded to a plain
    // diagonal row, outright harvest failure) and, in CouplingCounters, inject-side
    // term counts (present, departed, κ-shrunk).  Without these, a run whose coupling
    // carry degrades to diagonal rows without a signal (or never runs) cannot be told
    // apart from a working one, and a byte-identical A/B would hide it.
    // Logged once at run end when the mechanism is armed.
    /// Harvest-side stash counts of the coupling carry: entries stashed with a non-empty regression,
    /// entries stashed with an empty regression (degraded to a plain diagonal row), and outright
    /// harvest failures.
    size_t n_cpl_stash = 0, n_cpl_stash_empty = 0, /**< Entries stashed with an empty regression (degraded to a plain diagonal row). */ n_cpl_harvest_fail = 0;   /**< Outright coupling harvest failures. */
    /// Arcs dropped in an epoch (any outcome) that the gap prune erased in the same epoch.
    long long prm_pruned_after_drop = 0;
    // network.parallel_carry_harvest: the carried columns computed ahead of the walk, those the
    // walk read, and the stations of the handover ledger computed ahead of its walk.  A column
    // computed and not read is one the walk skipped (a non-finite value).
    /// Carried columns computed ahead of the walk, those the walk then read, and the stations of the
    /// handover ledger computed ahead of its walk.
    long long n_harvest_ahead_cols = 0, n_harvest_ahead_read = 0, /**< Carried columns computed ahead that the walk then read. */ n_harvest_ahead_ledger = 0;   /**< Stations of the handover ledger computed ahead of its walk. */
};

struct NetworkRunContext;   // network/state/RunContext.hpp
struct SyncedEpoch;         // rinex/MultiRinexSync.hpp

/**
 * @brief Folds the stations' free-epoch skip counts (slip re-leveling) into the run counter.
 *
 * Serial, after the parallel produce: each station counted its own skips in its slot. Does
 * nothing unless the free-epoch latch is armed.
 *
 * @param ctx     The run context: the counter is written.
 * @param asm_res The stations' assembled blocks, read.
 */
void networkAmbiguityFreeEpochTally(NetworkRunContext& ctx,
                                    const std::vector<StationAssembly>& asm_res);

/**
 * @brief Folds the stations' inject-side stale skips into the run counters and records the
 *        worst epoch.
 *
 * Serial, after the parallel produce. Keeps the epoch's week, time of week and station count
 * with the largest skip total, as a handle a trace filter can use to find the epoch.
 *
 * @param ctx     The run context: the stale-skip counters are written.
 * @param asm_res The stations' assembled blocks, read.
 * @param se      The epoch (its time stamps the worst epoch).
 */
void networkAmbiguityStaleSkipTally(NetworkRunContext& ctx,
                                    const std::vector<StationAssembly>& asm_res,
                                    const SyncedEpoch& se);

} // namespace GnssProcessor
