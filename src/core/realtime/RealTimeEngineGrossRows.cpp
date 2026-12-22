/**
 * @file RealTimeEngineGrossRows.cpp
 * @brief The gross-error test of each satellite's code before the update (processing.gross_row_test).
 *
 * testGrossRows_ builds the inputs, applies the response and writes the trace; the arithmetic, the episodes and the
 * counters are realtime/GrossRowTest.hpp.
 */

#include "realtime/RealTimeEngine.hpp"

#include "common/GnssIdentity.hpp"
#include "common/SignalBand.hpp"
#include "filter/StateKeySchema.hpp"            // makeAmbiguityKey (the phase half)
#include "math/TimeUtils.hpp"
#include "measurement/ObservationEquation.hpp"   // kSatBiasSign (the prefits)
#include "products/SsrCorrectionStore.hpp"
#include "realtime/GrossRowTest.hpp"
#include "realtime/ThirdSignal.hpp"              // eraseObservable

#include <Eigen/Dense>
#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

namespace {

const char* grossRowSysLetter(System sys) {
    switch (sys) {
        case System::GPS:     return "G";
        case System::Galileo: return "E";
        case System::BeiDou:  return "C";
        case System::QZSS:    return "J";
        default:              return "?";
    }
}

/// One log line per episode edge.
void logGrossRowEvents(const std::vector<gross_row::GrossRowEpisodes::Event>& events,
                       const std::vector<gross_row::SatInput>& in, const gross_row::EpochVerdict& verdict,
                       const std::vector<std::string>& action, const std::string& epoch_prefix,
                       const std::shared_ptr<spdlog::logger>& log) {
    for (const auto& ev : events) {
        using Kind = gross_row::GrossRowEpisodes::Event::Kind;
        if (ev.kind == Kind::Open) {
            const auto it = std::find_if(verdict.sats.begin(), verdict.sats.end(),
                                         [&](const gross_row::SatVerdict& v) { return v.sat == ev.sat; });
            const std::size_t i = static_cast<std::size_t>(it - verdict.sats.begin());
            log->info("{}Gross-row test: {} declared (range statistic {:.1f}, offset {:+.3f} m, scale {:.3f} m; "
                      "band-fit residual {}; {} band(s), elevation {:.1f} deg; {}; action {})",
                      epoch_prefix, ev.sat, it->T, it->range_m - it->centre_m, std::max(it->sigma_m, it->robust_m),
                      it->resid_tested ? fmt::format("{:.1f} of {:.1f}", it->resid_chi2, it->resid_crit) : std::string("untested"),
                      it->n_bands, in[i].elev_deg, in[i].has_ambiguity ? "carried ambiguities" : "no ambiguity state",
                      action[i]);
        } else if (ev.kind == Kind::Return) {
            log->info("{}Gross-row test: {} returns ({})", epoch_prefix, ev.sat,
                      ev.by_abstention ? "its constellation abstains" : "below the bar");
        } else {
            log->info("{}Gross-row test: {} lost while declared (left the epoch's set)", epoch_prefix, ev.sat);
        }
    }
}

}  // namespace

/// The predicted position covariance (this epoch's prediction runs later, in the update).
Eigen::Matrix3d RealTimeEngine::predictedPositionCovariance_(double dt) const {
    Eigen::Matrix3d p_pos = state_manager_->getPositionCovariance();
    const auto& pn = config_.getProcessNoise();
    if (state_manager_->hasVelocity()) {
        const Eigen::MatrixXd P = state_manager_->getCovariance();
        const Eigen::Index ip = static_cast<Eigen::Index>(state_manager_->getPositionIndex());
        const Eigen::Index iv = static_cast<Eigen::Index>(state_manager_->getVelocityIndex());
        p_pos = P.block<3, 3>(ip, ip) + dt * (P.block<3, 3>(ip, iv) + P.block<3, 3>(iv, ip))
              + dt * dt * P.block<3, 3>(iv, iv)
              + Eigen::Matrix3d::Identity() * (pn.acceleration_psd * dt * dt * dt / 3.0);
    } else {
        p_pos += Eigen::Matrix3d::Identity() * (pn.position * dt);
    }
    return p_pos;
}

