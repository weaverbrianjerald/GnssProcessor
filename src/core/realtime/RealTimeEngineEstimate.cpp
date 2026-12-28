/**
 * @file RealTimeEngineEstimate.cpp
 * @brief Estimation tail for RealTimeEngine::processEpoch.
 *
 * Measurement update, the soft a-priori wet delay, ambiguity
 * resolution and the trace sweep.
 *
 * The constraints sit after the update and before AR on purpose: they
 * shrink the covariance the resolver reads (applyPseudoObservation updates
 * state AND covariance, which is what lets height recover; a value-only
 * clamp would not).  Those fed by the network are RealTimeEngineNetworkAtmosphere.cpp.
 *
 * Around the resolver: the detached hold (RealTimeEngineDetachedHold.cpp) and, after the traces, the
 * re-validation of the float ambiguities (RealTimeEngineAmbLevel.cpp).
 */

#include "realtime/RealTimeEngine.hpp"

#include "app/EpochUpdateSupport.hpp"
#include "common/GnssIdentity.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "math/TimeUtils.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "realtime/NetworkZwdPrior.hpp"   // the wet-delay seed's run-end line
#include "realtime/ThirdSignal.hpp"       // unsettledThirdSignalSatellites

#include <Eigen/Dense>
#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

/**
 * @brief KF measurement update with the outlier / pivot-handover rebuild loop.
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 1961-2045); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::runMeasurementUpdate(RtEpochContext& ctx) {
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    EpochMeasurement& meas_update = ctx.meas_update;
    bool& update_applied = ctx.update_applied;

    // One forced handover to a pivot carrying the third carrier (ewl_pivot_handover), once per constellation.  It bars
    // the present pivot with every other satellite that lacks the carrier, so it waits until one that has it can take
    // over, with states of its own: a satellite that came back this epoch has none.
    if (config_.getArEwlPivotHandover()) {
        auto& pivots = meas_model_->getPivotManager();
        for (const auto& [cons, pivot] : pivots.getPivotSatellites()) {
            if (ewl_pivot_requested_.count(cons)) continue;
            const auto carriers = thirdSignalCarriers(modeled_obs, cons, config_.getArPrimaryBands());
            if (carriers.empty() || carriers.count(pivot)) continue;
            std::set<std::string> exclude;
            for (const auto& obs : modeled_obs)
                if (systemName(obs.system) == cons && !carriers.count(obs.satellite)) exclude.insert(obs.satellite);
            if (!pivots.forcedHandoverCanLand(cons, modeled_obs, *state_manager_, exclude)) continue;
            pivots.requestForcedHandover(cons, "pivot without the third carrier (ewl_pivot_handover)", exclude);
            ewl_pivot_requested_.insert(cons);
            log_manager_.getLogger("rt_engine")->info(
                "{}EWL pivot handover: {} pivot {} carries no third carrier; one forced handover requested ({} "
                "candidates carry it)", epoch_prefix, cons, pivot, carriers.size());
        }
    }

    // The pass budget and the forced-pivot-handover forwarding are shared with
    // the post-processing driver via EpochUpdateSupport, so the two paths
    // cannot diverge on them (a divergence once left real-time with no
    // handover at all).
    const int max_passes =
        computeRebuildPassBudget(*state_manager_, config_, modeled_obs);

    std::set<std::string> carry_excluded;
    // Soft-LLI bridge: phase signals held across a receiver LLI gap pending
    // a bridge repair are excluded from the update so their still-slipped
    // ambiguities cannot contaminate shared states across the MW one-epoch
    // confirmation delay.  Empty unless turbo_edit_bridge_lli holds.
    if (soft_lli_) {
        auto held = soft_lli_->heldKeys();
        carry_excluded.insert(held.begin(), held.end());
        // The held ambiguity states must also survive the measurement
        // model's prune-on-first-miss for the duration of the outage;
        // deleting them would destroy the pre-gap state the bridge
        // repair restores.  Same source set as the exclusion above.
        meas_model_->setProtectedAmbiguityKeys(std::move(held));
    }
    // Code rows whose stream code bias is missing (processing.ssr_code_bias_gap_response full).
    addCodeBiasGapExclusions_(carry_excluded);
    // The three-carrier test's held phase rows (estimation.cycle_slip.three_carrier_m).
    addThreeCarrierHoldExclusions_(ctx, carry_excluded);
    // No pass and no change of the pivot lets one of these in.  The present pivot's own rows without a bias or under the
    // three-carrier test's hold belong to them: they stand in the update only while it is the pivot.
    std::set<std::string> held_rows = carry_excluded;
    for (const std::string& key : code_bias_gap_.excludedRowKeys()) held_rows.insert(key);
    held_rows.insert(ctx.tc_hold_rows.begin(), ctx.tc_hold_rows.end());
    size_t carry_bad = 0;
    // The receiver's own phase factor on float satellites' phase rows (float_phase_scale).
    applyFloatPhaseScale_(ctx);
    // Pre-update innovation screen: tests every row's innovation against the predicted
    // state before the first update pass can spread a gross row over the states, and
    // builds that first pass itself (with the flagged rows held out).  False when the
    // screen is off, so the loop builds the pass as it always did.
    const bool first_pass_built = screenInnovations_(ctx, carry_excluded);
    if (first_pass_built) auditCovariance_("screen_first_pass_build");
    for (int pass = 0; pass < max_passes; ++pass) {
        if (!(pass == 0 && first_pass_built))
            meas_update = meas_model_->computeMeasurementUpdate(
                modeled_obs, state_manager_->getStateVector(), carry_excluded);
        auditCovariance_("model_build");   // the row build adds, prunes and freezes states
        if (meas_update.innovations.size() == 0
            || !meas_model_->validateMeasurementUpdate(meas_update))
            break;

        meas_update.bad_residual_count = carry_bad;
        const auto result = kalman_filter_->update(meas_update);
        if (result != KalmanFilter::UpdateResult::NeedsMeasurementRebuild) {
            update_applied = true;   // clean commit (or post-reset commit)
            break;
        }

        // Rebuild requested: carry the running tally/exclusions, then forward
        // any forced pivot handovers (re-references the SD frame and
        // re-inflates contaminated non-pivot states on the next pass).
        carry_bad = meas_update.bad_residual_count;
        carry_excluded = meas_update.excluded_measurements;
        forwardKfPivotHandovers(
            *kalman_filter_, *meas_model_, mw_slip_detector_.get(),
            log_manager_, epoch_prefix, held_rows, carry_excluded);
        auditCovariance_("forwardKfPivotHandovers");

        // Re-inflate iono / sat-bias variances for any sat whose phase
        // ambiguities the KF fully reset this pass, so the reseed doesn't
        // bake a stale partition.  Shared with the post-processing driver, so
        // both paths re-inflate the same way.
        // No-op on a complete reset / when slip_state_reinflation is off.
        reinflateResetSatStates(*kalman_filter_, *state_manager_,
                                *meas_model_, config_);
        auditCovariance_("reinflateResetSatStates");

        // Clear MW / TurboEdit arc history for everything the KF just
        // reset, mirroring Application::runFilterUpdateLoop.  Per the
        // MwSlipDetector contract (resetSatellite docs), an externally
        // reset ambiguity must drop its arc: a stale pre-reset MW mean
        // or GF level otherwise flags against the reseeded state on the
        // next epoch, and the TurboEdit joint solve can convert that
        // echo into a confident wrong integer repair on top of a state
        // the KF already corrected.
        if (kalman_filter_->wasCompleteReset()) {
            for (const auto& obs : modeled_obs) {
                mw_slip_detector_->resetSatellite(obs.satellite);
                if (turbo_edit_resolver_)
                    turbo_edit_resolver_->resetSatellite(obs.satellite);
            }
        } else {
            std::set<std::string> covered_sats;
            for (const auto& [sat_id, sig] :
                 kalman_filter_->getLastResetSignals()) {
                mw_slip_detector_->resetSatelliteSignal(sat_id, sig);
                if (turbo_edit_resolver_)
                    turbo_edit_resolver_->resetSatelliteSignal(sat_id, sig);
                covered_sats.insert(sat_id);
            }
            for (const auto& sat_id :
                 kalman_filter_->getLastResetSatellites()) {
                if (covered_sats.count(sat_id)) continue;
                mw_slip_detector_->resetSatellite(sat_id);
                if (turbo_edit_resolver_)
                    turbo_edit_resolver_->resetSatellite(sat_id);
            }
        }
    }
    // The post-fit test's events for the default log: every phase reset or exclusion with its rule, the rows'
    // return, the code re-seeds and the significant identities, whatever the keys.
    for (const std::string& line : kalman_filter_->takeDefaultLogLines())
        log_manager_.getLogger("rt_engine")->info("{}", line);
    // The post-fit screen's events, both edges, under filter.trace_postfit_screen (telemetry only).
    observePostFitScreen_(ctx);
    // The phase-factor estimator reads the committed update (phase_scale_measure).
    observeFloatPhaseScale_(ctx);
}

void RealTimeEngine::applyFloatPhaseScale_(RtEpochContext& ctx) {
    if (!config_.getFloatPhaseScale()) return;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    const double tow = ctx.current_time.tow;
    static const std::set<std::string> kNoneHeld;
    const std::set<std::string>& held = ambiguity_resolver_ ? ambiguity_resolver_->heldSatellites() : kNoneHeld;
    std::vector<std::string> sats;
    sats.reserve(modeled_obs.size());
    for (const auto& o : modeled_obs) sats.push_back(o.satellite);
    float_phase_scale_map_ = float_phase_scale_.scaleMap(sats, held);
    meas_model_->setPhaseVarianceScale(float_phase_scale_map_);
    auto log = log_manager_.getLogger("rt_engine");
    if (log->should_log(spdlog::level::debug)) {
        for (const auto& [sat, to_bulk] : float_phase_scale_.lastEdges())
            log->debug("PHSCALE tow={:.1f} sat={} {} factor={:.4f}", tow, sat,
                       to_bulk ? "to_receiver_factor" : "to_configured", float_phase_scale_.factor(sat[0]));
    }
}

void RealTimeEngine::observeFloatPhaseScale_(RtEpochContext& ctx) {
    if (!config_.getPhaseScaleMeasure() || !ctx.update_applied) return;
    const EpochMeasurement& m = ctx.meas_update;
    const double tow = ctx.current_time.tow;
    const Eigen::Index n = std::min<Eigen::Index>(m.residuals.size(), static_cast<Eigen::Index>(m.signal_types.size()));
    std::vector<FloatPhaseScaleRow> rows;
    rows.reserve(static_cast<std::size_t>(n));
    for (Eigen::Index i = 0; i < n && i < static_cast<Eigen::Index>(m.satellite_ids.size()); ++i) {
        const double r_applied = (m.R_full.rows() > i) ? m.R_full(i, i) : (m.R_v.size() > i ? m.R_v(i) : 0.0);
        const double sr = (m.residuals_covariance.rows() > i) ? m.residuals_covariance(i, i) : 0.0;
        const auto [sat_i, sat_p] = splitRowSatellites(m.satellite_ids[static_cast<std::size_t>(i)]);
        rows.push_back({ sat_i, sat_p, m.signal_types[static_cast<std::size_t>(i)], m.residuals(i), r_applied, sr });
    }
    float_phase_scale_.observeEpoch(tow, rows, float_phase_scale_map_);
}

/**
 * @brief Closes the epoch's post-fit screen events (filter.trace_postfit_screen; the arming gate is its first
 *        statement): the filter's rows, the re-admissions of code rows excluded earlier (the committed update's
 *        code rows), the held flag from the resolver's held set, and one hold release of its own kind (a
 *        counter on the resolver and an rt_engine line) per held satellite whose phase row the screen reset.
 *        Telemetry only: no state, hold or exclusion changes.
 *
 * @param ctx The epoch's context (reads the committed update).
 */
