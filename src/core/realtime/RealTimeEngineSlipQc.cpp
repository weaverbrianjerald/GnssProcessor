/**
 * @file RealTimeEngineSlipQc.cpp
 * @brief Cycle-slip detection and repair for RealTimeEngine::processEpoch: the main step.
 *
 * detectAndRepairSlips owns the order of the slip tests.  Roughly two thirds of it is reachable only with
 * estimation.cycle_slip.turbo_edit armed (the TurboEdit joint MW+GF repair
 * and the soft-LLI gap bridge); the remainder is the MW mandate path that
 * every real-time run takes.
 *
 * The other tests it calls have a file each: the three-carrier test (RealTimeEngineThreeCarrier.cpp), the
 * geometry-free jump and the pair step (RealTimeEngineGfJump.cpp).  The response to a wind-up restart, which the
 * driver calls next, is RealTimeEngineWindUpRestart.cpp.
 */

#include "realtime/RealTimeEngine.hpp"

#include "common/GnssIdentity.hpp"
#include "common/SignalBand.hpp"
#include "filter/StateKeySchema.hpp"
#include "math/TimeUtils.hpp"
#include "network/slip/ThreeCarrier.hpp"  // the three-carrier test's result
#include "realtime/GfJumpUser.hpp"        // the geometry-free jump test's result
#include "slip/GfJumpWitness.hpp"         // what the other phases say to a geometry-free flag
#include "slip/PairStepDetector.hpp"      // the step test on two phases of one frequency

#include <Eigen/Dense>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

/// Whether a satellite is the BSSD pivot for its constellation.  The
/// pivot's SD ambiguity is fixed at 0, so an in-frame integer shift has no
/// meaning there and a pivot LLI needs a handover instead.
bool RealTimeEngine::isBssdPivot_(const std::string& sat) const {
    if (!config_.enableBetweenSatelliteSd()) return false;
    const auto& pivots = meas_model_->getBssdPivotSatellites();
    auto it = pivots.find(systemName(systemOfSat(sat)));
    return it != pivots.end() && it->second == sat;
}

