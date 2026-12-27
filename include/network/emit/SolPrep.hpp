#pragma once
/**
 * @file SolPrep.hpp
 * @brief Emit-side solution preparation and discontinuity signalling for the PPP-RTK
 *        network producer: the front half of the emit pipeline (the back half, store
 *        push + product write + closed-loop, stays in SB_EMITSTORE).
 *
 * Maps the post-fit shared estimate to a @ref GnssProcessor::NetworkSolutionEpoch "NetworkSolutionEpoch" and prepares it
 * for emission:
 *   - build @c sol via @c est.toSolutionEpoch; stamp per-sat C1 drift (two-state
 *     clock_model), generation time/id, and, in
 *     brdc_rts mode, the per-sat broadcast IODE (clock_iode);
 *   - erase record values the solve did not measure: pinned band-2 companion ISCs
 *     and held extra-band columns;
 *   - RT0-5 clock-runaway quarantine + RTA-10 per-constellation σ̂0 carve-out, and the per-satellite withholds of
 *     the gross line-of-sight screen: a satellite it stood down, and one its declared lines of sight leave with too
 *     few contributing stations (all prune @c sol.sats);
 *   - B1 per-sat URA (+ RTB-7 cold-start quality ramp) and B1b per-(sat,signal)
 *     phase-bias σ;
 *   - datum-bump + PIVOT events, the retro-bump / eph-cutover / CB-excursion / clock-anchor / IF-pin-reselect /
 *     CB-reseed per-sat discontinuity landings (all emit-only, replay-faithful present/pending splits), the
 *     prev_pivot/last_pivot + emitted_anchor emit-baseline advance, the code-bias datum declaration (cbpin=), the
 *     deferred v2 contract-writer open, the M4 combined-correction σ (sigc/sigcc/rho), the L14 satellite
 *     bias-state trace and the phase-bias variance trace;
 *   - last, the per-signal wire fill (network.n3c_wire_per_signal) and the settled flags of the ring fix.
 *
 * Created at decomposition INC-11pre, which moved the SB_SOLPREP block unchanged out
 * of Application::runNetwork (dedent only, no substitution).  Owns no state: every
 * carry / emit-side object is an explicit reference into the caller's
 * NetworkRunContext / NetworkSetupResult.
 *
 * Crossing outputs: the five members of the returned @ref GnssProcessor::NetworkSolPrepResult "NetworkSolPrepResult"
 * (stored as ep.prep) are read by networkEmitStore: @c sol, the withheld-constellation set (H heartbeat), the datum
 * bump (global_bump + serialized_consts, E record) and the landed retro bumps (R record, the clock re-base's forced
 * satellites).  The epoch-status row counts the retro bumps too, and @c sol is read after the emission by the roster
 * audit, the live record and the station verdict's return.
 *
 * Ordering contract: runs on the solution the wire carries (ep.x_emit()) in the SB_SOLPREP bracket, before
 * SB_EMITSTORE, which consumes the returned @ref GnssProcessor::NetworkSolPrepResult "NetworkSolPrepResult".  This
 * epoch's SB_CLOCKUPD runs after the emission, so the @c clock_osc drift published as C1 is the one the previous
 * epoch left.  The seam mutates persistent state (the satellites' pending disc bits and last_if_pin_sel, prev_pivot
 * and last_pivot, emitted_anchor, the RTB-7 ramp state) and the emit-side objects (@c emitter datum/disc bumps; opens
 * @c product_writer at first emit).  The caller
 * keeps the @c networkSubBegin/End(SB_SOLPREP) brackets.
 */

#include "network/driver/SetupResult.hpp"        // NetworkSetupResult
#include "network/solve/Estimator.hpp"       // NetworkEstimator + PerConstSigma0
#include "network/solve/Sbasis.hpp"          // NetworkSbasis::Plan
#include "products/NetworkProductEmitter.hpp"// NetworkSolutionEpoch
#include "rinex/MultiRinexSync.hpp"          // SyncedEpoch

#include <Eigen/Core>

#include <map>
#include <memory>
#include <set>
#include <string>
#include <cstddef>
#include <cstdint>

namespace spdlog { class logger; }