void RealTimeEngine::observePostFitScreen_(RtEpochContext& ctx) {
    if (!config_.tracePostfitScreen()) return;
    const EpochMeasurement& m = ctx.meas_update;
    const double tow = ctx.current_time.tow;
    // The committed update's code rows: the re-admission edge of the code rows excluded at earlier epochs.
    std::vector<PostFitCommittedRow> committed;
    if (ctx.update_applied) {
        const Eigen::Index n = std::min<Eigen::Index>(
            m.residuals.size(), static_cast<Eigen::Index>(std::min(m.satellite_ids.size(), m.signal_types.size())));
        for (Eigen::Index i = 0; i < n; ++i) {
            const std::string& sig = m.signal_types[static_cast<std::size_t>(i)];
            if (sig.empty() || sig[0] != 'C') continue;
            const double sr = (m.residuals_covariance.rows() > i && m.residuals_covariance.cols() > i)
                                  ? m.residuals_covariance(i, i) : std::numeric_limits<double>::quiet_NaN();
            PostFitCommittedRow c;
            c.sat = splitRowSatellites(m.satellite_ids[static_cast<std::size_t>(i)]).first;
            c.sig = sig;
            c.sres = (m.residuals_standardized.size() > i) ? m.residuals_standardized(i)
                                                            : std::numeric_limits<double>::quiet_NaN();
            c.residual_m = m.residuals(i);
            c.sigma_m = std::isfinite(sr) ? std::sqrt(std::max(sr, 0.0)) : sr;
            committed.push_back(std::move(c));
        }
    }
    std::vector<PostFitScreenRow> rows = postfit_screen_ledger_.closeEpoch(kalman_filter_->postFitScreenRows(), committed);
    static const std::set<std::string> kNoneHeld;
    const std::set<std::string>& held = ambiguity_resolver_ ? ambiguity_resolver_->heldSatellites() : kNoneHeld;
    std::set<std::string> released;
    for (PostFitScreenRow& r : rows) {
        r.held = held.count(r.sat) > 0;
        // A held integer the screen reset: a hold release of its own kind (telemetry only, the held memory is kept).
        if (r.held && r.action == PostFitScreenAction::PhaseReset && released.insert(r.sat).second) {
            ++postfit_screen_ledger_.held_releases;
            if (ambiguity_resolver_) ambiguity_resolver_->notePostFitScreenRelease();
            log_manager_.getLogger("rt_engine")->info(
                "Hold release by the post-fit screen: tow={:.1f} sat={} sig={} rule={} sres={:.2f} (total {}; "
                "telemetry only)", tow, r.sat, r.sig, r.rule, r.sres, postfit_screen_ledger_.held_releases);
        }
    }
    postfit_screen_rows_ = std::move(rows);
}

