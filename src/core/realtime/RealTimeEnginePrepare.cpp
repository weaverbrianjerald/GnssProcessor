/**
 * @file RealTimeEnginePrepare.cpp
 * @brief Measurement-set conditioning seams for RealTimeEngine::processEpoch.
 *
 * Steps that reshape the epoch's observation set or the filter's starting
 * point after computeModels and before the KF predict.  Two of them have files of their own: a satellite without its
 * stream records (RealTimeEngineUnrecorded.cpp) and the gross-row test (RealTimeEngineGrossRows.cpp).
 *
 * seedClockFromWls and regaugeBssd are mutually exclusive by construction:
 * the seed requires hasClock(), the re-gauge requires !hasClock() (and BSSD
 * enabled).  Under BSSD the filter carries no receiver clock state to seed,
 * and the re-gauge exists for that case.  Each self-gates, so the driver
 * calls both unconditionally.
 */

#include "realtime/RealTimeEngine.hpp"

#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"
#include "common/SignalBand.hpp"
#include "math/TimeUtils.hpp"
#include "math/WlsEstimator.hpp"
#include "products/LiveEphemerisStore.hpp"   // the stamped-record rule's held test
#include "products/SsrCorrectionStore.hpp"
#include "realtime/ThirdSignal.hpp"          // scaleThirdSignalPhases

#include <Eigen/Dense>
#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

/**
 * @brief Drop broadcast-grade satellites (@c broadcast_only set) from the precise SSR
 *        PPP-RTK solution when the corrections-ready gate's drop_broadcast_grade is set.
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 1235-1244); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::dropBroadcastGrade(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    if (config_.getCorrectionsReadyGate().drop_broadcast_grade) {
        size_t dropped = 0;
        for (auto it = modeled_obs.begin(); it != modeled_obs.end(); ) {
            if (it->broadcast_only) { it = modeled_obs.erase(it); ++dropped; }
            else ++it;
        }
        if (dropped > 0)
            log->debug("{}Dropped {} broadcast-grade sat(s) (no SSR clock) from the precise solution",
                       epoch_prefix, dropped);
    }
}

/**
 * @brief Leave out every satellite whose stamped broadcast record is not held, on a wire whose clock refers to it.
 *
 * On a wire whose clock store declares @c stampedClockWire (S line "brdc:<nav>": the network ran on the broadcast
 * orbit and clock; or "sp3+brdc:<SP3>|<nav>|ttom": the precise orbit and the broadcast clock) each clock record
 * corrects the broadcast clock of the record it is stamped with.  The stamped IODE is the one the clock application
 * uses (@c GnssCorrections::stampedClockIode, the same freshness window); the record is held when the ephemeris
 * store returns a record whose IODE matches it, the clock gate's own test (@c SsrCorrectionStore::iodeMatches).  A
 * satellite whose record is not held would otherwise keep the bare broadcast clock, metres off, beside corrected
 * satellites (or, with no record held at all, the correction on a zero clock).  It is erased from the epoch before
 * the slip detectors and the update, so its absence is handled as any other (its states pruned by the update, new
 * at its return).  A satellite without a clock record is not this rule's (processing.ssr_drop_unrecorded is).
 *
 * Inert unless the clock store declares the wire.  The decisions, edges and counters are @c StampedRecordGate's
 * (realtime/StampedRecordGate.hpp); this seam asks the stores, erases the satellites left out and logs each edge.
 */