// TurboEdit MW+GF joint repair (high-rate): pair the MW wide-lane
// integer with the geometry-free phase jump to split a dual-frequency
// slip into per-signal integer repairs (covariance preserved) and to
// catch the MW dN1==dN2 blind spot.  Satellites it handles are skipped
// by the default reset loop; everything else falls back to a
// plain ambiguity reset (the real-time behavior without TurboEdit).
void RealTimeEngine::turboEditStep_(const RtEpochContext& ctx, const std::vector<MwSlipResult>& slip_results,
                                    double epoch_now_s, TurboEditEpoch& out) {
    if (!turbo_edit_resolver_) return;
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    const double dt = ctx.dt;
    const double reset_std = config_.getAmbiguityStd();
    std::set<std::string>& soft_lli_repaired = out.soft_lli_repaired;                      // written
    std::set<std::string>& turbo_handled_sats = out.handled_sats;                          // written
    std::map<std::string, std::set<std::string>>& code_clean_signals = out.code_clean_signals;   // written
    std::set<std::string>& te_pending = out.pending_sats;                                  // written

    // The clean-pair set gates the resolver's GF-only equal-slip
    // split on positive MW evidence rather than on MW silence alone
    // (a WL-locked arc absorbs real slips without emitting a result);
    // the across-gap WL evidence feeds the bridged solve's WL-settle
    // deferral.
    const auto te = turbo_edit_resolver_->resolve(
        slip_results, mw_slip_detector_->getEpochCleanPairs(),
        modeled_obs, dt,
        mw_slip_detector_->getAcrossGapWlEvidence(epoch_now_s));
    te_pending = te.pending_sats;

    // WL-settle deferral: the still-slipped phase of a pending satellite
    // stays out of the filter while the resolver waits, so holds are
    // registered for its recently converged phase signals (idempotent;
    // the held keys feed the KF exclusion and prune protection).
    // Pivots are excluded, as elsewhere; their deferral runs until the
    // resolver's timeout reset.
    if (soft_lli_) {
        for (const auto& psat : te.pending_sats) {
            if (isBssdPivot_(psat)) {
                log->warn("{}TurboEdit WL-settle pending for BSSD "
                          "pivot {} — holds unavailable for a pivot; "
                          "deferral will run to its timeout-reset",
                          epoch_prefix, psat);
                continue;
            }
            soft_lli_->registerHold(psat, {}, *turbo_edit_resolver_,
                                    epoch_now_s, epoch_prefix);
        }
    }

    // Soft-LLI bridge resolution (pre-pass): apply snapshot + dN·λ
    // covariance-restoring repairs to any held ambiguities the bridge
    // resolved this epoch.  This runs before the per-signal repair loop,
    // because x += dN·λ applied to a held satellite's reset value would
    // be wrong.  Both loops below skip the repaired satellites.  No-op
    // unless something is held (estimation.cycle_slip.turbo_edit_bridge_lli).
    if (soft_lli_ && !soft_lli_->empty()) {
        int n_rep = 0, n_res = 0;
        const SoftLliBridge::ResetFn reset_fn =
            [&](const std::string& key, const std::string& /*sat*/,
                const std::string& /*sig*/) {
                state_manager_->resetAmbiguity(key, reset_std);
            };
        soft_lli_->resolveHolds(te, *turbo_edit_resolver_, modeled_obs,
                                *state_manager_, epoch_now_s, epoch_prefix,
                                soft_lli_repaired, n_rep, n_res, reset_fn);
        turbo_handled_sats.insert(soft_lli_repaired.begin(),
                                  soft_lli_repaired.end());
    }

    // Confident per-signal integer repairs (additive, covariance preserved).
    // The BSSD pivot's SD ambiguity is fixed at 0, so an integer shift has
    // no meaning there; the pivot is reset instead, and the KF
    // coherent-disturbance detector or forwardKfPivotHandovers drives the
    // re-referencing.
    for (const auto& r : te.repairs) {
        if (soft_lli_repaired.count(r.satellite)) continue;  // restored above
        const std::string key = StateKeys::makeAmbiguityKey(r.satellite, r.signal);
        const int idx = state_manager_->getAmbiguityIndex(key);
        if (idx < 0) continue;
        if (isBssdPivot_(r.satellite)) {
            state_manager_->resetAmbiguity(key, reset_std);
            log->info("{}TurboEdit repair refused for {} {} (BSSD pivot); reset",
                      epoch_prefix, r.satellite, r.signal);
        } else if (!(r.lambda > 0.0)) {
            state_manager_->resetAmbiguity(key, reset_std);
            log->info("{}TurboEdit repair refused for {} {} (invalid wavelength); reset",
                      epoch_prefix, r.satellite, r.signal);
        } else {
            Eigen::VectorXd x = state_manager_->getStateVector();
            const double prev = x(idx);
            x(idx) += static_cast<double>(r.dN) * r.lambda;
            state_manager_->setStateVector(x);
            state_manager_->noteAmbiguityDiscontinuity(key);
            log->info("{}TurboEdit REPAIR {} {}: dN={:+d} cyc, delta={:+.4f} m, "
                      "x: {:.4f} -> {:.4f} (covariance preserved)",
                      epoch_prefix, r.satellite, r.signal, r.dN,
                      static_cast<double>(r.dN) * r.lambda, prev, x(idx));
        }
        turbo_handled_sats.insert(r.satellite);
    }

    // Satellites the GF jump flagged but could not resolve (iono
    // disturbed / non-integer split): reset their phase ambiguities.
    for (const auto& sat : te.reset_sats) {
        const PppObservation* obs = nullptr;
        for (const auto& o : modeled_obs)
            if (o.satellite == sat) { obs = &o; break; }
        if (!obs) continue;
        for (const auto& [sig, val] : obs->observed) {
            (void)val;
            if (obsTypeOf(sig) != ObsType::Phase) continue;
            if (isIonoFreePairLabel(sig)) continue;
            const std::string key = StateKeys::makeAmbiguityKey(sat, sig);
            if (state_manager_->getAmbiguityIndex(key) < 0) continue;
            state_manager_->resetAmbiguity(key, reset_std);
        }
        turbo_handled_sats.insert(sat);
    }

    // MW-only code-domain events: MW flagged, but the GF phase was
    // positively stable under trusted conditions, so the event is in the
    // code observable (multipath, NLOS, DLL stress) and not in the phase.
    // The adjudicated-clean signals are recorded so that the default loop
    // below skips the mandated phase reset; no state is changed here.  A
    // real slip vetoed in error is a null-line pair that puts at least
    // |4·λ1| ≈ 0.76 m into the phase innovation at this epoch's update;
    // the KF residual-gate reset (and the MW/TurboEdit arc clear that
    // follows it below) catches that case.
    for (const auto& ce : te.code_events) {
        code_clean_signals[ce.satellite].insert(ce.sig1);
        code_clean_signals[ce.satellite].insert(ce.sig2);
        log->info("{}TurboEdit code-domain event {} {}/{}: MW flagged "
                  "(dN_WL={:+d}{}) but GF stable (|TD2|={:.4f} m <= "
                  "{:.4f} m) — phase reset suppressed (KF residual "
                  "gate is the backstop)",
                  epoch_prefix, ce.satellite, ce.sig1, ce.sig2,
                  ce.dN_wl, ce.wl_known ? "" : ", integer unknown",
                  ce.td2_m, ce.zero_gate_m);
    }

    // Gap-bridge moot attributions (across-gap slip already absorbed
    // by the prune-and-reseed on the signal's return) and clean
    // adjudications (dN == 0 partners) share the code-event caller
    // semantic: suppress the mandate, touch nothing.
    for (const auto& [msat, sigs] : te.moot_signals) {
        code_clean_signals[msat].insert(sigs.begin(), sigs.end());
        for (const auto& s : sigs)
            log->info("{}TurboEdit bridged moot adjudication {} {}: "
                      "across-gap slip already absorbed by the fresh "
                      "reseed — phase reset suppressed",
                      epoch_prefix, msat, s);
    }
    for (const auto& [csat, sigs] : te.clean_signals)
        code_clean_signals[csat].insert(sigs.begin(), sigs.end());
}

