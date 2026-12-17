/**
 * @file RealTimeEngineEstimate.cpp
 * @brief Estimation tail for RealTimeEngine::processEpoch.
 *
 * Measurement update, the two pseudo-observation constraints, ambiguity
 * resolution and the trace sweep.
 *
 * The constraints sit after the update and before AR on purpose: both
 * shrink the covariance the resolver reads (applyPseudoObservation updates
 * state AND covariance, which is what lets height recover � a value-only
 * clamp would not).
 */

#include "realtime/RealTimeEngine.hpp"
#include "common/GnssIdentity.hpp"
#include "app/EpochUpdateSupport.hpp"
#include "math/TimeUtils.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "realtime/ThirdSignal.hpp"           // unsettledThirdSignalSatellites
#include "common/Constants.hpp"         // SPEED_OF_LIGHT
#include "common/PppUtils.hpp"          // carrier wavelengths
#include "filter/StateKeySchema.hpp"    // makeAmbiguityKey
#include "config/NetworkConfigTypes.hpp"
#include "realtime/NetworkZwdPrior.hpp"   // the user's wet-delay seed (network.closed_loop.zwd_prior)
#include "realtime/NetworkRegionalWire.hpp"   // the regional wire's events and the station events (card RGW)
#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <set>
#include <fmt/format.h>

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

    // One forced handover to a pivot carrying the third carrier (ewl_pivot_handover), once per constellation.
    if (config_.getArEwlPivotHandover()) {
        auto& pivots = meas_model_->getPivotManager();
        for (const auto& [cons, pivot] : pivots.getPivotSatellites()) {
            if (ewl_pivot_requested_.count(cons)) continue;
            const auto carriers = thirdSignalCarriers(modeled_obs, cons, config_.getArPrimaryBands());
            if (carriers.empty() || carriers.count(pivot)) continue;
            std::set<std::string> exclude;
            for (const auto& obs : modeled_obs)
                if (systemName(obs.system) == cons && !carriers.count(obs.satellite)) exclude.insert(obs.satellite);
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
            log_manager_, epoch_prefix, carry_excluded);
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
 * @brief The wet-delay seed (network.closed_loop.zwd_prior "seed", card UWD2): one pseudo-observation row on the
 *        user's wet-delay state at its birth and at each re-birth, valued from the network's station wet delays.
 *
 * Sits with the other pseudo-observation constraints, after the measurement update and before AR.  The decision
 * (NetworkZwdPrior::decide) sees the state's standard deviation and its birth value (initial_std.troposphere); the
 * row is z = value - x_zwd, H = e_zwd, R = sigma^2.  Each applied seed is logged with its value, the state before it
 * and the neighbours used.  No-op unless armed.
 */
void RealTimeEngine::applyNetworkZwdPrior_(RtEpochContext& ctx) {
    if (!zwd_prior_ || !kalman_filter_ || !state_manager_) return;
    const std::size_t ti = state_manager_->getTropoIndex();
    const Eigen::VectorXd x = state_manager_->getStateVector();
    if (ti >= static_cast<std::size_t>(x.size())) return;
    const double sd = std::sqrt(std::max(0.0, state_manager_->getStateVariance(static_cast<int>(ti))));
    const double tow_s = TimeUtils::continuousGpsSeconds(ctx.current_time);
    if (std::isnan(regional_seed_first_s_)) regional_seed_first_s_ = tow_s;   // the station events' span (card RGW)
    regional_seed_last_s_ = tow_s;
    const int no_epoch_before = zwd_prior_->counters().no_epoch;
    const ZwdSeedDecision d = zwd_prior_->decide(tow_s, sd, config_.getInitialStd().troposphere);
    if (regional_wire_ && regional_wire_->fill.zwd != nullptr && zwd_prior_->counters().no_epoch > no_epoch_before) {
        const RegionalWireEvents& ev = regional_wire_->fill.events;
        if (ev.pair_ended && tow_s >= ev.pair_ended_s - 0.5) {
            ++regional_wire_->counts.seed_after_end;   // the pair ended (card RGW): not a missing network epoch
        } else {
            ++regional_wire_->counts.seed_missing;   // a missing network epoch on the wire: withheld, or not in it
            if (ev.withheldAt(tow_s)) ++regional_wire_->counts.seed_missing_withheld;
        }
    }
    if (!d.apply) return;
    const auto i = static_cast<Eigen::Index>(ti);
    Eigen::MatrixXd H = Eigen::MatrixXd::Zero(1, x.size());
    H(0, i) = 1.0;
    Eigen::VectorXd z(1);
    z(0) = d.value_m - x(i);
    Eigen::MatrixXd R(1, 1);
    R(0, 0) = d.sigma_m * d.sigma_m;
    kalman_filter_->applyPseudoObservation(H, z, R);
    log_manager_.getLogger("rt_engine")->info(
        "zwd_prior {}: value {:.4f} m sigma {:.4f} m; state before {:.4f} m sd {:.4f} m; neighbours {} {} {}"
        " (network sigma {:.4f} {:.4f} {:.4f} m)",
        d.reseed ? "reseed" : "first_use", d.value_m, d.sigma_m, x(i), sd,
        d.neighbours[0].empty() ? "-" : d.neighbours[0], d.neighbours[1].empty() ? "-" : d.neighbours[1],
        d.neighbours[2].empty() ? "-" : d.neighbours[2], d.neighbour_sigma_m[0], d.neighbour_sigma_m[1],
        d.neighbour_sigma_m[2]);
    if (d.rule_applied)
        log_manager_.getLogger("rt_engine")->info(
            "zwd_prior {}: sigma rule distance_height, sigma {:.5f} m = hypot(s(D) {:.5f} m at D {:.2f} km (bin {}), "
            "lever {:.3f} m km x slope sd = {:.5f} m)",
            d.reseed ? "reseed" : "first_use", d.sigma_m, d.terms.s_d_m, d.terms.d_km, d.terms.bin,
            d.terms.lever_m_km, d.terms.s_h_m);
}

/**
 * @brief Count one plane epoch for the regional wire (card RGW, measure only): the user's span, a missing network
 *        epoch split into withheld and not in the product, and the producer's re-anchor marks at active corrections.
 * @param gps_seconds  The epoch.
 * @param has_epoch    The table holds a network epoch for it.
 * @param dec          This epoch's decision (its active satellites).
 */
void RealTimeEngine::countRegionalPlaneEpoch_(double gps_seconds, bool has_epoch, const IonoFileDecision& dec) {
    if (std::isnan(regional_plane_first_s_)) regional_plane_first_s_ = gps_seconds;   // the station events' span
    regional_plane_last_s_ = gps_seconds;
    if (!regional_wire_ || regional_wire_->fill.iono == nullptr) return;   // the counts below: the wire only
    RegionalWireUser& wire = *regional_wire_;
    if (!has_epoch) {
        if (wire.fill.events.pair_ended && gps_seconds >= wire.fill.events.pair_ended_s - 0.5) {
            ++wire.counts.plane_after_end;   // the pair ended (card RGW): not a missing network epoch
        } else {
            ++wire.counts.plane_missing;
            if (wire.fill.events.withheldAt(gps_seconds)) ++wire.counts.plane_missing_withheld;
        }
    }
    std::set<std::string> active;
    for (const auto& r : dec.sats)
        if (r.active) active.insert(r.sat);
    regionalCountReanchor(wire.fill.events, gps_seconds, regional_plane_active_, active, wire.counts);
    regional_plane_active_ = std::move(active);
}

/**
 * @brief The regional pair's run-end lines (card RGW): the wire's events and the user's counts of them (a wire source
 *        armed), and each armed table's station events over the user's span (either source).
 * @param tag  The summary's tag.
 */
void RealTimeEngine::logRegionalWireRunEnd_(const char* tag) const {
    auto log = log_manager_.getLogger("rt_engine");
    if (regional_wire_)
        log->info("[{}] {}", tag,
                  regionalWireRunEndLine(regional_wire_->fill.events, regional_wire_->counts,
                                         regional_wire_->fill.iono != nullptr, regional_wire_->fill.zwd != nullptr));
    if (regional_wire_ && regional_wire_->growing)   // card RGW version 2
        log->info("[{}] {}", tag, regionalGrowingRunEndLine(regional_wire_->fill));
    const auto presence_between = [](const auto& epochs, const auto& names_of) {
        std::vector<std::vector<std::string>> presence;
        presence.reserve(epochs.size());
        for (const auto& [t, values] : epochs) presence.push_back(names_of(*values));
        return presence;
    };
    if (iono_file_ && !std::isnan(regional_plane_first_s_)) {
        const auto epochs = iono_file_->epochsBetween(regional_plane_first_s_, regional_plane_last_s_ + 1.0);   // [first, last]
        const auto presence = presence_between(epochs, [](const NetworkIonoEpoch& e) {
            std::vector<std::string> names;
            for (const auto& [station, sats] : e) names.push_back(station);
            return names;
        });
        log->info("[{}] {}", tag,
                  regionalStationEventsLine("plane", regionalStationEvents(config_.getNetworkConfig().closed_loop
                                                                               .iono_file_stations, presence)));
    }
    if (zwd_prior_ && !std::isnan(regional_seed_first_s_)) {
        const NetworkZwdFile& table = zwd_prior_->file();
        const auto epochs = table.epochsBetween(regional_seed_first_s_, regional_seed_last_s_ + 0.1);   // [first, last]
        const auto presence = presence_between(epochs, [&table](const std::vector<NetworkZwdValue>& values) {
            std::vector<std::string> names;
            for (const auto& v : values) names.push_back(table.stations()[v.station].name);
            return names;
        });
        log->info("[{}] {}", tag, regionalStationEventsLine("seed", regionalStationEvents(table.stationNames(), presence)));
    }
}

/**
 * @brief Network slant-ionosphere prior (ionosphere-weighted / BLUP).
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 2100-2163); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::applyNetworkIonoPrior(RtEpochContext& ctx) {
    const GnssTime& current_time = ctx.current_time;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    const double dt = ctx.dt;

    if (consume_network_iono_ && kalman_filter_ && state_manager_) {
        const auto& iw = config_.getIonosphereWeightingConfig();
        const SsrCorrectionStore& store = ssrStore();
        const Eigen::VectorXd x = state_manager_->getStateVector();
        const std::set<std::string>& frozen_pivots =
            state_manager_->getFrozenPivotSatellites();
        // Same-epoch supply only: reject a value the producer did not refresh this
        // epoch (its pierce point / STEC is stale), rather than trust it at the
        // tight per-LOS σ.  The producer pushes received_time == the epoch time.
        const double iono_max_age = (dt > 0.0) ? 0.5 * dt : 30.0;

        std::vector<int>    idx;    // iono-state column index
        std::vector<double> innov;  // network slant delay - current iono state (m)
        std::vector<double> var;    // per-row pseudo-obs variance (m^2)
        std::vector<System> cons;   // constellation, for the common-mode block

        for (const auto& obs : modeled_obs) {
            if (obs.elevation < iw.elevation_cutoff_deg) continue;
            const int iono_idx = state_manager_->getIonosphereIndex(obs.satellite);
            if (iono_idx < 0 || iono_idx >= static_cast<int>(x.size())) continue;
            if (frozen_pivots.count(obs.satellite) ||
                state_manager_->getStateVariance(iono_idx) <= 0.0) {
                continue;
            }
            const auto si = store.getSlantIono(obs.satellite, current_time, iono_max_age);
            if (!si || !(si->sigma_m > 0.0)) continue;
            double sg = iw.std_scale * si->sigma_m;   // consumer-side tightening knob
            // Floor the tightened σ so std_scale < 1 cannot drive the supplied iono prior
            // below the per-LOS representativeness floor (an over-tight prior locks the slant
            // iono to an under-observed SH value).  Gated by the producer toggle, so
            // byte-identical when off (T3f).
            if (config_.getNetworkConfig().iono_supply_formal_sigma)
                sg = std::max(iw.floor_m, sg);
            if (!(sg > 0.0)) continue;
            idx.push_back(iono_idx);
            innov.push_back(si->iono_m - x(iono_idx));
            var.push_back(sg * sg);
            cons.push_back(obs.system);
        }

        const int m = static_cast<int>(idx.size());
        if (m > 0) {
            const int n = static_cast<int>(x.size());
            Eigen::MatrixXd H = Eigen::MatrixXd::Zero(m, n);
            Eigen::VectorXd z(m);
            for (int k = 0; k < m; ++k) {
                H(k, idx[k]) = 1.0;
                z(k) = innov[k];
            }
            const double common_var = iw.common_mode_sigma_m * iw.common_mode_sigma_m;
            Eigen::MatrixXd R = Eigen::MatrixXd::Zero(m, m);
            for (int r = 0; r < m; ++r) {
                for (int c = 0; c < m; ++c)
                    if (cons[r] == cons[c]) R(r, c) = common_var;
                R(r, r) += var[r];
            }
            kalman_filter_->applyPseudoObservation(H, z, R);

            double sum_abs = 0.0;
            for (double e : innov) sum_abs += std::abs(e);
            log_manager_.getLogger("ionosphere")->debug(
                "Network iono prior: {} sats constrained, mean|innov|={:.3f} m", m,
                sum_abs / static_cast<double>(m));
        }
    }
}

/**
 * @brief The network's slant ionosphere from a network run's traces (network.closed_loop.iono_file).
 *
 * After the measurement update and the other pseudo-observations, before the integer search, so the
 * resolver sees the tightened float.  The satellites the user offers are those of the epoch's
 * modelled observations with a slant state; their corrections come from the network epoch's links
 * (ionoFileCorrections), the per-satellite events and the innovation test from the owner across
 * epochs (NetworkIonoConstraint::decide).  A satellite released on its innovation has its slant
 * variance (and rate variance, when estimated) reset before the rows are applied.  The rows are
 * between-satellite differences within a constellation, x_s - x_r = c_s - c_r, with covariance
 * D diag(sigma^2) D^T; the BSSD pivot's slant state is frozen (zero variance), so a row against
 * the pivot moves x_s alone and the pivot's state is never moved.  Self-gated on the
 * key (the reader exists only when it is on) and on an applied update.
 */
void RealTimeEngine::applyNetworkIonoFile_(RtEpochContext& ctx) {
    if (!iono_file_ || !ctx.update_applied || !kalman_filter_ || !state_manager_) return;
    const GnssTime& current_time = ctx.current_time;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    // The satellites the user offers: one entry per satellite with a slant state.
    const Eigen::VectorXd x = state_manager_->getStateVector();
    const std::set<std::string>& pivots = state_manager_->getFrozenPivotSatellites();
    static const std::set<std::string> kNoHeld;
    const std::set<std::string>& held = ambiguity_resolver_ ? ambiguity_resolver_->heldSatellites() : kNoHeld;
    std::vector<IonoFileUserSat> sats;
    std::map<std::string, IonoFileUserState> state;
    std::map<std::string, double> elevation;
    std::map<std::string, Eigen::Index> column;
    for (const auto& obs : modeled_obs) {
        if (state.count(obs.satellite)) continue;
        const int idx = state_manager_->getIonosphereIndex(obs.satellite);
        if (idx < 0 || idx >= static_cast<int>(x.size())) continue;
        IonoFileUserState st;
        st.x_m = x(idx);
        st.var_m2 = state_manager_->getStateVariance(idx);
        st.pivot = pivots.count(obs.satellite) > 0;
        st.held = held.count(obs.satellite) > 0;
        state[obs.satellite] = st;
        elevation[obs.satellite] = obs.elevation;
        column[obs.satellite] = idx;
        sats.push_back({ obs.satellite, obs.elevation });
    }
    // pivot_anchor: the held satellites' slant-state covariances, for the screen's covariance by state class.
    if (config_.getNetworkConfig().closed_loop.iono_file_pivot_anchor) {
        const Eigen::MatrixXd P = state_manager_->getCovariance();
        for (auto& [sat_i, st_i] : state) {
            if (!st_i.held || st_i.pivot) continue;
            for (const auto& [sat_j, st_j] : state)
                if (sat_j != sat_i && st_j.held && !st_j.pivot)
                    st_i.cov_m2[sat_j] = P(column.at(sat_i), column.at(sat_j));
        }
    }

    const double gps_seconds = TimeUtils::continuousGpsSeconds(current_time);
    const NetworkIonoEpoch* links = iono_file_->epochAt(gps_seconds);
    iono_file_constraint_.primeRowError(*iono_file_, gps_seconds, iono_file_offsets_);   // error_state, once
    const std::vector<IonoFileCorrection> corr =
        iono_file_constraint_.corrections(links, sats, iono_file_offsets_, gps_seconds);
    const IonoFileDecision dec = iono_file_constraint_.decide(corr, state, elevation);
    countRegionalPlaneEpoch_(gps_seconds, links != nullptr, dec);   // measure only (card RGW)
    const bool apply = !config_.getNetworkConfig().closed_loop.iono_file_measure_only;
    writeIonoFileTrace_(current_time, corr, state, elevation, dec, apply);
    if (!apply) return;   // measure only: formed, tested, counted and written, nothing applied
    for (const auto& sat : dec.refloat) {
        state_manager_->reinflateIonosphereVariance(sat, 0.0);       // to the initial slant variance
        state_manager_->reinflateIonosphereRateVariance(sat, 0.0);   // no-op without rate states
    }

    // error_state: the corrections' error states follow the passes (birth at a start, pruned at an end,
    // propagated over the step before the rows); births and prunes move the indices, so they are read again.
    const bool error_state = iono_file_constraint_.settings().error_state;
    std::map<std::string, Eigen::Index> error_column;
    Eigen::VectorXd x_rows = x;
    if (error_state) {
        std::set<std::string> keep;
        for (const auto& st : dec.row_error) keep.insert(st.sat);
        state_manager_->pruneIonoRowErrorStatesExcept(keep);
        for (const auto& st : dec.row_error) {
            if (st.start != IonoPassStart::None || state_manager_->getIonoRowErrorIndex(st.sat) < 0)
                state_manager_->birthIonoRowErrorState(st.sat, st.start != IonoPassStart::None
                                                                   ? st.birth_var_m2 : st.sbar_m * st.sbar_m);
            else if (st.propagate)
                state_manager_->propagateIonoRowErrorState(st.sat, st.phi, st.q_m2);
        }
        x_rows = state_manager_->getStateVector();
        for (auto& [sat, idx] : column) idx = state_manager_->getIonosphereIndex(sat);
        for (const auto& [sat, idx] : state_manager_->getIonoRowErrorStates())
            error_column[sat] = static_cast<Eigen::Index>(idx);
    }

    std::map<std::string, double> value, sigma;
    for (const auto& c : corr) {
        value[c.sat] = c.value_m;
        sigma[c.sat] = c.sigma_m;
    }
    Eigen::Index m = 0;
    for (const auto& rows : dec.rows) m += static_cast<Eigen::Index>(rows.sats.size());
    if (m > 0) {
        const IonoFileRowSystem sys =
            ionoFileRowSystem(dec.rows, value, sigma, column, x_rows, error_state ? &error_column : nullptr);
        kalman_filter_->applyPseudoObservation(sys.H, sys.z, sys.R);
    }

    auto log = log_manager_.getLogger("rt_engine");
    if (!dec.events.empty()) {
        std::string text;
        for (const auto& e : dec.events) text += (text.empty() ? "" : "; ") + e;
        log->info("IONOF tow={:.1f} {}", current_time.tow, text);
    }
    if (log->should_log(spdlog::level::debug)) {
        std::string text;
        for (const auto& rows : dec.rows) text += fmt::format(" {}:{}+{}", rows.constellation, rows.reference, rows.sats.size());
        log->debug("IONOF tow={:.1f} rows {}{}", current_time.tow, m, text);
    }
}

/**
 * @brief One row per offered satellite of the file corrections (logs/iono_file_trace.csv).
 *
 * The epoch's correction (its level is arbitrary per constellation), the user's slant state and
 * variance, the innovation against the constellation's centre and its bound, whether the satellite
 * is active and its row's reference, and whether rows are applied (0 in the measure-only form).  The
 * same-epoch form (network.closed_loop.iono_file_sigma_form "epoch") appends its own columns: the
 * test's scale, nu, the critical value, the spread (plane residual sd or pair MAD), the user's leverage, the plane's sites (the pair's
 * pool size), inside the hull, and the plane reference.
 */
void RealTimeEngine::writeIonoFileTrace_(const GnssTime& t, const std::vector<IonoFileCorrection>& corr,
                                         const std::map<std::string, IonoFileUserState>& state,
                                         const std::map<std::string, double>& elevation,
                                         const IonoFileDecision& dec, bool applied) {
    if (!iono_file_trace_) return;
    std::map<char, std::string> reference;
    for (const auto& rows : dec.rows) reference[rows.constellation] = rows.reference;
    std::map<std::string, const IonoFileSatResult*> result;
    for (const auto& r : dec.sats) result[r.sat] = &r;
    std::map<std::string, const IonoRowErrorStep*> steps;   // error_state
    for (const auto& st : dec.row_error) steps[st.sat] = &st;
    for (const auto& c : corr) {
        if (c.sat.empty()) continue;
        const auto st = state.find(c.sat);
        const auto el = elevation.find(c.sat);
        const auto rs = result.find(c.sat);
        const IonoFileSatResult* r = rs == result.end() ? nullptr : rs->second;
        const auto ref = reference.find(c.sat[0]);
        iono_file_trace_ << fmt::format("{},{:.3f},{},{:.2f},{:.2f},{},{},{:.5f},{:.5f},{:.3e},{:.4f},{:.5f},{:.5f},{},{},{},{}",
                                        t.week, t.tow, c.sat, el == elevation.end() ? 0.0 : el->second,
                                        c.elevation_net_deg, c.valid ? 1 : 0,
                                        c.valid ? "" : ionoFileCauseName(c.cause), c.value_m,
                                        st == state.end() ? 0.0 : st->second.x_m,
                                        st == state.end() ? 0.0 : st->second.var_m2, c.sigma_m,
                                        r ? r->innov_m : 0.0, r ? r->bound_m : 0.0, r && r->tested ? 1 : 0,
                                        r && r->active ? 1 : 0, ref == reference.end() ? "" : ref->second,
                                        applied ? 1 : 0);
        if (iono_file_constraint_.settings().sigma_form == IonoFileSigmaForm::Epoch)
            iono_file_trace_ << fmt::format(",{:.6f},{:.4f},{:.4f},{:.6f},{:.6f},{},{},{}", c.scale_m, c.nu, c.t_crit,
                                            c.spread_m, c.leverage_u, c.n_sites, c.inside ? 1 : 0, c.reference);
        if (iono_file_constraint_.settings().error_state) {
            const auto stp = steps.find(c.sat);
            const IonoRowErrorStep* st = stp == steps.end() ? nullptr : stp->second;
            const auto tau = iono_file_constraint_.rowError().tau(c.sat[0]);
            iono_file_trace_ << fmt::format(",{:.3f},{},{},{},{:.9f},{:.6e},{:.6f},{}", tau ? *tau : 0.0,
                                            st ? 1 : 0, st ? st->k : -1, st ? static_cast<int>(st->start) : -1,
                                            st ? st->phi : 0.0, st ? st->q_m2 : 0.0, st ? st->sbar_m : 0.0,
                                            st && st->apply ? 1 : 0);
        }
        if (iono_file_constraint_.settings().local)
            iono_file_trace_ << fmt::format(",{},{:.6f},{:.6f}", c.local ? 1 : 0, c.local_delta_m, c.sigma_plane_m);
        iono_file_trace_ << '\n';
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
        held_test_rows_.clear();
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

// ---------------------------------------------------------------------------
// The detached hold (estimation.ambiguity_resolution.detached_hold; card HRT, design (b))
// ---------------------------------------------------------------------------
//
// One float recursion that no fix touches; the integers in memory (filter/HeldMemory.hpp), one
// record per satellite against one anchor per (constellation, signal) group; the search run every
// epoch on the float conditioned on the memory, so it sees the state the held run carries; the fix
// it installs taken into the memory; the output formed every epoch as the float conditioned on the
// memory.  With estimation.ambiguity_resolution.hold_test the held set of each constellation is
// tested against the float before the search (measure: traced; act: a set above the level leaves
// the memory, a reset and never a repair) and a fix enters only if its own set is under the level.

namespace {

/// The members of a memory as "sat signal" strings (the closure counts).
std::set<std::string> heldMembers(const HeldMemory& m) {
    std::set<std::string> out;
    for (const auto& [key, g] : m.groups) {
        if (g.anchor.empty()) continue;
        out.insert(g.anchor + " " + g.signal);
        for (const auto& [sat, e] : g.sats) out.insert(sat + " " + g.signal);
    }
    return out;
}

/// The groups of one constellation copied from @p from into @p to (those of @p to removed first).
void restoreConstellation(HeldMemory& to, const HeldMemory& from, char c) {
    for (auto it = to.groups.begin(); it != to.groups.end();)
        it = it->second.constellation == c ? to.groups.erase(it) : std::next(it);
    for (const auto& [key, g] : from.groups)
        if (g.constellation == c) to.groups[key] = g;
}

}  // namespace

void RealTimeEngine::setFixingBarred(bool barred) {
    if (barred == fixing_barred_) return;
    fixing_barred_ = barred;
    fixing_bar_released_ = false;
}

bool RealTimeEngine::fixingBarredEpoch_(RtEpochContext& ctx) {
    if (!fixing_barred_) return false;
    ++n_fixing_barred_epochs_;
    if (fixing_bar_released_) return true;
    fixing_bar_released_ = true;
    // Every hold leaves: the held satellites' ambiguities re-floated at the reset sigma (all signals), their held
    // pairs forgotten, and the detached hold's memory emptied.  The float of the other satellites is left alone.
    std::set<std::string> sats;
    if (ambiguity_resolver_) sats = ambiguity_resolver_->heldSatellites();
    for (const auto& s : held_memory_.satellites()) sats.insert(s);
    const double reset_std = config_.getAmbiguityStd();
    int n_keys = 0;
    for (const auto& sat : sats) {
        std::vector<std::string> keys;
        for (const auto& [key, idx] : state_manager_->getAmbiguities()) {
            (void)idx;
            const auto parts = StateKeys::parseAmbiguityKey(key);
            if (parts && parts->satellite == sat) keys.push_back(key);
        }
        for (const auto& key : keys)
            if (state_manager_->resetAmbiguity(key, reset_std)) ++n_keys;
        noteAmbLevelDisturbed_(sat);
    }
    if (ambiguity_resolver_) ambiguity_resolver_->forgetHeldPairs(sats);
    held_memory_ = HeldMemory{};
    n_fixing_bar_released_ += static_cast<long long>(sats.size());
    std::string list;
    for (const auto& s : sats) list += (list.empty() ? "" : ",") + s;
    log_manager_.getLogger("rt_engine")->warn(
        "{}Refused product contract: fixing barred; {} held satellite(s) released ({} ambiguity key(s) re-floated at "
        "std {:.3f} m): {}", ctx.epoch_prefix, sats.size(), n_keys, reset_std, list.empty() ? "none" : list);
    return true;
}

void RealTimeEngine::heldForget_(const std::string& epoch_prefix) {
    const HeldForget f = heldMemoryForget(held_memory_, *state_manager_);
    held_counters_.left_restart += f.restarted;
    held_counters_.left_absent  += f.absent;
    held_counters_.left_emptied += f.emptied;
    held_counters_.rekeys       += f.rekeyed;
    if (f.left.empty()) return;
    auto log = log_manager_.getLogger("rt_engine");
    std::string list;
    for (const auto& e : f.left) list += (list.empty() ? "" : "; ") + e;
    log->info("{}HELDMEM leave: {} member(s) ({} restart, {} absent, {} emptied; {} anchor(s) re-keyed): {}",
              epoch_prefix, f.left.size(), f.restarted, f.absent, f.emptied, f.rekeyed, list);
}

void RealTimeEngine::heldTestAndRelease_(RtEpochContext& ctx) {
    const int mode = config_.getArHoldTest();
    if (mode == 0 || held_memory_.groups.empty()) {
        for (auto& [c, run] : held_above_run_) run = 0;
        return;
    }
    auto log = log_manager_.getLogger("rt_engine");
    const Eigen::VectorXd x = state_manager_->getStateVector();
    const Eigen::MatrixXd P = state_manager_->getCovariance();
    const double hv = config_.getArHoldVariance();
    Eigen::VectorXd xc;
    Eigen::MatrixXd Pc;
    conditionOnHeld(x, P, heldMemoryRows(held_memory_, *state_manager_), hv, xc, Pc);
    const double pos_q = heldPositionForm(x, P, xc, Pc, static_cast<int>(state_manager_->getPositionIndex()));
    const double t_s = TimeUtils::continuousGpsSeconds(ctx.current_time);
    std::set<char> tested;
    for (const HeldSetTest& t : heldMemoryTest(held_memory_, *state_manager_, x, P, kHoldTestAlpha)) {
        tested.insert(t.constellation);
        ++held_counters_.test_evaluations;
        int& run = held_above_run_[t.constellation];
        const bool above = t.above();
        if (above) {
            ++held_counters_.test_above;
            if (run == 0) ++held_counters_.crossings_1;
            if (++run == 10) ++held_counters_.crossings_10;
        } else {
            run = 0;
        }
        HeldTestTraceRow row{ "test", t.constellation, held_memory_.memberCount(t.constellation), t.rows, t.T,
                              t.level, pos_q, t.worst_w, t.worst_sat, t.worst_signal };
        held_test_rows_.push_back(row);
        if (!above || mode != 2) continue;
        // Act: the constellation's held set leaves the memory (a reset, not a repair).
        HeldReleaseOpen rel;
        rel.constellation = t.constellation;
        rel.t_s = t_s;
        restoreConstellation(rel.released, held_memory_, t.constellation);
        const int n_members = held_memory_.memberCount(t.constellation);
        restoreConstellation(held_memory_, HeldMemory{}, t.constellation);
        held_counters_.left_release += n_members;
        ++held_counters_.releases;
        held_releases_open_.push_back(std::move(rel));
        row.event = "release";
        held_test_rows_.push_back(row);
        run = 0;
        log->info("{}HELDREL release {}: {} member(s), T {:.2f} above {:.2f} ({} rows); worst {} {} w {:+.2f}; "
                  "position form {:.2f}", ctx.epoch_prefix, t.constellation, n_members, t.T, t.level, t.rows,
                  t.worst_sat, t.worst_signal, t.worst_w, pos_q);
    }
    for (auto& [c, run] : held_above_run_)
        if (!tested.count(c)) run = 0;
}

AmbiguityResolution RealTimeEngine::resolveDetached_(RtEpochContext& ctx, const std::map<std::string, int>& wl_ambs,
                                                     const std::map<std::string, double>& wl_fracs,
                                                     const std::map<std::string, WlArcQuality>& wl_quality) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const double hv = config_.getArHoldVariance();
    const Eigen::VectorXd x = state_manager_->getStateVector();
    const Eigen::MatrixXd P = state_manager_->getCovariance();

    // The search reads the float conditioned on the memory: the state the held run carries.
    StateManager conditioned(*state_manager_);
    {
        Eigen::VectorXd xc;
        Eigen::MatrixXd Pc;
        conditionOnHeld(x, P, heldMemoryRows(held_memory_, *state_manager_), hv, xc, Pc);
        conditioned.setStateVector(xc);
        conditioned.setCovariance(Pc);
    }
    ambiguity_resolver_->setHeldMemory(&held_memory_);   // the census counts from the memory
    AmbiguityResolution ar_result =
        ambiguity_resolver_->resolve(conditioned, ctx.modeled_obs, wl_ambs, wl_fracs, wl_quality);
    last_ar_ran_ = true;
    last_ar_result_ = ar_result;
    ++held_counters_.searches;
    if (!ar_result.success && !ar_result.state_written) return ar_result;
    if (ar_result.success)
        log->info("{}AR: fixed {}/{} ambs, ratio={:.2f} (detached hold: into the memory)",
                  epoch_prefix, ar_result.num_fixed, ar_result.num_candidates, ar_result.ratio);

    // Take the fix into a copy of the memory; the entry test of each constellation it touched.
    const PppUtils& utils = ppp_model_->pppUtils();
    const HeldWavelengthFn lambda = [&utils](const std::string& sat, const std::string& sig) {
        return utils.getWavelength(systemOfSat(sat), sig, sat);
    };
    HeldMemory tentative = held_memory_;
    const HeldHarvest h = heldMemoryHarvest(tentative, *state_manager_, ar_result.fixed_state,
                                            ar_result.fixed_covariance, hv, lambda);
    held_counters_.changed += h.changed;
    held_counters_.islands += h.islands;
    const int mode = config_.getArHoldTest();
    if (mode != 0 && (h.joined > 0 || h.changed > 0)) {
        std::set<char> touched;
        for (const auto& js : h.joined_sats) touched.insert(js.empty() ? 'G' : js[0]);
        if (h.changed > 0)
            for (const auto& [key, g] : tentative.groups) touched.insert(g.constellation);
        for (const HeldSetTest& t : heldMemoryTest(tentative, *state_manager_, x, P, kHoldTestAlpha)) {
            if (!touched.count(t.constellation)) continue;
            ++held_counters_.entry_tests;
            const bool above = t.above();
            if (above) ++held_counters_.entry_above;
            const bool refuse = above && mode == 2;
            held_test_rows_.push_back(HeldTestTraceRow{ refuse ? "entry_refused" : "entry", t.constellation,
                                                        tentative.memberCount(t.constellation), t.rows, t.T,
                                                        t.level, 0.0, t.worst_w, t.worst_sat, t.worst_signal });
            if (!refuse) continue;
            restoreConstellation(tentative, held_memory_, t.constellation);
            log->info("{}HELDREL entry refused {}: T {:.2f} above {:.2f} ({} rows); worst {} {} w {:+.2f}",
                      epoch_prefix, t.constellation, t.T, t.level, t.rows, t.worst_sat, t.worst_signal, t.worst_w);
        }
    }
    const std::set<std::string> before = heldMembers(held_memory_);
    const std::set<std::string> after  = heldMembers(tentative);
    std::vector<std::string> joined;
    for (const auto& mbr : after)
        if (!before.count(mbr)) joined.push_back(mbr);
    held_counters_.joined += static_cast<long long>(joined.size());
    if (!joined.empty()) ++held_counters_.fixes_taken;
    held_memory_ = std::move(tentative);
    if (!joined.empty()) {
        std::string list;
        for (const auto& e : joined) list += (list.empty() ? "" : "; ") + e;
        log->info("{}HELDMEM join: {} member(s): {}", epoch_prefix, joined.size(), list);
    }
    heldNoteReturns_(TimeUtils::continuousGpsSeconds(ctx.current_time), epoch_prefix);
    return ar_result;
}

void RealTimeEngine::heldNoteReturns_(double t_s, const std::string& epoch_prefix) {
    if (held_releases_open_.empty()) return;
    auto log = log_manager_.getLogger("rt_engine");
    for (auto it = held_releases_open_.begin(); it != held_releases_open_.end();) {
        if (it->t_first_member < 0.0 && held_memory_.memberCount(it->constellation) > 0) it->t_first_member = t_s;
        // Compare every pair of released satellites that are both members again, group by group.
        int compared = 0, differ = 0;
        for (const auto& [key, old_g] : it->released.groups) {
            const auto ng = held_memory_.groups.find(key);
            if (ng == held_memory_.groups.end()) continue;
            std::vector<std::string> both;
            if (ng->second.holds(old_g.anchor)) both.push_back(old_g.anchor);
            for (const auto& [sat, e] : old_g.sats)
                if (ng->second.holds(sat)) both.push_back(sat);
            for (std::size_t a = 1; a < both.size(); ++a) {
                const int d_old = old_g.integerOf(both[a]) - old_g.integerOf(both[0]);
                const int d_new = ng->second.integerOf(both[a]) - ng->second.integerOf(both[0]);
                ++compared;
                if (d_old != d_new) ++differ;
            }
        }
        if (compared == 0) { ++it; continue; }
        const bool same = differ == 0;
        ++(same ? held_counters_.after_same : held_counters_.after_other);
        const double without = (it->t_first_member - it->t_s) / 60.0;
        held_counters_.minutes_without_hold += without;
        log->info("{}HELDREL return {}: {} after {:.1f} min ({} of {} pair(s) differ); first member again after "
                  "{:.1f} min", epoch_prefix, it->constellation, same ? "after_same" : "after_other",
                  (t_s - it->t_s) / 60.0, differ, compared, without);
        it = held_releases_open_.erase(it);
    }
}

void RealTimeEngine::formHeldOutput_() {
    const Eigen::VectorXd x = state_manager_->getStateVector();
    const Eigen::MatrixXd P = state_manager_->getCovariance();
    conditionOnHeld(x, P, heldMemoryRows(held_memory_, *state_manager_), config_.getArHoldVariance(), held_fix_x_,
                    held_fix_P_);
    held_fix_valid_ = true;
    ++held_counters_.epochs;
    if (!held_memory_.groups.empty()) ++held_counters_.epochs_any_held;
}

void RealTimeEngine::heldView_(Eigen::VectorXd& x, Eigen::MatrixXd& P) const {
    HeldMemory continuous = held_memory_;
    heldMemoryForget(continuous, *state_manager_);
    const Eigen::VectorXd xf = state_manager_->getStateVector();
    const Eigen::MatrixXd Pf = state_manager_->getCovariance();
    conditionOnHeld(xf, Pf, heldMemoryRows(continuous, *state_manager_), config_.getArHoldVariance(), x, P);
}

std::string RealTimeEngine::detachedHoldRunEndLine() const {
    const DetachedHoldCounters& c = held_counters_;
    const long long at_end = held_memory_.memberCount();
    const long long left = c.left_restart + c.left_absent + c.left_emptied + c.left_release;
    const bool closed = c.joined == left + at_end;
    const char* mode = config_.getArHoldTest() == 2 ? "act" : (config_.getArHoldTest() == 1 ? "measure" : "off");
    return fmt::format(
        "Detached hold: {} epochs, {} with a member ({:.1f} %); {} searches on the conditioned float, {} fixes taken; "
        "members {} joined, {} integers moved, {} islands not taken; left {} restart, {} absent, {} emptied, {} "
        "released; {} anchors re-keyed; {} held at the end; closure {} = {} + {} {}; hold test {}: {} sets tested, {} "
        "above (alpha 1e-5), crossings {} (one epoch) and {} (ten epochs), {} releases ({} after_same, {} "
        "after_other, {} not returned, {:.1f} min without a member over the returned), entry {} tested, {} above",
        c.epochs, c.epochs_any_held,
        c.epochs > 0 ? 100.0 * static_cast<double>(c.epochs_any_held) / static_cast<double>(c.epochs) : 0.0,
        c.searches, c.fixes_taken, c.joined, c.changed, c.islands, c.left_restart, c.left_absent, c.left_emptied,
        c.left_release, c.rekeys, at_end, c.joined, left, at_end, closed ? "(holds)" : "(FAILS)", mode,
        c.test_evaluations, c.test_above, c.crossings_1, c.crossings_10, c.releases, c.after_same, c.after_other,
        held_releases_open_.size(), c.minutes_without_hold, c.entry_tests, c.entry_above);
}

void RealTimeEngine::logArFixQualitySummary(const char* tag) const {
    if (ppp_model_)   // silent with the ocean tide loading off
        logOceanTideSource(log_manager_.getLogger("rt_engine"), fmt::format("[{}] ", tag),
                           ppp_model_->getGeometry().oceanTideSource());
    if (config_.getPhaseScaleMeasure())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, float_phase_scale_.runEndLine());
    if (iono_file_)   // silent unless network.closed_loop.iono_file
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, iono_file_constraint_.runEndLine());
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
    if (!ambiguity_resolver_) return;   // ar_mode 0: no resolver, no line
    log_manager_.getLogger("rt_engine")->info("[{}] {}", tag,
                                              ambiguity_resolver_->fixQualityRunEndLine());
    if (detachedHoldActive())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag, detachedHoldRunEndLine());
    if (ambiguity_resolver_->unheldSearchActive())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info("[{}] {}", tag,
                                                  ambiguity_resolver_->unheldSearchRunEndLine());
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
            "(band5_unsettled_response)", tag, band5_unsettled_sat_epochs_, band5_unsettled_entered_,
            band5_unsettled_left_);
    if (config_.ssrUnsettledPhaseOut())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info(
            "[{}] Unsettled-phase rule: {} phase rows left out; {} signals left, {} returned "
            "(processing.ssr_unsettled_phase_out)", tag, unsettled_phase_rows_, unsettled_phase_entered_,
            unsettled_phase_left_);
    if (config_.ssrDropUnrecordedThirdSignal())   // silent unless armed
        log_manager_.getLogger("rt_engine")->info(
            "[{}] Third-signal rule: {} observables removed for a missing phase-bias record, on {} satellite-epochs "
            "(processing.ssr_drop_unrecorded_third_signal)", tag, third_signal_removed_, third_signal_sat_epochs_);
}

// The phase-colour column's per-satellite run statistics (documented in RealTimeEngine.hpp).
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

// The phase-colour column per satellite at run end (documented in RealTimeEngine.hpp).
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
// same ambiguity_std, that the reset_disc path in RealTimeEngineSsrBreaks.cpp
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

} // namespace GnssProcessor