/// What the gross-row test's response and trace need of a satellite besides its inputs.
struct RealTimeEngine::GrossRowSatFacts {
    std::size_t obs_index{ 0 };   ///< Index into the epoch's modelled set.
    std::string bands;            ///< "1:+12.345;2:+10.111" (code prefits by band, m).
    bool        was_reference{ false };
};

/// One entry per tested-constellation satellite of the epoch's set, in its order.
std::vector<gross_row::SatInput> RealTimeEngine::grossRowInputs_(const RtEpochContext& ctx,
                                                                 std::vector<GrossRowSatFacts>& facts) const {
    const double dt = std::max(ctx.dt, 0.0);
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    const SsrCorrectionStore& store = ssrStore();
    const bool   apply_bias   = config_.getProcessingMode() != ProcessingMode::PPP_RTK_Network;
    const bool   bias_gate    = config_.enableSsrBiasMaxAge();
    const double bias_max_age = config_.getSsrBiasMaxAge() * config_.getSsrBiasStaleHoldFactor();
    const double f_ref        = nominalCarrierFrequencyHz(kIonoReferenceBand);
    const double iono_sd0     = config_.getInitialStd().ionosphere;
    const auto&  references   = meas_model_->getBssdPivotSatellites();

    const Eigen::Matrix3d p_pos = predictedPositionCovariance_(dt);
    const Eigen::VectorXd x = state_manager_->getStateVector();

    std::vector<gross_row::SatInput> in;
    for (std::size_t k = 0; k < modeled_obs.size(); ++k) {
        const PppObservation& obs = modeled_obs[k];
        if (obs.system == System::GLONASS) continue;   // FDMA: no common band set
        gross_row::SatInput si;
        GrossRowSatFacts f;
        f.obs_index = k;
        si.sat = obs.satellite;
        si.sys = obs.system;
        si.elev_deg = obs.elevation;
        si.f_ref_hz = f_ref;
        si.iono_prior_var_m2 = iono_sd0 * iono_sd0;
        si.geom_var_m2 = std::max(0.0, obs.los.dot(p_pos * obs.los));
        const int iono_idx = state_manager_->getIonosphereIndex(obs.satellite);
        if (iono_idx >= 0) {
            si.has_iono = true;
            si.iono_ref_m = x(iono_idx);
            si.iono_var_m2 = state_manager_->getStateVariance(iono_idx);
        }
        std::string l1_phase;
        for (const auto& kv : obs.modeled) {
            const std::string& code = kv.first;
            if (isIonoFreePairLabel(code) || code.size() < 2) continue;
            const auto o = obs.observed.find(code);
            const auto v = obs.variances.find(code);
            if (o == obs.observed.end() || v == obs.variances.end()) continue;
            const ObsType type = obsTypeOf(code);
            if (type == ObsType::Phase) {
                if (state_manager_->getAmbiguityIndex(StateKeys::makeAmbiguityKey(obs.satellite, code)) >= 0)
                    si.has_ambiguity = true;
                if (code[1] == '1' && l1_phase.empty()) l1_phase = code;
                continue;
            }
            if (type != ObsType::Code) continue;
            const char digit = code[1];
            if (std::any_of(si.code.begin(), si.code.end(),
                            [digit](const gross_row::CodeBand& b) { return b.digit == digit; }))
                continue;
            const double freq = nominalCarrierFrequencyOfDigitHz(obs.system, digit);
            if (!(freq > 0.0)) continue;
            double bias = 0.0;
            if (apply_bias)
                bias = kSatBiasSign * (bias_gate ? store.getCodeBias(obs.satellite, code, obs.time, bias_max_age)
                                                 : store.getCodeBias(obs.satellite, code));
            const double u = o->second - kv.second - bias;
            si.code.push_back({ digit, freq, u, v->second });
            f.bands += fmt::format("{}{}:{:+.3f}", f.bands.empty() ? "" : ";", digit, u);
        }
        if (!l1_phase.empty() && si.has_iono) {
            const int amb_idx = state_manager_->getAmbiguityIndex(StateKeys::makeAmbiguityKey(obs.satellite, l1_phase));
            if (amb_idx >= 0) {
                double pb = 0.0;
                if (apply_bias) {
                    const auto rec = bias_gate ? store.getPhaseBias(obs.satellite, l1_phase, obs.time, bias_max_age)
                                               : store.getPhaseBias(obs.satellite, l1_phase);
                    if (rec) pb = kSatBiasSign * rec->bias_m;
                }
                const double f1 = nominalCarrierFrequencyOfDigitHz(obs.system, '1');
                const double mu1 = (f1 > 0.0) ? (f_ref / f1) * (f_ref / f1) : 1.0;
                double colour = 0.0, colour_var = 0.0;
                const int col_idx = state_manager_->getPhaseColourIndex(obs.satellite);
                if (col_idx >= 0) { colour = x(col_idx); colour_var = state_manager_->getStateVariance(col_idx); }
                si.phase_testable = true;
                si.phase_u_m = obs.observed.at(l1_phase) - obs.modeled.at(l1_phase) - pb - x(amb_idx)
                             + mu1 * si.iono_ref_m - colour;
                si.phase_var_m2 = obs.variances.at(l1_phase) + state_manager_->getStateVariance(amb_idx)
                                + mu1 * mu1 * si.iono_var_m2 + colour_var + si.geom_var_m2;
            }
        }
        const auto ref_it = references.find(systemName(obs.system));
        f.was_reference = (ref_it != references.end() && ref_it->second == obs.satellite);
        in.push_back(std::move(si));
        facts.push_back(std::move(f));
    }
    return in;
}