/**
 * @brief Soft a-priori ZWD constraint (one pseudo-observation row).
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 2063-2076); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::applyZwdConstraint(RtEpochContext& ctx) {
    const auto& zc = config_.getZwdConstraint();
    if (zc.enabled && zc.sigma_m > 0.0) {
        const Eigen::VectorXd x = state_manager_->getStateVector();
        const size_t tropo_idx = state_manager_->getTropoIndex();
        if (tropo_idx < static_cast<size_t>(x.size())) {
            Eigen::MatrixXd H = Eigen::MatrixXd::Zero(1, x.size());
            H(0, static_cast<Eigen::Index>(tropo_idx)) = 1.0;
            Eigen::VectorXd z(1);
            z(0) = zc.apriori_m - x(static_cast<Eigen::Index>(tropo_idx));
            Eigen::MatrixXd R(1, 1);
            R(0, 0) = zc.sigma_m * zc.sigma_m;
            kalman_filter_->applyPseudoObservation(H, z, R);
        }
    }
}

/**
 * @brief Integer ambiguity resolution (MLAMBDA).
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 2169-2193); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::resolveAmbiguities(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    bool& update_applied = ctx.update_applied;

    // Observe-mode integer search: reads this epoch's float ahead of the resolver and
    // writes nothing back.  It gates itself on its own knob and on an applied update, and
    // not on the resolver, which ar_mode 0 never builds.
    observeIntegerSearch_(ctx);

    fixing_step_reached_ = true;
    last_ar_ran_ = false;
    last_ar_result_ = AmbiguityResolution{};
    // A refused product contract: no search; the holds were released at the first epoch under the bar.
    if (fixingBarredEpoch_(ctx)) {
        if (detachedHoldActive()) formHeldOutput_();
        return;
    }
    // The detached hold: the memory follows the float's continuity, then the held sets are tested
    // against the float before any search (no-op with the key off).
    const bool detached = detachedHoldActive();
    if (detached) {
        held_.test_rows.clear();
        heldForget_(epoch_prefix);
        if (update_applied) heldTestAndRelease_(ctx);
    }
    if (ambiguity_resolver_ && update_applied) {
        ambiguity_resolver_->readPostFitRows(ctx.meas_update);   // no-op without wl_rounding_receiver_scale
        // Default: feed the MW-resolved WL integers (halves the LAMBDA search).
        // Closed-loop network-bias validation: suppress them so AR runs pure
        // MLAMBDA on the KF float, which carries the consumed network phase bias;
        // the MW WL is in the separate .BIA frame and would re-inject a
        // conflicting WL datum (see setArIgnoreMwWl).
        const std::map<std::string, int>    no_wl_ambs;
        const std::map<std::string, double> no_wl_fracs;
        const auto wl_ambs  = ar_ignore_mw_wl_ ? no_wl_ambs
                                               : mw_slip_detector_->getResolvedWlAmbiguities();
        const auto wl_fracs = ar_ignore_mw_wl_ ? no_wl_fracs
                                               : mw_slip_detector_->getResolvedWlFractions();
        // Convert the detector's lock quality into the resolver's vocabulary so
        // the WL-only FFR gate can bound each arc's rounding failure rate.  The
        // map is empty when the MW feed is suppressed, and an empty map makes
        // the gate reject every WL constraint, which is correct: with no MW
        // integers there is nothing for the WL-only path to assert.
        std::map<std::string, WlArcQuality> wl_quality;
        if (!ar_ignore_mw_wl_) {
            for (const auto& [k, q] : mw_slip_detector_->getResolvedWlQuality())
                wl_quality[k] = WlArcQuality{ q.sigma_mean_cycles, q.count, q.exact };
        }
        if (config_.getArBand5UnsettledResponse()) {
            // The satellites whose third-signal phase bias the product marks unsettled (signal_integer 0).
            const SsrCorrectionStore& ssr = ssrStore();
            ambiguity_resolver_->setUnsettledThirdSignal(unsettledThirdSignalSatellites(
                modeled_obs, config_.getArPrimaryBands(),
                [&ssr](const std::string& sat, const std::string& code) -> std::optional<bool> {
                    const auto pb = ssr.getPhaseBias(sat, code);
                    if (!pb) return std::nullopt;
                    return pb->signal_integer;
                }));
        }
        AmbiguityResolution ar_result;
        if (detached) {
            // The float is never written: the search runs on its conditioning and its fix goes to the memory.
            ar_result = resolveDetached_(ctx, wl_ambs, wl_fracs, wl_quality);
        } else {
            ar_result = ambiguity_resolver_->resolve(*state_manager_, modeled_obs, wl_ambs, wl_fracs, wl_quality);
            last_ar_ran_ = true;
            last_ar_result_ = ar_result;   // recorded even when not accepted (carries num_candidates)
            // The edges of each constellation's held set (fix_by_constellation; empty otherwise).
            for (const ConstellationHeldEvent& e : ar_result.split_events) {
                if (e.start)
                    log->info("{}AR by constellation: held set of {} STARTS ({} held pair(s))", epoch_prefix, e.system,
                              e.n_held);
                else
                    log->info("{}AR by constellation: held set of {} ENDS ({} held pair(s) before; the constellation is {} "
                              "the DD pairs)", epoch_prefix, e.system, e.n_held, e.present ? "still in" : "absent from");
            }
            if (ar_result.state_written && !ar_result.success) {   // ewl_decided_first: the held extra-wide lanes alone
                state_manager_->setStateVector(ar_result.fixed_state);
                state_manager_->setCovariance(ar_result.fixed_covariance);
            }
            if (ar_result.success) {
                state_manager_->setStateVector(ar_result.fixed_state);
                state_manager_->setCovariance(ar_result.fixed_covariance);
                ambiguity_resolver_->holdAmbiguities(*state_manager_, ar_result);
                log->info("{}AR: fixed {}/{} ambs, ratio={:.2f}",
                          epoch_prefix, ar_result.num_fixed, ar_result.num_candidates, ar_result.ratio);
            }
        }
        // Held-pair release and partner refloat, after the fix is installed.
        if (!ar_result.release_satellites.empty()) {
            const int n_keys = ambiguity_resolver_->refloatSatellites(
                *state_manager_, ar_result.release_satellites, config_.getInitialStd().ambiguity);
            log->info("{}AR release: {} satellite(s), {} ambiguity key(s) refloated "
                      "(run totals: hold release {}, partner refloat {})",
                      epoch_prefix, ar_result.release_satellites.size(), n_keys,
                      ambiguity_resolver_->holdReleaseCount(),
                      ambiguity_resolver_->partnerReleaseCount());
        }
        // A contradiction between the code and the iono-free phase (wl_branch_check)
        // returns the satellites at fault to the prior of their code-bias states.
        if (config_.estimateRxSatCodeBias()) {
            for (const auto& sat : ar_result.bias_reset_satellites) {
                const std::size_t n_states = state_manager_->resetRxSatCodeBiasStatesToPrior(sat);
                rx_sat_cb_resets_.wide_lane += static_cast<long long>(n_states);
                log->info("{}AR code-bias reset: satellite {}, {} receiver-satellite code-bias "
                          "state(s) returned to the prior", epoch_prefix, sat, n_states);
            }
        }
        // A refloat of the float above restarts its ambiguities: their members leave the memory now.
        if (detached && !ar_result.release_satellites.empty()) heldForget_(epoch_prefix);
    }
    if (detached) formHeldOutput_();
}

/**
 * @brief Log the user's run-end lines on the @c rt_engine logger: the source of its ocean
 *        tide loading, the lines of the parts that are armed, then the resolver's endings
 *        and its held census (AmbiguityResolver::fixQualityRunEndLine).
 *
 * Printed at the end of a closed-loop run, of a replay and of a live session.  The
 * resolver's lines are silent when the engine has no resolver (ar_mode 0).
 *
 * @param tag Where the line comes from ("closed loop", "end of replay", "end of run").
 */