void RealTimeEngine::dropUnheldStamped(RtEpochContext& ctx) {
    const SsrCorrectionStore& clock_store =
        clock_store_override_ ? *clock_store_override_ : SsrCorrectionStore::getInstance();
    if (!ppp_model_ || !clock_store.stampedClockWire()) return;
    const GnssCorrections& corrections = ppp_model_->getCorrections();
    const LiveEphemerisStore& eph = LiveEphemerisStore::getInstance();
    std::vector<StampedRecordGate::SatState> sats;
    sats.reserve(ctx.modeled_obs.size());
    for (const auto& obs : ctx.modeled_obs) {
        StampedRecordGate::SatState st;
        st.sat          = obs.satellite;
        st.stamped_iode = corrections.stampedClockIode(obs.satellite, obs.time);
        if (st.stamped_iode >= 0) {
            const auto bc = eph.computeSatelliteClock(obs.satellite, obs.time, st.stamped_iode);
            st.held_iode  = bc ? bc->iode : -1;
            st.held       = bc.has_value() && SsrCorrectionStore::iodeMatches(bc->iode, st.stamped_iode);
        }
        sats.push_back(st);
    }
    std::set<std::string> out;
    const auto events = stamped_gate_.step(sats, TimeUtils::continuousGpsSeconds(ctx.current_time), out);
    if (!out.empty()) {
        auto& obs = ctx.modeled_obs;
        obs.erase(std::remove_if(obs.begin(), obs.end(),
                                 [&out](const PppObservation& o) { return out.count(o.satellite) > 0; }),
                  obs.end());
    }
    auto log = log_manager_.getLogger("rt_engine");
    for (const auto& ev : events) {
        if (ev.kind == StampedRecordGate::EventKind::LeftOut)
            log->info("{}Stamped-record rule: LEFT OUT {}: the network's clock refers to broadcast record IODE {}, "
                      "the receiver holds {}; out of the solution until it holds that record",
                      ctx.epoch_prefix, ev.sat, ev.stamped_iode,
                      ev.held_iode < 0 ? std::string("none") : std::to_string(ev.held_iode));
        else
            log->info("{}Stamped-record rule: BACK {} after {:.0f} s: the receiver holds IODE {}; its states are new",
                      ctx.epoch_prefix, ev.sat, ev.gap_s, ev.stamped_iode);
    }
}

/**
 * @brief Two INFO lines: the broadcast record changes that the step tests met (silent without one), then the
 *        stamped-record rule's counters (satellites, spells, epochs, seconds left out, the satellites still left out;
 *        silent unless the rule left a satellite out).  Printed by @c logUserRunEndReport and @c flush().
 * @param tag Where the line comes from ("end of run", "end of replay").
 */
void RealTimeEngine::logStampedRecordSummary(const char* tag) const {
    if (rec_hist_rebased_ > 0 || rec_hist_unknown_ > 0)
        log_manager_.getLogger("rt_engine")->info(
            "Broadcast record changes in the step tests ({}): {} history(ies) re-expressed in the new record, "
            "{} left as they were (a record not held)", tag, rec_hist_rebased_, rec_hist_unknown_);
    const auto& counts = stamped_gate_.counts();
    if (counts.empty()) return;
    std::size_t spells = 0, epochs = 0;
    double seconds = 0.0;
    std::string per_sat;
    for (const auto& [sat, c] : counts) {
        spells  += c.spells;
        epochs  += c.epochs_out;
        seconds += c.seconds_out;
        per_sat += fmt::format("{}{} {}x/{:.0f}s", per_sat.empty() ? "" : ", ", sat, c.spells, c.seconds_out);
    }
    std::string open;
    for (const auto& [sat, t] : stamped_gate_.open()) open += (open.empty() ? "" : " ") + sat;
    log_manager_.getLogger("rt_engine")->info(
        "Stamped-record rule ({}): {} satellite(s) left out in {} spell(s), {} satellite-epoch(s), {:.0f} s in all "
        "(per satellite, spells/seconds: {}); still left out: {}",
        tag, counts.size(), spells, epochs, seconds, per_sat, open.empty() ? std::string("none") : open);
}

/**
 * @brief State the phase of each third signal (a carrier outside its constellation's primary bands: GPS L5,
 *        Galileo E5b, BeiDou B1C, B2a and B2b with the default bands) less
 *        accurate by @c filter.measurement_noise.third_signal_phase_sigma_scale.
 *
 * A third carrier's phase disagrees with the primary two by more than its noise (about 1.6 mm a link on GPS L5), and the
 * three share one slant ionosphere: stated as accurate as they are, it moves their residuals too.  The receivers'
 * counterpart of @c network.extra_band_phase_sigma_scale, which acts on the network's rows and never here.
 */
