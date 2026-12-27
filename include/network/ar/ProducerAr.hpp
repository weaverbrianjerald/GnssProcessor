#pragma once
/**
 * @file ProducerAr.hpp
 * @brief Producer-side network ambiguity-resolution diagnostic (Phase 2, log only)
 *        plus the one-shot full-arrowhead normal-equation export.
 *
 * Runs on the final accepted network solution and only reads it: no new datum pin, no new solve.  Its integers reach a
 * product only through networkFixedCycles (network/ar/FixedCycles.hpp): in the held solve that `fixed_cycles.fold` emit
 * hands the emission, and in the ledger of `trace_lattice`, which the ring fix's veto reads.  Two cooperating pieces:
 *
 *  1. **Producer network AR, Phase 2** (`network.ambiguity_resolution.enable` +
 *     `min_epochs`): reconstructs the per-station float ambiguities, forms an
 *     independent between-station double-difference basis (GPS+Galileo only; the star unless another basis is armed,
 *     below), takes the exact DD covariance from blockConditionalCovariances (uncapped block search) or else from
 *     @ref GnssProcessor::NetworkEstimator::jointConditionalCovariance "NetworkEstimator::jointConditionalCovariance", converts to cycles, and runs
 *     @ref GnssProcessor::ils::ilsFix "ils::ilsFix" (under `decorrelated_partial` its decorrelated or block form) to
 *     log how many integers the network could fix, with the median DD formal-σ and float-fraction gauges.  The DD
 *     ambiguities are datum-invariant, so the fix attempt is independent of the phase-bias datum.
 *     With `network.ambiguity_resolution.trace` also armed it writes every DD of the
 *     basis to `logs/network_producer_ar.csv` (@ref GnssProcessor::kProducerArHeader "kProducerArHeader") with its
 *     identity, float value, formal σ, subset membership and returned integer, so the
 *     search can be graded against simulator truth offline
 *     (`scripts/simnet_producer_ar_grade.py`); a fix count alone is not a grade.  The
 *     run-end readout is the "Network (producer AR, Phase 2 log-only)" clause of
 *     networkProducerArRunEnd (below), fed by the `ctx.counters.netar_*` tallies.
 *     With `network.ambiguity_resolution.suspect_epochs` every DD with a
 *     (station, satellite) corner that the slip layer freed, dropped or flagged in the
 *     last few epochs stays in the basis and the trace but is kept out of the search
 *     (network/ar/ArSuspect.hpp, @ref GnssProcessor::netar::maskedSearchOrder "netar::maskedSearchOrder"); the trace then
 *     carries the DD's suspect cause bits and its re-entry flag, and the release back
 *     into the search is counted (@ref GnssProcessor::netar::reentryOutcome "netar::reentryOutcome").  The basis is the star
 *     unless `tree_basis` (a spanning tree of station baselines per
 *     (constellation, signal)) or `cycle_basis` (a sticky, full-coverage cycle
 *     basis per family of a constellation's signals, network/ar/ArCycleBasis.hpp,
 *     searched one block per station, @ref GnssProcessor::netar::searchBlockKey "netar::searchBlockKey") is armed.  Under
 *     `trace_lattice` or an armed fixed-cycle fold the seam returns the epoch's determined DDs as cycles with
 *     every band-arc's life reading (@ref GnssProcessor::ArEpochFixes "ArEpochFixes"); networkFixedCycles
 *     (network/ar/FixedCycles.hpp) reads them in the SB_SOLPREP bracket, for the ledger of ArLattice.hpp and the fold.
 *  2. **One-shot NEQ export** (`network.neq_export_epoch`): a post-solve, read-only dump
 *     of the assembled arrowhead normal equations (border N_ss raw and reduced, with
 *     RHS; each station's N_sr / N_rr / u_r; shared and local column labels) as
 *     row-major little-endian double `.bin` for offline spectral / weak-direction
 *     attribution.  Fires on one epoch per run; the solution is untouched.
 *
 * Relocated out of Application::runNetwork's SB_NETAR block at decomposition INC-9b
 * (see docs/record/network_decomposition_plan.md, the SOLVE-REGION decomposition).  Owns no
 * state.  The caller keeps the @c networkSubBegin/End(SB_NETAR) brackets.
 */