// Default reset path for everything TurboEdit did not handle.  LLI
// mandates (empty signal pair) reset, because a loss of lock is
// authoritative; the one exception is a satellite the soft-LLI bridge
// restored this epoch.  Pair slips on a TurboEdit-handled satellite are
// skipped to keep its per-signal repair, and a mandate whose own signal
// the code-domain veto adjudicated clean is skipped to keep the phase
// ambiguity, which is taken to be unslipped.  The per-mandate-signal test
// is the same as CycleSlipManager's signalFromAmbiguityKey rule: a
// mandate from a pair outside the GF solve still resets its
// unadjudicated signal, and a combined-IF amb_key (suffix "L1C_L2W")
// never matches the raw-signal clean set, so the IF ambiguity resets,
// as in post-processing.
void RealTimeEngine::resetMandatedSlips_(const RtEpochContext& ctx, const std::vector<MwSlipResult>& slip_results,
                                         double epoch_now_s, const TurboEditEpoch& te,
                                         const std::map<std::string, ThreeCarrierLinkEpoch>& tc_link,
                                         std::set<std::string>& tc_mw_sats) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const double reset_std = config_.getAmbiguityStd();
    const bool tc_armed = config_.getCycleSlipConfig().three_carrier_m > 0;
    const bool tc_waveoff = tc_armed && config_.getCycleSlipConfig().three_carrier_code_outlier;
    const std::set<std::string>& soft_lli_repaired = te.soft_lli_repaired;
    const std::set<std::string>& turbo_handled_sats = te.handled_sats;
    const std::map<std::string, std::set<std::string>>& code_clean_signals = te.code_clean_signals;
    const std::set<std::string>& te_pending = te.pending_sats;

    for (const auto& sr : slip_results) {
        const bool is_lli = sr.sig1.empty() || sr.sig2.empty();
        std::string sat = sr.satellite;
        if (sat.empty()) {
            const auto p = sr.amb_key.find('_');
            sat = (p != std::string::npos) ? sr.amb_key.substr(0, p) : sr.amb_key;
        }
        // Restored by the bridge this epoch (snapshot + dN·λ in the pre-pass):
        // its ambiguities are already correct and are not reset.
        if (soft_lli_repaired.count(sat)) continue;
        if (!is_lli && turbo_handled_sats.count(sat)) continue;
        // WL-settle deferral pending: mandate suppressed (the holds keep
        // the affected phase out of the filter), GF/MW arcs preserved,
        // until the deferral resolves in a later epoch.
        if (!is_lli && te_pending.count(sat)) {
            log->info("{}MW mandate for {} suppressed: TurboEdit WL-settle "
                      "deferral pending (holds active)", epoch_prefix, sat);
            continue;
        }
        if (!is_lli) {
            const auto cit = code_clean_signals.find(sat);
            if (cit != code_clean_signals.end()) {
                const auto p = sr.amb_key.find('_');
                if (p != std::string::npos &&
                    cit->second.count(sr.amb_key.substr(p + 1)))
                    continue;  // mandate's own signal adjudicated clean: keep the phase
            }
        }
        // Three-carrier code outlier (card L5T2), under its own switch (default off): an MW mandate on a three-band
        // satellite whose phase test ran and stayed quiet, with no loss of lock, keeps its phase.
        if (tc_armed && !is_lli) {
            const auto tit = tc_link.find(sat);
            if (tc_waveoff && tit != tc_link.end() && tit->second.tested && !tit->second.d_flag && !tit->second.step_resolved
                && !tit->second.lli12 && !tit->second.lli5) {
                ++tc_counters_.code_outliers;
                ++tc_counters_.code_outlier_by_signal[sr.sig1 + "_" + sr.sig2];
                log->info("{}Three-carrier: MW mandate {} ({}/{}) is a code outlier (phase test quiet, p {:.2e}); "
                          "phase kept", epoch_prefix, sr.amb_key, sr.sig1, sr.sig2, tit->second.p);
                noteConsumerSatEvent_(sat + "|" + sr.sig1, "tc_code_outlier");
                continue;
            }
            if (tit != tc_link.end()) tc_mw_sats.insert(sat);
        }
        state_manager_->resetAmbiguity(sr.amb_key, reset_std);
        // A receiver-declared loss of lock also invalidates the TurboEdit
        // GF arc levels for the satellite: a slip contained in prev_gf would
        // reappear, sign-flipped, in the next epoch's TD2 at the epoch where
        // MW flags the pair with the true integer, and the joint solve would
        // corrupt the just-reseeded ambiguity.  The MW EWMA is kept across
        // an LLI on purpose (observation-domain history; see the detector's
        // LLI branch).
        //
        // Exception, the soft-LLI bridge: for an AR-capable, non-pivot
        // satellite at high rate, a hold is registered across the short LLI
        // gap and the bridge integer-repairs the ambiguities when the gap
        // ends.  That requires the GF arc's pre-gap level, so the arc is not
        // reset here.  The hold records the pre-gap snapshot values and
        // marks the signals held-continuous in the resolver.
        if (is_lli && turbo_edit_resolver_) {
            if (soft_lli_ && !isBssdPivot_(sat) &&
                soft_lli_->qualifies(sat, epoch_now_s)) {
                soft_lli_->registerHold(sat, { sr.amb_key },
                                        *turbo_edit_resolver_, epoch_now_s,
                                        epoch_prefix);
                // The GF arc is kept on purpose (no resetSatellite).
            } else {
                turbo_edit_resolver_->resetSatellite(sat);
            }
        }
    }
}

