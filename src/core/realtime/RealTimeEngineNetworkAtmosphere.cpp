/**
 * @file RealTimeEngineNetworkAtmosphere.cpp
 * @brief The network's atmosphere at the user: the wet-delay seed and the slant ionosphere, as pseudo-observations.
 *
 * Every constraint here sits after the measurement update and before the integer search, so the search sees the
 * tightened float:
 *  - applyNetworkZwdPrior_: the wet-delay seed (network.closed_loop.zwd_prior);
 *  - applyNetworkIonoPrior: the slant ionosphere of the correction stream;
 *  - applyNetworkIonoFile_: the slant ionosphere of a network run's traces or of the regional wire
 *    (network.closed_loop.iono_file), with its trace.
 * The counts and the run-end lines of the regional wire are beside them.  The soft a-priori wet delay, which needs no
 * network, stays with the update (RealTimeEngineEstimate.cpp).
 */

#include "realtime/RealTimeEngine.hpp"

#include "common/GnssIdentity.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "math/TimeUtils.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "realtime/NetworkRegionalWire.hpp"   // the regional wire's events and the station events
#include "realtime/NetworkZwdPrior.hpp"       // the user's wet-delay seed (network.closed_loop.zwd_prior)

#include <Eigen/Dense>
#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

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
    if (std::isnan(regional_.seed_first_s)) regional_.seed_first_s = tow_s;   // the station events' span (card RGW)
    regional_.seed_last_s = tow_s;
    const int no_epoch_before = zwd_prior_->counters().no_epoch;
    const ZwdSeedDecision d = zwd_prior_->decide(tow_s, sd, config_.getInitialStd().troposphere);
    if (regional_.wire && regional_.wire->fill.zwd != nullptr && zwd_prior_->counters().no_epoch > no_epoch_before) {
        const RegionalWireEvents& ev = regional_.wire->fill.events;
        if (ev.pair_ended && tow_s >= ev.pair_ended_s - 0.5) {
            ++regional_.wire->counts.seed_after_end;   // the pair ended (card RGW): not a missing network epoch
        } else {
            ++regional_.wire->counts.seed_missing;   // a missing network epoch on the wire: withheld, or not in it
            if (ev.withheldAt(tow_s)) ++regional_.wire->counts.seed_missing_withheld;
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
    if (std::isnan(regional_.plane_first_s)) regional_.plane_first_s = gps_seconds;   // the station events' span
    regional_.plane_last_s = gps_seconds;
    if (!regional_.wire || regional_.wire->fill.iono == nullptr) return;   // the counts below: the wire only
    RegionalWireUser& wire = *regional_.wire;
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
    regionalCountReanchor(wire.fill.events, gps_seconds, regional_.plane_active, active, wire.counts);
    regional_.plane_active = std::move(active);
}

/**
 * @brief The regional pair's run-end lines (card RGW): the wire's events and the user's counts of them (a wire source
 *        armed), and each armed table's station events over the user's span (either source).
 * @param tag  The summary's tag.
 */
void RealTimeEngine::logRegionalWireRunEnd_(const char* tag) const {
    auto log = log_manager_.getLogger("rt_engine");
    if (regional_.wire)
        log->info("[{}] {}", tag,
                  regionalWireRunEndLine(regional_.wire->fill.events, regional_.wire->counts,
                                         regional_.wire->fill.iono != nullptr, regional_.wire->fill.zwd != nullptr));
    if (regional_.wire && regional_.wire->growing)   // card RGW version 2
        log->info("[{}] {}", tag, regionalGrowingRunEndLine(regional_.wire->fill));
    const auto presence_between = [](const auto& epochs, const auto& names_of) {
        std::vector<std::vector<std::string>> presence;
        presence.reserve(epochs.size());
        for (const auto& [t, values] : epochs) presence.push_back(names_of(*values));
        return presence;
    };
    if (iono_supply_.file && !std::isnan(regional_.plane_first_s)) {
        const auto epochs =
            iono_supply_.file->epochsBetween(regional_.plane_first_s, regional_.plane_last_s + 1.0);   // [first, last]
        const auto presence = presence_between(epochs, [](const NetworkIonoEpoch& e) {
            std::vector<std::string> names;
            for (const auto& [station, sats] : e) names.push_back(station);
            return names;
        });
        log->info("[{}] {}", tag,
                  regionalStationEventsLine("plane", regionalStationEvents(config_.getNetworkConfig().closed_loop
                                                                               .iono_file_stations, presence)));
    }
    if (zwd_prior_ && !std::isnan(regional_.seed_first_s)) {
        const NetworkZwdFile& table = zwd_prior_->file();
        const auto epochs = table.epochsBetween(regional_.seed_first_s, regional_.seed_last_s + 0.1);   // [first, last]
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
    if (!iono_supply_.file || !ctx.update_applied || !kalman_filter_ || !state_manager_) return;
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
    const NetworkIonoEpoch* links = iono_supply_.file->epochAt(gps_seconds);
    iono_supply_.constraint.primeRowError(*iono_supply_.file, gps_seconds, iono_supply_.offsets);   // error_state, once
    const std::vector<IonoFileCorrection> corr =
        iono_supply_.constraint.corrections(links, sats, iono_supply_.offsets, gps_seconds);
    const IonoFileDecision dec = iono_supply_.constraint.decide(corr, state, elevation);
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
    const bool error_state = iono_supply_.constraint.settings().error_state;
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
    if (!iono_supply_.trace) return;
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
        iono_supply_.trace << fmt::format("{},{:.3f},{},{:.2f},{:.2f},{},{},{:.5f},{:.5f},{:.3e},{:.4f},{:.5f},{:.5f},"
                                          "{},{},{},{}",
                                          t.week, t.tow, c.sat, el == elevation.end() ? 0.0 : el->second,
                                          c.elevation_net_deg, c.valid ? 1 : 0,
                                          c.valid ? "" : ionoFileCauseName(c.cause), c.value_m,
                                          st == state.end() ? 0.0 : st->second.x_m,
                                          st == state.end() ? 0.0 : st->second.var_m2, c.sigma_m,
                                          r ? r->innov_m : 0.0, r ? r->bound_m : 0.0, r && r->tested ? 1 : 0,
                                          r && r->active ? 1 : 0, ref == reference.end() ? "" : ref->second,
                                          applied ? 1 : 0);
        if (iono_supply_.constraint.settings().sigma_form == IonoFileSigmaForm::Epoch)
            iono_supply_.trace << fmt::format(",{:.6f},{:.4f},{:.4f},{:.6f},{:.6f},{},{},{}", c.scale_m, c.nu, c.t_crit,
                                              c.spread_m, c.leverage_u, c.n_sites, c.inside ? 1 : 0, c.reference);
        if (iono_supply_.constraint.settings().error_state) {
            const auto stp = steps.find(c.sat);
            const IonoRowErrorStep* st = stp == steps.end() ? nullptr : stp->second;
            const auto tau = iono_supply_.constraint.rowError().tau(c.sat[0]);
            iono_supply_.trace << fmt::format(",{:.3f},{},{},{},{:.9f},{:.6e},{:.6f},{}", tau ? *tau : 0.0,
                                              st ? 1 : 0, st ? st->k : -1, st ? static_cast<int>(st->start) : -1,
                                              st ? st->phi : 0.0, st ? st->q_m2 : 0.0, st ? st->sbar_m : 0.0,
                                              st && st->apply ? 1 : 0);
        }
        if (iono_supply_.constraint.settings().local)
            iono_supply_.trace << fmt::format(",{},{:.6f},{:.6f}", c.local ? 1 : 0, c.local_delta_m, c.sigma_plane_m);
        iono_supply_.trace << '\n';
    }
}

}  // namespace GnssProcessor