void RealTimeEngine::logArFixQualitySummary(const char* tag) const {
    if (ppp_model_)   // silent with the ocean tide loading off
        logOceanTideSource(log_manager_.getLogger("rt_engine"), fmt::format("[{}] ", tag),
                           ppp_model_->getGeometry().oceanTideSource());
    if (config_.getPhaseScaleMeasure())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, float_phase_scale_.runEndLine());
    if (iono_supply_.file)   // silent unless network.closed_loop.iono_file
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, iono_supply_.constraint.runEndLine());
    if (zwd_prior_)   // silent unless network.closed_loop.zwd_prior "seed"
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, zwd_prior_->runEndLine());
    logRegionalWireRunEnd_(tag);   // silent unless the plane or the seed is armed (card RGW)
    if (kalman_filter_)
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, kalman_filter_->codeReseedRunEndLine());
    if (kalman_filter_)
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, kalman_filter_->postFitEventRunEndLine());
    if (config_.tracePostfitScreen() && kalman_filter_) {   // silent unless filter.trace_postfit_screen
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, formatKalmanQcCounters(kalman_filter_->getQcCounters()));
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, postfit_screen_ledger_.runEndLine());
        if (ambiguity_resolver_)
            log_manager_.getLogger("rt_engine")->info(
                "[{}] Hold releases by kind: hold-release test {}, partner refloat {}, post-fit screen {} (the last "
                "telemetry only)", tag, ambiguity_resolver_->holdReleaseCount(),
                ambiguity_resolver_->partnerReleaseCount(), ambiguity_resolver_->postFitScreenReleaseCount());
    }
    if (config_.innovationIdentification() && kalman_filter_)   // silent unless armed
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag,
                                                  kalman_filter_->innovationIdentificationRunEndLine());
    if (config_.enableBetweenSatelliteSd() && meas_model_)   // silent on an undifferenced user
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag,
                                                  meas_model_->getPivotManager().statelessPivotRunEndLine());
    if (config_.enableBetweenSatelliteSd() && meas_model_)
        if (const std::string line = meas_model_->getPivotManager().roundingPivotRunEndLine(); !line.empty())
            log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, line);
    if (!ambiguity_resolver_) return;   // ar_mode 0: no resolver, no line
    log_manager_.getLogger("rt_engine")->info("[{}] {}", tag,
                                              ambiguity_resolver_->fixQualityRunEndLine());
    if (detachedHoldActive())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, detachedHoldRunEndLine());
    if (ambiguity_resolver_->unheldSearchActive())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag,
                                                  ambiguity_resolver_->unheldSearchRunEndLine());
    if (ambiguity_resolver_->fixByConstellationActive())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, ambiguity_resolver_->fixByConstellationRunEndLine());
    if (ambiguity_resolver_->fixingGateFormsActive())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag,
                                                  ambiguity_resolver_->fixingGatesRunEndLine());
    if (ambiguity_resolver_->wlRoundingActive())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag,
                                                  ambiguity_resolver_->wlRoundingRunEndLine());
    if (ambiguity_resolver_->wlNewcomerActive())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag,
                                                  ambiguity_resolver_->wlNewcomerRunEndLine());
    if (ambiguity_resolver_->pairConditionsActive() || ambiguity_resolver_->pairTestFloorActive())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag,
                                                  ambiguity_resolver_->pairConditionsRunEndLine());
    if (ambiguity_resolver_->searchPivotActive())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag,
                                                  ambiguity_resolver_->searchPivotRunEndLine());
    if (config_.getNetworkConfig().phase_colour_state || config_.userPhaseColourState())   // silent unless a colour key is set
        log_manager_.getLogger("rt_engine")->info(
            "[{}] Phase-colour column carried by this user: {}; {} born, {} pruned with their satellite", tag,
            config_.phaseColourColumnText(), state_manager_->phaseColourBirths(), state_manager_->phaseColourPrunes());
    if (config_.phaseColourColumnArmed())   // silent unless a colour column is armed at this user
        logUserColourStateSummary_(tag);
    if (config_.userPhaseColourState())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info(
            "[{}] User phase-colour state: {} born, {} pruned with their satellite; sigma_zen {:.4f} m, tau {:.0f} s, "
            "floor {:.0f} deg (estimation.phase_colour_state)", tag, state_manager_->phaseColourBirths(),
            state_manager_->phaseColourPrunes(), config_.userColourSigmaZenM(), config_.userColourTauS(),
            config_.userColourElevFloorDeg());
    if (ambiguity_resolver_->thirdSignalRestartScopeActive())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info(
            "[{}] Third-signal restart scope: {} restarts of the third signal alone refloated it only; pivots kept {} "
            "times, {} single differences refloated (third_signal_restart_scope)", tag,
            ambiguity_resolver_->thirdSignalOnlyRestartCount(), meas_model_->getPivotManager().thirdSignalPivotResponses(),
            meas_model_->getPivotManager().thirdSignalSdRefloats());
    log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, mw_slip_detector_->laneEventRunEndLine());
    if (mw_slip_detector_->lockLossScopeActive())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, mw_slip_detector_->lockLossScopeRunEndLine());
    if (mw_slip_detector_->oneBandLockLossActive())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, mw_slip_detector_->oneBandLockLossRunEndLine());
    if (ambiguity_resolver_->ratioOddsActive())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, ambiguity_resolver_->ratioOddsRunEndLine());
    if (ambiguity_resolver_->ewlFirstActive())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, ambiguity_resolver_->ewlFirstRunEndLine());
    if (config_.getArThirdSignalFloat() && !config_.getArExtraSignals())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, ambiguity_resolver_->extraSignalsRunEndLine());
    if (config_.getArBand5UnsettledResponse())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info(
            "[{}] Unsettled third-signal phase: left out on {} satellite-epochs; {} entries, {} returns "
            "(band5_unsettled_response)", tag, signal_rules_.band5_unsettled_sat_epochs,
            signal_rules_.band5_unsettled_entered, signal_rules_.band5_unsettled_left);
    if (config_.ssrUnsettledPhaseOut())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info(
            "[{}] Unsettled-phase rule: {} phase rows left out; {} signals left, {} returned "
            "(processing.ssr_unsettled_phase_out)", tag, signal_rules_.unsettled_phase_rows,
            signal_rules_.unsettled_phase_entered, signal_rules_.unsettled_phase_left);
    if (config_.ssrDropUnrecordedThirdSignal())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info(
            "[{}] Third-signal rule: {} observables removed for a missing phase-bias record, on {} satellite-epochs "
            "(processing.ssr_drop_unrecorded_third_signal)", tag, signal_rules_.third_signal_removed,
            signal_rules_.third_signal_sat_epochs);
    if (config_.getThirdSignalPhaseSigmaScale() > 1.0)   // silent unless armed
        log_manager_.getLogger("rt_engine")->info(
            "[{}] Third-signal phase stated {:.3f} times less accurate: {} phase row(s) "
            "(filter.measurement_noise.third_signal_phase_sigma_scale).  0 is inert wiring, or no third signal.", tag,
            config_.getThirdSignalPhaseSigmaScale(), signal_rules_.third_phase_scaled);
}