/// The response (act mode, code half): a declared satellite's code observables leave the epoch; a declared satellite
/// without an ambiguity state is put into @p erase_whole.  Returns each entry's action, "none" for most.
std::vector<std::string> RealTimeEngine::respondToGrossRows_(const std::vector<gross_row::SatInput>& in,
                                                             const std::vector<GrossRowSatFacts>& facts,
                                                             const gross_row::EpochVerdict& verdict,
                                                             std::vector<PppObservation>& modeled_obs,
                                                             std::set<std::size_t>& erase_whole) {
    auto& c = gross_rows_.counters;
    std::vector<std::string> action(in.size(), "none");
    if (parseGrossRowMode(config_.getGrossRowTest()) != GrossRowMode::Act) return action;
    for (std::size_t i = 0; i < in.size(); ++i) {
        if (!verdict.sats[i].declared) continue;
        PppObservation& obs = modeled_obs[facts[i].obs_index];
        if (!in[i].has_ambiguity) {
            erase_whole.insert(facts[i].obs_index);
            action[i] = "whole";
            ++c.declared_whole;
            continue;
        }
        std::vector<std::string> codes;
        for (const auto& kv : obs.observed)
            if (obsTypeOf(kv.first) == ObsType::Code) codes.push_back(kv.first);
        for (const auto& kv : obs.modeled)
            if (obsTypeOf(kv.first) == ObsType::Code
                && std::find(codes.begin(), codes.end(), kv.first) == codes.end())
                codes.push_back(kv.first);
        for (const auto& code : codes) eraseObservable(obs, code);
        for (auto it = obs.raw_observed.begin(); it != obs.raw_observed.end();) {
            if (obsTypeOf(it->first) == ObsType::Code) it = obs.raw_observed.erase(it);
            else ++it;
        }
        action[i] = "code_out";
        ++c.declared_code_out;
    }
    return action;
}

