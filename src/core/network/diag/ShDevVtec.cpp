/**
 * @file ShDevVtec.cpp
 * @brief Implementation of @ref networkShDevVtec (the SB_SHDEV_VTEC block), the per-epoch
 *        aging of the SH-deviation carry, and its run-end report.
 */

#include "network/diag/ShDevVtec.hpp"

#include "network/state/RunContext.hpp"
#include "config/GnssConfig.hpp"
#include "network/diag/RunTraces.hpp"
#include "common/GnssIdentity.hpp"     // systemOfSat, ionoDelayMetresPerTecu
#include "common/PppUtils.hpp"
#include "network/carry/CarryVce.hpp"
#include "network/solve/PivotHandover.hpp"
#include "network/state/StationParams.hpp"
#include "math/Coordinates.hpp"

#include <spdlog/spdlog.h>
#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <memory>
#include <numeric>
#include <set>
#include <string>
#include <utility>
#include <vector>

// The run-end reports at the end of this file:
#include "network/driver/SetupResult.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "rinex/MultiRinexSync.hpp"
#include "network/solve/Estimator.hpp"
#include "network/driver/RunTypes.hpp"

namespace GnssProcessor {

void networkShDevVtec(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch (writes are marked `// written`) ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkRunTraces& traces = run.traces;
    NetworkSetupResult& setup = run.setup;
    const SyncedEpoch& se = ep.se;
    const NetworkEstimator& est = run.engines.est;
    const Eigen::VectorXd& x_s = ep.solve.x_s;
    const NetworkSbasis::Plan& plan = ep.solve.plan;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const std::vector<std::vector<PppObservation>>& modeled = ep.pass_a.modeled;
    // ---- End of the bindings ----
    net::NetworkEntities& entities = ctx.entities;   // written: los
    const bool sh_dev_on = ctx.knobs.sh_dev_on;
    auto& sh_model = setup.sh_model;
    auto& sh_model2 = setup.sh_model2;   // dual-layer second shell (null unless armed)
    auto& stations = setup.stations;
    auto& vtec_sh_trace        = traces.vtec_sh_trace;
    const GlobalVtecShConfig& shc = config_.getGlobalVtecShConfig();


    // --- SH-deviation carry, exact update (serial) ----------
    // The solved pin functional û = ι̂ − Σ_l SH_l(ĉ) and its exact joint
    // posterior variance V̂ = cond_var + (m_ι + b_s)ᵀ Σ_free (m_ι + b_s)
    // (one stationRegression per LOS; the bordered inverse gives
    // Cov(ι, x_s) = −Σ_free·m_ι, which folds the −2·cross term into the
    // single quadratic form: the rowRedundancy identity with a_r = e_ι,
    // a_s = −b_s) drive the closed-form GM update shDevExactUpdate().
    // The update does not re-consume the pin-regularized residual as an
    // independent floor-noise observation: that is circular, collapsing P to
    // floor² after one update and turning the deviation into a lag-1 copy.
    // The exact gain uses the predicted variance and the recovered data-only
    // information U, so a weak epoch leaves P at P_pred and information
    // accumulates at the true rate (the per-LOS iono temporal-accumulation
    // channel).  Carried in vertical TECU via the layer-0 mapping (elevation-
    // stationary).
    // Insertions happen here and at a warm resume (both serial), never in the assembly.
    if (sh_dev_on) {
        const auto& iwh = config_.getIonosphereWeightingConfig();
        const double Re_h = shc.earth_radius_km * 1000.0;
        const double tecu_to_L1m_h =
            ionoDelayMetresPerTecu(nominalCarrierFrequencyHz(FrequencyBand::GpsL1));
        const double lon_sun_h = shc.sun_fixed ? meanSunLongitude(se.time) : 0.0;
        const std::vector<ShLayer> lay_h =
            shLayers(shc, sh_model.get(), sh_model2.get());
        bool cols_ok = !lay_h.empty();
        std::vector<std::vector<Eigen::Index>> shcols_h(lay_h.size());
        for (std::size_t l = 0; l < lay_h.size() && cols_ok; ++l) {
            const int Kl = lay_h[l].model->numCoeffs();
            shcols_h[l].resize(static_cast<std::size_t>(Kl));
            for (int k = 0; k < Kl && cols_ok; ++k) {
                const auto& c = lay_h[l].model->coeffs()[static_cast<std::size_t>(k)];
                try {
                    shcols_h[l][static_cast<std::size_t>(k)] =
                        est.vtecCoeffColumn(c.n, c.m, c.trig, lay_h[l].layer);
                } catch (...) { cols_ok = false; }
            }
        }
        if (cols_ok) {
            // Datum-as-known shared covariance, built once per epoch: the
            // pinned and ensemble-gauge columns are exactly zero there, so the
            // regression row's gauge-direction terms cancel.  Pinned
            // coefficients therefore stay in the row and are not removed.
            const Eigen::MatrixXd Sfree =
                est.datumFrameSharedCov(plan.shared_datum);
            const double now_s = se.time.week * 604800.0 + se.time.tow;
            const double floor_m2 = iwh.floor_m * iwh.floor_m;
            std::vector<double> bv;
            Eigen::VectorXd vrow;   // b_s + m_ι in shared space
            for (std::size_t i = 0; i < stations.size(); ++i) {
                if (est_index_of[i] < 0) continue;
                Eigen::VectorXd x_r;
                try {
                    x_r = est.reconstructStation(
                        static_cast<std::size_t>(est_index_of[i]), x_s);
                } catch (...) { continue; }
                const auto& h2l = asm_res[i].h2local;
                const StationParams& params = stations[i].params;
                for (const auto& o : modeled[i]) {
                    if (o.satellite.empty() || systemOfSat(o.satellite) == System::GLONASS) continue;
                    if (o.elevation < iwh.elevation_cutoff_deg) continue;
                    const auto sat_id = SatId::parse(o.satellite);
                    const int iono_idx = sat_id ? findParam(params, slantIonoRef(*sat_id)) : -1;
                    if (iono_idx < 0) continue;
                    const auto hit = h2l.find(iono_idx);
                    if (hit == h2l.end()) continue;
                    if (hit->second < 0
                        || static_cast<Eigen::Index>(hit->second) >= x_r.size()) continue;
                    const IppGeometry g0 = computeIppGeometry(
                        stations[i].ecef, o.sat_pos, Re_h, lay_h[0].shell_height_m);
                    if (!g0.valid) continue;
                    const double m0t = g0.mapping * tecu_to_L1m_h;
                    if (!(m0t > 0.0)) continue;
                    // û: the solved posterior pin functional (slant metres),
                    // and b_s: its border weight vector across all shells.
                    double sh_hat = 0.0;
                    vrow = Eigen::VectorXd::Zero(Sfree.rows());
                    for (std::size_t l = 0; l < lay_h.size(); ++l) {
                        const IppGeometry gl = (l == 0)
                            ? g0
                            : computeIppGeometry(stations[i].ecef, o.sat_pos, Re_h,
                                                 lay_h[l].shell_height_m);
                        if (!gl.valid) continue;
                        lay_h[l].model->basis(gl.ipp_lat_rad,
                                              gl.ipp_lon_rad - lon_sun_h, bv);
                        const double mlt = gl.mapping * tecu_to_L1m_h;
                        for (std::size_t j = 0; j < bv.size(); ++j) {
                            const Eigen::Index cj = shcols_h[l][j];
                            sh_hat   += mlt * bv[j] * x_s(cj);
                            vrow(cj) += mlt * bv[j];
                        }
                    }
                    const double iono_hat =
                        params.slots[static_cast<std::size_t>(iono_idx)].x_lin + x_r(hit->second);
                    const double u_hat = iono_hat - sh_hat;
                    NetworkNormalEquations::StationRegression reg;
                    try {
                        reg = est.stationRegression(
                            static_cast<std::size_t>(est_index_of[i]),
                            static_cast<Eigen::Index>(hit->second));
                    } catch (...) { continue; }
                    if (reg.row.size() == vrow.size()) vrow += reg.row;
                    const double v_hat = reg.cond_var + vrow.dot(Sfree * vrow);
                    ShDevCarry& dc = net::putLos(entities, static_cast<int>(i), o.satellite,
                                                 &net::LosState::sh_dev);
                    dc.var_ss = shc.representation_sigma_tecu
                                * shc.representation_sigma_tecu;
                    if (dc.t_s <= 0.0) {          // cold entry: seed at steady state
                        dc.dev = 0.0;
                        dc.var = dc.var_ss;
                        ++ctx.counters.shdev_cold_total;
                    } else {
                        ++ctx.counters.shdev_warm_total;
                    }
                    // Convert (û, V̂, effective floor) into the carry's
                    // vertical-TECU frame; then the exact closed form.
                    const double u_v  = u_hat / m0t;
                    const double v_v  = v_hat / (m0t * m0t);
                    const double f2_v = floor_m2 / (m0t * m0t);
                    if (v_v >= dc.var + f2_v) ++ctx.counters.shdev_nodata_total;
                    const auto upd =
                        shDevExactUpdate(dc.dev, dc.var, u_v, v_v, f2_v);
                    dc.dev = upd.first;
                    dc.var = upd.second;
                    dc.t_s = now_s;
                }
            }
        }
    }

    // --- Co-estimated SH-VTEC coefficient trace -------------------------
    // Dual-layer: with the second shell armed the rows carry a
    // `layer` column (the header matches, NetworkRunTraces::openAll); without
    // it the rows have no layer column and are byte-identical to the
    // single-layer format.  Written whenever the trace is open and an SH model
    // exists, independent of sh_dev_on.
    if (vtec_sh_trace.is_open() && sh_model) {
        const Eigen::MatrixXd& shcov = est.sharedCovariance();
        const bool lay_col = shc.layer2_max_degree > 0;
        for (const ShLayer& lay : shLayers(shc, sh_model.get(), sh_model2.get())) {
            for (const auto& c : lay.model->coeffs()) {
                Eigen::Index col;
                try { col = est.vtecCoeffColumn(c.n, c.m, c.trig, lay.layer); }
                catch (...) { continue; }
                const double val = x_s(col);
                const double v   = (col < shcov.rows() && col < shcov.cols())
                                       ? shcov(col, col) : 0.0;
                vtec_sh_trace << se.time.week << ','
                              << fmt::format("{:.3f}", se.time.tow) << ',';
                if (lay_col) vtec_sh_trace << lay.layer << ',';
                vtec_sh_trace << c.n << ',' << c.m << ',' << c.trig << ','
                              << fmt::format("{:.4f}", val) << ','
                              << fmt::format("{:.4f}", (v > 0.0) ? std::sqrt(v) : 0.0) << '\n';
            }
        }
    }
}

// ---- Run-end reports ----

// Run-end report: the SH deviation carry.
int networkShDevCarryRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    const bool sh_dev_on = v.ctx.knobs.sh_dev_on;   // the run's one derivation
    const GlobalVtecShConfig& shc = v.config.getGlobalVtecShConfig();