/**
 * @brief Add this epoch's posterior of the phase-colour column to the per-satellite run statistics, in either
 *        form (the user's Gauss-Markov state, estimation.phase_colour_state, or the network key's constant
 *        column).  Read-only on the filter: the state vector is not touched.  Called from @c writeEpochTraces
 *        when a colour column is armed at this user (@c GnssConfig::phaseColourColumnArmed); never otherwise.
 *
 * @param held True when this epoch's solution was held (the epoch's fix flag: the resolver ran and its fix was
 *             accepted, the replay's @c ar_success); such epochs are also counted apart.
 */
void RealTimeEngine::accumulateUserColourState_(bool held) {
    const Eigen::VectorXd& x = state_manager_->getStateVector();
    for (const auto& [sat, raw_idx] : state_manager_->getPhaseColourStates()) {
        const auto idx = static_cast<Eigen::Index>(raw_idx);
        if (idx >= x.size()) continue;
        UserColourStat& s = user_colour_stats_[sat];
        const double v = x(idx);
        ++s.n;
        s.sum += v;
        s.sumsq += v * v;
        s.last = v;
        if (held) {
            ++s.n_held;
            s.sum_held += v;
            s.sumsq_held += v * v;
        }
    }
}

/**
 * @brief The phase-colour column per satellite over the run, in either form: one INFO line per satellite
 *        ("PCOL state <sat>: epochs <n>, mean <mm>, sd <mm>, last <mm>; held epochs <n>, mean <mm>, sd <mm>;
 *        final <mm>, sd <mm>"), the mean and sd taken over the epochs the satellite carried the column and,
 *        apart, over those whose solution was held (before the first hold the column sits at its prior), the
 *        final value and stated sd from the filter when the satellite still carries it at the end.
 *        Called from @c logArFixQualitySummary when a colour
 *        column is armed at this user (@c GnssConfig::phaseColourColumnArmed); silent otherwise.
 *
 * @param tag Where the lines come from (for example "end of replay").
 */
