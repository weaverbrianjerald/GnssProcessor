/**
 * @file CouplingAbsent.cpp
 * @brief The absent update of a station's carried rows and the returning station's rows by route
 *        (network/carry/CouplingAbsent.hpp states both).
 */

#include "network/carry/CouplingAbsent.hpp"
#include "network/carry/CouplingExact.hpp"      // carryKeyOf, the stash's covariance
#include "network/carry/LocalCarryHarvest.hpp"  // HarvestBorder, networkHarvestCouplingRow
#include "network/carry/RxCodeBiasCarry.hpp"    // rxCbCarryQ
#include "network/state/RunContext.hpp"
#include "network/state/Entities.hpp"
#include "network/driver/Epoch.hpp"             // NetworkEpoch
#include "network/driver/Run.hpp"               // NetworkRun
#include "network/driver/RunTypes.hpp"          // kRxCbMaxGapS, StationAssembly
#include "config/GnssConfig.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace GnssProcessor {

namespace {

/// The marginal variance of a row on the stash: its conditional variance @p var_eff, the dense
/// terms through the stash covariance with their correlations, the others (no dense row, SH) on
/// their own.  A datum-pinned term (p_prev 0) adds nothing.
double absentMarginalVariance(const CouplingExactEpoch& xe, const LocalCarry& lc, double var_eff) {
    std::vector<std::pair<int, double>> dense;
    double other = 0.0;
    for (const CoupledShared& cs : lc.coupling) {
        if (cs.kind != SharedParamKind::VtecSh) {
            const std::optional<CarryKey> key = carryKeyOf(cs.kind, cs.id);
            const auto pit = key ? xe.p_of_key.find(*key) : xe.p_of_key.end();
            if (pit != xe.p_of_key.end() && pit->second >= 0 && pit->second < xe.P.rows()) {
                dense.emplace_back(pit->second, cs.coeff);
                continue;
            }
        }
        if (cs.p_prev > 0.0) other += cs.coeff * cs.coeff * cs.p_prev;
    }
    double quad = 0.0;
    for (const auto& [pa, ma] : dense)
        for (const auto& [pb, mb] : dense) quad += ma * mb * xe.P(pa, pb);
    return var_eff + std::max(0.0, quad) + other;
}

}  // namespace

CouplingAbsentRoute couplingAbsentRow(CouplingRowBuilder& cb, LocalCarry& lc, double var_eff, double gap,
                                      const HarvestBorder& border, const Eigen::VectorXd& x_s, double now_s) {
    const CouplingExactEpoch* xe = cb.cxu;
    if (xe == nullptr) return CouplingAbsentRoute::LeftNoStash;
    if (std::abs(lc.last_seen_s - xe->stash_s) > 1e-6) return CouplingAbsentRoute::LeftStale;
    CouplingAbsentRoute fallback = CouplingAbsentRoute::FallbackUnfactored;
    if (xe->ok) {
        // The row as PASS B would build it for this station present with no observation; its
        // linearization point is the carried value, so y is the row's whole right-hand side.
        PendCplRow row;
        double sigma2 = 0.0;
        if (cb.exactRowIngredients(/*col=*/0, /*x_lin_val=*/lc.value_abs, lc, var_eff, gap, row, sigma2)) {
            const Eigen::Index ns = x_s.size();
            Eigen::VectorXd m = Eigen::VectorXd::Zero(ns);
            bool in_border = true;
            for (const auto& [c, mc] : row.shared) {
                if (c < 0 || c >= ns) { in_border = false; break; }
                m(c) += mc;
            }
            const double value = lc.value_abs + row.y - m.dot(x_s);
            if (in_border && std::isfinite(value) && std::isfinite(sigma2) && sigma2 > 0.0) {
                lc.value_abs   = value;
                lc.var         = sigma2;
                lc.coupling    = networkHarvestCouplingRow(m, border, x_s);
                lc.last_seen_s = now_s;
                return CouplingAbsentRoute::Exact;
            }
        }
        fallback = CouplingAbsentRoute::FallbackRefused;
    }
    // The fallback needs the stash's covariance: never the term-by-term sum of a dense row.
    if (xe->P.rows() == 0) return CouplingAbsentRoute::LeftNoStash;
    const double marg = absentMarginalVariance(*xe, lc, var_eff);
    if (!(marg > 0.0) || !std::isfinite(marg)) return CouplingAbsentRoute::LeftNoStash;
    lc.var = marg;
    lc.coupling.clear();
    lc.last_seen_s = now_s;
    return fallback;
}

bool couplingAbsentPastHorizon(double now_s, double dt_s, double present_s, double horizon_s) {
    return now_s + std::max(0.0, dt_s) - present_s > horizon_s;
}