    if (!sh_dev_on) return 0;
    log->info("Network (Iono-2/T5v2 per-LOS deviation carry): {} warm harvest(s), "
              "{} cold seed(s), {} slip reset(s) (C3c funnel), {} no-information "
              "harvest skip(s), {} deviation(s) carried at run end (τ={} s, "
              "σ_ss={} TECU vertical, exact posterior harvest).",
              ctx.counters.shdev_warm_total, ctx.counters.shdev_cold_total,
              ctx.counters.shdev_slip_resets_total, ctx.counters.shdev_nodata_total,
              net::present(v.ctx.entities.los, &net::LosState::sh_dev), shc.rep_error_tau_s,
              shc.representation_sigma_tecu);
    // The rep_error_d5_keep clause prints only when armed, so the output is byte-identical with it off.
    if (shc.rep_error_d5_keep)
        log->info("Network (Iono-2/v3k D5-keep): {} D5-only re-tap(s) KEPT the level "
                  "(variance re-tapped to σ_ss), {} raw-confirmed erase(s) — the erase "
                  "policy split (SPEC_iono2_mechB_v3 addendum).",
                  ctx.counters.shdev_d5_keeps_total, ctx.counters.shdev_slip_resets_total);
    // The rep_error_demean clause prints only when armed, so the output is byte-identical with it off.
    if (shc.rep_error_demean)
        log->info("Network (Iono-2/v3 de-mean): global common-mode removed on {} epoch(s) "
                  "(mean |g| = {:.3f} TECU), per-station means removed {} station-epoch(s) "
                  "(anti-ratchet; the a00-twin / receiver-lump quasi-null directions stay "
                  "with the field and receiver states — SPEC_iono2_mechB_v3).",
                  ctx.counters.shdev_demean_epochs_total,
                  ctx.counters.shdev_demean_epochs_total > 0
                      ? ctx.counters.shdev_demean_abs_g_sum
                            / static_cast<double>(ctx.counters.shdev_demean_epochs_total)
                      : 0.0,
                  ctx.counters.shdev_demean_sta_total);
    return 0;
}

