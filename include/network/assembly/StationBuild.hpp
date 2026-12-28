#pragma once
/**
 * @file StationBuild.hpp
 * @brief PASS B's station build.
 *
 * The serial tally (networkAssemblyTally) folds the produce's per-station records into the run
 * counters, one family at a time; each family's fold is a tally function in the family's own
 * file. The per-station step tables are the parallel produce's.
 */

#include <memory>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>
#include <Eigen/Core>
#include "network/assembly/StationRows.hpp"   // StationDataRows
#include "network/assembly/ContributionKind.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/carry/Coupling.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/assembly/Responses.hpp"

namespace GnssProcessor {

struct EpochEvents;   // network/driver/Epoch.hpp

struct NetworkRun;              // network/driver/Run.hpp
struct NetworkEpoch;            // network/driver/Epoch.hpp
struct EpochPassA;              // network/driver/Epoch.hpp
struct EpochAssembly;           // network/driver/Epoch.hpp

struct NetworkRunContext;       // network/state/RunContext.hpp
struct NetworkSetupResult;      // network/driver/SetupResult.hpp
struct EpochClock;              // network/driver/Epoch.hpp
struct SyncedEpoch;             // rinex/MultiRinexSync.hpp
class GnssConfig;
class NetworkEstimator;
class GlobalIonosphereMap;

// ---- PASS B serial stages, declarations ----

/**
 * @brief Folds the per-station tallies of the produce into the run counters, serially and in
 *        station order.
 *
 * The free-epoch skips, the parameter inventory drain, the response table, the oracle pin, the
 * ring fix's hold rows, the inject-side stale skips, the local-block telemetry and its non-SPD
 * warning, the phase-colour edges, the wet-delay birth rows, the station position rows, the
 * coupling-term census with the resume seam, the exact coupling update, the SD-EWL trace, the
 * anchor-level hold and the receiver geometry-free datum.  Each is a call to the tally function
 * of its family, in the order listed here (networkAmbiguityFreeEpochTally first,
 * networkRxGfDatumTally last; the body names every one); the non-SPD warning stays here because
 * it names stations in the serial scatter, and it stands before the local-block tally.
 * Called by networkPassB_ after the parallel produce.
 *
 * @param run The run (network/driver/Run.hpp). Bindings: run.ctx (ctx), run.config (config_),
 *            run.log (log), run.setup (setup), run.traces (traces), run.engines.est (est).
 * @param ep The epoch (network/driver/Epoch.hpp), read only. Bindings: ep.se (se),
 *           ep.clock.pl_now_s (pl_now_s), ep.pass_a.present (present),
 *           ep.pass_a.shared_phase_keys (shared_phase_keys), ep.columns.registered_clock_sats
 *           (registered_clock_sats), ep.columns.registered_code_keys (registered_code_keys).
 * @param assembly The station blocks networkPassB_ is assembling, read (a group the caller
 *                 still writes, so it is passed rather than read through @p ep). Bindings:
 *                 assembly.asm_res (asm_res).
 */
void networkAssemblyTally(NetworkRun& run, const NetworkEpoch& ep,
                          const EpochAssembly& assembly);

// ---- End of the PASS B serial stages, declarations ----

// ---- PASS B station build: the step tables ----
//
// PASS B builds every present station's block in parallel (networkAssemblyProduce: one OpenMP
// iteration per station, schedule(dynamic)) and folds the blocks into the estimator serially,
// in station order (networkAssemblyConsume).  The parallel half is kStationBuildSteps: one row
// per family of the station's contributions, walked in table order for one station.  The
// carried-prior family is itself a table, kStationCarrySteps, walked over one StationCarryFrame.
//
// The parallel contract, as a type.  A step receives its station writable (NetStation: its births
// write its parameter set, the split its row counters; StationAssembly: the station's own slot) and
// everything else through const references: the run context (knobs, carry maps, counters),
// the configuration, the estimator's column layout, the setup, the epoch, every other station.
// A write to shared state does not compile, except through a pointer member, where const
// stops: among them each station's model, rows, mw_slip, turbo_edit and if_slip (reached through
// setup.stations), the setup's sync, brdc_apriori, pivot_coverage, sh_model, sh_model2, product_writer and
// consumer, ctx.carry.slip_oracle, oracle_pin, ring_fix and rhs_prev_frame, and events.phase_datum.chain.
//
// The orders a step may not change, because the normal equations sum in them:
//   - rows: data, phase-datum pins, anchor-level hold rows, GLONASS anchors, zero-ionosphere
//     rows, troposphere-gradient priors, ionosphere ties, SD-EWL, the coupling region,
//     phase-colour rows, wet-delay birth rows, station position rows (the table's first-appearance order);
//   - diagonal priors (StationCarryFrame::inj): ambiguity, oracle pin, ring-fix hold, wet delay, receiver
//     code bias, sorted by column with std::sort, which is not stable: which of two duplicates comes
//     first, and so the order of the sum and the tag kept, follows from the whole insertion order;
//   - local-block columns: ambiguity, wet delay, ionosphere, receiver clock, receiver code bias, receiver
//     phase bias, phase colour, station position (declared as spans in Contributions.cpp kBlk*);
//   - pending coupling rows (CouplingRowBuilder::crows, ::block): the ambiguity rows on the inline route (no block), or
//     the block's whitened rows, or, when the block fails to factor, the phase-colour, the station position
//     and then the ambiguity fallback rows (all built by local_block, in that order); then the wet-delay row,
//     when the wet delay is not a column of the block.
// tests/network/test_network_station_build.cpp pins the table orders.
//
// Adding a station contribution: a new step (or an existing family's step) in the family's
// own file, one row of the table with the kinds it creates, its kinds' builder column in
// Contributions.cpp naming the step, and the order constraints above checked by the test.

/// What a top-level step tells the walk.
enum class StationStep : std::uint8_t {
    Next,  ///< Go on to the next step.
    Done,  ///< The station has no usable block this epoch (no innovations, or an H/state
           ///< mismatch); its slot says which, and the consume drops it.
};

/// One station's assembly in PASS B: the station (writable) and a const view of the run.
/// Built by networkAssemblyProduce for one OpenMP iteration and passed to every step.
struct StationBuild {
    // ---- the const view: the run, the epoch, the other stations ----
    const NetworkRunContext&                    ctx;     ///< Knobs, carry maps (find only), counters (read).
    const GnssConfig&                           config;  ///< Bound as config_ in the steps.
    const NetworkEstimator&                     est;     ///< The column layout (frozen after registration).
    const NetworkSetupResult&                   setup;   ///< Stations (the gauge-pin test reads this station only), the SH models.
    const SyncedEpoch&                          se;      ///< The epoch's observations and time.
    const EpochClock&                           clock;   ///< dt, pl_now_s, carry_warm.
    const EpochPassA&                           pass_a;  ///< modeled, present, shared_phase_keys.
    const EpochEvents&                          events;  ///< The epoch's events (the relevel free-epoch latch).
    const std::unique_ptr<GlobalIonosphereMap>& gim;     ///< Application::gim_ for the GIM rows (null unless loaded).
    // ---- this station, writable ----
    const int        i;   ///< Roster index (int: the carry keys are tuple<int, ...>).
    NetStation&      st;  ///< Its parameter set and row inputs.
    StationAssembly& R;   ///< Its slot, asm_res[i].
    // ---- what one step hands a later one ----
    StationDataRows  rows;  ///< The data rows (data_rows writes; the split and congruence_geometry read).
    Eigen::VectorXd  post_state;                ///< The linearization points of the station's set (postUpdateState).
    bool             post_state_ready{false};   ///< True once post_state holds that copy.

