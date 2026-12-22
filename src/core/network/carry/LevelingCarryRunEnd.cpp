/**
 * @file LevelingCarryRunEnd.cpp
 * @brief Run-end report of the phase-leveling carry: the retirement census, the local block
 *        line and the wet delay's event response.
 *
 * The leveling carry is injected by the PASS B assembly and harvested by
 * networkHarvestLocalCarries (network/carry/LocalCarryHarvest.cpp).
 *
 * The table that orders the reports is network/runend/RunEnd.cpp.
 */

#include "network/carry/LevelingCarryRunEnd.hpp"

#include "network/state/RunContext.hpp"
#include "config/GnssConfig.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/driver/RunGroups.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/slip/SlipQc.hpp"

#include <cmath>
#include <memory>
#include <spdlog/spdlog.h>

namespace GnssProcessor {

// ---- Run-end reports ----

/**
 * @brief Run-end section: leveling-carry retirement census [B] and [A]; the local block.
 *
 * The leveling-carry retirement census, families [B] (the cliff) and [A] (departures), on every
 * run; then the local-block line and the wet delay's event response, each under its knob. The
 * first part of the census; networkLevelingResponseRunEnd prints families [C] and [D] next.
 *
 * Gate: the census always; the local block `ctx.knobs.pl_local_block`; the wet delay `ctx.knobs.zwd_event_on`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkLevelingRetirementRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;

    // ---- Leveling-carry retirement census ----
    // Always on: counters only, no CSV row, no solve effect.  It lets a fleet-scale
    // carry loss be attributed rather than inferred.
    //
    // Reported as four families and never as one total, because the units are not
    // commensurable.  A frame skip costs one solve of continuity for an arc the same
    // epoch re-stashes; a refloat costs one solve on the next epoch; a departure is
    // permanent; and the inject-side stale skip erases nothing at all, yet it is the
    // mechanism behind the mass re-level.  Summed, they would make a lineage with a
    // churning chain datum look like it retires an order of magnitude more carry than
    // one without, which is a false inference.
    const auto& C = ctx.counters;
    const double pl_gap = config_.networkPhaseLevelingMaxGapS();
    // Armed-state disclosure, the same qualifier family [C] carries.  Families [A]
    // and [B] both live on the phase-leveling carry, and [B] also sits at an inject
    // site that carry_invariant supersedes, so on those postures a 0 means unwired,
    // not clean.
    const bool pl_live    = config_.networkPhaseLeveling();
    const bool cliff_live = pl_live && !config_.networkCarryInvariant();
    log->info("Network (leveling-carry retirement census) [B] THE CLIFF{} — "
              "inject-side stale priors: {} carried prior(s) last seen more than "
              "{:.0f} s before the inject, over {} epoch(s); worst epoch {} at week {} tow "
              "{:.1f} across {} station(s).  The inject erases nothing.  On the "
              "leveling vehicle it skips such a prior: the arc solves free and the "
              "harvest re-stashes it from one epoch of code.  On the float vehicle "
              "the prior folds, at birth strength or weaker where its birth variance is "
              "known (one from before a stop of the network whose held integers are "
              "tested is skipped there too).  The harvest renews the entry, so the "
              "post-harvest prune below cannot see it.  A worst-epoch count near the "
              "carried fleet, on "
              "ONE epoch, spanning MANY stations, is the §1.3 mass re-level; "
              "the same count concentrated on one station index is that "
              "station dropping out, which is a different event entirely.",
              cliff_live ? "" : " ⚠ CHANNEL NOT ARMED on this posture "
                                "(phase_leveling off or carry_invariant on) — a 0 "
                                "here means UNWIRED, not clean",
              C.n_cr_inject_stale, pl_gap, C.n_cr_inject_stale_epochs,
              C.n_cr_inject_stale_max, C.n_cr_inject_stale_max_week,
              C.cr_inject_stale_max_tow, C.n_cr_inject_stale_max_sta);
    log->info("Network (leveling-carry retirement census) [A] DEPARTURES{} "
              "(permanent): {} amb-carry entr(ies) pruned on the {:.0f} s gap "
              "over {} epoch(s); worst {} of a {}-entry carry ({:.1f} %) at week "
              "{} tow {:.1f}.  Siblings on the same predicate: {} ZWD, {} "
              "receiver-PB.  ⚠ The prune runs AFTER the harvest has refreshed "
              "last_seen_s for every arc it stashed, so its candidates are only "
              "arcs NOT observed this epoch — read it as departures, never as "
              "amputation.",
              pl_live ? "" : " ⚠ CHANNEL NOT ARMED (phase_leveling off) — a 0 "
                             "here means UNWIRED, not clean",
              C.n_cr_gap_prune, pl_gap, C.n_cr_gap_prune_epochs,
              C.n_cr_gap_prune_max, C.n_cr_gap_prune_max_fleet,
              C.n_cr_gap_prune_max_fleet > 0
                  ? 100.0 * static_cast<double>(C.n_cr_gap_prune_max)
                          / static_cast<double>(C.n_cr_gap_prune_max_fleet)
                  : 0.0,
              C.n_cr_gap_prune_max_week, C.cr_gap_prune_max_tow,
              C.n_cr_zwd_gap_prune, C.n_cr_rpb_gap_prune);
    // ON-path telemetry of the station-wide, jointly whitened leveling-carry block
    // (network.phase_leveling_local_block, or implied by the float vehicle).  Printed
    // only when armed, so a log with the knob off is byte-identical.  Armed with 0
    // blocks means the inject never built one: a miswire
    // (carry_conditional_coupling off, or the carry never warmed), not a quiet run.  A
    // histogram below the station's carried-column count says the sibling columns were
    // marginalized out (freed, stale, reseed) rather than carried; fallbacks are the
    // station-epochs that got per-column rows instead of the block.
    if (ctx.knobs.pl_local_block)
        log->info("Network (leveling local-block F3){}: {} block(s) whitened, {} row(s) "
                  "emitted, {} column(s) marginalized at inject, {} pair(s) zeroed "
                  "(harvest-stamp mismatch), {} column(s) refused, {} factorization "
                  "fallback(s); block dim histogram <10:{} 10-24:{} 25-49:{} 50-74:{} "
                  "75+:{} (max {}); within-epoch refloat re-whiten {} ok / {} failed.  "
                  "ZWD in block: {} col(s), {} diagonal fallback(s), {} missing cross "
                  "term(s), {} RAIM-pool admission(s) of the ZWD row{}.  "
                  "Iono in block: {} col(s), {} fallback(s) (block non-SPD ⇒ NOT "
                  "folded; this carry has no diagonal iono row by design), {} missing "
                  "cross term(s), {} RAIM-pool admission(s), {} erased by T4, {} "
                  "dropped at gaps; q {:.3e} m² per epoch at L1, gap bound {:.0f} s{}.  "
                  "Rx clock in block: {} col(s) ({} ISB), {} not folded (block non-SPD "
                  "⇒ carried nothing; this carry has no diagonal clock row by design), "
                  "{} missing cross term(s), {} RAIM-pool admission(s), {} refused "
                  "(innovation: a clock JUMP at >{:.1f} sigma, carry erased), {} dropped "
                  "at gaps; bias q {:.3e} m² per epoch, drift q {:.3e} m²/s² per epoch "
                  "from {:.3e}, gap bound {:.0f} s{}",
                  (cliff_live && config_.networkCarryConditionalCoupling())
                      ? "" : " ⚠ CHANNEL NOT ARMED on this posture (phase_leveling "
                             "off, carry_invariant on, or carry_conditional_coupling "
                             "off) — a 0 here means UNWIRED, not clean",
                  C.n_pl_blk_blocks, C.n_pl_blk_rows, C.n_pl_blk_marg_cols,
                  C.n_pl_blk_pair_missing, C.n_pl_blk_col_refused, C.n_pl_blk_fallback,
                  C.n_pl_blk_hist[0], C.n_pl_blk_hist[1], C.n_pl_blk_hist[2],
                  C.n_pl_blk_hist[3], C.n_pl_blk_hist[4], C.n_pl_blk_max_dim,
                  C.n_pl_blk_refloat_rewhiten, C.n_pl_blk_refloat_fail,
                  // ZWD in the block (network.carry_zwd_in_block), printed on the
                  // local-block line because the block carries it.  0 columns under an
                  // armed knob means unwired, not clean; a large fallback count says
                  // the ZWD kept taking the diagonal row the block
                  // replaces (n_pl_blk_fallback above splits those into non-SPD blocks
                  // and station-epochs with no block at all).
                  C.n_pl_blk_zwd_cols, C.n_pl_blk_zwd_fallback_diag,
                  C.n_pl_blk_zwd_missing_cross, C.n_raim_pool_zwd_rows,
                  config_.networkCarryZwdInBlock()
                      ? (C.n_pl_blk_zwd_cols == 0
                             ? "  ⚠ 0 ZWD columns under an ARMED carry_zwd_in_block — "
                               "the channel is UNWIRED (no station-epoch reached the "
                               "block with a live ZWD carry), not quiet."
                             : "")
                      : " (knob OFF — these are structurally 0)",
                  // Iono in the block (network.carry_iono_in_block), on the local-block
                  // line because the block carries it.  0 columns under an armed knob
                  // means unwired, not clean; a large not-folded count
                  // says the station blocks kept failing to factorize, and with no
                  // diagonal iono row the iono carry then contributes nothing there.
                  C.n_pl_blk_iono_cols, C.n_pl_blk_iono_not_folded,
                  C.n_pl_blk_iono_missing_cross, C.n_raim_pool_iono_rows,
                  C.n_iono_blk_erased_t4, C.n_iono_blk_gap_drop,
                  config_.networkCarryIonoInBlockQM2(),
                  config_.networkCarryIonoInBlockMaxGapS(),
                  config_.networkCarryIonoInBlock()
                      ? (C.n_pl_blk_iono_cols == 0
                             ? "  ⚠ ARMED AND INERT: 0 iono columns under an ARMED "
                               "carry_iono_in_block — no station-epoch reached the "
                               "block with a live per-LOS iono carry, which is a "
                               "MISWIRE, not a quiet run."
                             : "")
                      : " (knob OFF — these are structurally 0)",
                  // Receiver clock in the block (network.carry_rx_clock_in_block), on
                  // the local-block line because the block carries it.  0 columns under
                  // an armed knob means unwired, not clean.  `refused` is the clock-jump
                  // census and the only
                  // jump detector the network's receiver clock has: 0 refusals over a
                  // field day means either a well-behaved receiver fleet or a gate set
                  // too loose, and a large count means the carry is rebuilt constantly
                  // (the drift model is not tracking).
                  C.n_pl_blk_rxclk_cols, C.n_pl_blk_rxclk_isb_cols,
                  C.n_pl_blk_rxclk_not_folded, C.n_pl_blk_rxclk_missing_cross,
                  C.n_raim_pool_rxclk_rows, C.n_rxclk_carry_refused,
                  config_.networkCarryRxClockJumpK(), C.n_rxclk_carry_gap_drop,
                  config_.networkCarryRxClockQM2(), config_.networkCarryRxClockRateQ(),
                  config_.networkCarryRxClockRateVar0(),
                  config_.networkCarryRxClockMaxGapS(),
                  config_.networkCarryRxClockInBlock()
                      ? (C.n_pl_blk_rxclk_cols == 0
                             ? "  ⚠ ARMED AND INERT: 0 receiver-clock columns under an "
                               "ARMED carry_rx_clock_in_block — no station-epoch reached "
                               "the block with a live clock carry, which is a MISWIRE, "
                               "not a quiet run."
                             : "")
                      : " (knob OFF — these are structurally 0)");
    // The event response of the wet delay on the float vehicle (both edges, standing invariants 1 and 7).  Printed
    // only when armed, so a run without the in-block wet-delay carry keeps its log.  Each decoupling feed is printed
    // beside the re-couplings of its cause, the supersessions (a re-created entry removed again before its first fold)
    // and the records still open at the run end.  They add up only for erased entries: an entry that
    // network.zwd_event_inflate_m keeps has no re-coupling, and a station's cold drop opens no record.  The first
    // folds after a first sighting are printed apart (a birth, never a re-coupling).  The identities are the ZWD rows
    // of network_events.csv.
    if (ctx.knobs.zwd_event_on) {
        const ZwdEdgeTally open_at_end = zwdEdgePendingByCause(ctx.entities.stations);
        const auto cell = [](const ZwdEdgeTally& t, ZwdEdgeCause c) {
            return t[static_cast<std::size_t>(c)];
        };
        const auto edge = [&](ZwdEdgeCause c) {
            return fmt::format("{} re-coupled, {} superseded, {} open at the end",
                               cell(C.n_zwd_recouple_by, c), cell(C.n_zwd_superseded_by, c),
                               cell(open_at_end, c));
        };
        log->info("Network (ZWD event response, float vehicle): decoupling edges: {} at a slip latch "
                  "[{}]; {} at a RAIM flag on an arc [{}]; {} at a prior-channel flag on the wet "
                  "delay's own row [{}]; {} gap prune(s) [{}].  A latch or a flag erases the carried "
                  "value (no carried prior for one epoch) or, with network.zwd_event_inflate_m above "
                  "0, keeps it with that sigma added; the folds of a value kept so close no edge.  A "
                  "station has at most one open edge, its last.  Re-coupling folds: {} in "
                  "all, of which {} after an absence within the horizon.  First sightings: {} "
                  "first fold(s) [{} superseded, {} open at the end], not re-couplings.",
                  C.n_zwd_event_drop_slip, edge(ZwdEdgeCause::SlipLatch),
                  C.n_zwd_event_drop_raim, edge(ZwdEdgeCause::RaimArc),
                  C.n_zwd_event_drop_prior, edge(ZwdEdgeCause::RaimPrior),
                  C.n_cr_zwd_gap_prune, edge(ZwdEdgeCause::GapPrune),
                  C.n_zwd_recouple, cell(C.n_zwd_recouple_by, ZwdEdgeCause::Return),
                  cell(C.n_zwd_recouple_by, ZwdEdgeCause::FirstSighting),
                  cell(C.n_zwd_superseded_by, ZwdEdgeCause::FirstSighting),
                  cell(open_at_end, ZwdEdgeCause::FirstSighting));
        if (C.n_zwd_event_inflated > 0)
            log->info("Network (ZWD event response, network.zwd_event_inflate_m): {} of those decoupling edges kept "
                      "the carried wet delay with an inflated sigma instead of erasing it.",
                      C.n_zwd_event_inflated);
    }
    return 0;
}

/**
 * @brief Run-end section: leveling-carry retirement census [C], [D] and the response.
 *
 * The leveling-carry retirement census, families [C] (one-solve refloats) and [D] and
 * the response line, on every run, with a note on the float vehicle.
 *
 * Gate: the census always; the float-vehicle note when `ctx.knobs.amb_float_kf`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkLevelingResponseRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    const auto& C = v.ctx.counters;
    const SlipQcChannel& slip_qc = v.run.engines.slip_qc;

    log->info("Network (leveling-carry retirement census) [C] ONE-SOLVE "
              "REFLOATS: {} T4 attribution and {} T3 consensus (quality-selected); "
              "the arcs stay tracked and the next harvest re-stashes them, so each "
              "costs one solve, not a departure.  "
              "⚠ These are a run-constant EITHER/OR, not a split — "
              "network.raim_attribution is {} on this run, so the other channel "
              "is structurally 0 and its zero means \"path not armed\", not "
              "\"path found nothing\".  [D] ONE-SOLVE FRAME SKIPS: {} eq34 "
              "chain-datum re-reference, {} phase-datum family re-reference, {} "
              "datum-slip re-reference.  [RESPONSE] {} A4 withhold free-erase.",
              C.n_cr_raim_attrib, C.n_cr_raim_consensus,
              config_.networkRaimAttribution() ? "ARMED" : "off",
              C.n_cr_eq34_reref, C.n_cr_phase_datum_reref,
              slip_qc.counters.datum_slip_carry_erases, C.n_wh_free_erases);
    if (ctx.knobs.amb_float_kf)
        log->info("Network (leveling-carry retirement census) [C]: on the float vehicle "
                  "the T4 and T3 responses are bounded drops (value kept, variance back to "
                  "birth strength, regression cleared), not erases; the counts above are "
                  "drops (the response table).");
    return 0;
}

// Run-end report of this subsystem: its sections in print order (
// declared in network/carry/LevelingCarryRunEnd.hpp).
int networkLevelingCarryRunEnd(const NetworkRunEndView& v) {
    return networkRunEndSections(v, {
        networkLevelingRetirementRunEnd,
        networkLevelingResponseRunEnd
    });
}

// ---- End of the run-end reports ----

} // namespace GnssProcessor
