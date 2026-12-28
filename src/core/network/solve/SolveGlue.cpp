/**
 * @file SolveGlue.cpp
 * @brief The network producer's solve for one epoch: the orchestrator
 *        networkSolveGlue, the stages that stay beside it (the pre-gate and post-gate folds, the
 *        clock model's warmth, the primary solve), and the exits (kSolveSkips,
 *        networkSolveSkip).  The stage table and its order constraints are in the header
 *        banner; the other stages live in the files the table names.
 */

#include "network/solve/SolveGlue.hpp"

#include "network/ar/RingFix.hpp"                  // networkRingFixWithheldEpoch
#include "network/ar/RingFixStopTest.hpp"          // stage 11a
#include "network/assembly/BiasAdmission.hpp"      // stage 6 (and the Kaula prior fold of stage 2)
#include "network/solve/ClockDatum.hpp"         // stage 3
#include "network/solve/CodeBiasDatum.hpp"      // stage 2
#include "network/qc/RaimWithinEpoch.hpp"    // stages 13, 14 and the sigma0 tail
#include "network/solve/RankGate.hpp"           // stages 5 and 8
#include "network/solve/SbasisCompletion.hpp"   // stage 7

#include "network/state/RunContext.hpp"
#include "common/GnssIdentity.hpp"   // systemOfSat, letterOfSat, constellationKey, SignalId
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/solve/ChainDatum.hpp"
#include "network/solve/ClockAnchor.hpp"   // guarded temporal clock anchor
#include "network/carry/ClockClone.hpp"    // the one-epoch clock clone
#include "network/carry/Inject.hpp"        // the event harness's planted withhold
#include "network/carry/SharedHistory.hpp" // the shared history
#include "network/solve/DatumGraph.hpp"   // datum graph census: the per-epoch spectral hand-off
#include "network/diag/FrameDiag.hpp"   // networkDatumInfoRatio
#include "network/solve/HandoverStransform.hpp"   // the clock-pivot handover S-transform
#include "network/solve/PhaseDatum.hpp"
#include "network/solve/PivotHandover.hpp"
#include "network/qc/PrefitCensus.hpp"   // networkPrefitSigma0, the census-fed H σ̂₀
#include "network/qc/Raim.hpp"           // RaimPoolAdmissionTally: the within-epoch pool's admission tally
#include "network/qc/Relevel.hpp"
#include "network/qc/RhsAttrib.hpp"   // flight-recorder trip latch and inline dump
#include "network/qc/RobustStats.hpp"
#include "network/assembly/RowClassify.hpp"   // the row tags' readers: the pools' admission rule
#include "network/solve/Sbasis.hpp"
#include "filter/StateKeySchema.hpp"
#include "products/LiveEphemerisStore.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "math/TimeUtils.hpp"

#include <Eigen/Dense>

#include <spdlog/spdlog.h>
#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "network/driver/SetupResult.hpp"
#include "rinex/MultiRinexSync.hpp"
#include "network/carry/DdPriorBuild.hpp"   // the replay's builders

