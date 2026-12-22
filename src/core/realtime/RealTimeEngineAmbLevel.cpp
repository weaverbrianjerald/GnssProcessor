/**
 * @file RealTimeEngineAmbLevel.cpp
 * @brief The re-validation of the user's float ambiguities against the level of their own code.
 *
 * checkAmbiguityLevel_ runs after the update, the constraints and the integer search.  The windows, the test and the
 * counters are realtime/AmbLevelCheck.hpp.
 */

#include "realtime/RealTimeEngine.hpp"

#include "common/Constants.hpp"         // SPEED_OF_LIGHT
#include "common/GnssIdentity.hpp"
#include "common/PppUtils.hpp"          // carrier wavelengths
#include "filter/StateKeySchema.hpp"    // makeAmbiguityKey
#include "realtime/AmbLevelCheck.hpp"

#include <Eigen/Dense>
#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <map>
#include <string>
#include <utility>

namespace GnssProcessor {

// ---------------------------------------------------------------------------
// Consumer re-validation of float ambiguities against their own code level
//: the re-coupling edge of invariant #7 for those two carries.
// ---------------------------------------------------------------------------
//
// New code, not relocated from the pre-cut source.  The declared-step carry and the phase-bias translation both
// preserve an ambiguity across a phase-bias product step; neither checks whether
// the preserved value is still correct.  PBT sec.7 found that mass resets, by
// re-levelling accumulated ambiguity error from code, left the reset-only arm
// nearer the truth than the translated arm.  This seam performs that
// re-levelling deliberately, with both edges instrumented.
//
// The levels come from the consumer's own corrected observations, never from a
// re-read of the products.  ctx.meas_update.innovations holds the pre-fit
// innovation of every committed row, i.e. observed minus the predicted
// observable of MeasurementModel::buildJacobianRow, in which the satellite clock
// (obs.modeled plus the clock states), the satellite code bias and the satellite
// phase bias (ssr_bias_term) have all been applied.  Two classical combinations
// of the four innovations of a dual-frequency satellite are therefore levels of
// the ambiguity error (AmbLevelCheck.hpp derives both):
//
//   WL, cycles : [ (f1*ip1 - f2*ip2)/(f1-f2) - (f1*ic1 + f2*ic2)/(f1+f2) ]/lambda_WL
//   IF, metres : (f1^2*(ip1-ic1) - f2^2*(ip2-ic2))/(f1^2-f2^2)
//
// Both are geometry-, troposphere- and (first-order) ionosphere-free, so the
// receiver clock common to code and phase and the slant-iono states cancel.  A
// phase-only receiver clock does not cancel, and neither do code or phase
// correction errors, so a trip alone does not prove an ambiguity error.  Each is a
// paired per-epoch (level - state) difference, so the window's own sample sigma
// is the noise of the quantity tested.
//
// Window continuity (ALC-ARC): StateManager assigns a new generation on birth,
// reset/reseed request, translation and explicit recovery edits.  Both selected
// signals are compared with the last sampled pair before a sample is pushed.
// These tokens survive reseeding and the measurement update, unlike reset
// variance, which the update may already have contracted.  They also survive
// missing pairs and epochs without an update.  An explicit satellite
// notification clears the window immediately, so it cannot be lost at the next
// epoch boundary either.  A changed arc starts at sample 1 and needs window_ep
// fresh samples to be tested.
//
// The variance guard is retained as a conservative readiness check only.  It
// does not prove arc continuity or convergence; the generations establish
// continuity.
//
// Mode.  `act` refloats both of the satellite's ambiguities through the existing
// first-sighting/reset path (the same StateManager::resetAmbiguity call, at the
// same ambiguity_std, that the reset_disc path in RealTimeEnginePhaseBiasStep.cpp
// uses).  `observe` writes nothing; it only counts and emits the
// AMB_LEVEL rows.
//
// Placement.  After the update, the constraints and AR, and before the CST
// harvest.  The innovations it reads are the epoch's committed ones; the epoch's
// own position is not changed retroactively by the refloat (the value is
// unchanged, only the variance is re-inflated, and the re-seed lands at the next
// epoch's ensureRequiredStates); and the CST row for this epoch reports both the
// `refloat_level` event and the re-inflated amb_var.

void RealTimeEngine::noteAmbLevelDisturbed_(const std::string& sat) {
    if (!config_.ambLevelCheck() || sat.empty()) return;
    amb_level_check_.restart(sat);
}

/// Re-validate every dual-frequency satellite's float ambiguities against
/// their own windowed code level and, in act mode
/// (@c processing.amb_level_check_mode), refloat the ones the code refuses.
/// Runs at the estimation tail, after the update / constraints / AR and
/// before the CST harvest, so the trip reads this epoch's committed
/// innovations and the refloat's variance re-inflation shows on the CST row.
/// No-op unless @c processing.amb_level_check.
void RealTimeEngine::checkAmbiguityLevel_(RtEpochContext& ctx) {
    if (!config_.ambLevelCheck()) return;

    // Resolve the three knobs once (the config cannot change mid-run).
    if (!amb_level_configured_) {
        AmbLevelCheck::Config c;
        c.window_ep = config_.getAmbLevelCheckWindowEp();
        c.k         = config_.getAmbLevelCheckK();
        c.mode      = (config_.getAmbLevelCheckMode() == "observe")
                    ? AmbLevelCheck::Mode::Observe : AmbLevelCheck::Mode::Act;
        amb_level_check_.configure(c);
        amb_level_configured_ = true;
    }

    // An epoch with no committed update has no innovations; every window keeps
    // its samples (a deferred epoch is not a disturbance, it is an absence).
    if (!ctx.update_applied) return;

    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;

    // Row-aligned (sat, signal) -> pre-fit innovation, the same harvest
    // traceConsumerSat_ makes (RealTimeEngineSsrDiag.cpp): BSSD / DD rows are
    // labelled "<sat_i>-<sat_p>" and are not a single-satellite quantity, so they
    // are skipped rather than attributed to one satellite.  A BSSD consumer
    // therefore contributes no rows at all and the check is inert there.
    std::map<std::string, double> innov_of;
    {
        const auto& mu = ctx.meas_update;
        const auto n_lbl = static_cast<Eigen::Index>(
            std::min(mu.satellite_ids.size(), mu.signal_types.size()));
        for (Eigen::Index i = 0; i < n_lbl; ++i) {
            const std::size_t u = static_cast<std::size_t>(i);
            const std::string& sat = mu.satellite_ids[u];
            if (hasSatPairSeparator(sat)) continue;
            if (i < mu.innovations.size())
                innov_of[sat + "|" + mu.signal_types[u]] = mu.innovations(i);
        }
    }
    if (innov_of.empty()) return;

    const PppUtils& utils = ppp_model_->pppUtils();
    const double reset_std = config_.getAmbiguityStd();
    const double reset_var = reset_std * reset_std;
    const bool   act = (amb_level_check_.config().mode == AmbLevelCheck::Mode::Act);

    for (const auto& obs : ctx.modeled_obs) {
        const std::string& sat = obs.satellite;
        if (sat.empty()) continue;

        // One raw phase signal per band, chosen deterministically: the
        // lexicographically smallest signal code of that band that carries both a
        // phase and a paired code innovation this epoch ("L1W" -> "C1W").  A
        // satellite tracked on L1C + L1W + L2W therefore contributes the L1C/L2W
        // pair, not an arbitrary one.  Bands beyond the two lowest band digits
        // present are ignored, since the combinations are two-frequency.
        std::map<char, std::string> band_sig;
        for (const auto& kv : obs.modeled) {
            const std::string& sig = kv.first;
            if (sig.size() < 2 || obsTypeOf(sig) != ObsType::Phase) continue;
            if (isIonoFreePairLabel(sig)) continue;
            const std::string code_sig = "C" + sig.substr(1);
            if (obs.modeled.find(code_sig) == obs.modeled.end()) continue;
            if (!innov_of.count(sat + "|" + sig) || !innov_of.count(sat + "|" + code_sig))
                continue;
            const char band = sig[1];
            const auto it = band_sig.find(band);
            if (it == band_sig.end() || sig < it->second) band_sig[band] = sig;
        }
        if (band_sig.size() < 2) continue;               // not tracked on two frequencies

        auto b1 = band_sig.begin();
        auto b2 = std::next(b1);
        const std::string& sig1 = b1->second;
        const std::string& sig2 = b2->second;

        const double lam1 = utils.getWavelength(obs.system, sig1, sat);
        const double lam2 = utils.getWavelength(obs.system, sig2, sat);
        if (!(lam1 > 0.0) || !(lam2 > 0.0)
            || !std::isfinite(lam1) || !std::isfinite(lam2)) continue;
        const double f1 = Constants::SPEED_OF_LIGHT / lam1;
        const double f2 = Constants::SPEED_OF_LIGHT / lam2;
        if (!(std::fabs(f1 - f2) > 1.0)) continue;        // same band => no wide lane
        const double lambda_wl = Constants::SPEED_OF_LIGHT / (f1 - f2);

        // --- Arc identity survives resets followed by covariance contraction. ---
        const std::string amb1 = StateKeys::makeAmbiguityKey(sat, sig1);
        const std::string amb2 = StateKeys::makeAmbiguityKey(sat, sig2);
        const int i1 = state_manager_->getAmbiguityIndex(amb1);
        const int i2 = state_manager_->getAmbiguityIndex(amb2);
        const auto generations = std::make_pair(
            state_manager_->getAmbiguityGeneration(amb1),
            state_manager_->getAmbiguityGeneration(amb2));
        const auto previous = amb_level_generations_.find(sat);
        bool restart = (previous == amb_level_generations_.end()
                        || previous->second != generations);
        if (i1 < 0 || i2 < 0) restart = true;
        else if (state_manager_->getStateVariance(i1) >= reset_var
                 || state_manager_->getStateVariance(i2) >= reset_var) restart = true;
        if (restart) {
            amb_level_check_.restart(sat);
            if (i1 < 0 || i2 < 0) continue;   // no state to compare against at all
        }

        amb_level_generations_[sat] = generations;

        const double ip1 = innov_of[sat + "|" + sig1];
        const double ip2 = innov_of[sat + "|" + sig2];
        const double ic1 = innov_of[sat + "|C" + sig1.substr(1)];
        const double ic2 = innov_of[sat + "|C" + sig2.substr(1)];

        const double wl_cyc = AmbLevelCheck::wlLevelMinusState(f1, f2, lambda_wl,
                                                               ip1, ip2, ic1, ic2);
        const double if_m   = AmbLevelCheck::ifLevelMinusState(f1, f2, ip1, ip2, ic1, ic2);

        const auto v = amb_level_check_.push(sat, wl_cyc, if_m);
        if (v.tested) ++amb_level_epoch_checks_;
        if (v.test == AmbLevelCheck::Test::None) continue;

        const char* which = AmbLevelCheck::testName(v.test);
        const std::string detail = fmt::format(
            "sig={}+{} k={:.2f} wl_mean={:.4f}cyc wl_sig={:.4f} if_mean={:.4f}m "
            "if_sig={:.4f} mode={}",
            sig1, sig2, amb_level_check_.config().k, v.wl_mean, v.wl_sigma,
            v.if_mean, v.if_sigma, act ? "act" : "observe");

        // Decoupling edge: the test fired.  Emitted in both modes.
        amb_level_events_.push_back(AmbLevelEvent{
            sat, "trip", which, v.diff, v.sigma, v.n, detail });
        log->info("{}Ambiguity LEVEL check ({}): {} {} + {} |state-level| {:.4f} > {:.2f} x "
                  "sigma {:.4f} (n {})", epoch_prefix, which, sat, sig1, sig2,
                  v.diff, amb_level_check_.config().k, v.sigma, v.n);

        if (!act) continue;                   // observe: counted, nothing written

        // Re-coupling edge: the response goes through the existing reset path,
        // StateManager::resetAmbiguity, with the same call and ambiguity_std as the
        // reset_disc path.  Both bands are refloated, because the tests
        // are two-frequency combinations and neither one identifies which band
        // carries the error.
        const bool r1 = state_manager_->resetAmbiguity(amb1, reset_std);
        const bool r2 = state_manager_->resetAmbiguity(amb2, reset_std);
        amb_level_check_.noteRefloat();
        noteAmbLevelDisturbed_(sat);
        amb_level_check_.restart(sat);
        noteConsumerSatEvent_(sat + "|" + sig1, "refloat_level");   // (no-op unarmed)
        noteConsumerSatEvent_(sat + "|" + sig2, "refloat_level");
        amb_level_events_.push_back(AmbLevelEvent{
            sat, "refloat", which, v.diff, v.sigma, v.n,
            fmt::format("{} reset_std={:.3f}m amb1={}({}) amb2={}({})",
                        detail, reset_std, amb1, r1 ? "ok" : "miss", amb2,
                        r2 ? "ok" : "miss") });
        log->info("{}Ambiguity LEVEL refloat: {} {} and {} re-floated at std {:.3f} m "
                  "({} test)", epoch_prefix, sat, amb1, amb2, reset_std, which);
    }
}

void RealTimeEngine::logAmbLevelCheckSummary_(const char* tag) {
    if (!config_.ambLevelCheck()) return;   // knob off: never printed (byte-identical)
    const auto& c = amb_level_check_.counters();
    log_manager_.getLogger("rt_engine")->info(
        "Consumer ambiguity LEVEL check (ALC, {}, mode '{}', window {} ep, k {:.2f}): "
        "sats {} / samples {} -> n_amb_level_checks {}; n_amb_level_trips_wl {} / "
        "n_amb_level_trips_if {}; n_amb_level_refloats {}; window restarts {}",
        tag, config_.getAmbLevelCheckMode(), config_.getAmbLevelCheckWindowEp(),
        config_.getAmbLevelCheckK(), c.sats, c.samples, c.checks, c.trips_wl,
        c.trips_if, c.refloats, c.restarts);
}

}  // namespace GnssProcessor