/**
 * @brief Cycle-slip detection / repair (MW + TurboEdit + soft-LLI bridge), run pre-estimation.
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 1371-1631); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::detectAndRepairSlips(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const GnssTime& current_time = ctx.current_time;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    const double dt = ctx.dt;

    const auto slip_results = mw_slip_detector_->detectLargeMwResets(modeled_obs);
    // Every flagged MW sample in the default log, with its identity: a slip (a reset follows) or, under
    // estimation.cycle_slip.mw_zero_slip_is_outlier, an outlier with no slip.
    for (const auto& e : mw_slip_detector_->drainLaneEvents())
        log->info("{}MW {} {} {}/{}: |dev| {:.3f} m, threshold {:.3f} m, lane {:.3f} m, estimate {}", epoch_prefix,
                  e.slip ? "slip" : "outlier, no slip", e.satellite, e.sig1, e.sig2, std::abs(e.dev_m), e.thresh_m,
                  e.lambda_m, e.estimate_known ? std::to_string(e.estimate) + " cycles" : std::string("unknown"));
    // Under estimation.cycle_slip.lli_taken_signals_only: each satellite whose loss-of-lock bits reset nothing.
    for (const auto& e : mw_slip_detector_->drainPassedOverLockLosses())
        log->info("{}Loss of lock on a signal not taken: {} {}, no reset", epoch_prefix, e.satellite, e.signals);
    // Under estimation.cycle_slip.lli_one_band_reset: each satellite reset without a wide-lane pair, with the sigma its
    // ambiguity had (read here, before any reset).
    const auto sigma_of = [this](const std::string& amb_key) {
        const int idx = state_manager_->getAmbiguityIndex(amb_key);
        return idx < 0 ? std::numeric_limits<double>::quiet_NaN()
                       : std::sqrt(std::max(0.0, state_manager_->getStateVariance(idx)));
    };
    for (const auto& e : mw_slip_detector_->drainOneBandLockLosses(sigma_of))
        log->info("{}{}", epoch_prefix, MwSlipDetector::oneBandLockLossText(e));
    const double epoch_now_s = TimeUtils::continuousGpsSeconds(current_time);

    // The three-carrier test (card L5T2): its test stage before any reset, so the default loop below can read a
    // code outlier; its response after the loop.  Empty and untouched with estimation.cycle_slip.three_carrier_m off.
    const bool tc_armed = config_.getCycleSlipConfig().three_carrier_m > 0;
    std::map<std::string, ThreeCarrierLinkEpoch> tc_link;
    std::set<std::string> tc_mw_sats;
    if (tc_armed) threeCarrierTest_(ctx, tc_link);
    // The geometry-free jump test (card GFU): its test stage before any reset, its response after the loop.  Empty and
    // untouched with estimation.cycle_slip.gf_jump_m off.
    const bool gfu_armed = config_.getCycleSlipConfig().gf_jump_m > 0;
    std::map<std::string, GfJumpUserLinkEpoch> gfu_link;
    if (gfu_armed) gfJumpTest_(ctx, gfu_link);
    // The satellites' other phases, which its response asks (estimation.cycle_slip.gf_jump_witness).
    if (GfJumpWitness::armed(config_.getCycleSlipConfig()))
        gfu_witness_.advance(modeled_obs, epoch_now_s, dt, ctx.gap_detected, config_.getCycleSlipConfig().lli_slip_mask);

    // --- Gap-hold registration (pre-pass) ---
    // A phase signal that dropped out this epoch (no observation, no LLI)
    // and has a recent converged snapshot is held instead of being pruned by
    // the measurement model on its first miss: the held key is protected
    // from pruning and excluded from the KF until the TurboEdit gap bridge
    // adjudicates the outage when the signal returns (as in
    // CycleSlipManager::detectAndRepair).  This must run before resolve() so
    // that the resolver sees the signal as held-continuous from the first
    // missing epoch.  No-op unless estimation.cycle_slip.turbo_edit_bridge_lli.
    if (soft_lli_ && turbo_edit_resolver_ && soft_lli_->enabled())
        soft_lli_->registerGapHolds(modeled_obs, *state_manager_,
                                    [this](const std::string& sat) { return isBssdPivot_(sat); },
                                    *turbo_edit_resolver_,
                                    epoch_now_s, epoch_prefix);

    // The TurboEdit repair, then the plain reset of everything it did not handle.
    TurboEditEpoch te;
    turboEditStep_(ctx, slip_results, epoch_now_s, te);
    resetMandatedSlips_(ctx, slip_results, epoch_now_s, te, tc_link, tc_mw_sats);

    // The three-carrier response (card L5T2).
    if (tc_armed) threeCarrierRespond_(ctx, tc_link, tc_mw_sats);

    // The geometry-free jump response (card GFU), then the pair-step test.  Each counts its resets of a satellite that
    // another test resets at this epoch: one with an MW or LLI mandate; for the pair step also one the geometry-free
    // test resets.
    const bool pair_step_armed = PairStepDetector::armed(config_.getCycleSlipConfig());
    if (gfu_armed || pair_step_armed) {
        std::set<std::string> reset_sats;
        for (const auto& sr : slip_results)
            reset_sats.insert(sr.satellite.empty() ? sr.amb_key.substr(0, sr.amb_key.find('_')) : sr.satellite);
        if (gfu_armed) reset_sats.merge(gfJumpRespond_(ctx, gfu_link, reset_sats));
        if (pair_step_armed) testPairSteps_(ctx, reset_sats);
    }

    // Advance the soft-LLI measured-spacing marker for the high-rate gate.
    if (soft_lli_) soft_lli_->advanceEpoch(epoch_now_s);
}

} // namespace GnssProcessor