/// The trace: one row per tested-constellation satellite.
void RealTimeEngine::writeGrossRowTrace_(const GnssTime& current_time, const std::vector<gross_row::SatInput>& in,
                                         const std::vector<GrossRowSatFacts>& facts,
                                         const gross_row::EpochVerdict& verdict,
                                         const std::set<std::string>& abstaining,
                                         const std::vector<std::string>& action) {
    auto log = log_manager_.getLogger("rt_engine");
    if (!gross_rows_.trace_tried) {
        gross_rows_.trace_tried = true;
        std::error_code ec;
        const std::filesystem::path log_dir{ "logs" };
        std::filesystem::create_directories(log_dir, ec);
        gross_rows_.trace.open(log_dir / "gross_row_test.csv");
        if (gross_rows_.trace)
            gross_rows_.trace << "week,tow,sat,sys,elev_deg,n_bands,bands_u_m,has_amb,has_iono,was_ref,geom_sd_m,"
                                "tested,range_m,centre_m,sigma_m,robust_m,T,resid_dof,resid_chi2,resid_crit,over,"
                                "declared,abstained,phase_tested,phase_d_m,phase_scale_m,phase_T,phase_over,action\n";
        else
            log->warn("Real-time engine: failed to open the gross-row trace {}",
                      (log_dir / "gross_row_test.csv").string());
    }
    if (gross_rows_.trace) {
        for (std::size_t i = 0; i < in.size(); ++i) {
            const auto& v = verdict.sats[i];
            gross_rows_.trace << fmt::format(
                "{},{:.3f},{},{},{:.2f},{},{},{},{},{},{:.3f},{},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{},{:.4f},{:.4f},"
                "{},{},{},{},{:.4f},{:.4f},{:.4f},{},{}\n",
                current_time.week, current_time.tow, v.sat, grossRowSysLetter(v.sys), in[i].elev_deg, v.n_bands,
                facts[i].bands, in[i].has_ambiguity ? 1 : 0, in[i].has_iono ? 1 : 0, facts[i].was_reference ? 1 : 0,
                std::sqrt(in[i].geom_var_m2), v.tested ? 1 : 0, v.range_m, v.centre_m, v.sigma_m, v.robust_m, v.T,
                v.resid_dof, v.resid_chi2, v.resid_crit, v.over ? 1 : 0, v.declared ? 1 : 0,
                abstaining.count(v.sat) ? 1 : 0, v.phase_tested ? 1 : 0, v.phase_d_m, v.phase_scale_m, v.phase_T,
                v.phase_over ? 1 : 0, action[i]);
        }
    }
}

/**
 * @brief The pre-update gross-error test of each satellite's code (processing.gross_row_test).
 *
 * The inputs, per satellite of a CDMA constellation (GLONASS is not tested):
 *  - one code prefit per band (the first code signal of each frequency digit in the modelled set):
 *    observed minus modelled minus the stream code bias, asked with the apply site's own test
 *    (ObservationEquation addSsrBias: the bias age limit times the stale-hold factor when the
 *    bias staleness gate is on; nothing on the network producer, which estimates its biases);
 *  - its row variance (the stochastic model's, as the update will use it);
 *  - the predicted position's variance along the line of sight, a^T P_pred a, with
 *    P_pred = P_pos + q_pos dt I without a velocity state and the CWNA block with one (the
 *    prediction of this epoch has not run yet, and the process noise is what the update will
 *    see: 3,000 m^2 per 30 s epoch at q_pos 100 m^2/s);
 *  - the slant ionosphere state and its variance, or the filter's initial ionosphere variance;
 *  - for the phase half, the L1 phase prefit with the stream phase bias, the carried ambiguity,
 *    the phase colour (when carried) removed and the ionosphere added back, its variance the row's
 *    plus those states' (correlations between them are ignored: the phase half measures only).
 *
 * The response (act mode only, code half only): a declared satellite without an ambiguity state
 * leaves the epoch whole, before the model chooses its reference satellite and builds its rows, so
 * nothing is seeded from it; the first epoch it is not declared seeds it afresh.  A declared
 * satellite with carried ambiguities loses every code observable, also from @c raw_observed, so the
 * seed, the slip detectors and the update see its phase only.  Every epoch re-tests every
 * satellite; the episodes close by a return or a loss, with the closure at run end.
 *
 * Runs right after dropUnrecorded and before the seed, the slip detectors and the update (realtime/GrossRowTest.hpp).
 * Writes one trace row per satellite (@c logs/gross_row_test.csv) and the counters; logs each episode edge.  The phase
 * half never acts.  A no-op with the key off.
 *
 * @param ctx Epoch context; @c modeled_obs is read and, in act mode, written; @c dt and @c current_time are read.
 */