void networkCouplingAbsentUpdate(NetworkRun& run, const NetworkEpoch& ep, const HarvestBorder& border) {
    // ---- From the run, the epoch and the harvest ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const NetworkEstimator& est = run.engines.est;
    const Eigen::VectorXd& x_s = ep.solve.x_s;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const double pl_now_s = ep.clock.pl_now_s;
    const double dt_s = ep.clock.dt;
    net::StationTable& sta_rows = ctx.entities.stations;   // written: the carried rows and the absence record
    CouplingAbsentCounters& C = ctx.counters;               // written
    // ---- End of the bindings ----
    if (!ctx.knobs.coupling_absent) return;
    const std::size_t n_sta = est_index_of.size();
    // A present station closes its absence (read at its return: by the return's event and the wet delay's harvest).
    for (std::size_t i = 0; i < n_sta; ++i)
        if (est_index_of[i] >= 0) net::drop(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::coupling_absent);
    // The clock clones and the shared history put terms on the rows that this update does not carry.
    if (ctx.knobs.carry_cpl_clone || ctx.knobs.carry_cpl_shx) {
        ++C.abs_unsupported_epochs;
        return;
    }
    const bool zwd_rows  = ctx.knobs.zwd_on;
    const bool rxcb_rows = ctx.knobs.rx_cb_on && ctx.knobs.rxcb_blk;
    if (!(zwd_rows || rxcb_rows)) return;
    const double zwd_q = ctx.knobs.zwdQEff(ctx.carry.zwd_seam_ep_left > 0);
    // One builder for every absent station, armed as PASS B arms its own; its counters go to a scratch
    // assembly that nothing appends.
    StationAssembly scratch;
    CouplingRowBuilder cb{est, config_.getGlobalVtecShConfig(),
                          ctx.params.q(SharedParamKind::Clock), ctx.params.q(SharedParamKind::CodeBias),
                          ctx.params.q(SharedParamKind::PhaseBias), ctx.knobs.carry_cpl_tu,
                          ctx.knobs.carry_cpl_gauge, ctx.knobs.carry_cpl_reinit, ctx.entities.sat_signals,
                          scratch};
    couplingRowBuilderArm(cb, ctx);
    for (std::size_t i = 0; i < n_sta; ++i) {
        if (est_index_of[i] >= 0) continue;
        const StationId sid{static_cast<int>(i)};
        const auto row_it = sta_rows.find(sid);
        if (row_it == sta_rows.end()) continue;
        net::StationState& srow = row_it->second;
        // The station's carried rows of the two families, with their process noise and horizon.
        struct Carried { LocalCarry* lc; double q; double horizon_s; };
        std::vector<Carried> rows;
        if (zwd_rows && srow.zwd) rows.push_back({&*srow.zwd, zwd_q, ctx.knobs.pl_max_gap_s});
        if (rxcb_rows)
            for (auto& [cb_key, ss] : srow.signals)
                if (ss.rx_cb)
                    rows.push_back({&*ss.rx_cb, rxCbCarryQ(cb_key, ctx.knobs.rx_cb_q, ctx.knobs.rx_ebd_q),
                                    kRxCbMaxGapS});
        if (rows.empty()) continue;
        // The absence opens at its first epoch: its origin is the last epoch the station was harvested.
        if (!srow.coupling_absent) {
            net::StationAbsentCarry rec;
            rec.present_s = rows.front().lc->last_seen_s;
            for (const Carried& r : rows) rec.present_s = std::max(rec.present_s, r.lc->last_seen_s);
            srow.coupling_absent = rec;
        }
        net::StationAbsentCarry& rec = *srow.coupling_absent;
        ++rec.epochs;
        ++C.abs_station_epochs;
        bool fell_back = false;
        for (const Carried& r : rows) {
            LocalCarry& lc = *r.lc;
            if (couplingAbsentPastHorizon(pl_now_s, dt_s, rec.present_s, r.horizon_s)) {
                // Past the horizon at the next epoch: hand the row back with its present time, so the
                // return refuses it and the prune erases it when they would without the key.
                if (lc.last_seen_s > rec.present_s) {
                    lc.last_seen_s = rec.present_s;
                    ++C.abs_rows_expired;
                }
                continue;
            }
            const double gap = std::max(0.0, pl_now_s - lc.last_seen_s);
            const double var_eff = lc.var + r.q * gap;
            switch (couplingAbsentRow(cb, lc, var_eff, gap, border, x_s, pl_now_s)) {
                case CouplingAbsentRoute::Exact:
                    ++C.abs_rows_exact;
                    ++rec.updates;
                    break;
                case CouplingAbsentRoute::FallbackUnfactored:
                    ++C.abs_rows_fb_unfactored;
                    ++rec.updates;
                    fell_back = true;
                    break;
                case CouplingAbsentRoute::FallbackRefused:
                    ++C.abs_rows_fb_refused;
                    ++rec.updates;
                    fell_back = true;
                    break;
                case CouplingAbsentRoute::LeftStale:
                    ++C.abs_rows_left_stale;
                    break;
                case CouplingAbsentRoute::LeftNoStash:
                    ++C.abs_rows_left_nostash;
                    break;
            }
            if (fell_back) ++rec.fallback_rows;
            fell_back = false;
        }
    }
}

StationReturnRows stationReturnRows(long long rows_exact, long long rows_stale, long long rows_unfactored,
                                    const net::StationAbsentCarry* absent, long long epochs_absent) {
    StationReturnRows r;
    r.epochs_absent = epochs_absent;
    r.rows = std::max(0LL, rows_exact) + std::max(0LL, rows_stale) + std::max(0LL, rows_unfactored);
    // A fallback row has no coupling terms and is on the stash: it takes the exact route at the return.
    r.fallback = absent ? std::min<long long>(std::max(0, absent->fallback_rows), std::max(0LL, rows_exact)) : 0;
    r.exact = std::max(0LL, rows_exact) - r.fallback;
    r.scalar = std::max(0LL, rows_stale) + std::max(0LL, rows_unfactored);
    r.absent_updates = absent ? absent->updates : 0;
    return r;
}

std::string stationReturnRowsDetail(const StationReturnRows& r) {
    return fmt::format("epochs_absent={};rows={};exact={};scalar={};fallback={};absent_updates={}",
                       r.epochs_absent, r.rows, r.exact, r.scalar, r.fallback, r.absent_updates);
}

}  // namespace GnssProcessor