    /**
     * @brief The linearization points of the station's parameter set, one per slot, copied once
     *        per station and epoch.
     *
     * The data rows step births the epoch's new parameters and prunes the ones no longer observed
     * before it builds the rows, so a copy taken before that step need not match the set's slots.
     * Every later step reads the same vector: none of them writes a slot of the set, so the first
     * caller's copy is the copy each of them would have made. Call only after the data rows step.
     *
     * @return The copy, valid for the rest of this station's build.
     */
    const Eigen::VectorXd& postUpdateState();
};

/// A top-level step: one family of a station's contributions.
using StationBuildFn = StationStep (*)(StationBuild& build);

/// One row of the station build: one family of a station's contributions.
struct StationBuildStep {
    const char*         name;    ///< Short name ("phase_datum_pins").
    const char*         home;    ///< The family's file, by a legacy name (filter/Network\<Family\>), not a current path.
    ContributionKindSet kinds;   ///< The row and prior kinds this step can create; 0 for a record-only step.
    StationBuildFn      build;   ///< Gates itself at its first line.
};
inline constexpr std::size_t kStationBuildStepCount = 16;  ///< Number of rows of @c kStationBuildSteps (the size of its array type).
/// The type of a station build's step table.
using StationBuildSteps = std::array<StationBuildStep, kStationBuildStepCount>;
/// The station build, in walk order (src/core/network/assembly/StationBuild.cpp).
extern const StationBuildSteps kStationBuildSteps;

/// An ambiguity column waiting for the station's local block (or its per-column fallback):
/// written by the ambiguity step, read by the rx_pb_block and local_block steps.
struct PlPend {
    Eigen::Index col;         ///< The ambiguity's column in the station's local block.
    int amb_idx;              ///< The ambiguity's slot in the station's parameter set (the index into its linearization point).
    const LocalCarry* lc;     ///< The carried entry the prior comes from (a pointer into the run's arc table).
    double var_eff;   ///< var + q·gap, before the tail
    double gap;   ///< clamped
    std::string sat,          ///< RINEX satellite id of the ambiguity.
                signal;       ///< Signal of the ambiguity's arc (RINEX observation code).
};

/// The carried-prior section of one station: the values its steps hand each other.  Built by
/// networkStationCarriedPriors on its own stack when its gate passes (a warm leveling carry, or the receiver
/// code-bias carry, its datum or an oracle pin armed), with or without a carried entry at the station; never copied.
struct StationCarryFrame {
    StationBuild&            build;                ///< The station and the const view.
    const bool               legacy_local_inject;  ///< The leveling carry injects here.
    const bool               do_amb_carry;         ///< The ambiguity carry injects (off under carry_invariant and for a pivot under the legacy datum).
    const Eigen::VectorXd&   x_lin;                ///< The station's linearization point (build.post_state).
    CouplingRowBuilder       cb;                   ///< The coupling rows and the local block.
    std::vector<std::tuple<Eigen::Index, double, double, RowTag>> inj;        ///< Post-PD diagonal priors (col, Lambda, eta, tag).
    std::vector<std::tuple<Eigen::Index, double, double, RowTag>> inj_prior;  ///< Pre-PD (before addStation's positive-definiteness test) datum rows.
    std::vector<PlPend>        pl_pend;            ///< Ambiguity columns for the block.
    std::vector<LocalBlockCol> iono_bc;            ///< The slant-ionosphere block columns.
    std::vector<LocalBlockCol> rxclk_bc;           ///< The receiver-clock block columns.
    std::vector<LocalCarry>    rxclk_pred;         ///< Their drift-predicted carries (rxclk_bc points here; reserved before the first push).
    std::vector<LocalBlockCol> rxcb_bc;            ///< The receiver code-bias block columns.
    std::vector<char>          rxcb_ifb;           ///< Which rxcb_bc columns are receiver IFBs.
    std::vector<LocalBlockCol> rpb_bc;             ///< The eq34 receiver phase-bias block columns.
    std::vector<LocalBlockCol> pc_bc;              ///< The phase-colour block columns.
    std::vector<LocalCarry>    pc_pred;            ///< Their predicted carries (pc_bc points here; reserved before the first push).
    std::vector<LocalBlockCol> pos_bc;             ///< The station position block columns (network.station_position_prior); they point at the station's entries.
};

/// A carry step: one family of the carried priors.
using StationCarryFn = void (*)(StationCarryFrame& carry);

/// One row of the carried-prior section.
struct StationCarryStep {
    const char*         name;    ///< Short name ("oracle_pin").
    const char*         home;    ///< The family's file, by a legacy name (filter/Network\<Family\>), not a current path.
    ContributionKindSet kinds;   ///< The row and prior kinds this step can create.
    StationCarryFn      build;   ///< Gates itself at its first line.
};
inline constexpr std::size_t kStationCarryStepCount = 14;  ///< Number of rows of @c kStationCarrySteps.
/// The carried-prior section, in walk order.
extern const std::array<StationCarryStep, kStationCarryStepCount> kStationCarrySteps;

/**
 * @brief Appends @p n zero rows to a station's block: the shared and local design matrices and
 *        the weight and innovation vectors.
 *
 * Every step that adds rows grows the block this way, but for the SD-EWL builder, which has the same
 * lines of its own (ar/SdEwlRows.cpp), and then writes its rows from the old row
 * count, which the caller reads first. The design rows are zeroed; the new weight and
 * innovation entries are left uninitialised, so the caller writes every one of them.
 *
 * @param A_s Shared-border design matrix, gains @p n zero rows.
 * @param A_r Local design matrix, gains @p n zero rows.
 * @param w   Row weights, gains @p n entries.
 * @param y   Row innovations, gains @p n entries.
 * @param n   Number of rows to append.
 */
void networkGrowBlockRows(Eigen::MatrixXd& A_s, Eigen::MatrixXd& A_r, Eigen::VectorXd& w,
                          Eigen::VectorXd& y, Eigen::Index n);

/**
 * @brief Whitens one group of correlated pseudo-observation rows by L^-1 (L L^T = @p cov) and
 *        writes them as unit-information rows into a block grown by networkGrowBlockRows.
 *
 * The rows of a group share one noise covariance (a per-constellation common mode plus each
 * row's own variance), so the group enters the station's diagonal-weight block only after
 * whitening: the same factor is applied to the local design, the shared design when there is
 * one, and the innovation, which makes the rows contribute exactly H^T cov^-1 H and
 * H^T cov^-1 z to the normals.
 *
 * @param cov Row covariance, mc x mc (mc rows in the group).
 * @param Hr  Local design rows of the group, mc x A_r.cols().
 * @param Hs  Shared design rows of the group, mc x A_s.cols(), or null when the group has none.
 * @param zc  Innovations of the group, mc entries.
 * @param out First block row of the group.
 * @param A_s Shared-border design matrix; rows out..out+mc-1 are written when @p Hs is set.
 * @param A_r Local design matrix; rows out..out+mc-1 are written.
 * @param w   Row weights; set to one for the group.
 * @param y   Row innovations; rows out..out+mc-1 are written.
 */
void networkWriteWhitenedRows(const Eigen::MatrixXd& cov, const Eigen::MatrixXd& Hr,
                              const Eigen::MatrixXd* Hs, const Eigen::VectorXd& zc,
                              Eigen::Index out, Eigen::MatrixXd& A_s, Eigen::MatrixXd& A_r,
                              Eigen::VectorXd& w, Eigen::VectorXd& y);

/**
 * @brief Builds one station's block: walks a step table in order.
 * @param build One station's build.
 * @param steps The steps (kStationBuildSteps in a run; a unit test passes its own).
 * @return false when a step ended the build (the slot names the cause).
 */
bool networkStationBuild(StationBuild& build, const StationBuildSteps& steps = kStationBuildSteps);

/**
 * @brief One station's turn of the produce loop: builds its block and records a throw in its slot.
 *
 * @c R.ok is set here, when the walk (networkStationBuild) ends with a complete block.  A throw is
 * caught here too: @c R.threw and @c R.err say that the station has no usable block this epoch (the
 * consume drops it with a warning).  The station's births write its set as they go, so the set is as
 * the births left it on every exit, and the readers that run before the station's next split (the
 * slip drains, the admissions, the election) find those columns.
 *
 * Writes only the station's own state: its slot, its set, and the row counters and split records of its NetStation.
 *
 * @param build One station's build.
 * @param steps The steps (kStationBuildSteps in a run; a unit test passes its own).
 */
void networkStationAssemble(StationBuild& build, const StationBuildSteps& steps = kStationBuildSteps);

/**
 * @brief PASS B's parallel produce: one station's block per OpenMP iteration, into its own
 *        slot.  The loop over the present stations; the body is networkStationAssemble.
 *
 * An epoch writer (run, ep, kept, outputs) and a row of
 * tests/network/test_network_epoch_contract.cpp; called by Application::networkPassB_.
 * Reads the run (ctx, config, setup, the estimator's layout) and the epoch (se, clock,
 * pass_a, events) and hands each step a const view of them (StationBuild).
 *
 * @param run      The run (network/driver/Run.hpp).
 * @param ep       The epoch (network/driver/Epoch.hpp), read only: se, clock, pass_a, events.
 * @param gim      Kept: Application::gim_ (the GIM rows), the one input NetworkRun does not
 *                 hold.
 * @param assembly [in/out] asm_res: each iteration writes its own station's slot.
 */
void networkAssemblyProduce(NetworkRun& run, const NetworkEpoch& ep,
                            const std::unique_ptr<GlobalIonosphereMap>& gim,
                            EpochAssembly& assembly);

// ---- End of the PASS B station build: the step tables ----

/// @brief Run-scope counters of StationBuild, a base of NetworkServiceCounters (network/state/RunContext.hpp).
struct StationBuildCounters {