namespace GnssProcessor {

// ---- Solve stages ----
/// The status row of an epoch the solve ends, with the admission and DD-fold columns when available.
static void networkSolveEpochStatusRow(NetworkRun& run, const NetworkEpoch& ep,
                                       const char* disposition, const EpochStatusRow& r) {
    // ---- From the run, the epoch and the solve's values ----
    NetworkRunContext& ctx = run.ctx;
    NetworkRunTraces& traces = run.traces;
    NetworkEstimator& est = run.engines.est;
    const SyncedEpoch& se = ep.se;
    const EpochEvents::Admission& admission_ev = ep.events.admission;
    // ---- End of the bindings ----
    // The measurement-admission census columns are stamped here rather than at each
    // exit: the census is measure-only, and a withheld epoch is the one for which the
    // absolute |z| population is most wanted.  The screen runs before assembly, so the
    // admission events already hold this epoch's numbers; the TOW compare leaves the
    // columns blank on an epoch the screen did not see.
    // The PD-safe DD fold columns are stamped here for the same reason: a degenerate
    // carry block is a plausible cause of a withheld epoch.
    //
    // The fold statistics are read from the kernel; ctx.carry keeps no per-epoch copy
    // (the install seam runs after this one, and only on an accepted epoch).
    // `ddFoldStats()` is per-epoch (NetworkEstimator::beginEpoch
    // resets it), so `blocks == 0` means no fold has run this epoch and the columns
    // stay blank.  A within-epoch RAIM re-solve folds again and overwrites, so the
    // value read is always from the latest fold.
    const bool have_adm =
        std::abs(admission_ev.adm_ep_tow - se.time.tow) < 1e-6;
    const NetworkNormalEquations::DdFoldStats& es_ddfold = est.ddFoldStats();
    const bool have_ddfold = es_ddfold.blocks > 0;
    if (have_adm || have_ddfold) {
        EpochStatusRow rr = r;
        if (have_adm) {
            rr.adm_sta_worst_z = admission_ev.ep_adm_sta_worst_z;
            rr.adm_net_worst_z = admission_ev.ep_adm_net_worst_z;
        }
        if (have_ddfold) {
            rr.ddfold_degen_blocks  = es_ddfold.degen_blocks;
            rr.ddfold_degen_rows    = es_ddfold.degen_rows;
            rr.ddfold_min_pivot_rel = es_ddfold.min_pivot_rel;
        }
        traces.emitEpochStatus(se.time, disposition, rr);
        return;
    }
    traces.emitEpochStatus(se.time, disposition, r);
}

/// The soft priors the gate must see and the datum verdict the next election reads (Doxygen at the declaration).
void networkPreGatePriors(NetworkRun& run, const NetworkEpoch& ep, const SolveDatum& datum,
                          EpochWorkspace& ws) {
    // ---- From the run, the epoch and the solve's values ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkSetupResult& setup = run.setup;
    NetworkEstimator& est = run.engines.est;
    double dt = ep.clock.carry_dt;
    const bool   within_epoch_armed = ctx.knobs.within_epoch_armed;   // network.raim_within_epoch
    auto& sh_model = setup.sh_model;
    auto& sh_model2 = setup.sh_model2;   // dual-layer second shell (null on the single-layer path)
    const bool& datum_changed = datum.datum_changed;
    // ---- End of the bindings ----
    networkInjectShVtecPrior(ctx, ws, config_, est, sh_model.get(),
                             sh_model2.get(), datum_changed,
                             dt, within_epoch_armed);

    // The open pin bridges (eq34 reattach hygiene).  Injected before the gate:
    // for a bridged key this soft row is the
    // datum (the election left the key unpinned on purpose), so it must be in the reduced
    // normals that the gate inspects.  No-op when no bridge is open.
    networkInjectPinBridgePrior(ctx, ws, est, within_epoch_armed, log);
    // Record this epoch's clock-datum verdict for the next election's bridge lifecycle.
    // After a pivot handover the bridge drops at the next hygiene pass with reason=datum.  The
    // drop is on the safe side: a handover moves the constellation's clocks, and the phase biases
    // have gauges of their own (network/solve/HandoverStransform.hpp).  The one-epoch
    // exposure is deliberate and bounded: the election commits to the bridge before
    // buildSharedDatum has chosen this epoch's pivots, and the row is soft, so a value
    // one epoch stale is outweighed by the data everywhere except along the gauge
    // direction that the row owns.
    ctx.carry.last_datum_changed = datum_changed;
}

/// The two-state clock model is past its warm-up (Doxygen at the declaration).
bool networkClockModelWarm(NetworkRun& run) {
    // ---- From the run, the epoch and the solve's values ----
    NetworkRunContext& ctx = run.ctx;
    const int    pl_warmup     = ctx.knobs.pl_warmup;
    const bool   clk_model_on   = ctx.knobs.clk_model_on;
    auto& n_emitted = ctx.counters.n_emitted;
    // ---- End of the bindings ----
    // Two-state clock model warmup gate (mirrors carry_warm): seed/predict only after the
    // cold-start convergence horizon.  Its per-epoch predictions (for the post-solve update
    // + normalized-innovation test) are stashed by networkInjectClockOscPrior.
    return clk_model_on && (static_cast<int>(n_emitted) >= pl_warmup);
}

/// The folds after the gate, in their load-bearing order (Doxygen at the declaration).
void networkPostGatePriors(NetworkRun& run, const NetworkEpoch& ep, const SolveDatum& datum,
                           bool clk_model_warm, EpochWorkspace& ws, EpochEvents& events) {
    // ---- From the run, the epoch and the solve's values ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkRunTraces& traces = run.traces;
    NetworkSetupResult& setup = run.setup;
    NetworkEstimator& est = run.engines.est;
    const SyncedEpoch& se = ep.se;
    const std::vector<std::string>& registered_clock_sats = ep.columns.registered_clock_sats;
    double dt = ep.clock.carry_dt;
    double pl_now_s = ep.clock.pl_now_s;
    const bool   within_epoch_armed = ctx.knobs.within_epoch_armed;   // network.raim_within_epoch
    const bool brdc_rts = setup.brdc_rts;
    const NetworkSbasis::Plan& plan = datum.plan;
    const std::set<char>& changed_consts = datum.changed_consts;
    const bool& datum_changed = datum.datum_changed;
    // ---- End of the bindings ----
    // --- Ephemeris-cutover re-level ---------------------------
    // Re-base the carried clock state by -Delta_eph on a broadcast IODE roll.  This must
    // run before the prior injection and the solve; Relevel.hpp holds the full
    // ordering rationale.
    networkEphCutoverRelevel(ctx, log, traces, se, registered_clock_sats, brdc_rts);

    // --- Clock-pivot handover S-transform
    // Re-express the changed constellation's carried shared means in the incoming clock
    // datum and mark them for fold release, so the prior below folds instead of being
    // skipped for one epoch.  It sits just before the D2 carry prior, which folds the carried
    // clocks.  The coupling rows of PASS B were built before it, on the carry as stashed; under
    // network.handover_stransform_before_rows the transform runs ahead of PASS B instead and this
    // call only keeps its books.  It runs after the ephemeris-cutover re-level so the two re-basings
    // compose in the order the carry experienced them: the cutover changes the a-priori
    // the carry is expressed against, and the handover changes the gauge the carry
    // realizes.  With the knob off it only counts the handover edge and the solve is
    // unchanged; the release set is an epoch event, so it cannot outlive the epoch.
    networkHandoverStransform(ctx, config_, log, traces, se.time, plan, datum_changed,
                              changed_consts, registered_clock_sats, events);

    networkInjectD2CarryPrior(ctx, ws, traces, se.time, est, datum_changed,
                              changed_consts, dt, within_epoch_armed, log, events);

    networkInjectClockOscPrior(ctx, ws, traces, se.time, est, registered_clock_sats,
                               clk_model_warm, datum_changed, changed_consts,
                               pl_now_s, dt, within_epoch_armed);

    networkFoldColdClockAnchor(run, ep, ws);
}

/// The shared solve and the coupling-solve checksum (Doxygen at the declaration).
EpochAction networkPrimarySolve(NetworkRun& run, const NetworkEpoch& ep, const SolveDatum& datum,
                                Eigen::VectorXd& x_s) {
    // ---- From the run, the epoch and the solve's values ----
    NetworkRunContext& ctx = run.ctx;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkEstimator& est = run.engines.est;
    const SyncedEpoch& se = ep.se;
    const bool   carry_cpl_cond = ctx.knobs.carry_cpl_cond; // conditional local carry on the coupling rows; requires fullcov_on, enforced at load
    auto& n_cpl_solve_dump = ctx.counters.n_cpl_solve_dump;
    const NetworkSbasis::Plan& plan = datum.plan;
    // ---- End of the bindings ----
    try {
        // parallel_carry: Eigen stays pinned to one thread here.  foldReducedDdPriors spreads
        // its per-station reduction and the columns of the K×K middle inverse across its own
        // OpenMP threads, and un-pins Eigen itself around its one large product (G M Gᵀ).  So,
        // unlike the two isolated build/install GEMM stages, solve() is not wrapped in a
        // CarryEigenScope: an un-pin here would nest Eigen's threads inside the fold's OpenMP
        // regions.
        x_s = est.solve(plan.shared_datum);
        // Debug: full-precision solve checksum for differencing A/B arms without print
        // precision loss.  Budgeted by n_cpl_solve_dump; log only.
        if (carry_cpl_cond && n_cpl_solve_dump > 0) {
            --n_cpl_solve_dump;
            log->info("Network (coupling-carry debug): solve checksum TOW {:.1f}: sum={:.17e} "
                      "norm={:.17e} n={}", se.time.tow, x_s.sum(), x_s.norm(), x_s.size());
        }
    } catch (const std::exception& ex) {
        log->warn("Network: solve failed at TOW {:.1f} ({}); skipping epoch",
                  se.time.tow, ex.what());
        return EpochAction::SkipEpoch;
    }
    return EpochAction::Proceed;
}

/// The solve of one epoch: the stages in order, the exits through kSolveSkips (Doxygen at the declaration).
NetworkSolveGlueResult networkSolveGlue(NetworkRun& run, const NetworkEpoch& ep, EpochWorkspace& ws,
                                        std::vector<int>& est_index_of, EpochDdBuild& dd_build, EpochEvents& events) {
    // Each exit is also reached by a planted withhold (network.inject), behind the stage that owns it.
    const auto planted = [&](SolveSkip skip) {
        return networkInjectWithhold(run.ctx, run.log, run.traces, ep.se.time,
                                     kSolveSkips[static_cast<std::size_t>(skip)].disposition);
    };
    networkCensusSigma0(run, ep, est_index_of);
    networkCodeBiasDatum(run, ep, ws, events);
    SolveDatum datum;
    if (networkClockDatum(run, ep, datum) == EpochAction::SkipEpoch || planted(SolveSkip::DatumFailed))
        return networkSolveSkip(run, ep, SolveSkip::DatumFailed, SolveSkipFacts{});
    networkPreGatePriors(run, ep, datum, ws);
    networkEstimabilityDump(run, ep, datum);
    networkKaulaMargin(run);
    networkSbasisCompletion(run, ep, datum, ws);
    if (networkRankGate(run, ep, datum, ws) == EpochAction::SkipEpoch || planted(SolveSkip::GateWithheld))
        return networkSolveSkip(run, ep, SolveSkip::GateWithheld, SolveSkipFacts::of(datum));
    const bool clk_model_warm = networkClockModelWarm(run);
    networkPostGatePriors(run, ep, datum, clk_model_warm, ws, events);

    // A clock-pivot handover re-references the whole shared solution; the forced bump
    // steps the discontinuity counters at the next emit.  (The emitter detects a code
    // channel's satellite-set change and a satellite's band change from the emitted epoch
    // itself, see NetworkProductEmitter; this signal, like the pin re-selections and code-bias
    // re-seeds that networkSolPrep marks, is known to the driver alone.)  The emitter datum bump
    // (markDatumChange) and the prev_pivot / last_pivot baseline advance are both
    // deferred to the emit site, because the maps must describe the datum of the last
    // emitted product (the consumer's view).  Advancing them here, before the solve,
    // would make a handover epoch that is then skipped (solve failure, σ̂0 withhold)
    // compare equal on the next epoch: the discontinuity signal would be lost, and the
    // old-datum prev_carry / clock_osc would fold as priors into the new-datum solve.
    // With the baseline frozen across skipped epochs, every skip path re-detects the
    // handover until an epoch emits in the new datum.
    Eigen::VectorXd x_s;
    if (networkPrimarySolve(run, ep, datum, x_s) == EpochAction::SkipEpoch)
        return networkSolveSkip(run, ep, SolveSkip::SolveFailed, SolveSkipFacts::of(datum));
    // The held integers after a stop of the whole network, tested together; every later stage reads the solution with the
    // accepted ones.  Returns at once at any other epoch and with the key off.
    if (networkRingFixStopTest(run, ep, datum, ws, est_index_of, dd_build, x_s) == EpochAction::SkipEpoch
        || planted(SolveSkip::SolveFailed))
        return networkSolveSkip(run, ep, SolveSkip::SolveFailed, SolveSkipFacts::of(datum));

    // Satellites whose carried shared state (clock and coupled phase/code bias) is
    // refloated at the end-of-epoch stash: those flagged by the per-satellite clock
    // monitor (a lone lock-in that the σ̂0 RAIM misses) or by the clock model's innovation test,
    // both in networkClockQc, and, only when clock_monitor_couple_raim is opted in, every satellite
    // the within-epoch or post-fit RAIM flags, so a slip that leaked into the shared clock
    // reinitializes the clock as well as the ambiguity.  Empty with network.clock_monitor and
    // network.clock_model both off, so the stash is then byte-identical.
    // Retro-bump / URA-inflate feed: the union of satellites that any QC
    // tier flags this epoch, independent of clock_monitor_couple_raim.
    // clock_refloat_sats captures the RAIM tiers only under the couple opt-in (it drives
    // the carry refloat, a numeric action), so a separate accumulator lets the
    // retro-bump reach every tier without forcing a carry refloat.  Populated only when
    // a URA feature that consumes it is on; otherwise inert (byte-identical).
    NetworkPostFitHandoff handoff;
    networkClockAnchorGuardEpoch(run, ep, datum, handoff, x_s, ws);
    WithinEpochOutcome we;
    if (networkWithinEpochAdapt(run, ep, datum, x_s, ws, est_index_of, dd_build, handoff, we, events)
            == EpochAction::SkipEpoch || planted(SolveSkip::WeRestoreFailed))
        return networkSolveSkip(run, ep, SolveSkip::WeRestoreFailed,
                                SolveSkipFacts::of(datum, we, est_index_of));
    Sigma0CeilingDecision ceiling;
    if (networkSigma0Ceiling(run, ep, we, ceiling, events) == EpochAction::SkipEpoch
        || planted(SolveSkip::Sigma0Withheld))
        return networkSolveSkip(run, ep, SolveSkip::Sigma0Withheld,
                                SolveSkipFacts::of(datum, we, est_index_of));

    NetworkSolveGlueResult result;
    // --- Result epilogue: hand the crossing locals to the caller. ---
    result.x_s = std::move(x_s);
    result.plan = std::move(datum.plan);
    result.changed_consts = std::move(datum.changed_consts);
    result.datum_changed = datum.datum_changed;
    result.clk_model_warm = clk_model_warm;
    result.handoff = std::move(handoff);
    result.retro_feed = run.ctx.knobs.retro_feed;
    result.n_adapt = we.n_adapt;
    result.sigma0_adapt = we.sigma0_adapt;
    result.perconst_active = ceiling.active;
    result.perconst_publish = std::move(ceiling.publish);
    result.perconst_dec_withhold = std::move(ceiling.dec_withhold);
    result.perconst_stats = std::move(ceiling.stats);
    result.we_t2_opp = we.t2_opp;
    result.we_t2_flag = we.t2_flag;
    result.we_landed = std::move(we.landed);
    return result;
}
// ---- End of the solve stages ----

// ---- The exits: the table, its facts and the one function that ends an epoch for the solve ----

/// The H line of a withheld epoch: a product-level heartbeat (an H line with no E line), so a
/// live tail can tell "withheld" from "producer died".  Before the deferred product
/// writer opens (at the first emit) it is buffered in setup.pending_h_pre_open and flushed at
/// the open, so a leg that opens inside a withhold era still records the era; with no product
/// path, or after an open that failed, there is nothing to flush into.  withheld="*" means the whole
/// epoch.  One statistic per wire: when the census feed is armed every H site carries it;
/// otherwise the caller passes its own (0.0 when unavailable, the H grammar's sentinel).
/// @param run    The run: the product writer or setup.pending_h_pre_open is written.
/// @param ep     The epoch, read: se.
/// @param state  The H state token.
/// @param sigma0 The H line's sigma0 field.
static void networkWithheldHeartbeat(NetworkRun& run, const NetworkEpoch& ep,
                                     NetworkProducerStatus::State state, double sigma0) {
    const GnssConfig& config_ = run.config;
    NetworkRunContext& ctx = run.ctx;
    NetworkSetupResult& setup = run.setup;
    const SyncedEpoch& se = ep.se;
    const auto& nc = config_.getNetworkConfig();
    auto& product_writer = setup.product_writer;
    const bool   emit_epoch_status = ctx.knobs.emit_epoch_status;     // per-epoch H heartbeat in the product file, withheld epochs included
    if (emit_epoch_status) {
        NetworkProducerStatus hst;
        hst.time.week = se.time.week;
        hst.time.tow  = se.time.tow;
        hst.state     = state;
        hst.sigma0    = sigma0;
        hst.withheld  = "*";
        if (product_writer) {
            product_writer->writeEpochStatus(hst);
            if (nc.product_flush_per_epoch) product_writer->flush();
        } else if (setup.contract_pending) {
            setup.pending_h_pre_open.push_back(hst);
        }
    }
}

// The five exits.  DatumFailed, SolveFailed and WeRestoreFailed write no H line and no
// trace row (pinned by tests/network/test_network_solve_skip.cpp).
const std::array<SolveSkipRow, 5> kSolveSkips{{
    //  skip                        disposition          site
    //  datum_changed  T2 sigma0  T2 meters  trace flag  H line  H state                                     tail
    {SolveSkip::DatumFailed,     "datum_failed",      "networkClockDatum",
     false, false, false, -1, false, NetworkProducerStatus::State::Unknown,        nullptr},
    {SolveSkip::GateWithheld,    "gate_withheld",     "networkRankGate",
     true,  false, false,  0, true,  NetworkProducerStatus::State::WithheldGate,   nullptr},
    {SolveSkip::SolveFailed,     "solve_failed",      "networkPrimarySolve",
     true,  false, false, -1, false, NetworkProducerStatus::State::Unknown,        nullptr},
    {SolveSkip::WeRestoreFailed, "we_restore_failed", "networkWithinEpochAdapt",
     true,  true,  false, -1, false, NetworkProducerStatus::State::Unknown,        nullptr},
    {SolveSkip::Sigma0Withheld,  "sigma0_withheld",   "networkSigma0Ceiling",
     true,  true,  true,   1, true,  NetworkProducerStatus::State::WithheldSigma0, networkSigma0WithholdTail},
}};

SolveSkipFacts SolveSkipFacts::of(const SolveDatum& d) {
    SolveSkipFacts f;
    f.plan = &d.plan;
    f.datum_changed = d.datum_changed;
    return f;
}

SolveSkipFacts SolveSkipFacts::of(const SolveDatum& d, const WithinEpochOutcome& we,
                                  const std::vector<int>& est_index_of) {
    SolveSkipFacts f = of(d);
    f.sigma0_adapt = we.sigma0_adapt;
    f.n_adapt = we.n_adapt;
    f.est_index_of = &est_index_of;
    return f;
}

NetworkSolveGlueResult networkSolveSkip(NetworkRun& run, const NetworkEpoch& ep, SolveSkip skip,
                                        const SolveSkipFacts& f) {
    const EpochEvents::Solve& solve_ev = ep.events.solve;
    NetworkRunContext& ctx = run.ctx;
    NetworkRunTraces& traces = run.traces;
    const SyncedEpoch& se = ep.se;
    int n_clock = ep.columns.n_clock;
    int n_pb = ep.columns.n_pb;
    int n_present = ep.columns.n_present;
    int total_pins = ep.assembly.total_pins;
    auto& trace                = traces.trace;
    auto& prev_tow = ctx.counters.prev_tow;
    auto& prev_week = ctx.counters.prev_week;
    auto& n_skipped = ctx.counters.n_skipped;
    const SolveSkipRow& row = kSolveSkips[static_cast<std::size_t>(skip)];
    ++n_skipped;
    // The network trace row: withheld flag 0 for the gate, 1 for the sigma0 ceiling.
    if (row.trace_flag >= 0) {
        if (trace) trace << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow)
                         << ',' << n_present << ',' << n_clock << ',' << n_pb
                         << ',' << f.plan->declared_dimension << ',' << row.trace_flag
                         << ",0,0,0," << total_pins << '\n';
    }
    { EpochStatusRow es;
      if (row.col_t2_sigma0) { es.sigma0 = f.sigma0_adapt; es.n_adapt = f.n_adapt; }
      es.n_present = n_present; es.n_clock_sats = n_clock;
      if (row.col_datum_changed) es.datum_changed = f.datum_changed ? 1 : 0;
      // A withheld epoch is where the tier's first-assess sigma0 and the impulse meter matter
      // most, so the T2 rows carry them onto the disposition row.
      if (row.col_t2_sigma0 && solve_ev.ep_sigma0_first >= 0.0) {
          es.sigma0_first = solve_ev.ep_sigma0_first;
          if (row.col_t2_meters) {
              if (solve_ev.ep_we_refloat_sats >= 0)
                  es.n_we_refloat_sats = solve_ev.ep_we_refloat_sats;
              if (solve_ev.ep_we_clk_move_max >= 0.0) {
                  es.we_clk_move_max_m   = solve_ev.ep_we_clk_move_max;
                  es.we_clk_move_max_sat = solve_ev.ep_we_clk_move_sat;
              }
          }
      }
      networkSolveEpochStatusRow(run, ep, row.disposition, es); }
    // The census sigma0 is computed before the solve (stage 1), so it exists on a gate-withheld
    // epoch; f.sigma0_adapt is 0.0 there, the H grammar's "unavailable".
    if (row.h_line)
        networkWithheldHeartbeat(run, ep, row.h_state,
                                 ctx.knobs.h_sigma0_census ? ctx.carry.ep_h_sigma0_census
                                                           : f.sigma0_adapt);
    if (row.tail) row.tail(run, ep, f);
    networkRingFixWithheldEpoch(run, ep);   // the decision, which would note the links, does not run
    // nor the stash, which would store what the fold has stamped, nor perhaps the anchor's guard
    clockAnchorWithheldEpoch(ctx, traces, se.time, ep.clock.pl_now_s, ep.events.slip.sat_clock_step);
    networkHandoverStransformWithheld(run, ep);   // nor the emission, which would move the handover's baseline
    prev_week = se.time.week; prev_tow = se.time.tow;
    NetworkSolveGlueResult result;
    result.action = EpochAction::SkipEpoch;
    return result;
}

} // namespace GnssProcessor
