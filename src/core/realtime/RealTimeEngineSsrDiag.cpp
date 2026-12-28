/**
 * @file RealTimeEngineSsrDiag.cpp
 * @brief Consumer-side SSR observability seams for RealTimeEngine::processEpoch.
 *
 * Diagnostics only: none of these functions mutates estimator state.  The two
 * seams run before the broadcast-grade drop, so satellites the precise solution
 * discards still appear in the census and the trace.  The per-satellite readout
 * of the consumer trace (traceConsumerSat_) runs at the epoch tail instead; see its section.
 */

#include "realtime/RealTimeEngine.hpp"
#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"
#include "filter/AmbiguityResolverStages.hpp"   // isHeldDdVariance
#include "filter/KalmanFilter.hpp"     // KalmanFilter::covAudit (processing.cov_audit)
#include "filter/StateKeySchema.hpp"   // StateKeys::makeAmbiguityKey
#include "math/TimeUtils.hpp"
#include "measurement/ObservationEquation.hpp"   // kSatBiasSign
#include "products/SsrCorrectionStore.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <fmt/format.h>

namespace GnssProcessor {

/**
 * @brief One-line per-epoch SSR coverage summary: whether corrections are arriving
 *        and whether they are applied.
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 1130-1144); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::logSsrCoverage(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const GnssTime& current_time = ctx.current_time;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    if (config_.realtimeUsesLiveOrbitClockSource()) {
        std::vector<std::string> sats;
        sats.reserve(modeled_obs.size());
        size_t n_cm = 0;
        for (const auto& o : modeled_obs) {
            sats.push_back(o.satellite);
            if (!o.broadcast_only) ++n_cm;
        }
        const auto cov = ssrStore().coverageFor(sats, current_time);
        log->info("{}SSR coverage: {} sats | clk-applied {}/{} | in-store orb {}/{} "
                  "clk {}/{} cbias {}/{} pbias {}/{}",
                  epoch_prefix, cov.total, n_cm, cov.total,
                  cov.orbit, cov.total, cov.clock, cov.total,
                  cov.code_bias, cov.total, cov.phase_bias, cov.total);
    }
}

/**
 * @brief L10 consumer-side SSR-application trace (network.trace_ssr_consumer).
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 1156-1225); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::traceSsrConsumer(RtEpochContext& ctx) {
    const GnssTime& current_time = ctx.current_time;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    if (ssr_consumer_trace_.is_open()) {
        const auto& store = ssrStore();
        const double now_s = TimeUtils::continuousGpsSeconds(current_time);
        // Mirror the apply-site windows (RTA-9(b)): with the clock stale-hold rung
        // armed, the clock/URA lookups accept the same widened window the apply
        // gate uses, and the recomputed r_add_var grows with the true dt as the
        // URA channel does at the apply site.  The rung's fallback-q² term for
        // satellites without a URA is not included here; those rows are the ones
        // with clk_applied set and a blank ura_m.
        const double ssr_max_age = SsrCorrectionStore::clockHoldWindow(
            config_.getSsrMaxAge(), config_.getSsrClockStaleHoldFactor());
        const bool   consume_ura = config_.networkConsumeUra();
        const double ura_q2 = config_.networkUraStalenessQ2();
        const bool   bias_age_on = config_.enableSsrBiasMaxAge();
        const double bias_limit = config_.getSsrBiasMaxAge() * config_.getSsrBiasStaleHoldFactor();
        for (const auto& obs : modeled_obs) {
            const std::string& sat = obs.satellite;
            auto& o = ssr_consumer_trace_;
            o << current_time.week << ',' << fmt::format("{:.3f}", current_time.tow) << ','
              << sat << ',';
            const auto ep = store.getSsrEpoch(sat);
            double ssr_dt = 0.0; bool have_ep = false;
            if (ep) { ssr_dt = now_s - TimeUtils::continuousGpsSeconds(*ep); have_ep = true;
                      o << fmt::format("{:.3f}", ssr_dt); }
            o << ',';
            o << (obs.broadcast_only ? 0 : 1) << ',';                       // clk_applied (whether the clock was actually applied)
            const auto oc = store.getOrbitClock(sat, current_time, ssr_max_age);
            if (oc && oc->has_clock) o << fmt::format("{:.4f}", oc->c0);
            o << ',';
            const auto ura = store.getUra(sat, current_time, ssr_max_age);
            if (ura) o << fmt::format("{:.4f}", *ura);
            o << ',';
            double add_var = 0.0;   // recomputed R-inflation (0 when consume_ura off / no URA)
            if (consume_ura && ura) {
                add_var = (*ura) * (*ura);
                if (ura_q2 > 0.0 && have_ep && ssr_dt > 0.0)
                    add_var += ura_q2 * ssr_dt * ssr_dt * ssr_dt / 3.0;   // == MeasurementModel apply site
            }
            o << fmt::format("{:.6e}", add_var) << ',';
            const auto pbt = store.getPhaseBiasTime(sat);
            if (pbt) o << fmt::format("{:.3f}", now_s - TimeUtils::continuousGpsSeconds(*pbt));
            o << ',';
            int n_pb = 0;
            int pb_disc_max = std::numeric_limits<int>::min();
            int cb_disc_max = std::numeric_limits<int>::min();
            for (const auto& kv : obs.modeled) {              // mirror the A5 tracked-signal filter
                const std::string& code = kv.first;
                if (code.empty() || isIonoFreePairLabel(code)) continue;
                if (obsTypeOf(code) == ObsType::Phase) {
                    auto pb = bias_age_on ? store.getPhaseBias(sat, code, current_time, bias_limit)
                                          : store.getPhaseBias(sat, code);
                    if (pb) { ++n_pb; pb_disc_max = std::max(pb_disc_max, pb->discontinuity_counter); }
                } else if (obsTypeOf(code) == ObsType::Code) {
                    auto d = store.getCodeBiasDiscontinuity(
                        sat, code, current_time,
                        bias_age_on ? bias_limit : std::numeric_limits<double>::max());
                    if (d) cb_disc_max = std::max(cb_disc_max, *d);
                }
            }
            o << n_pb << ',';
            const auto cd = store.getClockDiscontinuity(sat);
            if (cd) o << *cd;                                              // blank on nullopt
            o << ',';
            if (pb_disc_max != std::numeric_limits<int>::min()) o << pb_disc_max;
            o << ',';
            if (cb_disc_max != std::numeric_limits<int>::min()) o << cb_disc_max;
            o << ',';
            o << (n_pb > 0 ? 1 : 0) << '\n';                              // pb_fresh
        }
    }
}

// ---------------------------------------------------------------------------
// Per-satellite readout of the closed-loop consumer's own epoch
// ---------------------------------------------------------------------------
//
// Added after the seam cut (not a relocation).  The two seams above run before
// the broadcast-grade drop because they report what arrived.  traceConsumerSat_
// reports what the consumer did, so it runs at the processEpoch tail, after the
// update, the constraints, AR and the ambiguity level check; only the epoch stamp
// and the state snapshot follow it.  The states it reads must be the committed
// ones, so that a declared reset appears as variance re-inflation in the row of
// the epoch that applied it.
//
// Purpose (docs/record/refound/EV6_hour6_decouple_event_2026-09-15.md §9 item 1):
// closed_loop_trace.csv carries position and n_sats only, so from it a
// consumer-side float re-convergence cannot be separated from the slant-iono half
// of the RF-0b applied pair, and an undeclared wire step arriving at the consumer
// is not visible.
//
// Measure-only.  Every read is a const lookup into state the epoch has already
// committed; nothing is written back, so the consumer's solve is byte-identical
// with the knob armed.

/// Record what a reaction (an SSR datum-break reaction or the level check)
/// did to one key, for this epoch's rows.  @p key is
/// "<sat>|<signal>" for the phase/code-bias reactions and "<sat>|CLK" for the
/// clock one; the declared level step writes "<sat>|LVL" and the broadcast-baseline
/// jump "<sat>|EPH", which no row reads.  Repeated actions on one key in one epoch
/// are joined with ';'.  No-op unless armed.
void RealTimeEngine::noteConsumerSatEvent_(const std::string& key, const char* action) {
    if (!consumer_trace_.armed) return;   // unarmed: not even a map write
    auto& slot = consumer_trace_.events[key];
    if (slot.empty()) slot = action;
    else { slot += ';'; slot += action; }
}

/// Harvest this epoch's per-(sat, raw phase signal) rows into
/// consumer_trace_.rows.  Runs at the processEpoch tail
/// (post-update, post-AR) so the states and residuals it reads are the
/// committed ones; no-op unless consumer_trace_.armed.
void RealTimeEngine::traceConsumerSat_(RtEpochContext& ctx) {
    if (!consumer_trace_.armed) return;

    const GnssTime& current_time = ctx.current_time;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    // The measurement model reads code/phase biases from the bias-routed store;
    // the geometry/corrections read the satellite clock from the clock-routed
    // one.  Under the closed-loop harness's default profile
    // (consume_clock == consume_bias == true) they are the same object, but a
    // clock-on/bias-off profile splits them, and a row that read the wrong one
    // would report a correction the consumer never applied.
    const SsrCorrectionStore& bias_store = ssrStore();
    const SsrCorrectionStore& clk_store =
        clock_store_override_ ? *clock_store_override_ : bias_store;

    // Mirror the apply-site staleness windows exactly (the same construction the
    // L10 trace above uses), so a correction rejected by the age gate reads blank
    // here: the row then means "the consumer applied nothing", not "it applied zero".
    const double ssr_max_age = SsrCorrectionStore::clockHoldWindow(
        config_.getSsrMaxAge(), config_.getSsrClockStaleHoldFactor());
    const bool   bias_age_on = config_.enableSsrBiasMaxAge();
    const double bias_limit  = config_.getSsrBiasMaxAge() * config_.getSsrBiasStaleHoldFactor();

    // Row-aligned (sat, signal) -> pre-fit innovation / post-fit residual from the
    // committed update.  meas_update is per-epoch transport (RtEpochContext) and
    // does not outlive the epoch, so this harvest runs in the engine rather than
    // in the network seam that writes the file.  An epoch whose update did not
    // commit leaves both maps empty and every residual column blank.
    std::map<std::string, double> innov_of, resid_of;
    // The between-satellite code and phase rows of a differenced consumer, keyed "<sat>|<signal>" by the non-pivot
    // satellite: (pivot, innovation, residual, root of the row's variance).
    struct SdRow { std::string pivot; double innov{ 0.0 }, res{ 0.0 }, sigma{ 0.0 }; };
    std::map<std::string, SdRow> sd_of;
    // A pair's label repeats on its code and phase rows of every signal, which the update writes next to each
    // other: the label is split once per run of equal labels, and a row with the same label reuses that split.
    std::string split_label;
    SatPairId split_pair;
    if (ctx.update_applied) {
        const auto& mu = ctx.meas_update;
        const auto n_lbl = static_cast<Eigen::Index>(
            std::min(mu.satellite_ids.size(), mu.signal_types.size()));
        for (Eigen::Index i = 0; i < n_lbl; ++i) {
            const std::size_t u = static_cast<std::size_t>(i);
            // BSSD / DD rows are labelled "<sat_i>-<sat_p>" and are not a
            // single-satellite quantity; skip them rather than attribute a
            // differenced residual to one satellite.  (This consumer is
            // undifferenced on the RF-0hv posture, so nothing is skipped there.)
            const std::string& sat = mu.satellite_ids[u];
            if (hasSatPairSeparator(sat)) {
                const std::string& sig = mu.signal_types[u];
                if (sig.empty() || (sig[0] != 'C' && sig[0] != 'L') || i >= mu.innovations.size() ||
                    i >= mu.residuals.size())
                    continue;
                if (sat != split_label) {   // a label with a separator is never empty, so the first row splits
                    split_pair = SatPairId::splitAtFirstDash(sat);
                    split_label = sat;
                }
                const SatPairId& pair = split_pair;
                double var = 0.0;
                if (mu.R_full.rows() > i && mu.R_full.cols() > i) var = mu.R_full(i, i);
                else if (mu.R_v.size() > i) var = mu.R_v(i);
                sd_of[pair.primary + "|" + sig] =
                    SdRow{ pair.reference, mu.innovations(i), mu.residuals(i), std::sqrt(std::max(var, 0.0)) };
                continue;
            }
            const std::string k = sat + "|" + mu.signal_types[u];
            if (i < mu.innovations.size()) innov_of[k] = mu.innovations(i);
            if (i < mu.residuals.size())   resid_of[k] = mu.residuals(i);
        }
    }

    // The detached hold reports its output (the float conditioned on the held integers).
    const bool held_out = held_.fix_valid && detachedHoldActive()
                       && held_.fix_x.size() == static_cast<Eigen::Index>(state_manager_->getStateSize());
    const Eigen::VectorXd x = held_out ? held_.fix_x : state_manager_->getStateVector();
    auto stateAt = [&](int idx, double& v, double& var) {
        if (idx < 0 || idx >= static_cast<int>(x.size())) return false;
        v   = x(idx);
        var = held_out ? held_.fix_P(idx, idx) : state_manager_->getStateVariance(idx);
        return true;
    };

    // The phase against the model at the final state (ConsumerSatRow::PhaseMisfit), a differenced consumer's alone.
    const auto& references = meas_model_->getBssdPivotSatellites();
    const bool phase_misfit = ctx.update_applied && !sd_of.empty();
    const bool apply_bias = config_.getProcessingMode() != ProcessingMode::PPP_RTK_Network;
    const Eigen::Vector3d final_position = getPosition();
    const double colour_zen_m = config_.userPhaseColourState() ? config_.userColourSigmaZenM() : 0.0;

    for (const auto& obs : modeled_obs) {
        const std::string& sat = obs.satellite;
        if (sat.empty()) continue;

        // n_sig first: the row-level count of raw phase signals (keys without '_')
        // this satellite contributes, so a reader can tell a one-band epoch from a
        // two-band one without grouping the whole file.
        int n_sig = 0;
        for (const auto& kv : obs.modeled) {
            const std::string& c = kv.first;
            if (c.size() >= 2 && obsTypeOf(c) == ObsType::Phase && !isIonoFreePairLabel(c)) ++n_sig;
        }
        if (n_sig == 0) continue;

        // Per-satellite quantities, resolved once and repeated on the satellite's rows.
        const auto oc = clk_store.getOrbitClock(sat, current_time, ssr_max_age);
        const bool   have_clk = static_cast<bool>(oc) && oc->has_clock;
        const double clk_m    = have_clk ? oc->c0 : 0.0;
        const auto   clk_disc = clk_store.getClockDiscontinuity(sat);
        const auto   ev_clk   = consumer_trace_.events.find(sat + "|CLK");

        double iono_v = 0.0, iono_var = 0.0;
        const bool have_iono =
            stateAt(state_manager_->getIonosphereIndex(sat), iono_v, iono_var);

        for (const auto& kv : obs.modeled) {
            const std::string& sig = kv.first;
            if (sig.size() < 2 || obsTypeOf(sig) != ObsType::Phase) continue;      // phase only
            if (isIonoFreePairLabel(sig)) continue;                     // raw signal only

            ConsumerSatRow r;
            r.sat = sat;
            r.sig = sig;
            r.elev_deg = obs.elevation;
            r.n_sig = n_sig;

            // The code signal with the same band and attribute ("L1W" -> "C1W"),
            // only when the epoch carries it.  The satellite code bias and the
            // slant ionosphere are the RF-0b pair a consumer applies together,
            // so they belong on one row.
            std::string code_sig = "C" + sig.substr(1);
            if (obs.modeled.find(code_sig) == obs.modeled.end()) code_sig.clear();
            r.code_sig = code_sig;

            r.have_clk = have_clk; r.clk_m = clk_m;
            if (clk_disc) { r.have_clk_disc = true; r.clk_disc = *clk_disc; }

            // The phase bias the model applied this epoch, read the way the model
            // reads it (MeasurementModel ssr_bias_term: gated when the staleness
            // gate is on, ungated otherwise).
            const auto pb = bias_age_on
                ? bias_store.getPhaseBias(sat, sig, current_time, bias_limit)
                : bias_store.getPhaseBias(sat, sig);
            if (pb) {
                r.have_pb = true; r.pb_m = pb->bias_m;
                r.have_pb_disc = true; r.pb_disc = pb->discontinuity_counter;
            }

            if (!code_sig.empty()) {
                const bool cb_present = bias_age_on
                    ? bias_store.hasCodeBias(sat, code_sig, current_time, bias_limit)
                    : bias_store.hasCodeBias(sat, code_sig);
                if (cb_present) {
                    r.have_cb = true;
                    r.cb_m = bias_age_on
                        ? bias_store.getCodeBias(sat, code_sig, current_time, bias_limit)
                        : bias_store.getCodeBias(sat, code_sig);
                }
                const auto cbd = bias_store.getCodeBiasDiscontinuity(
                    sat, code_sig, current_time,
                    bias_age_on ? bias_limit : std::numeric_limits<double>::max());
                if (cbd) { r.have_cb_disc = true; r.cb_disc = *cbd; }
            }

            // What the consumer did with each declaration this epoch: invariant
            // #7's re-coupling edge, read from the consumer's side.
            {
                const auto it = consumer_trace_.events.find(sat + "|" + sig);
                if (it != consumer_trace_.events.end()) r.ev_pb = it->second;
            }
            if (!code_sig.empty()) {
                const auto it = consumer_trace_.events.find(sat + "|" + code_sig);
                if (it != consumer_trace_.events.end()) r.ev_cb = it->second;
            }
            if (ev_clk != consumer_trace_.events.end()) r.ev_clk = ev_clk->second;

            {
                const auto it = innov_of.find(sat + "|" + sig);
                if (it != innov_of.end()) { r.have_innov_phase = true;
                                            r.innov_phase_m = it->second; }
            }
            {
                const auto it = resid_of.find(sat + "|" + sig);
                if (it != resid_of.end()) { r.have_res_phase = true;
                                            r.res_phase_m = it->second; }
                const auto kt = sd_of.find(sat + "|" + sig);
                if (kt != sd_of.end()) {
                    r.have_sd_phase = true;
                    r.sd_pivot = kt->second.pivot;
                    r.sd_innov_phase_m = kt->second.innov;
                    r.sd_res_phase_m = kt->second.res;
                    r.sd_sigma_phase_m = kt->second.sigma;
                }
            }
            if (!code_sig.empty()) {
                const auto it = innov_of.find(sat + "|" + code_sig);
                if (it != innov_of.end()) { r.have_innov_code = true;
                                            r.innov_code_m = it->second; }
                const auto jt = resid_of.find(sat + "|" + code_sig);
                if (jt != resid_of.end()) { r.have_res_code = true;
                                            r.res_code_m = jt->second; }
                const auto kt = sd_of.find(sat + "|" + code_sig);
                if (kt != sd_of.end()) {
                    r.have_sd_code = true;
                    r.sd_pivot = kt->second.pivot;
                    r.sd_innov_code_m = kt->second.innov;
                    r.sd_res_code_m = kt->second.res;
                    r.sd_sigma_code_m = kt->second.sigma;
                }
            }

            r.have_amb = stateAt(state_manager_->getAmbiguityIndex(
                                     StateKeys::makeAmbiguityKey(sat, sig)),
                                 r.amb_m, r.amb_var);
            r.have_iono = have_iono; r.iono_m = iono_v; r.iono_var = iono_var;

            if (phase_misfit && r.have_amb && (pb || !apply_bias)) {
                const auto ref = references.find(systemName(obs.system));
                const auto observed = obs.observed.find(sig);
                const auto variance = obs.variances.find(sig);
                ConsumerSatRow::PhaseMisfit& m = r.omc;
                m.reference = ref != references.end() && ref->second == sat;
                m.system = obs.system;
                m.freq_hz = nominalCarrierFrequencyOfDigitHz(obs.system, sig[1]);
                m.usable = m.freq_hz > 0.0 && observed != obs.observed.end() && variance != obs.variances.end()
                           && (m.reference
                               || (r.have_sd_phase && isHeldDdVariance(r.amb_var, config_.getArHoldVariance())));
                if (m.usable) {
                    m.value_m = observed->second - kv.second - (apply_bias ? kSatBiasSign * r.pb_m : 0.0) - r.amb_m
                                + obs.los.dot(final_position - obs.rx_pos_linearization);
                    m.var_m2 = variance->second;
                    const double e = std::max(obs.elevation, config_.userColourElevFloorDeg()) * Constants::PI / 180.0;
                    m.colour_var_m2 = colour_zen_m > 0.0 ? std::pow(colour_zen_m / std::sin(e), 2) : 0.0;
                    m.azim_deg = obs.azimuth;
                    m.mf_wet = obs.mf_w;
                }
            }

            consumer_trace_.rows.push_back(std::move(r));
        }
    }
}

// ---------------------------------------------------------------------------
// Covariance audit (processing.cov_audit): measure-only
// ---------------------------------------------------------------------------

/**
 * @brief The covariance audit's checkpoint (processing.cov_audit): records the covariance after the epoch step
 *        named @p step.  Measure-only; a no-op when the key is off.
 * @param step Name of the step that ran just before.
 */
void RealTimeEngine::auditCovariance_(const char* step) {
    if (!kalman_filter_ || !kalman_filter_->covAudit().armed() || !state_manager_) return;
    kalman_filter_->covAudit().check(step, state_manager_->getCovariance(), state_manager_->getStateLabels());
}

/**
 * @brief The covariance audit's run-end line (processing.cov_audit): steps checked, the first step with a
 *        non-positive variance and with a negative eigenvalue, the smallest eigenvalue, matrices dumped.
 *        Silent unless armed.  Printed by @c logUserRunEndReport and @c flush().
 *
 * @param tag Where the line comes from (for example "closed loop", "end of replay").
 */
void RealTimeEngine::logCovAuditSummary(const char* tag) const {
    if (!kalman_filter_ || !kalman_filter_->covAudit().armed()) return;   // silent unless armed (byte-identical)
    log_manager_.getLogger("rt_engine")->info("[RT] [{}] {}", tag, kalman_filter_->covAudit().runEndLine());
}

} // namespace GnssProcessor