    // The cliff: a carried prior whose gap exceeded the horizon at the inject.  The leveling
    //     vehicle does not inject it, so the arc solves free and is then re-stashed from one epoch of
    //     code; the float vehicle folds it at birth strength (but for an entry from before a tested stop).
    //     The inject erases nothing and the harvest renews the entry, so the gap prune cannot see it.
    long long n_cr_inject_stale       = 0;  ///< carried priors past pl_max_gap_s at the inject (the mass re-level)
    long long n_cr_inject_stale_epochs= 0;  ///< epochs with at least one such prior
    long long n_cr_inject_stale_max   = 0;  ///< largest single-epoch stale-skip count
    long long n_cr_inject_stale_max_week = 0; ///< GPS week of that epoch
    double    cr_inject_stale_max_tow = 0.0;  ///< TOW (s) of that epoch: the attribution handle for a cliff
    long long n_cr_inject_stale_max_sta  = 0; ///< distinct stations in that epoch's stale set (separates a fleet-wide era from one station dropping out)
    long long n_amb_block_fallback    = 0;  ///< station-epochs whose joint block fell back to per-column rows under the float_kf vehicle: a vehicle change on one station-epoch, so it is counted rather than noted.  The run-end bar (on n_pl_blk_fallback) fails a run whose fallback rate exceeds 1 % of attempted station-epochs.

