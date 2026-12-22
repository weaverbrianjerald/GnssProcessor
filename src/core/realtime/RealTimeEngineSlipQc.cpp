/**
 * @file RealTimeEngineSlipQc.cpp
 * @brief Cycle-slip detection and repair for RealTimeEngine::processEpoch: the main step.
 *
 * detectAndRepairSlips owns the order of the slip tests; resetMandatedSlips_ is the MW mandate path that every
 * real-time run takes.
 *
 * What else it calls has a file each: the TurboEdit joint MW+GF repair with the resolution of the soft loss-of-lock
 * bridge's holds (RealTimeEngineTurboEdit.cpp), the three-carrier test (RealTimeEngineThreeCarrier.cpp), the
 * geometry-free jump and the pair step (RealTimeEngineGfJump.cpp).  The response to a wind-up restart, which the
 * driver calls next, is RealTimeEngineWindUpRestart.cpp.
 */

#include "realtime/RealTimeEngine.hpp"
#include "realtime/TurboEditEpoch.hpp"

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

/**
 * @brief The default ambiguity reset of every mandate that the TurboEdit step did not handle.
 *
 * Default reset path for everything TurboEdit did not handle.  LLI
 * mandates (empty signal pair) reset, because a loss of lock is
 * authoritative; the one exception is a satellite the soft-LLI bridge
 * restored this epoch.  Pair slips on a TurboEdit-handled satellite are
 * skipped to keep its per-signal repair, and a mandate whose own signal
 * the code-domain veto adjudicated clean is skipped to keep the phase
 * ambiguity, which is taken to be unslipped.  The per-mandate-signal test
 * is the same as CycleSlipManager's signalFromAmbiguityKey rule: a
 * mandate from a pair outside the GF solve still resets its
 * unadjudicated signal, and a combined-IF amb_key (suffix "L1C_L2W")
 * never matches the raw-signal clean set, so the IF ambiguity resets,
 * as in post-processing.
 *
 * @param ctx          Epoch context (read).
 * @param slip_results The MW detector's mandates of the epoch.
 * @param epoch_now_s  The epoch's continuous GPS time (s).
 * @param te           What the TurboEdit step decided.
 * @param tc_link      The three-carrier test's results, by satellite (empty with that test off).
 * @param tc_mw_sats   Out: the satellites of that test which an MW mandate resets.
 */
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
                ++three_carrier_.counters.code_outliers;
                ++three_carrier_.counters.code_outlier_by_signal[sr.sig1 + "_" + sr.sig2];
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
 * The order: the tests that run before any reset, the bridge's gap holds, the TurboEdit repair, the default resets,
 * the responses of those tests, then the pair-step test with its own.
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

    // The three-carrier test (card L5T2): its test stage before any reset, so the default resets can read a
    // code outlier; its response after them.  Empty and untouched with estimation.cycle_slip.three_carrier_m off.
    const bool tc_armed = config_.getCycleSlipConfig().three_carrier_m > 0;
    std::map<std::string, ThreeCarrierLinkEpoch> tc_link;
    std::set<std::string> tc_mw_sats;
    if (tc_armed) threeCarrierTest_(ctx, tc_link);
    // The geometry-free jump test (card GFU): its test stage before any reset, its response after the resets.
    // Empty and untouched with estimation.cycle_slip.gf_jump_m off.
    const bool gfu_armed = config_.getCycleSlipConfig().gf_jump_m > 0;
    std::map<std::string, GfJumpUserLinkEpoch> gfu_link;
    if (gfu_armed) gfJumpTest_(ctx, gfu_link);
    // The satellites' other phases, which its response asks (estimation.cycle_slip.gf_jump_witness).
    if (GfJumpWitness::armed(config_.getCycleSlipConfig()))
        gf_jump_.witness.advance(modeled_obs, epoch_now_s, dt, ctx.gap_detected,
                                  config_.getCycleSlipConfig().lli_slip_mask);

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