void RealTimeEngine::logUserColourStateSummary_(const char* tag) const {
    auto log = log_manager_.getLogger("rt_engine");
    // Either form of the column: the user's Gauss-Markov state or the network key's constant column.  Per satellite:
    // the value's mean and sd over the epochs it was carried and its last value; the same over the epochs whose
    // solution was held (before the first hold the column sits at its prior, so the two regimes are kept apart);
    // then, for a satellite that still carries the column at the end, its final value and stated sd from the filter.
    const Eigen::VectorXd& x = state_manager_->getStateVector();
    const Eigen::MatrixXd& P = state_manager_->getCovariance();
    const auto& live = state_manager_->getPhaseColourStates();
    log->info("[{}] Phase-colour column per satellite ({}; {} satellites): mean and sd of the value over the epochs it "
              "was carried, last value; mean and sd over the held epochs; final value and stated sd where the "
              "satellite still carries it", tag,
              config_.userPhaseColourState() ? "the user's state" : "the network key's constant column",
              user_colour_stats_.size());
    for (const auto& [sat, s] : user_colour_stats_) {
        if (s.n <= 0) continue;
        const double mean = s.sum / static_cast<double>(s.n);
        const double var  = std::max(0.0, s.sumsq / static_cast<double>(s.n) - mean * mean);
        std::string fin = "not carried at the end";
        const auto it = live.find(sat);
        if (it != live.end()) {
            const auto idx = static_cast<Eigen::Index>(it->second);
            if (idx < x.size() && idx < P.rows())
                fin = fmt::format("final {:+.2f} mm, sd {:.2f} mm", 1000.0 * x(idx),
                                  1000.0 * std::sqrt(std::max(P(idx, idx), 0.0)));
        }
        std::string held = "held epochs 0";
        if (s.n_held > 0) {
            const double hm = s.sum_held / static_cast<double>(s.n_held);
            const double hv = std::max(0.0, s.sumsq_held / static_cast<double>(s.n_held) - hm * hm);
            held = fmt::format("held epochs {}, mean {:+.2f} mm, sd {:.2f} mm", s.n_held, 1000.0 * hm,
                               1000.0 * std::sqrt(hv));
        }
        log->info("PCOL state {}: epochs {}, mean {:+.2f} mm, sd {:.2f} mm, last {:+.2f} mm; {}; {}", sat, s.n,
                  1000.0 * mean, 1000.0 * std::sqrt(var), 1000.0 * s.last, held, fin);
    }
}

