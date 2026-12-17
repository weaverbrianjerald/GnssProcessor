/**
 * @file RealTimeEngineSlipQc.cpp
 * @brief Cycle-slip detection and repair for RealTimeEngine::processEpoch.
 *
 * The largest single seam.  Roughly two thirds of it is reachable only with
 * estimation.cycle_slip.turbo_edit armed (the TurboEdit joint MW+GF repair
 * and the soft-LLI gap bridge); the remainder is the MW mandate path that
 * every real-time run takes.
 */

#include "realtime/RealTimeEngine.hpp"
#include "common/GnssIdentity.hpp"
#include "filter/StateKeySchema.hpp"
#include "math/TimeUtils.hpp"
#include "common/PppUtils.hpp"
#include "network/slip/ThreeCarrier.hpp"      // the combination, the arc state and the counters (one owner)
#include "network/slip/GfArcJump.hpp"         // gfArcJumpLooCentreScale (the warm form's centre)
#include "network/qc/CrossSectionTest.hpp"    // the small cross-section (the cold form)
#include "math/StudentT.hpp"
#include "realtime/GfJumpUser.hpp"        // the geometry-free jump test's result and counters
#include "slip/GfJumpWitness.hpp"         // what the other phases say to a geometry-free flag
#include "slip/PairStepDetector.hpp"      // the step test on two phases of one frequency
#include "slip/SlipResetWatch.hpp"        // what a slip test's resets met
#include "realtime/WindUpRestartResponse.hpp"   // the ambiguities a wind-up restart re-floats
#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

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
    const double reset_std = config_.getAmbiguityStd();
    const double epoch_now_s = TimeUtils::continuousGpsSeconds(current_time);

    // The three-carrier test (card L5T2): its test stage before any reset, so the default loop below can read a
    // code outlier; its response after the loop.  Empty and untouched with estimation.cycle_slip.three_carrier_m off.
    const bool tc_armed = config_.getCycleSlipConfig().three_carrier_m > 0;
    const bool tc_waveoff = tc_armed && config_.getCycleSlipConfig().three_carrier_code_outlier;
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

    // Whether a satellite is the BSSD pivot for its constellation.  The
    // pivot's SD ambiguity is fixed at 0, so an in-frame integer shift has no
    // meaning there and a pivot LLI needs a handover instead.  Defined here so
    // that both the TurboEdit block and the default LLI loop can use it.
    auto isBssdPivot = [&](const std::string& sat) -> bool {
        if (!config_.enableBetweenSatelliteSd()) return false;
        const auto& pivots = meas_model_->getBssdPivotSatellites();
        auto it = pivots.find(systemName(systemOfSat(sat)));
        return it != pivots.end() && it->second == sat;
    };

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
                                    isBssdPivot, *turbo_edit_resolver_,
                                    epoch_now_s, epoch_prefix);

    // Satellites whose soft-LLI-held ambiguities the bridge integer-repaired
    // this epoch (snapshot + dN·λ in the pre-pass below).  Both the TurboEdit
    // repair loop and the default reset loop skip them.
    std::set<std::string> soft_lli_repaired;

    // TurboEdit MW+GF joint repair (high-rate): pair the MW wide-lane
    // integer with the geometry-free phase jump to split a dual-frequency
    // slip into per-signal integer repairs (covariance preserved) and to
    // catch the MW dN1==dN2 blind spot.  Satellites it handles are skipped
    // by the default reset loop below; everything else falls back to a
    // plain ambiguity reset (the real-time behavior without TurboEdit).
    std::set<std::string> turbo_handled_sats;
    // MW-only code-domain events (GF positively stable): per-satellite phase
    // signals the resolver adjudicated clean.  The default reset loop below
    // skips a non-LLI MW mandate when the mandate's own signal (the amb_key
    // suffix) is adjudicated clean.  The test is per mandate signal, the same
    // rule as the post-processing CycleSlipManager, so a mandate on a pair
    // outside the GF solve (arc in warm-up, per-signal dropout) still resets
    // its unadjudicated signal.
    std::map<std::string, std::set<std::string>> code_clean_signals;
    // Satellites with a WL-settle deferral pending (bridged adjudication
    // waiting on the post-restart MW mean): mandates suppressed, holds
    // kept alive.  Filled inside the turbo block, consumed by the
    // default reset loop below.
    std::set<std::string> te_pending;
    if (turbo_edit_resolver_) {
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
                if (isBssdPivot(psat)) {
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
            if (isBssdPivot(r.satellite)) {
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
            if (soft_lli_ && !isBssdPivot(sat) &&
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

// =====================================================================
// The response of a slip test that flags a satellite: reset its phases (the geometry-free jump and pair-step tests)
// =====================================================================

namespace {

/// Log what the held set shows of a test's last resets: the satellites that left it and those held again.
void logHeldSetEdges(spdlog::logger& log, const std::string& prefix, const char* test,
                     const SlipResetWatch::Census& census) {
    for (const std::string& sat : census.left)
        log.info("{}{}: {} left the held set at the census after the flag of {} (not flagged itself)", prefix, test, sat,
                 census.reset);
    for (const auto& [sat, epochs] : census.back)
        log.info("{}{}: {} held again, {} epoch(s) after its reset", prefix, test, sat, epochs);
}

}  // namespace

const std::set<std::string>& RealTimeEngine::heldSatellites_() const {
    static const std::set<std::string> kNoneHeld;
    return ambiguity_resolver_ ? ambiguity_resolver_->heldSatellites() : kNoneHeld;
}

SlipReset RealTimeEngine::slipResetMeets_(const std::string& sat, const std::set<std::string>& reset_sats) const {
    SlipReset out;
    out.satellite  = sat;
    out.held       = heldSatellites_().count(sat) > 0;
    out.pivot      = state_manager_->getFrozenPivotSatellites().count(sat) > 0;
    out.with_other = reset_sats.count(sat) > 0;
    if (last_ar_ran_)
        for (const auto& h : last_ar_result_.held_pairs) out.reference = out.reference || h.sat_ref == sat;
    return out;
}

SlipReset RealTimeEngine::resetSlippedPhases_(const std::string& sat, const std::array<std::string, 2>& signals,
                                              const std::set<std::string>& reset_sats) {
    SlipReset out = slipResetMeets_(sat, reset_sats);
    for (const std::string& sig : signals) {
        const std::string key = StateKeys::makeAmbiguityKey(sat, sig);
        if (state_manager_->getAmbiguityIndex(key) < 0) continue;
        state_manager_->resetAmbiguity(key, config_.getAmbiguityStd());
        ++out.ambiguities;
    }
    return out;
}

// =====================================================================
// The three-carrier slip test at the user (card L5T2; estimation.cycle_slip.three_carrier_m)
// =====================================================================
//
// The network's test (network/slip/ThreeCarrier.hpp) at one receiver: D = IF(L1,L2) - IF(L1,L5) per GPS satellite
// with phase on bands 1, 2 and 5; the step's centre is the receiver's other three-band satellites' leave-one-out
// median (it takes out the receiver clock's and L5 bias's common part); the scale is the satellite's own variance
// over its last m unflagged values (Student t, m degrees of freedom).  Before that (the cold form) the step is
// tested by the small cross-section (network/qc/CrossSectionTest.hpp): against the mean of the receiver's other
// three-band steps of the epoch, the scale pooled over the last epochs' others with the tested satellite left out,
// Student t at the pool's degrees of freedom; it needs 3 three-band satellites where the median-and-MAD fit of
// the network needs 8, which a receiver of 5 or 6 never reaches.  The pool holds the epoch's candidate steps less
// the flagged ones: a flagged step, a spike's return and the step that resolves a hold are left out of it, and within
// the epoch the cold test runs in rounds, the largest refused step dropped before the rest are tested again, so
// one slip does not refuse its neighbours through their mean.  The user's rule differs from the
// network's in one place: the user has no ionosphere-free L1/L2 detector (no IF-TD), and its MW is blind to the
// classes (1,1), (4,5) and (3,4) that D sees on L1/L2 alone, so a held step resets L1, L2 and L5 (reset, not
// repair), where the network refloats L5 alone.

namespace {

constexpr double kTcUserNaN = std::numeric_limits<double>::quiet_NaN();

char tcUserDigit(const std::string& sig) {
    const auto s = SignalId::fromObsCode(System::GPS, sig);
    return s ? s->digit : '\0';
}

double tcUserFreq(const std::string& sig) {
    const auto s = SignalId::fromObsCode(System::GPS, sig);
    return s ? s->frequencyHz(0) : kTcUserNaN;
}

struct TcUserStep {
    std::string sat;
    ThreeCarrierLinkEpoch out;
    ThreeCarrierArc* arc{nullptr};
    double d_m{kTcUserNaN};
    double med{kTcUserNaN};
    double s_cs{kTcUserNaN};
    bool   adjacent{false};
    bool   candidate{false};   ///< A step to test this epoch (not a spike's return, not resolving a hold).
    bool   warm{false};        ///< Tested in the arc's own variance.
    bool   tested{false};      ///< Tested (warm, or by a formed small cross-section).
    bool   flag{false};        ///< p < kThreeCarrierAlpha.
    double v{kTcUserNaN};      ///< The step about its centre (m).
    double centre{kTcUserNaN}; ///< The centre (the others' median when warm, their mean when cold) (m).
    double scale{kTcUserNaN};  ///< The scale of v (m).
    double nu{kTcUserNaN};     ///< Degrees of freedom of the scale.
    double z{kTcUserNaN};      ///< |v| / scale.
};

}  // namespace

void RealTimeEngine::threeCarrierTest_(RtEpochContext& ctx, std::map<std::string, ThreeCarrierLinkEpoch>& out) {
    const int m = config_.getCycleSlipConfig().three_carrier_m;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    ThreeCarrierCounters& C = tc_counters_;
    ++tc_epoch_idx_;
    if (ctx.gap_detected) {
        for (auto& [sat, arc] : tc_arcs_) { (void)sat; arc.own.clear(); arc.held = false; arc.last_epoch = -1; }
        tc_small_pool_.epochs.clear();
    }

    // (1) D and its step for every three-band GPS satellite (the phases the user models, read raw in cycles).
    std::vector<TcUserStep> S;
    for (const PppObservation& obs : modeled_obs) {
        const auto sid = SatId::parse(obs.satellite);
        if (!sid || sid->sys != System::GPS) continue;
        std::string sig[3];
        for (const auto& [code, val] : obs.observed) {
            (void)val;
            if (obsTypeOf(code) != ObsType::Phase || isIonoFreePairLabel(code)) continue;
            const char dg = tcUserDigit(code);
            const int b = dg == '1' ? 0 : dg == '2' ? 1 : dg == '5' ? 2 : -1;
            if (b >= 0 && sig[b].empty()) sig[b] = code;
        }
        if (sig[0].empty() || sig[1].empty() || sig[2].empty()) continue;
        double ph[3];
        bool ok = true;
        int lli[3] = {0, 0, 0};
        for (int b = 0; b < 3; ++b) {
            const auto it = obs.raw_observed.find(sig[b]);
            const double lam = 299792458.0 / tcUserFreq(sig[b]);
            if (it == obs.raw_observed.end() || !std::isfinite(it->second) || !(lam > 0.0)) { ok = false; break; }
            ph[b] = it->second * lam;
            const auto li = obs.lli_flags.find(sig[b]);
            lli[b] = li == obs.lli_flags.end() ? 0 : li->second;
        }
        if (!ok) continue;
        ++C.arcs_seen;
        TcUserStep st;
        st.sat = obs.satellite;
        for (int b = 0; b < 3; ++b) st.out.sig[b] = sig[b];
        st.out.el = obs.elevation;
        st.out.lli12 = ((lli[0] | lli[1]) & 1) != 0;
        st.out.lli5  = (lli[2] & 1) != 0;
        st.d_m = threeCarrierCombination(ph[0], ph[1], ph[2], tcUserFreq(sig[0]), tcUserFreq(sig[1]), tcUserFreq(sig[2]));
        ThreeCarrierArc& arc = tc_arcs_[obs.satellite];
        st.arc = &arc;
        st.adjacent = arc.last_epoch >= 0 && arc.last_epoch == tc_epoch_idx_ - 1 && arc.sig1 == sig[0]
                   && arc.sig2 == sig[1] && arc.sig5 == sig[2] && !st.out.lli12 && !st.out.lli5;
        if (st.adjacent) {
            st.out.y = st.d_m - arc.d_m;
            ++C.steps;
        } else if (arc.last_epoch >= 0) {
            arc.own.clear();
            arc.skip_next = false;
            ++C.restarts;
        }
        S.push_back(std::move(st));
    }
    std::vector<double> y(S.size(), kTcUserNaN);
    for (std::size_t k = 0; k < S.size(); ++k) y[k] = S[k].out.y;
    for (std::size_t k = 0; k < S.size(); ++k)
        if (std::isfinite(y[k])) gfArcJumpLooCentreScale(y, k, S[k].med, S[k].s_cs);
    // (2) The tests, before any arc state changes.  Warm: the arc's own variance about the others' median.  Cold:
    // the small cross-section in rounds; the pool's epoch holds the candidates' steps, and a flagged step leaves it.
    const long long prev = tc_epoch_idx_ - 1;
    CrossSectionSmallEpoch now;
    for (TcUserStep& st : S) {
        const ThreeCarrierArc& arc = *st.arc;
        st.candidate = std::isfinite(st.out.y) && !arc.skip_next && !(arc.held && arc.held_epoch == prev);
        now.ids.push_back(st.sat);
        now.x.push_back(st.candidate ? st.out.y : kTcUserNaN);
        if (!st.candidate || !std::isfinite(st.med) || arc.own.size() < static_cast<std::size_t>(m)) continue;
        double ss = 0.0;
        for (double x : arc.own) ss += x;
        const double scale = std::sqrt(ss / static_cast<double>(arc.own.size()));
        if (!(scale > 0.0)) continue;
        st.warm = st.tested = true;
        st.centre = st.med;
        st.v = st.out.y - st.med;
        st.scale = scale;
        st.nu = static_cast<double>(m);
        st.z = std::abs(st.v) / scale;
        st.flag = StudentT::twoSidedTail(st.z, st.nu) < kThreeCarrierAlpha;
        if (st.flag) now.x.back() = kTcUserNaN;
    }
    crossSectionSmallPush(tc_small_pool_, std::move(now));
    std::vector<double>& pooled = tc_small_pool_.epochs.back().x;    // indexed as S
    std::vector<std::size_t> cold;
    for (std::size_t k = 0; k < S.size(); ++k)
        if (S[k].candidate && !S[k].warm) cold.push_back(k);
    while (!cold.empty()) {
        std::size_t worst = cold.size();
        for (std::size_t i = 0; i < cold.size(); ++i) {
            TcUserStep& st = S[cold[i]];
            const CrossSectionSmallTest r = crossSectionSmallTest(tc_small_pool_, st.sat, kThreeCarrierAlpha);
            st.tested = r.formed;
            st.flag = false;
            if (!r.formed) continue;
            const double scale = r.scale * std::sqrt(1.0 + 1.0 / static_cast<double>(r.n - 1));
            st.v = r.t * scale;
            st.centre = st.out.y - st.v;
            st.scale = scale;
            st.nu = r.nu;
            st.z = std::abs(r.t);
            st.flag = r.refused;
            if (st.flag && (worst == cold.size() || st.z > S[cold[worst]].z)) worst = i;
        }
        if (worst == cold.size()) break;
        pooled[cold[worst]] = kTcUserNaN;           // the largest refusal leaves the pool; the rest are tested again
        cold.erase(cold.begin() + static_cast<std::ptrdiff_t>(worst));
    }
    // (3) Resolve the previous epoch's holds, test, open holds, settle.
    std::set<std::string> seen;
    for (TcUserStep& st : S) {
        ThreeCarrierArc& arc = *st.arc;
        ThreeCarrierLinkEpoch& o = st.out;
        seen.insert(st.sat);
        const bool spike_return = arc.skip_next;
        arc.skip_next = false;
        if (arc.held && arc.held_epoch == tc_epoch_idx_ - 1) {
            arc.held = false;
            if (st.adjacent && std::isfinite(st.med) && arc.held_scale > 0.0) {
                const double v2 = (st.d_m - arc.held_d_before) - (arc.held_centre + st.med);
                o.p = StudentT::twoSidedTail(std::abs(v2) / arc.held_scale, arc.held_nu);
                if (o.p < kThreeCarrierAlpha) { o.step_resolved = true; ++C.steps_held; }
                else                          { o.spike_resolved = true; ++C.spikes; }
            } else {
                o.unresolved = true;
                ++C.unresolved;
            }
        } else {
            arc.held = false;
            if (st.candidate) {
                (void)spike_return;                     // a spike's return is not a candidate (step 2)
                if (!st.tested) {
                    ++C.untested;
                } else {
                    o.tested = true;
                    o.warm   = st.warm;
                    o.v      = st.v;
                    o.scale  = st.scale;
                    o.p      = StudentT::twoSidedTail(st.z, st.nu);
                    o.d_flag = st.flag;
                    ++C.tests;
                    ++(o.warm ? C.tests_warm : C.tests_cold);
                    if (st.z > C.max_abs_z || C.max_abs_z_id.empty()) {
                        C.max_abs_z = st.z;
                        C.max_abs_z_id = st.sat + "@" + std::to_string(tc_epoch_idx_);
                    }
                    if (!o.d_flag) {
                        arc.own.push_back(st.v * st.v);
                        while (arc.own.size() > static_cast<std::size_t>(m)) arc.own.pop_front();
                    } else {
                        ++C.flags;
                        arc.held          = true;
                        arc.held_epoch    = tc_epoch_idx_;
                        arc.held_d_before = arc.d_m;
                        arc.held_centre   = st.centre;
                        arc.held_scale    = st.scale;
                        arc.held_nu       = st.nu;
                        arc.skip_next     = true;
                    }
                }
            }
        }
        arc.last_epoch = tc_epoch_idx_;
        arc.sig1 = o.sig[0];
        arc.sig2 = o.sig[1];
        arc.sig5 = o.sig[2];
        arc.d_m  = st.d_m;
        out[st.sat] = o;
    }
    // (4) A held satellite with no row this epoch: unresolved.
    for (auto& [sat, arc] : tc_arcs_)
        if (arc.held && arc.held_epoch == tc_epoch_idx_ - 1 && !seen.count(sat)) {
            arc.held = false;
            arc.skip_next = false;
            ThreeCarrierLinkEpoch o;
            o.sig[0] = arc.sig1;
            o.sig[1] = arc.sig2;
            o.sig[2] = arc.sig5;
            o.unresolved = true;
            ++C.unresolved;
            out[sat] = o;
        }
}

void RealTimeEngine::threeCarrierRespond_(RtEpochContext& ctx, const std::map<std::string, ThreeCarrierLinkEpoch>& tc,
                                          const std::set<std::string>& mw_sats) {
    auto log = log_manager_.getLogger("rt_engine");
    const double reset_std = config_.getAmbiguityStd();
    ThreeCarrierCounters& C = tc_counters_;
    auto reset_all = [&](const std::string& sat, const ThreeCarrierLinkEpoch& o, int from) {
        int n = 0;
        for (int b = from; b < 3; ++b) {
            if (o.sig[b].empty()) continue;
            const std::string key = StateKeys::makeAmbiguityKey(sat, o.sig[b]);
            if (state_manager_->getAmbiguityIndex(key) < 0) continue;
            state_manager_->resetAmbiguity(key, reset_std);
            ++n;
        }
        C.bands_freed += n;
        if (n == 0) ++C.responses_no_arc;
        return n;
    };
    for (const auto& [sat, o] : tc) {
        const char* edge = nullptr;
        int from = 0;
        if (o.lli12) {
            // Loss of lock on L1 or L2: the LLI mandate resets the pair; L5 goes with it (equal slips are invisible).
            edge = "tc_lli12";
            ++C.responses[static_cast<std::size_t>(ThreeCarrierPattern::L12Only)];
            from = 2;
        } else if (o.lli5) {
            edge = "tc_lli5";
            ++C.lli5_refloats;
            from = 2;
        } else if (o.d_flag && mw_sats.count(sat)) {
            // D and an MW mandate (confirmed by the phase): the three carriers now.
            edge = "tc_reset";
            ++C.responses[static_cast<std::size_t>(ThreeCarrierPattern::DAndL12)];
        } else if (o.d_flag) {
            edge = "tc_hold";
            ++C.holds;
        } else if (o.step_resolved || o.unresolved) {
            edge = o.step_resolved ? "tc_step" : "tc_unresolved";
            ++C.responses[static_cast<std::size_t>(ThreeCarrierPattern::DOnly)];
        } else if (o.spike_resolved) {
            edge = "tc_spike";
        }
        if (edge == nullptr) continue;
        if (o.d_flag && !o.lli12 && !o.lli5 && !mw_sats.count(sat)) {
            // The hold: the satellite's three phase rows leave this epoch's update; the ambiguities are kept.
            for (int b = 0; b < 3; ++b)
                if (!o.sig[b].empty()) ctx.tc_hold_rows.insert(sat + "_" + o.sig[b]);
        } else if (std::string(edge) != "tc_spike") {
            const int n = reset_all(sat, o, from);
            if (o.d_flag && tc_arcs_.count(sat)) {           // an immediate reset closes a hold opened this epoch
                ThreeCarrierArc& arc = tc_arcs_[sat];
                if (arc.held) { arc.held = false; arc.skip_next = false; ++C.holds_overtaken; }
            }
            (void)n;
        }
        log->info("{}Three-carrier {} {}: {}/{}/{} step {:+.4f} m, centred {:+.4f}, scale {:.4f}, p {:.2e}, {}",
                  ctx.epoch_prefix, edge, sat, o.sig[0], o.sig[1], o.sig[2], o.y, o.v, o.scale, o.p,
                  o.warm ? "warm" : "cold");
        noteConsumerSatEvent_(sat + "|" + o.sig[2], edge);
    }
}

void RealTimeEngine::addThreeCarrierHoldExclusions_(const RtEpochContext& ctx, std::set<std::string>& excluded) {
    if (ctx.tc_hold_rows.empty()) return;
    const std::set<std::string>& pivots = state_manager_->getFrozenPivotSatellites();
    for (const std::string& key : ctx.tc_hold_rows) {
        if (pivots.count(key.substr(0, key.find('_')))) { ++tc_counters_.responses_pivot; continue; }
        excluded.insert(key);
    }
}

void RealTimeEngine::logThreeCarrierSummary(const char* tag) const {
    if (config_.getCycleSlipConfig().three_carrier_m <= 0) return;   // silent unless armed (byte-identical)
    const ThreeCarrierCounters& C = tc_counters_;
    const auto& R = C.responses;
    std::string by_sig;
    for (const auto& [sig, n] : C.code_outlier_by_signal)
        by_sig += (by_sig.empty() ? "" : ", ") + sig + " " + std::to_string(n);
    log_manager_.getLogger("rt_engine")->info(
        "[RT] Three-carrier slip test ({}, m {}, card L5T2): {} three-band satellite-epoch(s), {} step(s), {} "
        "restart(s), {} not tested; {} test(s) ({} own variance, {} cross-section), {} flag(s); holds {}: spikes "
        "{}, steps {}, unresolved {}, overtaken {}; resets: L1+L2+L5 now (D with MW) {}, after a held step or "
        "unresolved {}, L5 after loss of lock on L1/L2 {}, L5 for loss of lock on L5 {}; ambiguities reset {}, none "
        "live {}; held pivot rows kept {}; code outliers (MW mandate, phase kept) {}{}{}; largest |z| {:.1f} at {}",
        tag, config_.getCycleSlipConfig().three_carrier_m, C.arcs_seen, C.steps, C.restarts, C.untested, C.tests,
        C.tests_warm, C.tests_cold, C.flags, C.holds, C.spikes, C.steps_held, C.unresolved, C.holds_overtaken,
        R[static_cast<std::size_t>(ThreeCarrierPattern::DAndL12)],
        R[static_cast<std::size_t>(ThreeCarrierPattern::DOnly)],
        R[static_cast<std::size_t>(ThreeCarrierPattern::L12Only)], C.lli5_refloats, C.bands_freed,
        C.responses_no_arc, C.responses_pivot, C.code_outliers, by_sig.empty() ? "" : ": ", by_sig, C.max_abs_z,
        C.max_abs_z_id.empty() ? std::string("none") : C.max_abs_z_id);
}


// =====================================================================
// The two-carrier geometry-free jump test at the user (card GFU; estimation.cycle_slip.gf_jump_m)
// =====================================================================
//
// The network's hybrid jump test (network/slip/GfArcJump.hpp, "The hybrid form"; card GFI2) at one receiver, on GPS
// L1/L2 (the pair whose integer signatures the network's statistic is built on).  Per satellite: the 30 s
// geometry-free step against the arc's last clean step and the one-epoch Melbourne-Wubbena step, each in the
// satellite's own variance over its last m unflagged values, or in the receiver's small cross-section before that;
// the joint p-value over the integer pairs nearest no slip, a flag where it is below 1e-3 and a slip explains the step
// better than no slip.  The ionosphere-free term of the network's test is absent: the user has no ionosphere-free
// time-difference detector.  The response resets the satellite's L1 and L2 ambiguities (reset, not repair: the
// geometry-free change cannot say which carrier slipped); the held set's edges around each flag are counted with
// identity (standing invariant 7).  With estimation.cycle_slip.gf_jump_witness the response first asks the satellite's
// other phases (slip/GfJumpWitness.hpp): where they show that nothing broke, neither in the flagged step nor in the one
// the test compares it with, the reset is withheld, and the next epoch looks again.  The test itself does not know of it:
// its flags, arcs and scales stay the same.

namespace {

constexpr double kGfuNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kGfuC   = 299792458.0;
constexpr double kGfuF1  = 1575.42e6;   ///< GPS L1 (the network statistic's integer signatures are GPS L1/L2)
constexpr double kGfuF2  = 1227.60e6;   ///< GPS L2

/// The code of the band of phase signal @p ph: the same tracking attribute first, else the band's first code.
std::string gfuCodeOf(const PppObservation& obs, const std::string& ph) {
    const std::string same = "C" + ph.substr(1);
    if (obs.raw_observed.count(same)) return same;
    for (const auto& [code, val] : obs.raw_observed) {
        (void)val;
        if (code.size() >= 3 && obsTypeOf(code) == ObsType::Code && !isIonoFreePairLabel(code) && code[1] == ph[1])
            return code;
    }
    return std::string();
}

/// The L1 and L2 phase signals the user models for a GPS satellite (the first of each band) and their codes.
bool gfuSignals(const PppObservation& obs, std::string& l1, std::string& l2, std::string& c1, std::string& c2) {
    const auto sid = SatId::parse(obs.satellite);
    if (!sid || sid->sys != System::GPS) return false;
    for (const auto& [code, val] : obs.observed) {
        (void)val;
        if (code.size() < 3 || obsTypeOf(code) != ObsType::Phase || isIonoFreePairLabel(code)) continue;
        if (code[1] == '1' && l1.empty()) l1 = code;
        if (code[1] == '2' && l2.empty()) l2 = code;
    }
    if (l1.empty() || l2.empty()) return false;
    c1 = gfuCodeOf(obs, l1);
    c2 = gfuCodeOf(obs, l2);
    return true;
}

/// A raw observable's value; NaN when the signal is absent or empty.
double gfuRaw(const PppObservation& obs, const std::string& code) {
    if (code.empty()) return kGfuNaN;
    const auto it = obs.raw_observed.find(code);
    return it == obs.raw_observed.end() ? kGfuNaN : it->second;
}

/// The user's stochastic-model variance (m^2, elevation-amplified, from PppModel) of @p code; for a code signal the
/// user does not model, the variance of the first modelled code of the same band.  NaN when there is none.
double gfuVar(const PppObservation& obs, const std::string& code) {
    if (code.empty()) return kGfuNaN;
    if (const auto it = obs.variances.find(code); it != obs.variances.end() && it->second > 0.0) return it->second;
    if (obsTypeOf(code) != ObsType::Code) return kGfuNaN;
    for (const auto& [c, v] : obs.variances)
        if (c.size() >= 3 && obsTypeOf(c) == ObsType::Code && !isIonoFreePairLabel(c) && c[1] == code[1] && v > 0.0)
            return v;
    return kGfuNaN;
}

/// The unit of the Melbourne-Wubbena term: the standard deviation of one MW value under the user's stochastic model at
/// the satellite's elevation, propagated from the four signals' variances.  The MW terms of satellites at different
/// elevations (and of one arc across its elevations) are compared in this unit, as the GF terms are in the slant
/// factor.  NaN (the term is left out) when a variance is missing.
double gfuMwUnit(const PppObservation& obs, const std::string& l1, const std::string& l2, const std::string& c1,
                 const std::string& c2) {
    const double a1 = kGfuF1 / (kGfuF1 - kGfuF2), a2 = kGfuF2 / (kGfuF1 - kGfuF2);
    const double b1 = kGfuF1 / (kGfuF1 + kGfuF2), b2 = kGfuF2 / (kGfuF1 + kGfuF2);
    const double v = a1 * a1 * gfuVar(obs, l1) + a2 * a2 * gfuVar(obs, l2) + b1 * b1 * gfuVar(obs, c1)
                   + b2 * b2 * gfuVar(obs, c2);
    return std::isfinite(v) && v > 0.0 ? std::sqrt(v) : kGfuNaN;
}

/// Loss of lock (bit 0) on a signal.
bool gfuLli(const PppObservation& obs, const std::string& sig) {
    const auto it = obs.lli_flags.find(sig);
    return it != obs.lli_flags.end() && (it->second & 1) != 0;
}

/// One tested satellite of the epoch.
struct GfuStep {
    std::string         sat;
    GfArcJumpArc*       arc{nullptr};
    GfArcJumpVerdict    v;
    GfJumpUserLinkEpoch o;
    double unit[kGfJumpUserTerms]{1.0, 1.0};          ///< The slant factor M for the GF term; the model's MW sigma for MW.
    double val[kGfJumpUserTerms]{kGfuNaN, kGfuNaN};   ///< The terms over their unit (the pools' and histories' values).
    double s_own[kGfJumpUserTerms]{kGfuNaN, kGfuNaN}; ///< The own scale (m); NaN before m values.
    /// The floor on each own scale (m): none for GF (NaN), the model's sigma of one MW value for MW (the own scale
    /// in the model unit at least 1).  The user's phase sigma is a weight chosen to be safe, not the receiver's
    /// noise, so a GF floor taken from it would sit above the real noise of r and blind the test.
    double floor[kGfJumpUserTerms]{kGfuNaN, kGfuNaN};
    bool   floored[kGfJumpUserTerms]{false, false};  ///< The own scale was raised to its floor.
    bool   cold{false};                               ///< A present term has no own scale yet.
};

}  // namespace

void RealTimeEngine::gfJumpTest_(RtEpochContext& ctx, std::map<std::string, GfJumpUserLinkEpoch>& out) {
    const int m = config_.getCycleSlipConfig().gf_jump_m;
    GfJumpUserCounters& C = gfu_counters_;
    ++gfu_epoch_idx_;
    if (ctx.gap_detected) {
        gfu_arcs_.clear();
        for (CrossSectionSmallPool& pool : gfu_pool_) pool.epochs.clear();
    }
    GfArcJumpParams prm;
    prm.armed    = true;
    prm.hybrid_m = m;
    const double t_s  = TimeUtils::continuousGpsSeconds(ctx.current_time);
    const double lam1 = kGfuC / kGfuF1, lam2 = kGfuC / kGfuF2;

    // (1) Each satellite's GF and MW, the arc's step against its last clean step, the terms and their own scales.
    std::vector<GfuStep> S;
    for (const PppObservation& obs : ctx.modeled_obs) {
        std::string l1, l2, c1, c2;
        if (!gfuSignals(obs, l1, l2, c1, c2)) continue;
        const double L1 = gfuRaw(obs, l1), L2 = gfuRaw(obs, l2);
        if (!std::isfinite(L1) || !std::isfinite(L2)) continue;
        ++C.sats_seen;
        GfJumpUserLinkEpoch o;
        o.sig1 = l1;
        o.sig2 = l2;
        o.el   = obs.elevation;
        o.lli  = gfuLli(obs, l1) || gfuLli(obs, l2);
        if (o.lli) {                                   // the LLI mandate answers; the arc opens again next epoch
            if (gfu_arcs_.erase(obs.satellite)) ++C.lli_restarts;
            out[obs.satellite] = o;
            continue;
        }
        const double p1 = L1 * lam1, p2 = L2 * lam2;
        const double P1 = gfuRaw(obs, c1), P2 = gfuRaw(obs, c2);
        const double mw = std::isfinite(P1) && std::isfinite(P2)
                        ? (kGfuF1 * p1 - kGfuF2 * p2) / (kGfuF1 - kGfuF2) - (kGfuF1 * P1 + kGfuF2 * P2) / (kGfuF1 + kGfuF2)
                        : kGfuNaN;
        GfuStep st;
        st.sat = obs.satellite;
        st.arc = &gfu_arcs_[obs.satellite];
        st.v   = gfArcJumpAdvance(*st.arc, gfu_epoch_idx_, t_s, l1, l2, p1 - p2, prm, mw);
        st.o   = o;
        if (st.v.restarted) ++C.restarts;
        if (!st.v.tested) { out[obs.satellite] = o; continue; }
        st.o.r_m        = st.v.r_m;
        st.o.clean_back = 1 + st.arc->flag_run;        // the flagged steps since the clean one
        st.o.mw_step_m  = st.v.mw_step_m;
        st.unit[0] = gfArcJumpSlantFactor(obs.elevation);
        st.unit[1] = gfuMwUnit(obs, l1, l2, c1, c2);
        st.val[0]  = st.v.r_m / st.unit[0];
        st.val[1]  = st.v.mw_step_m / st.unit[1];      // NaN (no MW term) without the model's variances
        st.floor[1] = st.unit[1];
        const std::deque<double>* own[kGfJumpUserTerms] = {&st.arc->hyb_gf, &st.arc->hyb_mw};
        for (int t = 0; t < kGfJumpUserTerms; ++t) {
            st.v.hyb_val[t] = st.val[t];               // what the arc keeps if the step stays unflagged
            if (!std::isfinite(st.val[t])) continue;
            if (own[t]->size() >= static_cast<std::size_t>(m)) {
                double ss = 0.0;
                for (double x : *own[t]) ss += x * x;
                st.s_own[t] = st.unit[t] * std::sqrt(ss / static_cast<double>(own[t]->size()));
                if (st.floor[t] > st.s_own[t]) {
                    st.s_own[t]   = st.floor[t];
                    st.floored[t] = true;
                }
            }
            if (!(st.s_own[t] > 0.0)) st.cold = true;
        }
        S.push_back(std::move(st));
    }

    // (2) The decisions.  The pools' epoch holds every tested satellite's terms; a flagged satellite leaves it.  A
    //     satellite whose terms are all in its own variance is decided first; the others are decided in rounds, the
    //     most significant flag leaving the pools before the rest are decided again (one slip does not refuse its
    //     neighbours through their mean).
    for (int t = 0; t < kGfJumpUserTerms; ++t) {
        CrossSectionSmallEpoch e;
        for (const GfuStep& st : S) {
            e.ids.push_back(st.sat);
            e.x.push_back(st.val[t]);
        }
        crossSectionSmallPush(gfu_pool_[t], std::move(e));
    }
    auto decide = [&](GfuStep& st) {
        GfJumpUserLinkEpoch& o = st.o;
        double y[3] = {kGfuNaN, kGfuNaN, kGfuNaN}, s[3] = {kGfuNaN, kGfuNaN, kGfuNaN}, nu[3] = {kGfuNaN, kGfuNaN, kGfuNaN};
        for (int t = 0; t < kGfJumpUserTerms; ++t) {
            o.form[t] = '-';
            if (!std::isfinite(st.val[t])) continue;
            if (st.s_own[t] > 0.0) {
                y[t]  = st.unit[t] * st.val[t];
                s[t]  = st.s_own[t];
                nu[t] = static_cast<double>(m);
                o.form[t] = st.floored[t] ? 'F' : 'w';
            } else {
                const CrossSectionSmallTest r = crossSectionSmallTest(gfu_pool_[t], st.sat, kGfArcJumpHybridAlpha);
                if (!r.formed || !(r.scale > 0.0)) continue;
                const double sc = r.scale * std::sqrt(1.0 + 1.0 / static_cast<double>(r.n - 1));
                y[t]  = st.unit[t] * r.t * sc;
                s[t]  = st.unit[t] * sc;
                nu[t] = r.nu;
                o.form[t] = 'c';
            }
        }
        for (int t = 0; t < kGfJumpUserTerms; ++t) { o.y[t] = y[t]; o.s[t] = s[t]; o.nu[t] = nu[t]; }
        o.p      = gfArcJumpExactPValue(y, s, nu, &o.t);
        o.tested = std::isfinite(o.p);
        o.flag   = o.tested && o.p < kGfArcJumpHybridAlpha && o.t > 0.0;
        o.reject_no_pair = o.tested && o.p < kGfArcJumpHybridAlpha && !(o.t > 0.0);
        o.n1 = o.n2 = 0;
        if (std::isfinite(o.t)) gfArcJumpJointStat(y, s, &o.n1, &o.n2);
    };
    auto leavePools = [&](std::size_t k) {
        for (CrossSectionSmallPool& pool : gfu_pool_) pool.epochs.back().x[k] = kGfuNaN;
    };
    std::vector<std::size_t> cold;
    for (std::size_t k = 0; k < S.size(); ++k) {
        if (S[k].cold) { cold.push_back(k); continue; }
        decide(S[k]);
        if (S[k].o.flag) leavePools(k);
    }
    while (!cold.empty()) {
        std::size_t worst = cold.size();
        for (std::size_t i = 0; i < cold.size(); ++i) {
            decide(S[cold[i]]);
            const GfJumpUserLinkEpoch& o = S[cold[i]].o;
            if (o.flag && (worst == cold.size() || o.p < S[cold[worst]].o.p)) worst = i;
        }
        if (worst == cold.size()) break;
        leavePools(cold[worst]);
        cold.erase(cold.begin() + static_cast<std::ptrdiff_t>(worst));
    }

    // (3) Settle every arc on its decision (a flagged step never becomes the reference or enters the own variance)
    //     and count.
    for (GfuStep& st : S) {
        const GfJumpUserLinkEpoch& o = st.o;
        gfArcJumpSettle(*st.arc, st.v, o.flag, prm);
        if (!o.tested) {
            ++C.untested;
        } else {
            ++C.tests;
            for (int t = 0; t < kGfJumpUserTerms; ++t)
            {
                ++(o.form[t] == 'w' || o.form[t] == 'F' ? C.terms_warm[t] : o.form[t] == 'c' ? C.terms_cold[t]
                                                                                             : C.terms_none[t]);
                if (o.form[t] == 'F') ++C.terms_floored[t];
            }
            const int band = std::clamp(static_cast<int>(std::floor(o.el / 10.0)) * 10, 0, 80);
            auto& by = C.by_elevation[band];
            ++by[0];
            if (o.flag) { ++C.flags; ++by[1]; }
            if (o.reject_no_pair) ++C.rejects_no_pair;
            if (o.p < C.min_p || C.min_p_id.empty()) {
                C.min_p    = o.p;
                C.min_p_id = st.sat + "@" + std::to_string(gfu_epoch_idx_);
            }
        }
        out[st.sat] = o;
    }
}

std::set<std::string> RealTimeEngine::gfJumpRespond_(RtEpochContext& ctx,
                                                     const std::map<std::string, GfJumpUserLinkEpoch>& gf,
                                                     const std::set<std::string>& mw_sats) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::set<std::string>& held = heldSatellites_();
    logHeldSetEdges(*log, ctx.epoch_prefix, "GF jump", gfu_resets_.begin(held));
    const bool witness = GfJumpWitness::armed(config_.getCycleSlipConfig());
    std::set<std::string> reset_sats;
    for (const auto& [sat, o] : gf) {
        if (!o.flag) continue;
        std::string other_phases;   // what they said, at the end of the line
        if (witness) {
            const SlipReset     met     = slipResetMeets_(sat, mw_sats);
            const GfJumpVerdict verdict = gfu_witness_.judge(sat, o.sig1, o.sig2, o.clean_back, met);
            if (verdict.withheld) {
                log->info("{}GF jump withheld {} tow {:.1f}: {}; r {:+.4f} m (scale {:.4f}, {}), p {:.2e}, pair "
                          "({:+d},{:+d}), el {:.1f}; {}{}", ctx.epoch_prefix, sat, ctx.current_time.tow,
                          verdict.reading.text(), o.r_m, o.s[0], o.form[0], o.p, o.n1, o.n2, o.el, met.text("a mandate"),
                          verdict.comparedText());
                noteConsumerSatEvent_(sat + "|" + o.sig1, "gf_jump_withheld");
                continue;
            }
            other_phases = "; other phases: " + verdict.reading.text() + verdict.comparedText();
        }
        const SlipReset reset = resetSlippedPhases_(sat, { o.sig1, o.sig2 }, mw_sats);
        gfu_resets_.add(reset);
        reset_sats.insert(sat);
        log->info("{}GF jump {}: {}/{} r {:+.4f} m (scale {:.4f}, {}), MW step {:+.3f} m (scale {:.3f}, {}), p {:.2e}, "
                  "T {:.1f}, pair ({:+d},{:+d}), el {:.1f}; {}{}",
                  ctx.epoch_prefix, sat, o.sig1, o.sig2, o.r_m, o.s[0], o.form[0], o.mw_step_m, o.s[1], o.form[1],
                  o.p, o.t, o.n1, o.n2, o.el, reset.text("a mandate"), other_phases);
        noteConsumerSatEvent_(sat + "|" + o.sig1, "gf_jump");
    }
    if (witness) gfJumpLateResets_(ctx, gf, mw_sats, reset_sats);
    gfu_resets_.end(held);
    return reset_sats;
}

void RealTimeEngine::gfJumpLateResets_(const RtEpochContext& ctx, const std::map<std::string, GfJumpUserLinkEpoch>& gf,
                                       const std::set<std::string>& mw_sats, std::set<std::string>& reset_sats) {
    auto log = log_manager_.getLogger("rt_engine");
    for (const GfJumpSecondLook& look : gfu_witness_.secondLooks()) {
        if (look.reading.quiet()) continue;
        const std::string& sat = look.satellite;
        if (!look.reading.read()) {
            const auto it = gf.find(sat);
            log->info("{}GF jump withheld before, not read now {} tow {:.1f}: {}; the test {} now", ctx.epoch_prefix, sat,
                      ctx.current_time.tow, look.reading.text(),
                      it == gf.end() || !it->second.tested ? "does not test it"
                      : it->second.flag                    ? "flags it again"
                                                           : "does not flag it");
            continue;
        }
        std::string met = "reset with the test's new flag";
        if (reset_sats.insert(sat).second) {
            const SlipReset reset = resetSlippedPhases_(sat, { kGfJumpWitnessTaken[0], kGfJumpWitnessTaken[1] }, mw_sats);
            gfu_resets_.add(reset);
            met = reset.text("a mandate");
        }
        log->info("{}GF jump late {} tow {:.1f}: {}; {}", ctx.epoch_prefix, sat, ctx.current_time.tow, look.reading.text(),
                  met);
        noteConsumerSatEvent_(sat + "|" + kGfJumpWitnessTaken[0], "gf_jump_late");
    }
}

void RealTimeEngine::logGfJumpSummary(const char* tag) const {
    if (config_.getCycleSlipConfig().gf_jump_m <= 0) return;   // silent unless armed (byte-identical)
    const GfJumpUserCounters& C = gfu_counters_;
    std::string elev;
    for (const auto& [b, tf] : C.by_elevation)
        elev += (elev.empty() ? "" : ", ") + std::to_string(b) + "-" + std::to_string(b + 10) + " "
              + std::to_string(tf[1]) + "/" + std::to_string(tf[0]);
    const double per_k = C.tests > 0 ? 1000.0 * static_cast<double>(C.flags) / static_cast<double>(C.tests) : 0.0;
    auto log = log_manager_.getLogger("rt_engine");
    log->info(
        "[RT] Geometry-free jump test ({}, m {}, card GFU): {} L1/L2 satellite-epoch(s), {} restart(s), {} for loss "
        "of lock; {} test(s), {} untested; terms GF own {} / cross-section {} / none {}, MW own {} "
        "(at the floor {}) / cross-section {} / none {}; exact law; {} flag(s) ({:.2f} per 1,000), {} rejected for no "
        "pair; {}; flags/tests by elevation {}; smallest p {:.2e} at {}",
        tag, config_.getCycleSlipConfig().gf_jump_m, C.sats_seen, C.restarts, C.lli_restarts, C.tests, C.untested,
        C.terms_warm[0], C.terms_cold[0], C.terms_none[0], C.terms_warm[1], C.terms_floored[1], C.terms_cold[1],
        C.terms_none[1],
        C.flags, per_k, C.rejects_no_pair, gfu_resets_.counts().text("an MW or LLI mandate"),
        elev.empty() ? std::string("none") : elev, C.min_p, C.min_p_id.empty() ? std::string("none") : C.min_p_id);
    if (!GfJumpWitness::armed(config_.getCycleSlipConfig())) return;
    log->info("[RT] Geometry-free jump test asks the other phases ({}): {}", tag, gfu_witness_.summary());
    if (gfu_witness_.neverRead())
        log->warn("[RT] Geometry-free jump test ({}): it is to ask the other phases and never read them, though flagged "
                  "satellites have L2C and L5.", tag);
}

// =====================================================================
// The step test on two phases of one frequency (estimation.cycle_slip.pair_step_cyc)
// =====================================================================

void RealTimeEngine::testPairSteps_(const RtEpochContext& ctx, const std::set<std::string>& reset_sats) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::set<std::string>& held = heldSatellites_();
    logHeldSetEdges(*log, ctx.epoch_prefix, "Pair step", pair_step_resets_.begin(held));
    const std::vector<PairStep> steps = pair_steps_.detect(
        ctx.modeled_obs, TimeUtils::continuousGpsSeconds(ctx.current_time), ctx.dt, ctx.gap_detected,
        config_.getCycleSlipConfig());
    for (const PairStep& s : steps) {
        const SlipReset reset = resetSlippedPhases_(s.satellite, { s.row->taken[0], s.row->taken[1] }, reset_sats);
        pair_step_resets_.add(reset);
        log->info("{}Pair step {} tow {:.1f}: {} less {} {:+.3f} cycle, bound {:.2f}, el {:.1f}; {}", ctx.epoch_prefix,
                  s.satellite, ctx.current_time.tow, s.row->phase, s.partner, s.step_cyc, s.bound_cyc, s.elevation,
                  reset.text("another test"));
        noteConsumerSatEvent_(s.satellite + "|" + s.row->phase, "pair_step");
    }
    pair_step_resets_.end(held);
}

void RealTimeEngine::logPairStepSummary(const char* tag) const {
    const CycleSlipConfig& config = config_.getCycleSlipConfig();
    if (!PairStepDetector::armed(config)) return;   // silent unless armed (byte-identical)
    auto log = log_manager_.getLogger("rt_engine");
    log->info("[RT] Pair-step test ({}): {}; {}", tag, pair_steps_.summary(config),
              pair_step_resets_.counts().text("another test"));
    if (pair_steps_.neverTested(config))
        log->warn("[RT] Pair-step test ({}): a pair is armed and was never tested.", tag);
}


// =====================================================================
// The wind-up accumulator across a skip, and the response to its restart
// (estimation.cycle_slip.windup_restart_refloat; armed without the key by the waiting queue)
// =====================================================================
//
// In accumulated mode the modelled wind-up of a satellite is unwrapped from the last epoch the model saw it.  A
// satellite unseen for more than estimation.phase_windup_max_gap_s restarts from the raw angle, and the model steps by
// whole cycles on every band while the phase goes on: no loss-of-lock bit, no slip test, and every integer held on
// the satellite wrong by that number (a reference satellite's step reaches every pair of its system).  Two parts:
//  - the walk: a network epoch the waiting queue skips still advances the accumulator (geometry only), so a skip of
//    any length unwraps at the network interval as an unbroken run does;
//  - the response: what restarts anyway (a gap of the receiver itself, a satellite unseen through the skip) re-floats
//    the restarted satellite, a reference satellite its system (realtime/WindUpRestartResponse.hpp).
// The ledger is cleared at each drain: every entry it holds was recorded after the last drain, and a restart at an
// epoch that never reached the update steps the arc the filter carries all the same.

std::size_t RealTimeEngine::walkWindUpThrough(const std::vector<RinexObservation>& obs) {
    if (obs.empty() || !config_.accumulatePhaseWindUp() || !config_.getModelCorrections().enable_phase_windup) return 0;
    // From the filter's own position only: before the first processed epoch the position is the seed of
    // seedInitialState (configured, RINEX or the Earth-centred fallback), not one to walk from.
    if (epoch_count_ == 0) return 0;
    const Eigen::Vector3d rx = ppp_state_.position;
    if (!rx.allFinite() || rx.norm() < 1.0e6) return 0;
    const auto& active = config_.getActiveSystems();
    std::size_t walked = 0;
    for (const RinexObservation& o : obs) {
        const char* name = o.system == System::Unknown ? nullptr : systemName(o.system);   // the active systems only
        if (!name || std::find(active.begin(), active.end(), name) == active.end()) continue;
        bool has_phase = false;   // the accumulator is advanced where a modelled epoch would advance it
        for (const auto& kv : o.measurements)
            if (kv.first.size() >= 3 && obsTypeOf(kv.first) == ObsType::Phase && std::isfinite(kv.second)
                && kv.second != 0.0) { has_phase = true; break; }
        if (has_phase && ppp_model_->walkWindUp(o.satellite, o.system, o.time, rx)) ++walked;
    }
    ++wu_restart_counters_.walk_epochs;
    wu_restart_counters_.walk_satellites += static_cast<long long>(walked);
    return walked;
}

void RealTimeEngine::respondToWindUpRestarts_(RtEpochContext& ctx) {
    if (!windUpRestartResponseArmed()) return;   // arming gate: off, the ledger is left as before
    const auto& ledger = ppp_model_->wuRestarts();
    if (ledger.empty()) return;
    auto log = log_manager_.getLogger("rt_engine");
    std::vector<WindUpRestartEntry> restarted;
    restarted.reserve(ledger.size());
    for (const auto& [sat, rec] : ledger) restarted.push_back({ sat, rec.gap_s });
    // The reference satellites: the state's live pivot set and the measurement model's map, whichever names one.
    std::set<std::string> references = state_manager_->getFrozenPivotSatellites();
    for (const auto& [cons, sat] : meas_model_->getBssdPivotSatellites()) references.insert(sat);
    std::vector<std::string> keys;
    keys.reserve(state_manager_->getAmbiguities().size());
    for (const auto& [key, idx] : state_manager_->getAmbiguities()) keys.push_back(key);
    const double reset_std = config_.getAmbiguityStd();
    WindUpRestartCounters& C = wu_restart_counters_;
    for (const WindUpRestartTarget& t : windUpRestartTargets(restarted, references, keys)) {
        ++C.restarts;
        if (t.reference) ++C.reference_restarts;
        if (t.within_system) ++C.within_system;
        int n = 0;
        for (const std::string& key : t.keys) {
            if (!state_manager_->resetAmbiguity(key, reset_std)) continue;
            ++n;
            const auto parts = StateKeys::parseAmbiguityKey(key);
            noteConsumerSatEvent_(parts->satellite + "|" + parts->signal, "wu_restart");   // no-op unarmed
            noteAmbLevelDisturbed_(parts->satellite);                                       // no-op unarmed
        }
        C.refloated += n;
        if (n == 0 && !t.within_system) ++C.none_live;
        const char* what = t.reference ? (t.within_system ? ", a reference of a system re-floated already"
                                                           : ", a reference satellite: its system re-floated")
                                       : (t.within_system ? ", its system re-floated by its reference" : "");
        log->info("{}Wind-up restart: {} after {:.0f} s{}: {} ambiguit{} re-floated", ctx.epoch_prefix, t.sat,
                  t.gap_s, what, n, n == 1 ? "y" : "ies");
    }
    ppp_model_->clearWuRestarts();
}

void RealTimeEngine::logWindUpRestartSummary(const char* tag) const {
    if (!windUpRestartResponseArmed()) return;   // silent unless armed (byte-identical)
    const WindUpRestartCounters& C = wu_restart_counters_;
    log_manager_.getLogger("rt_engine")->info(
        "[RT] Wind-up restart response ({}, armed by {}): {} restart(s), {} of a reference satellite (its system "
        "re-floated), {} within a re-floated system; {} ambiguit(ies) re-floated, {} restart(s) with none live; the "
        "accumulator walked through {} skipped network epoch(s), {} satellite-epoch(s){}",
        tag, config_.getCycleSlipConfig().windup_restart_refloat ? "estimation.cycle_slip.windup_restart_refloat"
                                                                 : "the waiting queue",
        C.restarts, C.reference_restarts, C.within_system, C.refloated, C.none_live, C.walk_epochs,
        C.walk_satellites,
        config_.accumulatePhaseWindUp() ? ""
                                        : "; inert: the wind-up is not accumulated (estimation.accumulate_phase_windup off)");
}

} // namespace GnssProcessor