namespace GnssProcessor {

class GnssConfig;
struct NetworkRunContext;   // network/state/RunContext.hpp, included in the .cpp only
struct NetworkRunTraces;    // network/diag/RunTraces.hpp, included in the .cpp only

/**
 * @brief The five SB_SOLPREP locals that SB_EMITSTORE and the heartbeat consume.
 *
 * Returned by value; the driver stores it as @c ep.prep, and each reader binds the members it uses in its own
 * preamble.
 */
struct NetworkSolPrepResult {
    NetworkSolutionEpoch     sol;                   ///< The prepared solution epoch (post prune/URA/σ stamps).
    std::set<char>           epoch_withheld_consts; ///< Constellations withheld by RT0-5 / RTA-10 (H heartbeat).
    bool                     global_bump = false;   ///< A global (non-scoped) datum bump this emit.
    std::set<char>           serialized_consts;     ///< The per-constellation datum-bump set (product write).
    std::set<std::string>    retro_emit_sats;       ///< Per-sat disc bumps that landed this emit: B1 retro plus the
                                                    ///< folded queue marks (eph-cutover / CB-excursion / clock-anchor /
                                                    ///< IF-pin reselect / CB-reseed), serialized as the R record
                                                    ///< (replay) and counted in the epoch-status row.
};

struct SignalRoster;            // network/assembly/SignalRoster.hpp

/// @brief What one @ref networkWireFillModelledSignals pass added.
struct NetworkWireFillCounts {
    long long sats{0};    ///< Satellites that received at least one record.
    long long phase{0};   ///< Phase-bias records added.
    long long code{0};    ///< Code-bias records added.
};

/**
 * @brief Give every satellite with a clock record one bias per modelled signal
 *        (@c network.n3c_wire_per_signal).
 *
 * The signals are the roster's modelled phases (second phases included) and modelled
 * and companion codes on the satellite's constellation, taken over all stations. For a
 * modelled signal the satellite has no record for, the value is that of a record the
 * satellite does have on the same band digit and in the same channel family
 * (@c NetworkSbasis::channelFamilyOf, "X against the rest"); the lexically first such
 * record when several qualify. The whole phase-bias record is copied (value, integer
 * flags, sigma), a code bias copies the value. A signal with no such source stays
 * absent, so the wire never asserts a value across families or bands. Records are
 * added after every source has been read, so a filled record is never itself a source.
 *
 * @param sol    The solution epoch to complete (modified).
 * @param roster The signal roster of this epoch.
 * @return Counts of what was added.
 */
NetworkWireFillCounts networkWireFillModelledSignals(NetworkSolutionEpoch& sol,
                                                     const SignalRoster& roster);

struct NetworkRun;              // network/driver/Run.hpp
struct NetworkEpoch;            // network/driver/Epoch.hpp
struct EpochEvents;             // network/driver/Epoch.hpp

/**
 * @brief Prepare + stamp this epoch's emitted solution and land the emit-only
 *        discontinuity signals.  See the file banner for the full step list and the
 *        ordering contract.
 *
 * Epoch form; the explicit form and its forwarding adapter
 * retired (the unit tests call this form through
 * tests/support/NetworkTestRun.hpp).
 *
 * @param run The run (network/driver/Run.hpp). Written through non-const bindings: run.ctx (ctx),
 *            run.traces (traces), run.setup (setup). Read: run.config (config_), run.log
 *            (log), run.engines.est (est).
 * @param ep The epoch (network/driver/Epoch.hpp), read only. Bindings: ep.se (se), ep.x_emit()
 *           (x_s), ep.solve.plan (plan), ep.clock.pl_now_s (pl_now_s), ep.solve.datum_changed (datum_changed), and
 *           of ep.solve, under their own names, changed_consts, sigma0_adapt, perconst_active, perconst_publish,
 *           perconst_dec_withhold and perconst_stats; ep.events (events_ro) and of it code_datum (code_datum_ev),
 *           gross (gross_ev), handover (handover_ev) and phase_datum.this_epoch_anchor
 *           (this_epoch_anchor).
 *
 * The former parameters, by binding:
 *   - @p ctx = run.ctx: [in/out] carry (disc-pending sets, pivots, anchors, URA/ramp state) + counters (iod, generation_id, n_emitted, runaway/perconst tallies) + knobs.  Passed whole so that a missing `&` cannot drop a carry/emit mutation; the body opens with an alias preamble copied from the former run-TU alias block.
 *   - @p config_ = run.config: the switches of the phase-bias sigma, the combined sigma and the wire fill, and nc = getNetworkConfig().
 *   - @p log = run.log: "main_log": generation-id / runaway / withhold / contract / anchor-handover lines.
 *   - @p traces = run.traces: events_trace + the emitEvent forwarder, and the two satellite bias traces.
 *   - @p setup = run.setup: [in/out] emitter, product_writer, pending_contract, contract_pending, pending_h_pre_open; read: prod_path, brdc_rts, prior_product_run_count.
 *   - @p se = ep.se: Current synced epoch (content time / week / TOW).
 *   - @p est = run.engines.est: toSolutionEpoch / sharedCovariance / *Column / zeroPhaseGaugeColumns (all const).
 *   - @p x_s = ep.x_emit(): Post-fit shared solution vector.
 *   - @p plan = ep.solve.plan: Shared datum (pins) + per-constellation clock pivots.
 *   - @p pl_now_s = ep.clock.pl_now_s: Continuous-GPS seconds of this epoch (per-sat C1 Δt, ramp / contract timing).
 *   - @p datum_changed = ep.solve.datum_changed: Whether a pivot handover re-referenced the datum.
 *   - @p changed_consts = ep.solve.changed_consts: Constellations whose pivot changed (scoped bump).
 *   - @p sigma0_adapt = ep.solve.sigma0_adapt: This epoch's final within-epoch σ̂0 (0 = did not run).
 *   - @p perconst_active = ep.solve.perconst_active: A publishable per-constellation subset exists.
 *   - @p perconst_publish = ep.solve.perconst_publish: Constellations to keep in the emission.
 *   - @p perconst_dec_withhold = ep.solve.perconst_dec_withhold: Constellations the σ̂0 decision withheld.
 *   - @p perconst_stats = ep.solve.perconst_stats: Per-constellation σ̂0 stats (events / log).
 *
 * @return the five crossing locals (see @ref GnssProcessor::NetworkSolPrepResult "NetworkSolPrepResult").
 *
 * @param events The epoch's events; written: qc (rhs_trip_pending).
 */
NetworkSolPrepResult networkSolPrep(NetworkRun& run, const NetworkEpoch& ep, EpochEvents& events);

/**
 * @brief Pure function: the mark queue's drain split ("mark == land").
 *
 * A satellite queued for a per-satellite discontinuity mark (@c net::Disc::UraRetro) lands
 * only if it is in this epoch's emission after every prune; otherwise it stays queued for its
 * next emission, so the R record describes only marks that reached the product.
 *
 * @param queued  Satellites with a mark queued.
 * @param present Satellites of this epoch's emission (post-prune @c sol.sats).
 * @param land    [out] Queued and present: marked and serialized this epoch.
 * @param pending [out] Queued and absent: kept queued.
 */
void networkRetroDrainSplit(const std::set<std::string>& queued, const std::set<std::string>& present,
                            std::set<std::string>& land, std::set<std::string>& pending);

// ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

struct NetworkRunEndView;

/**
 * @brief Run-end report: solution prep: the clock-runaway quarantine (RT0-5), the per-constellation
 *        sigma0 carve-out (RTA-10), the per-signal wire fill.
 *
 * The subsystem's one row of kNetworkRunEndReports.  Its sections, defined beside it in SolPrep.cpp, print in this
 * order, each gated on its own knob: networkClockRunawayRunEnd (the clock-runaway quarantine, RT0-5),
 * networkPerConstellationRunEnd (the per-constellation sigma0 carve-out, RTA-10) and networkWireFillRunEnd (the
 * per-signal wire fill, network.n3c_wire_per_signal).
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0, or the last non-zero verdict of its sections.
 */
int networkSolPrepRunEnd(const NetworkRunEndView& v);

// ---- End of the run-end reports ----

/// @brief Run-scope counters of SolPrep, a base of NetworkServiceCounters (network/state/RunContext.hpp).
struct SolPrepCounters {
    // Per-run solution-generation id, minted at the first emit from that epoch's GPS
    // time: deterministic under replay (the id is serialized per epoch), and different after a cold
    // restart, whose first emit is later; a warm resume restores the earlier run's id.  0 = unset.
    uint32_t generation_id = 0;   ///< per-run solution-generation id of the emitted product (0 = unset)
    // The producer run within the generation's history (the S line's run=): restored from a resumed snapshot; at the
    // writer's open 1 without a counted snapshot, else the larger of it and the replaced file's, plus 1.  0 = unset.
    uint32_t run_count = 0;       ///< the producer run of the S line's run= (0 = unset; network.emit_generation_id)
    // Product time (s) of the last written S contract line (the deferred v2 header
    // counts as the first); -1 until the contract writer opens.
    double last_contract_emit_s = -1.0;   ///< product time (s) of the last S contract line written; -1 until the contract writer opens
    long long n_resume_datum_first_reattach = 0; ///< anchor handovers at the first emit after a warm resume
    long long n_resume_datum_first_cb_disc  = 0; ///< CB_DATUM/reseed_disc_landed satellites at that emit
    /// Emit-site outcome of the continued pair changes (emit_clock_disc
    /// only): re-selection discontinuities left undeclared for a continued satellite
    /// (its last emitted pair was the pair the builder continued from, and no re-seed
    /// was marked or pending); declared anyway (the last emitted pair differed, as for
    /// a satellite pruned from an earlier kept epoch's emission, or a re-seed was
    /// marked or pending); and continued satellites outside that epoch's emission,
    /// compared when they next emit (the conservative direction).
    size_t n_if_pin_continued_undeclared = 0,   ///< pair changes left undeclared for a continued satellite (its last emitted pair was the pair the builder continued from, and no re-seed was marked or pending)
           n_if_pin_continued_declared = 0,   ///< pair changes declared anyway (last emitted pair differed, or a re-seed was marked or pending)
           n_if_pin_continued_unemitted = 0;   ///< continued satellites outside that epoch's emission, compared when they next emit
    size_t n_perconst_partial_epochs = 0;     ///< epochs published partially: the σ̂0 carve-out pruned >=1 constellation (RTA-10)
    size_t n_perconst_diffuse_published = 0;  ///< epochs published in full although the global σ̂0 tripped, every constellation being individually clean: the diffuse cross-constellation edge of the per-const approximation (RTA-10)
    long long cb_exc_bumps           = 0;   ///< code-bias discontinuity bumps landed
    NetworkWireFillCounts wire_fill;        ///< Records added under network.n3c_wire_per_signal.
    long long wire_fill_epochs = 0;         ///< Emitted epochs on which the fill ran.
};

} // namespace GnssProcessor