/**
 * @brief Posterior state extract, per-epoch summary line and the trace-logger sweep.
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 2196-2243); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::writeEpochTraces(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const GnssTime& current_time = ctx.current_time;
    const std::vector<RinexObservation>& epoch_obs = ctx.epoch_obs;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    const std::map<std::string, DropReason>& drop_reasons = ctx.drop_reasons;
    EpochMeasurement& meas_update = ctx.meas_update;
    bool& update_applied = ctx.update_applied;

    state_manager_->updatePppStateFromVector(
        state_manager_->getStateVector(), ppp_state_, *state_manager_);
    if (config_.phaseColourColumnArmed())   // read-only; silent unless a colour column is armed
        accumulateUserColourState_(last_ar_ran_ && last_ar_result_.success);   // this epoch's fix (resolveAmbiguities ran)

    ++epoch_count_;

    // Periodic obs-code attribute-mismatch summary (RTA-13): one line every
    // 300 processed epochs; silent when no mismatch was ever counted.
    if (epoch_count_ % 300 == 0) {
        logBiasAttrMismatchSummary("periodic");
        logOrbitEchoMismatchSummary("periodic");   // same cadence and silence rule
    }

    // The wet delay's stated sigma beside its estimate (reporting only: the log line, no trace column).
    const double zwd_sd = std::sqrt(std::max(0.0, state_manager_->getStateVariance(
                                                      static_cast<int>(state_manager_->getTropoIndex()))));
    log->info("{}Epoch {}: pos=({:.3f},{:.3f},{:.3f}) clk={:.3f} zwd={:.4f} zwd_sd={:.4f} sats={}",
              epoch_prefix, epoch_count_,
              ppp_state_.position.x(), ppp_state_.position.y(), ppp_state_.position.z(),
              ppp_state_.clock_bias, ppp_state_.troposphere_zwd, zwd_sd,
              modeled_obs.size());
    // The position is put out: its age on the shared clock of a live rehearsal (nothing unless armed).
    if (output_age_.clock.armed()) {
        const double t = TimeUtils::continuousGpsSeconds(current_time);
        noteOutput(OutputKind::Update, t, t);
    }

    // --- Trace logging ---
    if (trace_logger_ && trace_logger_->isInitialized()) {
        // Trace files carry pure GPS time so timestamps line up exactly
        // with RINEX epoch records.  See Application::writeEpochTraces for
        // the rationale (no leap-second conversion in either direction).
        const GnssTime& gps_time = current_time;
        trace_logger_->logState(gps_time, *state_manager_);
        trace_logger_->logAmbiguities(gps_time, *state_manager_);
        trace_logger_->logIonosphere(gps_time, *state_manager_);
        trace_logger_->logSatBiases(gps_time, *state_manager_);
        trace_logger_->logReceiverCodeBiases(gps_time, *state_manager_);
        trace_logger_->logResiduals(gps_time, meas_update);

        // Satellite-status strip chart: real-time engine has no CSM-driven
        // MW slip set (slip detection lives in the post-processing
        // Application path), so the only slip signal here is the KF's
        // ambiguity-reset list from the latest update.  Raw epoch_obs is
        // forwarded so the logger can surface BelowMask rows for sats
        // dropped by ModelGeometry.  No-op for an unconfigured trace.
        const auto& reset_vec = kalman_filter_->getLastResetSatellites();
        const std::set<std::string> reset_sats(reset_vec.begin(), reset_vec.end());
        trace_logger_->logSatelliteStatus(
            gps_time, epoch_obs, modeled_obs, drop_reasons,
            meas_update, /*have_applied=*/update_applied,
            *state_manager_, /*slipped_sats=*/{}, reset_sats,
            config_.getElevationMaskDeg());
        trace_logger_->logDops(
            gps_time, modeled_obs, meas_update, /*have_applied=*/update_applied,
            *state_manager_);
    }
}


} // namespace GnssProcessor
