/**
 * @file RealTimeEngineTurboEdit.cpp
 * @brief The user's TurboEdit joint MW+GF slip repair and the resolution of the soft loss-of-lock bridge
 *        (estimation.cycle_slip.turbo_edit, estimation.cycle_slip.turbo_edit_bridge_lli).
 *
 * Called by detectAndRepairSlips (RealTimeEngineSlipQc.cpp) before the default resets, which read what it decided.
 */

#include "realtime/RealTimeEngine.hpp"
#include "realtime/TurboEditEpoch.hpp"

#include "common/GnssIdentity.hpp"
#include "common/SignalBand.hpp"
#include "filter/StateKeySchema.hpp"

#include <Eigen/Dense>

#include <map>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

/**
 * @brief The TurboEdit joint MW+GF repair and the soft-LLI bridge's resolution, called by detectAndRepairSlips
 *        (RealTimeEngineTurboEdit.cpp).
 *
 * Returns at once without the resolver (@c estimation.cycle_slip.turbo_edit off).
 *
 * TurboEdit MW+GF joint repair (high-rate): pair the MW wide-lane
 * integer with the geometry-free phase jump to split a dual-frequency
 * slip into per-signal integer repairs (covariance preserved) and to
 * catch the MW dN1==dN2 blind spot.  Satellites it handles are skipped
 * by the default reset loop; everything else falls back to a
 * plain ambiguity reset (the real-time behavior without TurboEdit).
 *
 * @param ctx          Epoch context (read).
 * @param slip_results The MW detector's mandates of the epoch.
 * @param epoch_now_s  The epoch's continuous GPS time (s).
 * @param out          What the step decided.
 */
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
    // be wrong.  The per-signal repairs below and the default resets
    // (resetMandatedSlips_) skip the repaired satellites.  No-op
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
    // The adjudicated-clean signals are recorded so that the default resets
    // (resetMandatedSlips_) skip the mandated phase reset; no state is changed here.  A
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

} // namespace GnssProcessor