void RealTimeEngine::testGrossRows_(RtEpochContext& ctx) {
    if (parseGrossRowMode(config_.getGrossRowTest()) == GrossRowMode::Off) return;
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const GnssTime& current_time = ctx.current_time;
    std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    std::vector<GrossRowSatFacts> facts;
    const std::vector<gross_row::SatInput> in = grossRowInputs_(ctx, facts);
    const gross_row::EpochVerdict verdict = gross_row::evaluateGrossRows(in);

    // Counters.
    auto& c = gross_rows_.counters;
    ++c.epochs;
    std::set<System> abstaining_sys;
    for (const auto& cv : verdict.cons) {
        if (cv.n_code > 0 && !cv.tested) ++c.too_few;
        if (cv.abstained) { ++c.abstained; abstaining_sys.insert(cv.sys); }
        if (cv.phase_abstained) ++c.phase_abstained;
    }
    std::set<std::string> present, declared, abstaining;
    for (std::size_t i = 0; i < in.size(); ++i) {
        const auto& v = verdict.sats[i];
        present.insert(v.sat);
        if (abstaining_sys.count(v.sys)) abstaining.insert(v.sat);
        if (v.tested) {
            ++c.sat_epochs;
            if (v.n_bands == 1) ++c.single_band;
            if (v.T > gross_row::kNormalCrit) ++c.over_range;
        }
        if (v.resid_tested) {
            ++c.resid_tested;
            if (v.resid_chi2 > v.resid_crit) ++c.over_resid;
        }
        if (v.declared) {
            declared.insert(v.sat);
            ++c.declared;
            if (v.n_bands == 1) ++c.declared_single_band;
        }
        if (v.phase_tested) ++c.phase_sat_epochs;
        if (v.phase_over) ++c.phase_over;
    }

    std::set<std::size_t> erase_whole;
    const std::vector<std::string> action = respondToGrossRows_(in, facts, verdict, modeled_obs, erase_whole);
    writeGrossRowTrace_(current_time, in, facts, verdict, abstaining, action);

    // The episode edges.
    const auto events = gross_rows_.episodes.step(present, declared, abstaining, c);
    logGrossRowEvents(events, in, verdict, action, epoch_prefix, log);

    if (!erase_whole.empty()) {
        std::vector<PppObservation> kept;
        kept.reserve(modeled_obs.size());
        for (std::size_t k = 0; k < modeled_obs.size(); ++k)
            if (!erase_whole.count(k)) kept.push_back(std::move(modeled_obs[k]));
        modeled_obs = std::move(kept);
    }
}

/**
 * @brief One INFO block with the counters of the pre-update gross-error test
 *        (processing.gross_row_test) and its episode closure. Silent unless armed. Called at
 *        the same tails as @c logInnovationScreenSummary.
 *
 * @param tag Where the line comes from (for example "closed loop", "end of replay").
 */
void RealTimeEngine::logGrossRowTestSummary(const char* tag) const {
    if (parseGrossRowMode(config_.getGrossRowTest()) == GrossRowMode::Off) return;   // key off: never printed
    const auto& c = gross_rows_.counters;
    auto log = log_manager_.getLogger("rt_engine");
    log->info("[RT] Consumer gross-row test ({}, mode '{}', alpha {:g}, max fraction {:.2f}): epochs {} / "
              "satellite-epochs tested {} (single-band {}) -> over the range bar {}, over the residual bar {} "
              "(of {} tested); declared {} (single-band {}); act: whole {} / code out {}; abstained {} / "
              "too few {} constellation-epochs",
              tag, config_.getGrossRowTest(), gross_row::kAlpha, gross_row::kMaxFraction, c.epochs, c.sat_epochs,
              c.single_band, c.over_range, c.over_resid, c.resid_tested, c.declared, c.declared_single_band,
              c.declared_whole, c.declared_code_out, c.abstained, c.too_few);
    log->info("[RT] Consumer gross-row test ({}): phase half (measured only) satellite-epochs {} -> over {}, "
              "abstained {}; episodes {} -> returned {} (by abstention {}) / lost {} / still out {}; closure {}",
              tag, c.phase_sat_epochs, c.phase_over, c.phase_abstained, c.opened, c.returned,
              c.returned_by_abstention, c.lost, gross_rows_.episodes.open(),
              gross_rows_.episodes.closureHolds(c) ? "HOLDS" : "BROKEN");
}

}  // namespace GnssProcessor