#include "filter/IlsCore.hpp"            // ils::IlsResult / IlsGateConfig (blockDecorrelatedFix)
#include "network/ar/ArCycleBasis.hpp" // ArEpochFixes (the lattice observatory's input)
#include "network/ar/ArSuspect.hpp"   // ArSuspectReentry (reentryOutcome)
#include "network/solve/Estimator.hpp"   // NetworkEstimator
#include "network/solve/Sbasis.hpp"      // NetworkSbasis::Plan (shared_datum)
#include "network/driver/RunTypes.hpp"    // NetStation / StationAssembly
#include "rinex/MultiRinexSync.hpp"      // MultiRinexSync::SyncedEpoch (bare SyncedEpoch)

#include <Eigen/Core>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace spdlog { class logger; }

namespace GnssProcessor {

class GnssConfig;
struct NetworkRunTraces;    // network/diag/RunTraces.hpp, included in the .cpp only
struct NetworkRunContext;  // network/state/RunContext.hpp, included in the .cpp only

/**
 * @brief Pure helpers of the search: the masked subset, the block search and its key, the pair lanes and the re-entry
 *        count, and the ILS cap permutation with its inverse (unit-tested in tests/network/test_producer_ar_trace.cpp).
 *
 * They are separate from @ref networkProducerAr because the ILS receives a
 * capped, re-ordered copy of the DD basis: @c ils::IlsResult::kept indexes the
 * search vector, not the basis, and a trace that maps those indices back
 * directly would label the wrong satellite with the wrong integer while still
 * looking well-formed.  Both steps are pure functions of their inputs, so the
 * mapping can be tested on a constructed case rather than on a 24 h run.
 */
namespace netar {

/**
 * @brief Indices of the @p cap lowest-formal-σ DDs, i.e. the search subset.
 *
 * Sorts 0..n-1 ascending by @f$Q_{aa}@f$ (the standard partial-AR ordering) and
 * truncates to @p cap.  @p cap <= 0 or >= n returns the identity permutation,
 * unsorted: the uncapped search consumes the basis in its original order.
 *
 * @param Q_cyc  DD covariance in cycles²; only the diagonal is read.
 * @param cap    Search-dimension cap (@c network.ambiguity_resolution.ils_max_dim).
 * @return `search_of`: search row a ↦ its index in the full DD basis.
 */
std::vector<int> lowestSigmaOrder(const Eigen::MatrixXd& Q_cyc, int cap);

/**
 * @brief The search subset under the suspect-corner mask (
 *        network/ar/ArSuspect.hpp).
 *
 * With @p masked empty or all zero this is exactly @ref lowestSigmaOrder, so an unarmed
 * or quiet epoch searches the same subset in the same order.  Otherwise the masked DDs
 * are left out first and the cap applies to the rest: uncapped (or a cap at or above the
 * eligible count) gives the eligible DDs in basis order, a cap below it gives the @p cap
 * lowest-formal-σ eligible DDs.
 *
 * @param Q_cyc   DD covariance in cycles²; only the diagonal is read.
 * @param cap     Search-dimension cap (@c network.ambiguity_resolution.ils_max_dim).
 * @param masked  One flag per basis DD (non-zero = kept out of the search), or empty.
 * @return `search_of`: search row a ↦ its index in the full DD basis.
 */
std::vector<int> maskedSearchOrder(const Eigen::MatrixXd& Q_cyc, int cap,
                                   const std::vector<char>& masked);

/// Per-basis-DD outcome of one epoch's search: the content of the trace's
/// @c in_subset / @c fixed_int / @c kept columns.
struct DdFixLabel {
    bool   in_subset = false;  ///< This DD entered the (possibly capped) ILS search.
    bool   kept      = false;  ///< The ILS returned an integer for it.
    double fixed_int = 0.0;    ///< That integer (cycles).  Meaningless unless @c kept.
};

/**
 * @brief Map an @c ils::IlsResult back onto the full DD basis.
 *
 * @param n_dd       Size of the full DD basis (the trace's row population).
 * @param search_of  Search row ↦ basis index (from @ref maskedSearchOrder).
 * @param kept       @c IlsResult::kept: indices into the search vector.
 * @param afix       @c IlsResult::afix: integers in @p kept order.
 * @return One label per basis DD, indexed 0..n_dd-1.
 *
 * Out-of-range entries in @p search_of / @p kept are dropped, and a @p kept
 * longer than @p afix stops at the length of @p afix, so a mis-sized result
 * loses rows instead of mislabelling them.
 */
std::vector<DdFixLabel> mapFixToBasis(int n_dd,
                                      const std::vector<int>& search_of,
                                      const std::vector<int>& kept,
                                      const Eigen::VectorXd& afix);

/// One basis DD's pair identity for @ref GnssProcessor::netar::pairLaneColumns "pairLaneColumns": two DDs with the same
/// @c key (constellation, sat_j, ref_sat, sta_r, ref_sta) and different
/// wavelengths are the two bands of one pair.
struct DdPairKey {
    std::string key;     ///< Pair identity without the signal.
    double lambda = 0.0; ///< The DD's wavelength (m).
};

/**
 * @brief The decorrelated partial fix run block by block (block_search).
 *
 * Search rows sharing a @p block_of id (one baseline: its L1 and L2 DDs) are fixed
 * together by @ref ils::ilsFixDecorrelatedPartial on their marginal covariance, each
 * with its own bootstrap and ratio test, so one weak baseline no longer refuses the
 * whole network and the search cost is the sum of small blocks instead of one large
 * one.  The merged result: @c kept / @c afix over all blocks (search indices,
 * ascending), @c z_fixed / @c z_total summed, @c ratio the smallest accepted block
 * ratio, @c p_succ the product of the accepted blocks' bootstrap rates (a bound for
 * the epoch), @c full_ratio the smallest block ratio tried.  @c a_cond / @c Q_cond
 * hold each fixed block's conditioned values inside its block and the floats
 * (@p y, @p Q) elsewhere, so a combination inside one block reads its conditioned
 * value.  Pure.
 *
 * @param y        Search floats (cycles).
 * @param Q        Search covariance (cycles²).
 * @param block_of Block id per search row (any integers; rows with equal ids share a block).
 * @param gates    Acceptance gates, as for @ref ils::ilsFixDecorrelatedPartial.
 * @param determined_sigma_cyc As for @ref ils::ilsFixDecorrelatedPartial.
 * @return The merged result.  @c ok is true when at least one row was kept and
 *         @c partial when fewer than all rows were.  When no block fixed anything @c kept,
 *         @c a_cond and @c Q_cond are empty and @c p_succ is 0.  When @p block_of is not one id
 *         per row, or the search is empty, no block is tried: @c kept is empty, @c p_succ is 0 and
 *         @c a_cond / @c Q_cond are @p y and @p Q.
 */
ils::IlsResult blockDecorrelatedFix(const Eigen::VectorXd& y, const Eigen::MatrixXd& Q,
                                    const std::vector<int>& block_of,
                                    const ils::IlsGateConfig& gates,
                                    double determined_sigma_cyc);

/// One basis DD's pair lanes (decorrelated_partial): the values behind the
/// trace's four pair columns, equal on the two rows of a pair.
struct PairLane {
    int    partner        = -1;     ///< Basis index of the other band's DD; -1 = no partner in the search.
    double wl_float_sigma = 0.0;    ///< The pair's wide lane a1 - a2 formal sigma before the fix (cycles).
    bool   have_cond      = false;  ///< The search returned a conditioned solution (something fixed).
    double wl_cond        = 0.0;    ///< The wide lane conditioned on the fixed components (cycles).
    double wl_cond_sigma  = 0.0;    ///< Its sigma (cycles).
    double nl_cond_sigma  = 0.0;    ///< The conditioned narrow lane's sigma (narrow-lane cycles).
};

/**
 * @brief The pair lanes per basis DD (decorrelated_partial).
 *
 * For each basis DD whose pair partner (same @c key, other wavelength) is also in
 * the search: the pair's wide lane a1 - a2 formal sigma before the fix (from
 * @p Q_search), its wide lane conditioned on the fixed decorrelated components
 * (value and sigma, from @p a_cond / @p Q_cond), and the conditioned narrow lane
 * sigma, (f1 a1 - f2 a2) / (f1 - f2) in narrow-lane cycles, where band 1 is the
 * shorter wavelength.  Both DDs of a pair get the same values.  Without a partner the
 * entry stays default (@c partner -1); with @p a_cond empty (nothing fixed) the
 * conditioned values are unset (@c have_cond false).
 *
 * @param keys      One entry per basis DD.
 * @param search_of Search row ↦ basis index (@ref maskedSearchOrder); rows past
 *                  @p n_search are not searched.
 * @param n_search  Search dimension.
 * @param Q_search  Search covariance (cycles²), search order.
 * @param a_cond    @c IlsResult::a_cond (search order), may be empty.
 * @param Q_cond    @c IlsResult::Q_cond (search order), may be empty.
 * @return One entry per basis DD.
 */
std::vector<PairLane> pairLanes(const std::vector<DdPairKey>& keys,
                                const std::vector<int>& search_of, int n_search,
                                const Eigen::MatrixXd& Q_search,
                                const Eigen::VectorXd& a_cond,
                                const Eigen::MatrixXd& Q_cond);

/**
 * @brief The trace's four pair columns from @ref pairLanes.
 * @param lanes One entry per basis DD.
 * @return One string per basis DD: ",wl_float_sigma,wl_cond,wl_cond_sigma,nl_cond_sigma"
 *         (leading comma, six decimals; ",,,," without a partner, the last three fields
 *         empty without a conditioned solution).
 */
std::vector<std::string> pairLaneText(const std::vector<PairLane>& lanes);

/**
 * @brief @ref pairLaneText of @ref GnssProcessor::netar::pairLanes "pairLanes": the trace's four pair columns per basis DD.
 * @param keys      One entry per basis DD.
 * @param search_of Search row ↦ basis index.
 * @param n_search  Search dimension.
 * @param Q_search  Search covariance (cycles²), search order.
 * @param a_cond    @c IlsResult::a_cond (search order), may be empty.
 * @param Q_cond    @c IlsResult::Q_cond (search order), may be empty.
 * @return One string per basis DD.
 */
std::vector<std::string> pairLaneColumns(const std::vector<DdPairKey>& keys,
                                         const std::vector<int>& search_of, int n_search,
                                         const Eigen::MatrixXd& Q_search,
                                         const Eigen::VectorXd& a_cond,
                                         const Eigen::MatrixXd& Q_cond);

/**
 * @brief What the DDs the suspect-corner mask released got at their first search
 *        (the release edge of network/ar/ArSuspect.hpp).
 *
 * Counts the DDs flagged in @p reentry and those of them kept, and over the L1/L2 pairs
 * whose two DDs both re-entered (each pair once): both singles kept, or else the wide lane
 * determined (@c have_cond and @c wl_cond_sigma <= @p det_sigma_cyc), the classes of
 * scripts/simnet_producer_ar_pairs.py.  Pure.
 *
 * @param reentry        One flag per basis DD (@ref ArSuspectSearch::reentry); empty = none.
 * @param labels         @ref mapFixToBasis of this search.
 * @param lanes          @ref pairLanes of this search; empty = no pair counts.
 * @param det_sigma_cyc  The wide-lane determination bar
 *                       (@c network.ambiguity_resolution.decorrelated_determined_sigma_cyc).
 * @return The counts.
 */
ArSuspectReentry reentryOutcome(const std::vector<char>& reentry,
                                const std::vector<DdFixLabel>& labels,
                                const std::vector<PairLane>& lanes, double det_sigma_cyc);

/**
 * @brief The search block of a DD: "cons|sta_r|ref_sta" (one block per baseline under the
 *        block_search), or "cons|sta_r" under the cycle basis (one block per station:
 *        a station's partner and borrowed DDs in every band, so the two bands of a chord
 *        share a block).  The covariance readback and the search use the same key.
 * @param cons        Constellation key ("G").
 * @param sta_r       The DD's station.
 * @param ref_sta     Its reference station.
 * @param per_station True under @c network.ambiguity_resolution.cycle_basis.
 * @return The block key.
 */
std::string searchBlockKey(const std::string& cons, const std::string& sta_r, const std::string& ref_sta,
                           bool per_station);

} // namespace netar

struct NetworkRun;              // network/driver/Run.hpp
struct NetworkEpoch;            // network/driver/Epoch.hpp

/**
 * @brief Run the log-only producer-AR and NEQ-export tail for this epoch.
 *
 * Epoch form (generated by scripts/nom_ep1_cut.py): the run and the epoch
 * replace the explicit parameters; the definition binds each former parameter in its preamble,
 * under its former name.
 *
 * @param run The run (network/driver/Run.hpp). Written through non-const bindings: run.ctx (ctx),
 *            run.traces (traces). Read: run.config (config_), run.log (log), run.engines.est
 *            (est), run.setup.stations (stations), run.log_dir (log_dir_).
 * @param ep The epoch (network/driver/Epoch.hpp), read only. Bindings: ep.se (se), ep.solve.x_s
 *           (x_s), ep.assembly.est_index_of (est_index_of), ep.assembly.asm_res (asm_res),
 *           ep.solve.plan (plan), ep.events.slip.relevel (relevel).
 *
 * The former parameters, by binding:
 *   - @p ctx = run.ctx: [in,out] run context: reads `counters.n_emitted` (the min_epochs and
 *     NEQ-export gates) and `knobs.carry_aware_covariance`, and adds to the `counters.netar_*`
 *     run-end tallies. With `knobs.ar_suspect_epochs` > 0 (the suspect-corner mask,
 *     network/ar/ArSuspect.hpp) it also folds this epoch's free-epoch latch (ep.events.slip.relevel)
 *     and the `entities.arcs` stamps into `carry.ar_suspect` at loop epoch
 *     `counters.n_loop_epochs`, keeps every DD with a suspect corner out of the search, counts
 *     the corners it releases back into the search and what their DDs get there
 *     (`carry.ar_suspect.masking`), and adds to `counters.netar_suspect`. Under
 *     `network.ambiguity_resolution.cycle_basis` it reads each family's memory in its constellation's
 *     row (`entities.constellations`, `ar_basis`: the last search's links, basis and arc lives), each
 *     arc's ledger record and carry (`entities.arcs`), the station table's `amb_flag_ep` and the latch
 *     (the arc life stamps, network/ar/ArcLife.hpp), stores the memory back after the search and adds to
 *     `counters.netar_cycle`. Under `trace_lattice` or an armed fixed-cycle fold it also reads the latch's
 *     `free_cause` (each freed arc's cause bits, for the ledger's attribution). Taken whole for
 *     seam-family uniformity.
 *   - @p config_ = run.config: Reconstructs `nc = config_.getNetworkConfig()` and `netar =
 *     nc.ambiguity_resolution`.
 *   - @p log = run.log: "main_log": the Phase-2 AR summary and NEQ-export info rows.
 *   - @p traces = run.traces: Trace-stream owner; the seam writes @c producer_ar_trace (one
 *     row per DD, @ref GnssProcessor::kProducerArHeader "kProducerArHeader") when @c network.ambiguity_resolution.trace is armed.
 *   - @p se = ep.se: Current synced epoch (week/TOW for the log rows).
 *   - @p est = run.engines.est: Post-solve estimator (const): reconstructStation /
 *     jointConditionalCovariance / blockConditionalCovariances / normals / column labels.
 *   - @p x_s = ep.solve.x_s: Post-fit shared solution vector (non-empty guard and the
 *     per-station reconstruction).
 *   - @p stations = run.setup.stations: This run's network stations (float-amb reconstruction
 *     source).
 *   - @p est_index_of = ep.assembly.est_index_of: Per-station estimator-slot map (< 0 = not in
 *     this epoch).
 *   - @p asm_res = ep.assembly.asm_res: Per-station assembly results (h2local: each pooled ambiguity's
 *     local column, and the local-column labels of the NEQ export).
 *   - @p plan = ep.solve.plan: S-basis plan (shared_datum for the conditional covariance).
 *   - @p log_dir_ = run.log_dir: Output root for the NEQ-export artifacts
 *     (log_dir_/neq_export).
 *
 * @return What networkFixedCycles reads this epoch: the determined DDs as cycles and every band-arc's
 *         life reading, and under an armed fixed-cycle fold also every searched DD's float and every
 *         pooled arc's live column.  Empty (@c searched false) unless the search block ran under
 *         `network.ambiguity_resolution.trace_lattice` or an armed fold.
 */
ArEpochFixes networkProducerAr(NetworkRun& run, const NetworkEpoch& ep);

// ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

struct NetworkRunEndView;

/**
 * @brief Run-end report: the producer ambiguity-resolution search.
 *
 * The producer ambiguity-resolution search (Phase 2, log-only): epochs searched, the
 * ratio and success-rate medians and the fix counts, and a warning when the search never
 * reached the ILS.
 *
 * Gate: returns 0 at once unless `nc.ambiguity_resolution.enable`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
int networkProducerArRunEnd(const NetworkRunEndView& v);

// ---- End of the run-end reports ----

/// @brief Run-scope counters of ProducerAr, a base of NetworkServiceCounters (network/state/RunContext.hpp).
struct ProducerArCounters {

    // --- Run tallies of producer AR, phase 2 (network.ambiguity_resolution).
    // These give the diagnostic a run-end clause; otherwise its only output would be
    // one log line per epoch.  Standing invariant #4 in its ordinary form:
    // `netar_epochs == 0` on an armed run means the search never reached the ILS
    // (min_epochs never cleared, the covariance request threw, or the basis never had
    // two undifferenced columns), which cannot be told apart from a clean quiet run
    // without a denominator.  The distributions are kept as raw per-epoch samples
    // rather than running means because the reported statistic is a median: ratio and
    // p_succ are both heavy-tailed (an accepted ratio can be as high as ratio_upper_bound, 1e4),
    // and a mean of either is dominated by the epochs a grader would discard.  One
    // double per epoch per series is about 120 kB at 24 h.
    long long netar_epochs     = 0;   ///< epochs the ILS search ran (denominator)
    long long netar_fix_epochs = 0;   ///< …of those, epochs the acceptance battery passed (full or partial)
    long long netar_dd_fixed   = 0;   ///< Σ fixed DDs over the run (kept.size() summed)
    long long netar_rows       = 0;   ///< trace rows written: P1 for the trace (0 with the trace armed = dead wiring)
    bool      netar_carry_aware = false; ///< covariance mode the search consumed (docs/record/SPEC_carry_aware_covariance.md §4); part of the reading, not a footnote
    std::vector<double> netar_n_dd;      ///< per-epoch full DD-basis size
    std::vector<double> netar_n_search;  ///< per-epoch searched subset size (== n_dd when uncapped)
    std::vector<double> netar_ratio;     ///< per-epoch accepted-fix ratio
    std::vector<double> netar_p_succ;    ///< per-epoch accepted-fix bootstrap success rate
    std::vector<double> netar_med_sigma; ///< per-epoch median DD formal σ (cycles): the convergence gauge
};

} // namespace GnssProcessor