void RealTimeEngine::weakenThirdSignalPhases(RtEpochContext& ctx) {
    const double scale = config_.getThirdSignalPhaseSigmaScale();
    if (scale == 1.0) return;
    signal_rules_.third_phase_scaled += scaleThirdSignalPhases(ctx.modeled_obs, config_.getArPrimaryBands(), scale);
}

/**
 * @brief WLS receiver-clock seed.  Self-gated on hasClock(), so it never runs together with
 *        regaugeBssd().  Overwrites the KF clock with the WLS clock when they differ by at
 *        least 0.05 ms (about 15 km), after a data gap, or on the first epoch.
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 1249-1271); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::seedClockFromWls(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const GnssTime& current_time = ctx.current_time;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    const bool gap_detected = ctx.gap_detected;

    if (state_manager_->hasClock()) {
        const auto wls_result = wls_estimator_->estimate(current_time, modeled_obs);
        if (wls_result.success() && wls_result.state.size() >= 4) {
            const double wls_clock = wls_result.state(3);
            const Eigen::VectorXd sv = state_manager_->getStateVector();
            const size_t clk_idx = state_manager_->getClockIndex();
            const double kf_clock = (sv.size() > static_cast<Eigen::Index>(clk_idx))
                                    ? sv(clk_idx) : 0.0;

            constexpr double kJumpThresh = 0.00005 * Constants::SPEED_OF_LIGHT; // 0.05 ms (5e-5 s), about 14.99 km
            const double delta = wls_clock - kf_clock;
            const bool should_seed = (std::abs(delta) >= kJumpThresh)
                                     || gap_detected || first_epoch_;
            if (should_seed && sv.size() > static_cast<Eigen::Index>(clk_idx)) {
                Eigen::VectorXd sv2 = sv;
                sv2(clk_idx) = wls_clock;
                state_manager_->setStateVector(sv2);
                ppp_state_.clock_bias = wls_clock;
                log->info("{}Seeded clock: wls={:.1f} kf={:.1f} d={:.1f}",
                          epoch_prefix, wls_clock, kf_clock, delta);
            }
        }
    }
}

/**
 * @brief BSSD code/phase re-gauge: remove the bulk receiver clock.  Self-gated on
 *        enableBetweenSatelliteSd() and !hasClock(), so it never runs together with
 *        seedClockFromWls().  Subtracts the median code innovation (metres) from every
 *        code and phase observable; a common-mode shift leaves the SD observations unchanged.
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 1300-1333); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::regaugeBssd(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    if (config_.enableBetweenSatelliteSd() && !state_manager_->hasClock()) {
        std::vector<double> code_innov;
        code_innov.reserve(modeled_obs.size());
        for (const auto& o : modeled_obs) {
            for (const auto& [code, val] : o.observed) {
                if (obsTypeOf(code) != ObsType::Code) continue;            // code only
                const auto mit = o.modeled.find(code);
                if (mit == o.modeled.end()) continue;
                const double innov = val - mit->second;
                if (std::isfinite(innov)) code_innov.push_back(innov);
            }
        }
        if (!code_innov.empty()) {
            const size_t mid = code_innov.size() / 2;
            std::nth_element(code_innov.begin(), code_innov.begin() + mid, code_innov.end());
            const double common_clock_m = code_innov[mid];
            if (std::isfinite(common_clock_m)) {
                size_t n_reduced = 0;
                for (auto& o : modeled_obs) {
                    for (auto& kv : o.observed) {
                        const std::string& code = kv.first;
                        if (code.empty()) continue;
                        const ObsType type = obsTypeOf(code);
                        if (type != ObsType::Code && type != ObsType::Phase) continue;  // code + phase
                        kv.second -= common_clock_m;               // common-mode: SD-invariant
                        ++n_reduced;
                    }
                }
                log->debug("{}BSSD re-gauge: removed common rx clock {:.3f} m "
                           "(median of {} code innovations) from {} observables",
                           epoch_prefix, common_clock_m, code_innov.size(), n_reduced);
            }
        }
    }
}


} // namespace GnssProcessor