    // On-path telemetry of the station-wide jointly whitened leveling-carry block (the float vehicle's, or
    //     that of network.phase_leveling_local_block).  Counted per station in the parallel produce
    //     phase (StationAssembly) and folded here serially; the two refloat counters
    //     (network/qc/RaimWithinEpoch.hpp) are written directly by the
    //     serial within-epoch RAIM re-solve.  Armed with blocks = 0 means the inject never
    //     built a block: a miswire (carry_cpl_cond off, or no station
    //     with an injectable carried column), not a quiet run.  pair_missing ≈
    //     Σ n(n−1)/2 over the stations on the first post-resume epoch is the expected
    //     one-epoch degradation (the harvest block is not snapshotted); a steady non-zero
    //     rate afterwards means columns re-harvested at different epochs (satellites
    //     dropping in and out).  marg_cols is the decoupling edge: every
    //     carried entry not admitted to its station's block this epoch (departed or marked for a re-seed; on
    //     the leveling vehicle also stale or freed); the block omits it and never conditions on it.
    long long n_pl_blk_blocks       = 0;             ///< blocks whitened (station-epochs)
    long long n_pl_blk_rows         = 0;             ///< whitened rows emitted
    long long n_pl_blk_marg_cols    = 0;             ///< carried entries not injected (marginalized out of their station's block)
    long long n_pl_blk_pair_missing = 0;             ///< (i,j) pairs zeroed: harvested at different epochs / no harvest block
    long long n_pl_blk_col_refused  = 0;             ///< block columns dropped by the scalar-row screen (non-finite RHS or non-positive variance)
    long long n_pl_blk_fallback     = 0;             ///< station-epochs whose block factorization failed (per-column rows instead)
    long long n_pl_blk_hist[5]      = {0, 0, 0, 0, 0}; ///< block dimension histogram <10 / 10-24 / 25-49 / 50-74 / ≥75
    long long n_pl_blk_max_dim      = 0;             ///< largest block dimension over the run
    // Telemetry of the in-block ZWD carry (network.carry_zwd_in_block).  A run with
    // the knob armed and n_pl_blk_zwd_cols == 0 is unwired, not clean; a large
    // n_pl_blk_zwd_fallback_diag says most station-epochs degraded, without a signal,
    // to the scalar ZWD row (a coupling row of its own) that the in-block carry replaces.
    long long n_pl_blk_zwd_cols     = 0;             ///< ZWD columns admitted into a block build (station-epochs; a block that then failed to factorize still counts, and n_pl_blk_zwd_fallback_diag says how many of those ended up on the scalar row instead)
    long long n_pl_blk_zwd_fallback_diag = 0;        ///< station-epochs whose ZWD fell back to the scalar ZWD row (no block for the station this epoch, or the block's factorization failed)
    long long n_pl_blk_zwd_missing_cross = 0;        ///< (ambiguity, ZWD) pairs zeroed because the harvest cross term was missing (harvest-stamp mismatch / ZWD stashed without a block); a subset of n_pl_blk_pair_missing
    // Telemetry of the in-block slant-ionosphere carry (network.carry_iono_in_block), with the
    // discipline of the ZWD split above.  An armed run with n_pl_blk_iono_cols == 0 is
    // unwired, not clean.  n_pl_blk_iono_not_folded is not a "degraded to the old row"
    // count: the in-block carry has no diagonal iono row (a diagonal per-LOS iono prior was
    // tried and falsified), so those columns carried nothing that station-epoch.
    long long n_pl_blk_iono_cols    = 0;             ///< per-LOS iono columns admitted into a block build (a block that then failed to factorize still counts; n_pl_blk_iono_not_folded says how many of those did not act)
    long long n_pl_blk_iono_not_folded = 0;          ///< iono columns pushed but not folded (non-SPD block / no block): their carry did not act this station-epoch, and there is no diagonal fallback, on purpose
    long long n_pl_blk_iono_missing_cross = 0;       ///< (iono, other) pairs zeroed because the harvest cross term was missing (harvest-stamp mismatch / entry stashed without a block); a subset of n_pl_blk_pair_missing
    // Telemetry of the in-block receiver-clock carry (network.carry_rx_clock_in_block),
    // with the discipline of the ZWD and iono splits.  An armed run with
    // n_pl_blk_rxclk_cols == 0 is unwired, not clean.  n_pl_blk_rxclk_not_folded is not
    // a "degraded to the old row" count: the in-block carry has no diagonal clock row
    // (a diagonal prior on the most station-common direction of all is the over-count
    // that falsified the diagonal ZWD carry), so those columns carried nothing that
    // station-epoch.
    long long n_pl_blk_rxclk_cols   = 0;             ///< receiver-clock-family columns admitted into a block build (a block that then failed to factorize still counts; n_pl_blk_rxclk_not_folded says how many did not act)
    long long n_pl_blk_rxclk_isb_cols = 0;           ///< …of which are ISB columns.  0 is not an alarm (a GPS-only network, or network.carry_rx_clock_isb off).
    long long n_pl_blk_rxclk_not_folded = 0;         ///< clock-family columns pushed but not folded (non-SPD block): their carry did not act, and there is no diagonal fallback, on purpose
    long long n_pl_blk_rxclk_missing_cross = 0;      ///< (clock-family, other) pairs zeroed because the harvest cross term was missing (harvest-stamp mismatch / entry stashed without a block); a subset of n_pl_blk_pair_missing
    // Telemetry of the in-block receiver code-bias carry (network.carry_rx_code_bias_in_block).
    // An armed run with n_pl_blk_rxcb_cols == 0 is unwired, not clean; the not-folded
    // count is a "carried nothing" count (no diagonal fallback, as for the clock).
    long long n_pl_blk_rxcb_cols = 0;                ///< receiver code-bias columns admitted into a block build
    long long n_pl_blk_rxcb_not_folded = 0;          ///< receiver code-bias columns pushed but not folded (non-SPD block)
    long long n_pl_blk_rxcb_missing_cross = 0;       ///< (receiver code-bias, other) pairs zeroed for a missing harvest cross term
    long long n_rxcb_blk_restored_skip = 0;          ///< carried entries without a harvest-block row (restored from a diagonal-carry snapshot) left out of the block and re-harvested
    // The per-line-of-sight phase nuisance state: every edge counted.
    long long n_pc_birth_rows         = 0;  ///< columns given the birth prior row (no live carry)
    long long n_pc_backstop_rows      = 0;  ///< planned carried columns the builder refused, given a birth row instead
    long long n_pc_block_folds        = 0;  ///< carried columns folded through the whitened block
    long long n_pc_fallback_folds     = 0;  ///< carried columns folded by the per-column fallback (non-SPD block)
    long long n_resume_cpl_seam_present  = 0;  ///< first warm epoch: coupling terms that resolved to a live column
    long long n_resume_cpl_seam_departed = 0;  ///< ...that marginalized (departed or reinit-diverted)
    long long n_cpl_readmit_diverted  = 0;  ///< coupling terms diverted to the departed route by a re-admission window
    // The responses of the carried instances, per site of the
    // declared table (network/assembly/Responses.hpp; the sites whose count source is
    // Increment).  The counts that go with them stand elsewhere: the free-epoch latch per cause,
    // the unique latched keys and the keys with more than one cause in ResponsesCounters
    // (network/assembly/Responses.hpp), the ambiguities the gap prune erased in the epoch the
    // stale-gap drop dropped them in LevelingCarryCounters (prm_pruned_after_drop, network/carry/LevelingCarry.hpp).
    long long prm_resp[kResponseSites]{};  ///< Responses counted per site of the declared table (indexed by @c ResponseSite).
    /// Run total of the latched arcs the inject met (relevel_free_epoch): the leveling vehicle skips them, the
    /// float vehicle folds them at the dropped variance.  0 on an armed, slip-bearing run is a miswire: the drains
    /// latched but the inject never looked.  Counted with or without a carried entry, on unpinned arcs with a row.
    long long n_relevel_free_skips = 0;
    int n_cpl_row_dump = 12;   ///< debug budget of the time update: one-shot assembled coupling-row dump
};

} // namespace GnssProcessor