// ---- End of the run-end reports ----

// ---- PASS B serial stages ----

void networkShDevCarryAge(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch (writes are marked `// written`) ----
    const SyncedEpoch& se = ep.se;
    NetworkRunContext& ctx = run.ctx;
    NetworkSetupResult& setup = run.setup;
    const std::set<std::pair<int, std::string>>& carry_slipped_ambs = ep.funnel.carry_slipped_ambs;
    const std::set<std::pair<int, std::string>>& carry_slipped_raw = ep.funnel.carry_slipped_raw;
    // ---- End of the bindings ----
    // The SH-deviation carry's switches, resolved in NetworkKnobs::snapshot.
    const double sh_dev_tau     = ctx.knobs.sh_dev_tau;
    const bool   sh_dev_on      = ctx.knobs.sh_dev_on;
    const bool   sh_dev_demean  = ctx.knobs.sh_dev_demean;    // anti-ratchet de-mean
    const bool   sh_dev_d5_keep = ctx.knobs.sh_dev_d5_keep;   // erase-policy split
    auto& stations = setup.stations;
    net::LosTable& los_rows = ctx.entities.los;   // the deviation carries
    // The "<station name>|<sat>" key of a line of sight.
    const auto nameKey = [&](const LosId& id) {
        return stations[static_cast<std::size_t>(id.station.index)].name + "|" + net::satKey(id.sat);
    };

    // Age the SH-deviation carries once per epoch, serially; the parallel
    // assembly below only reads them.  GM prediction in vertical TECU: dev *= λ,
    // P → λ²P + σ_ss²(1−λ²); entries unseen for > 5τ are dropped (fully
    // decorrelated, so the cold seed the pin then uses is statistically
    // equivalent).  Slip response: a cycle slip
    // aliases n·λ into the GF slant iono, so any (station,sat) with an entry in
    // this epoch's slip funnel is erased (reset, not repair; cold re-tap at σ_ss),
    // subject to the erase-policy split below.  The funnel's per-signal keys project to the
    // satellite (union semantics; an LLI single-band event still resets the
    // per-sat state).  The funnel is filled before this stage runs, so the erase
    // lands in the epoch the slip was seen.  Every producer of the funnel inserts under
    // network.carry_invariant only: without it the funnel is empty and no slip erases a deviation.
    if (!sh_dev_on) return;
    std::set<std::string> slipped_los;   // "STATION|SAT" projection of the funnel
    std::set<std::string> raw_los;       // the raw-detector-confirmed subset
    for (const auto& sk : carry_slipped_ambs) {
        if (sk.first < 0 || sk.first >= static_cast<int>(stations.size())) continue;
        const auto arc = net::satSignalKey(sk.second);
        if (!arc) continue;
        slipped_los.insert(stations[static_cast<std::size_t>(sk.first)].name
                           + "|" + net::satKey(arc->sat));
    }
    if (sh_dev_d5_keep) {
        for (const auto& sk : carry_slipped_raw) {
            if (sk.first < 0 || sk.first >= static_cast<int>(stations.size())) continue;
            const auto arc = net::satSignalKey(sk.second);
            if (!arc) continue;
            raw_los.insert(stations[static_cast<std::size_t>(sk.first)].name
                           + "|" + net::satKey(arc->sat));
        }
    }
    const double now_s = se.time.week * 604800.0 + se.time.tow;
    net::eraseIf(los_rows, &net::LosState::sh_dev, [&](const LosId& id, ShDevCarry& dc) {
        const double dt = now_s - dc.t_s;
        if (!slipped_los.empty() && slipped_los.count(nameKey(id))) {
            // Erase-policy split: a raw-confirmed slip (the funnel's raw subset: every
            // PASS A drain and the integrity and admission refloats) aliases n·λ into
            // the GF iono, so the pre-slip deviation is invalid and is erased.
            // A re-tap from the previous epoch's innovation gate alone (97 % have no raw observable
            // step) is iono tension the deviation exists to absorb: keep the
            // accumulated level and re-tap the confidence to steady state (a
            // weak prior, so a missed fine slip is re-estimated away within a
            // few harvests instead of being carried stiffly).  The de-mean
            // removes any common mode of the kept levels, so the keep cannot
            // re-open the ratchet.
            if (!sh_dev_d5_keep || raw_los.count(nameKey(id))) {
                ++ctx.counters.shdev_slip_resets_total;
                return true;
            }
            shDevD5Retap(dc);
            ++ctx.counters.shdev_d5_keeps_total;
            // falls through to staleness + GM aging (retap is idempotent
            // under the aging step: λ²σ_ss² + (1−λ²)σ_ss² = σ_ss²).
        }
        if (dc.t_s <= 0.0 || dt > 5.0 * sh_dev_tau) return true;
        if (dt > 0.0) {
            const double lam = std::exp(-dt / sh_dev_tau);
            dc.dev *= lam;
            dc.var  = lam * lam * dc.var + dc.var_ss * (1.0 - lam * lam);
        }
        return false;
    });
    // Anti-ratchet: remove the
    // information-weighted global and per-station means from the carried
    // priors.  A common vertical-TECU deviation shares the a00 column's exact
    // row signature (M(el)·tecu_to_m), so the pair is quasi-null and the
    // harvest→age→re-assert alternation ratchets it (a00 went from 25 to 104
    // TECU over 3 h with the carry alone, 207 to 255 with the dual layer).  The
    // common component belongs to a00 / the receiver DCB, which each epoch's
    // data re-derives; the carry must not re-assert it as an independent
    // prior.  Same serial context as the aging above.  The thresholds 30
    // and 4 are constants, not knobs.
    if (sh_dev_demean) {
        // The de-mean reads the carries as the "<station name>|<sat>" map it is written
        // against (its sums run in that order) and its results are written back.
        std::map<std::string, ShDevCarry> view;
        net::forEach(los_rows, &net::LosState::sh_dev,
                     [&](const LosId& id, const ShDevCarry& dc) { view.emplace(nameKey(id), dc); });
        const ShDevDemeanStats ds = shDevDemean(view, 30, 4);
        net::forEach(los_rows, &net::LosState::sh_dev,
                     [&](const LosId& id, ShDevCarry& dc) { dc = view.at(nameKey(id)); });
        if (ds.applied) {
            ++ctx.counters.shdev_demean_epochs_total;
            ctx.counters.shdev_demean_sta_total += ds.n_sta;
            ctx.counters.shdev_demean_abs_g_sum += std::abs(ds.g_tecu);
        }
    }
}

// ---- End of the PASS B serial stages ----

} // namespace GnssProcessor
