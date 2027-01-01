/**
 * @file RedundancyCensus.cpp
 * @brief Redundancy and testability census.  The design argument is in
 *        RedundancyCensus.hpp (docs/record/SPEC_redundancy_census.md).
 *
 * Measure-only.  Nothing here writes a weight, a state or a decision; the
 * translation unit reads the solved system and emits counters and events.
 *
 * ## The closure check (standing invariant #4, applied to the statistics)
 *
 * With @f$h_{ii} = w_i a_i^\top \mathrm{Cov}\,a_i = 1 - r_i@f$ the whitened
 * hat-matrix diagonal, and @f$\mathrm{Cov} = (A^\top W A + P)^{-1}@f$ with
 * @f$P \succeq 0@f$ the folded prior information,
 *
 *   @f[ \sum_i h_{ii} = \mathrm{tr}\big((A^\top W A)(A^\top W A + P)^{-1}\big)
 *       = n_\text{free} - \mathrm{tr}\big(P(A^\top W A+P)^{-1}\big)
 *       \le n_\text{free}. @f]
 *
 * Every @f$h_{ii} \ge 0@f$ (a quadratic form in a PSD covariance), so the bound
 * holds on any subset of rows, which makes it usable on a targeted single-station
 * sweep.  The census reports the slack @f$n_\text{free} - \sum h_{ii}@f$ and
 * treats a negative slack as a defect in the covariance or leverage path, not as
 * a finding about the data.
 *
 * Two caveats:
 *  - the kernel clamps @f$r_i@f$ to [0,1] (a non-finite @f$r_i@f$ becomes 0), so
 *    an over-unity leverage is reported as @f$h = 1@f$, and rows with
 *    @f$r_i \le 0@f$ are counted separately (@c redun_r_clamped).  Capping
 *    @f$h@f$ at 1 can only lower @f$\sum h_{ii}@f$, so it never produces a
 *    negative slack by itself;
 *  - @f$n_\text{free}@f$ is the swept stations' local columns plus the shared columns that are
 *    not exact gauges, measured directly as the non-zero columns of the datum-frame covariance, so
 *    the datum pins are excluded without this file having to know them.
 */

#include "network/qc/RedundancyCensus.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <fmt/format.h>

#include "network/state/RunContext.hpp"
#include "network/qc/BlockBaarda.hpp" // BlockFormal LOS-block rider on this sweep (SPEC_redundancy_census)
#include "network/qc/Congruence.hpp" // Station congruence rider on this sweep (SPEC_redundancy_census)
#include "network/qc/Mdb.hpp"        // Baarda MDB rider on the swept r_i (SPEC_redundancy_census)
#include "network/qc/Vcf.hpp"        // per-class variance factor rider on the swept (v, w, r_i)
#include "network/solve/NormalEquations.hpp"
#include "network/assembly/RowClassify.hpp"
#include "filter/StateKeySchema.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/qc/PrefitCensus.hpp"   // dataClassBit

// The run-end reports at the end of this file:
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/runend/RunEnd.hpp"
#include <memory>
#include <spdlog/spdlog.h>
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "network/driver/SetupResult.hpp"
#include "rinex/MultiRinexSync.hpp"

namespace GnssProcessor {

// ===========================================================================
//  Testable pieces (no run state, no I/O)
// ===========================================================================

StationPrefitCensus stationPrefitCensus(const std::vector<NetRowClass>& cls,
                                        const StationAssembly& R,
                                        int min_pool_rows,
                                        unsigned class_mask) {
    StationPrefitCensus c;
    const Eigen::Index m = std::min<Eigen::Index>(
        R.y.size(), static_cast<Eigen::Index>(cls.size()));
    if (m <= 0) return c;
    c.s.assign(static_cast<std::size_t>(m), std::numeric_limits<double>::quiet_NaN());

    // Pool 0/1/2 = code/phase/other.  iono_sh_row (data class index 3) carries no
    // receiver clock, so it is standardized raw and joins no pool.
    std::vector<double> pool[3];
    for (Eigen::Index row = 0; row < m; ++row) {
        const int d = dataClassIndex(cls[static_cast<std::size_t>(row)]);
        if (d >= 0 && d < 3 && std::isfinite(R.y(row))) pool[d].push_back(R.y(row));
    }
    bool pool_ok[3] = {false, false, false};
    for (int p = 0; p < 3; ++p) {
        c.n[p] = static_cast<int>(pool[p].size());
        if (c.n[p] == 0) continue;
        if (c.n[p] < min_pool_rows) { ++c.n_pool_skipped; continue; }
        std::nth_element(pool[p].begin(),
                         pool[p].begin() + static_cast<std::ptrdiff_t>(pool[p].size() / 2),
                         pool[p].end());
        c.med[p] = pool[p][pool[p].size() / 2];
        pool_ok[p] = true;
    }
    for (Eigen::Index row = 0; row < m; ++row) {
        const NetRowClass k = cls[static_cast<std::size_t>(row)];
        if (!isDataRowClass(k)) continue;                 // pins / coupling excluded
        if ((class_mask & dataClassBit(k)) == 0) continue;   // class outside the mask: no s
        const int d = dataClassIndex(k);
        const bool centred = (d >= 0 && d < 3);
        if (centred && !pool_ok[d]) continue;             // pool skipped this epoch
        const double w = (row < R.w.size()) ? R.w(row) : 1.0;
        if (!(w > 0.0) || !std::isfinite(R.y(row))) continue;
        const double dy = centred ? (R.y(row) - c.med[d]) : R.y(row);
        const double s  = std::abs(dy) * std::sqrt(w);
        if (!std::isfinite(s)) continue;
        c.s[static_cast<std::size_t>(row)] = s;
        ++c.n_data_rows;
        if (s > c.max_s) { c.max_s = s; c.max_row = row; }
    }
    return c;
}

std::vector<Eigen::Index> unobservableLocalColumns(const Eigen::VectorXd& pivots,
                                                   double eps) {
    std::vector<Eigen::Index> out;
    const Eigen::Index n = pivots.size();
    if (n <= 0 || !(eps > 0.0)) return out;
    // Median over the finite positive pivots only: a non-positive pivot is already
    // a finding and is kept out of the reference scale so it cannot lower it.
    std::vector<double> good;
    good.reserve(static_cast<std::size_t>(n));
    for (Eigen::Index k = 0; k < n; ++k)
        if (std::isfinite(pivots(k)) && pivots(k) > 0.0) good.push_back(pivots(k));
    if (good.empty()) {                    // every column degenerate: flag them all
        for (Eigen::Index k = 0; k < n; ++k) out.push_back(k);
        return out;
    }
    std::nth_element(good.begin(),
                     good.begin() + static_cast<std::ptrdiff_t>(good.size() / 2),
                     good.end());
    const double thresh = eps * good[good.size() / 2];
    for (Eigen::Index k = 0; k < n; ++k) {
        const double d = pivots(k);
        if (!std::isfinite(d) || d <= 0.0 || d < thresh) out.push_back(k);
    }
    return out;
}

namespace {

/**
 * @brief The label of one parameter in a census (see @ref localColumnLabels); empty when the
 *        census names no such kind.
 */
std::string censusLabel(const ParamRef& r) {
    using PK = NetworkParamKind;
    switch (r.kind) {
        case PK::SlantIono:   return "iono:" + keyText(r);
        case PK::Ambiguity:   return "amb:" + keyText(r);
        case PK::RxCodeBias:  return "rxcb:" + keyText(r);
        case PK::RxPhaseBias: return "rpb:" + keyText(r);
        case PK::Zwd:         return r.core == UserCore::None ? "zwd" : std::string();
        case PK::TropoGradient: return r.form == ParamForm::North ? "tgrad:n" : "tgrad:e";
        case PK::RxClock:
            return r.core == UserCore::None && r.form == ParamForm::None ? "rx_clock" : std::string();
        default:              break;
    }
    return {};
}

}  // namespace

std::map<Eigen::Index, std::string> localColumnLabels(const StationAssembly& R,
                                                      const StationParams& set) {
    std::map<Eigen::Index, std::string> out;
    for (std::size_t k = 0; k < set.slots.size(); ++k) {
        const LocalSlot& s = set.slots[k];
        const auto hit = R.h2local.find(static_cast<int>(k));
        if (hit == R.h2local.end() || hit->second < 0) continue;
        std::string label = censusLabel(s.ref);
        if (!label.empty()) out.emplace(static_cast<Eigen::Index>(hit->second), std::move(label));
    }
    return out;
}

// ===========================================================================
//  File-local helpers
// ===========================================================================

namespace {

/// Label of local column @p col, or the positional fallback.
std::string localLabel(const std::map<Eigen::Index, std::string>& labels,
                       Eigen::Index col) {
    const auto hit = labels.find(col);
    return (hit != labels.end()) ? hit->second : ("loc" + std::to_string(col));
}

}  // namespace

// ===========================================================================
//  The seam
// ===========================================================================

namespace {

/// One swept station's costly kernels, computed ahead of the census walk
/// (network.parallel_redundancy_census): the walk's own calls on the walk's own inputs.
struct CensusStationPre {
    bool            r_ok{false};    ///< rowRedundancy returned (the walk skips the station otherwise)
    Eigen::VectorXd r;              ///< the per-row redundancies
    bool            xr_called{false};  ///< the walk reaches the back-substitution
    double          xr_ms{0.0};     ///< its wall time, booked as a covariance consumer by the walk
    Eigen::VectorXd x_r;            ///< the back-substituted locals (empty when the call threw)
    Eigen::VectorXd resid;          ///< the post-fit residual formed with them (empty when not reached)
    std::vector<BlockBaardaCofactor> bb;   ///< the block census rider's cofactors
    CongruenceCofactor               cg;   ///< the congruence rider's cofactor
};

/// Feed one swept station's observation rows to the variance-factor rider.  A row on a line of
/// sight that carries a deweight this epoch (the unvetted-LOS phase scale, the gross-LOS code
/// scale, both keyed by satellite on the station) is passed as deweighted: it sits outside the
/// nominal stochastic model and is counted, not pooled.
void censusFeedVcf(NetworkVcfEpoch& acc, double tow, const NetStation& st,
                   const StationAssembly& R, const Eigen::VectorXd& resid,
                   const Eigen::VectorXd& r) {
    NetworkVcfStationFeed feed(acc, tow);
    const Eigen::Index m = std::min<Eigen::Index>(resid.size(), r.size());
    const bool any_dw = !st.phase_sigma_scale.empty() || !st.gl_code_sigma_scale.empty();
    for (Eigen::Index row = 0; row < m; ++row) {
        const RowTag& tag = rowTagAt(R, row);
        VcfKind kind;
        if (!vcfKindOf(tag.kind, kind)) continue;
        bool dw = false;
        if (any_dw && tag.sat.valid()) {
            const std::string sat = tag.sat.str();
            const bool phase = (kind == VcfKind::Phase || kind == VcfKind::PhaseSecond);
            const std::map<std::string, double>& scale =
                phase ? st.phase_sigma_scale : st.gl_code_sigma_scale;
            const auto hit = scale.find(sat);
            dw = hit != scale.end() && hit->second > 1.0;
        }
        feed.add(tag, (row < R.w.size()) ? R.w(row) : 1.0, resid(row), r(row), dw);
    }
}

/// Fill @p pre for one swept station.  Reads only its arguments; catches everything.
void censusStationPre(const NetworkNormalEquations& kernel, const NetworkBlockBaarda& bb_acc,
                      const NetworkCongruence& cg_acc, bool bb_on, bool cg_on, std::size_t slot,
                      const StationAssembly& R, const Eigen::VectorXd& x_s,
                      const Eigen::MatrixXd& cov_free, const PackedRightFactor* cov_packed,
                      CensusStationPre& pre) noexcept {
    try {
        const Eigen::Index m = R.y.size();
        try { pre.r = kernel.rowRedundancy(slot, R.A_s, R.A_r, R.w, cov_free); pre.r_ok = true; }
        catch (...) { pre.r_ok = false; }
        if (!pre.r_ok || pre.r.size() != m || !(bb_on || cg_on)) return;
        pre.xr_called = true;
        const auto t0 = std::chrono::steady_clock::now();
        try { pre.x_r = kernel.reconstructStation(slot, x_s); }
        catch (...) { pre.x_r.resize(0); }
        pre.xr_ms = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t0).count();
        if (pre.x_r.size() != R.A_r.cols()) return;
        // The walk's classes, satellites and residual, from the walk's own expressions.
        std::vector<NetRowClass> cls(static_cast<std::size_t>(m));
        std::vector<std::string> sat(static_cast<std::size_t>(m));
        for (Eigen::Index row = 0; row < m; ++row) {
            const std::size_t u = static_cast<std::size_t>(row);
            cls[u] = classifyRow(R, row, &sat[u]);
            if (cls[u] == NetRowClass::IonoShRow) sat[u].clear();
        }
        pre.resid = R.y - R.A_s * x_s - R.A_r * pre.x_r;
        if (bb_on) pre.bb = networkBlockBaardaCofactors(bb_acc, kernel, slot, R, cls, sat, pre.resid, cov_free, cov_packed);
        if (cg_on) pre.cg = networkCongruenceCofactor(cg_acc, kernel, slot, R, cls, pre.resid, cov_free, cov_packed);
    } catch (...) {
        // An allocation failure: leave the slot as far as it got; the walk recomputes what is missing.
    }
}

} // namespace

void networkRedundancyCensus(NetworkRun& run, const NetworkEpoch& nep, EpochEvents& events) {
    // ---- From the run and the epoch (the bindings, down to the marker that ends them, which
    //      scripts/nom_epoch_lint.py reads). Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    // The frozen body declares or uses `ep`, so this definition names the parameter nep
    // (specification 3.2).
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkRunTraces& traces = run.traces;
    const SyncedEpoch& se = nep.se;
    const std::vector<NetStation>& stations = run.setup.stations;
    const bool parallel_on = run.setup.parallel_on;
    const int n_threads = run.setup.n_threads;
    const NetworkEstimator& est = run.engines.est;
    const NetworkEstimator::Datum& plan_datum = nep.solve.plan.shared_datum;
    const std::vector<StationAssembly>& asm_res = nep.assembly.asm_res;
    const std::vector<int>& est_index_of = nep.assembly.est_index_of;
    const Eigen::VectorXd& x_s = nep.solve.x_s;
    const std::string& rhs_trip_pending = nep.events.qc.rhs_trip_pending;
    EpochEvents::Census& census_ev = events.census;   // written
    // ---- End of the bindings ----
    net::LosTable& los_rows = ctx.entities.los;   // written
    net::StationTable& station_tbl = ctx.entities.stations;   // written
    if (!ctx.knobs.redun_census_on) return;   // arming gate
    // Alias preamble (seam contract): the body reads the driver's names.
    const auto& nc      = config_.getNetworkConfig();
    auto& carry         = ctx.carry;
    auto& counters      = ctx.counters;
    const double eps        = nc.redundancy_eps;
    const double hot_sigma  = nc.redundancy_hot_sigma;
    const double pivot_eps  = nc.redundancy_pivot_eps;
    const double escal_sig  = nc.redundancy_escalate_sigma;
    const int    stride     = nc.redundancy_census_stride;
    const int    holdoff    = std::max(0, nc.redundancy_event_holdoff_ep);
    // MDB rider on this sweep's r_i (docs/record/SPEC_redundancy_census.md MDB-INC-0).
    // Swept-row MDB uses the census's stride and escalation unchanged: no extra
    // sweep, no second covariance product, one division per swept row.
    const bool   mdb_on     = ctx.knobs.mdb_on && ctx.knobs.mdb_from_census;
    const double mdb_delta0 = baardaDelta0(config_.dataSnoopingCritical());
    // BlockFormal (block-Baarda) rider on this sweep's swept stations
    // ("SPEC §n" in this file: docs/record/attic/SPEC_block_baarda.md).  It inherits the stride, the
    // targeted escalation and the forced full sweeps; SPEC §4 requires no new
    // scheduler, which is why it runs here rather than in a seam of its own.  It
    // needs the post-fit residual, so an empty x_s disarms it; run on the prefit
    // innovation it would produce a plausible ladder of the wrong quantity.
    const bool bb_on = ctx.knobs.bb_on && ctx.carry.bb.enabled() && x_s.size() > 0;
    // Congruence rider, the second rider on this sweep: the coordinate-fault screen
    // in position space (docs/record/SPEC_redundancy_census.md CG-INC-1).  Same host, same
    // stride, same post-fit residual (formed once below and passed to both riders),
    // and the same empty-x_s disarm: run on the prefit innovation it would produce
    // a plausible delta_hat of the wrong quantity.
    const bool cg_on = ctx.knobs.cg_on && ctx.carry.cg.enabled() && x_s.size() > 0;
    // The per-class variance factor, the third rider: it reads the post-fit residual, the
    // weight and the redundancy of every swept observation row, so it shares the residual the
    // two riders above form and the same empty-x_s disarm.
    const bool vcf_on = ctx.knobs.vcf_on && x_s.size() > 0;

    const auto t0 = std::chrono::steady_clock::now();
    ++counters.redun_passes;
    const long long ep = counters.redun_epochs++;   // stride phase; 0 on the first pass

    // ---- the epoch's scalars stay blank unless this pass fills them (epoch events) ----

    const Eigen::Index n_shared = est.numShared();
    if (n_shared <= 0) return;
    const Eigen::MatrixXd& cov_raw = est.sharedCovariance();
    if (cov_raw.rows() != n_shared || cov_raw.cols() != n_shared) {
        if (!counters.redun_cov_warned) {
            counters.redun_cov_warned = true;
            log->warn("Network (redundancy census): ARMED but the shared covariance is "
                      "{}x{} against {} shared columns at TOW {:.1f} — no solve to read. "
                      "Every sweep this run will be skipped (invariant #4).",
                      cov_raw.rows(), cov_raw.cols(), n_shared, se.time.tow);
        }
        return;
    }

    // ---- which stations get the costly sweep this epoch -------------------
    // A flight-recorder epoch always forces a full sweep, so the attribution dump
    // and the census describe the same epoch and a discharge can be attributed in
    // the run where it happens.  Two trip channels, both only read here (each dump
    // seam runs later in the same SB_FRAMEDIAG block and consumes its own):
    //   * an armed rhs_attrib_tow window that has not yet been spent, and
    //   * a trip raised earlier this epoch by a QC trigger site
    //     (SPEC_prefit_census_observability INC-5; "" = no trip).
    const bool trip = (nc.rhs_attrib_tow >= 0.0
                       && ctx.carry.rhs_attrib_done < std::max(1, nc.rhs_attrib_n_ep)
                       && se.time.tow >= nc.rhs_attrib_tow - 0.25)
                   || !rhs_trip_pending.empty();
    // The earthquake response's route B (network.station_open_response, network/qc/StationOpen.hpp): at route A's
    // epoch and the next ones the screen runs in full on demand, so a moved station beyond route A's group is named.
    const bool open_b = ctx.knobs.station_open
                        && ctx.carry.station_open.screenOnDemand(static_cast<long long>(counters.n_loop_epochs));
    const bool sweep_all = censusSweepsThisEpoch(ep, stride, trip || open_b);

    std::set<std::size_t> sweep_set;
    if (sweep_all) {
        for (std::size_t i = 0; i < stations.size() && i < asm_res.size(); ++i)
            if (i < est_index_of.size() && est_index_of[i] >= 0) sweep_set.insert(i);
    } else {
        // Targeted: the stations the cheap tier flagged last epoch.
        for (std::size_t i : carry.redun_escalate_pending)
            if (i < asm_res.size() && i < est_index_of.size() && est_index_of[i] >= 0)
                sweep_set.insert(i);
        if (!sweep_set.empty()) counters.redun_escalations +=
            static_cast<long long>(sweep_set.size());
    }
    carry.redun_escalate_pending.clear();

    // The cheap tier walks every station when escalation is armed, because it
    // decides which stations are swept next epoch; otherwise it walks only the
    // stations being swept, where the cross-flag needs the magnitude half.
    std::set<std::size_t> census_set = sweep_set;
    if (escal_sig > 0.0)
        for (std::size_t i = 0; i < stations.size() && i < asm_res.size(); ++i)
            if (i < est_index_of.size() && est_index_of[i] >= 0) census_set.insert(i);
    if (census_set.empty()) return;

    // Datum-frame shared covariance: one copy, for the whole walk, of the frame the solve
    // built (NetworkEstimator::datumFrameSharedCov).  The exact gauges are zero in it;
    // n_shared_free counts the columns left.
    Eigen::MatrixXd cov_free;
    try { cov_free = est.datumFrameSharedCov(plan_datum); }
    catch (...) { return; }
    Eigen::Index n_shared_free = 0;
    for (Eigen::Index c = 0; c < n_shared; ++c)
        if (!cov_free.col(c).isZero(0.0)) ++n_shared_free;

    const NetworkNormalEquations& kernel = est.normals();

    // network.parallel_redundancy_census: the costly kernels of the walk below (the row
    // redundancies, the back-substitution and the two riders' residual cofactors) for every
    // swept station at once, each into its own slot.  They read only the solved kernel and the
    // station's rows; the walk reads them in its own order and keeps every counter, ladder,
    // event and trace write serial, so its output is the serial walk's.
    std::vector<CensusStationPre> pre;
    std::vector<int> pre_of(asm_res.size(), -1);
    if (nc.parallel_redundancy_census && parallel_on && n_threads > 1) {
        std::vector<std::size_t> pre_sta;
        for (std::size_t i : sweep_set) {
            const StationAssembly& R = asm_res[i];
            if (!R.ok || R.A_s.cols() != n_shared || R.y.size() == 0) continue;
            pre_of[i] = static_cast<int>(pre_sta.size());
            pre_sta.push_back(i);
        }
        pre.resize(pre_sta.size());
        counters.redun_pre_stations += static_cast<long long>(pre_sta.size());
        const NetworkBlockBaarda& bb_acc = ctx.carry.bb;
        const NetworkCongruence& cg_acc = ctx.carry.cg;
        // The riders multiply by the covariance once a block: packed here once, only read in the loop.
        // Without the memory for the packed copy they multiply by the covariance itself, with the same bits.
        std::optional<PackedRightFactor> cov_packed;
        if ((bb_on || cg_on) && !pre_sta.empty()) {
            try { cov_packed.emplace(cov_free); }
            catch (...) { cov_packed.reset(); }
        }
        const PackedRightFactor* const packed = cov_packed ? &*cov_packed : nullptr;
        #pragma omp parallel for schedule(dynamic) num_threads(n_threads)
        for (long long k = 0; k < static_cast<long long>(pre_sta.size()); ++k) {
            const std::size_t i = pre_sta[static_cast<std::size_t>(k)];
            censusStationPre(kernel, bb_acc, cg_acc, bb_on, cg_on,
                             static_cast<std::size_t>(est_index_of[i]), asm_res[i], x_s, cov_free,
                             packed, pre[static_cast<std::size_t>(k)]);
        }
    }

    // ---- per-epoch accumulators -------------------------------------------
    long long ep_rows_data = 0, ep_unchk = 0, ep_unobs = 0, ep_clamped = 0;
    double    ep_unchk_max_s = 0.0;
    double    trace_h = 0.0;
    Eigen::Index n_local_swept = 0;
    bool      swept_any = false;

    auto emit = [&](const char* event, const std::string& sat,
                    const std::string& station, std::optional<double> statistic,
                    std::optional<double> threshold, const std::string& detail) {
        traces.emitEvent(se.time, "REDUNDANCY", event, sat, station, statistic,
                         threshold, "observe", detail);
        ++counters.redun_events;
    };

    for (std::size_t i : census_set) {
        const StationAssembly& R = asm_res[i];
        if (!R.ok || R.A_s.cols() != n_shared || R.y.size() == 0) continue;
        const std::size_t slot = static_cast<std::size_t>(est_index_of[i]);
        const std::string& sname = stations[i].name;

        // ---- cheap tier: classes and the centred magnitude metric ----------
        // Each row's class and satellite come from its contribution tag
        // (network/assembly/RowClassify.hpp).  An SH tie row is filed under no
        // satellite: a whitened tie row spans the slant ionospheres of several lines of
        // sight, so it joins no per-satellite cell, block or bin (the block-Baarda census
        // counts it as an unnamed row), as before the tags, when its only shared columns
        // were the SH coefficients.
        const Eigen::Index m = R.y.size();
        std::vector<NetRowClass> cls(static_cast<std::size_t>(m));
        std::vector<std::string> sat(static_cast<std::size_t>(m));
        for (Eigen::Index row = 0; row < m; ++row) {
            const std::size_t u = static_cast<std::size_t>(row);
            cls[u] = classifyRow(R, row, &sat[u]);
            if (cls[u] == NetRowClass::IonoShRow) sat[u].clear();
        }
        // The statistic covers the classes the prefit census lets raise events
        // (network.prefit_event_classes, phase excluded by default): a phase row's prefit
        // innovation is arc-specific, so its station median is no common mode and it
        // would otherwise supply nearly every cross-flag.
        const StationPrefitCensus pc =
            stationPrefitCensus(cls, R, kCensusMinPoolRows, ctx.knobs.pc_event_mask);
        counters.redun_pool_skips += pc.n_pool_skipped;

        // Escalation latch: this station's largest centred deviation decides
        // whether it gets a targeted sweep next epoch.  The latch is set even when
        // the station is swept this epoch: a park persists, and the next epoch's
        // sweep confirms it.
        if (escal_sig > 0.0 && pc.max_s > escal_sig) {
            carry.redun_escalate_pending.insert(i);
            ++counters.redun_escalate_flagged;   // counts flags, not sweeps taken
        }

        if (sweep_set.find(i) == sweep_set.end()) continue;   // cheap tier only

        // ---- costly tier: per-row redundancy ------------------------------
        const CensusStationPre* p = pre_of[i] >= 0 ? &pre[static_cast<std::size_t>(pre_of[i])] : nullptr;
        Eigen::VectorXd r;
        if (p) {
            if (!p->r_ok) continue;
            r = p->r;
        } else {
            try { r = kernel.rowRedundancy(slot, R.A_s, R.A_r, R.w, cov_free); }
            catch (...) { continue; }
        }
        if (r.size() != m) continue;
        swept_any = true;
        ++counters.redun_station_sweeps;
        n_local_swept += kernel.numLocal(slot);

        // The closure sums over every row (pin and coupling rows carry leverage
        // too); the census statistics below cover data rows only.
        for (Eigen::Index row = 0; row < m; ++row) {
            const double h = 1.0 - r(row);
            if (std::isfinite(h)) trace_h += h;
            if (r(row) <= 0.0) ++ep_clamped;
        }
        counters.redun_rows_all += static_cast<long long>(m);

        // The MDB rider's feed for this station.  It is constructed inside the
        // swept branch so it sees the same rows as the census statistics below;
        // the run-end uncheckable join relies on that shared domain.
        std::optional<NetworkMdbStationFeed> mdb_feed;
        if (mdb_on)
            mdb_feed.emplace(ctx.carry.mdb, se.time.tow, mdb_delta0,
                             ctx.knobs.mdb_event_m, sname, NetMdbSource::Census, eps);

        double sta_sum_r = 0.0;
        long long sta_rows = 0, sta_unchk = 0;
        for (Eigen::Index row = 0; row < m; ++row) {
            const NetRowClass k = cls[static_cast<std::size_t>(row)];
            if (!isDataRowClass(k)) continue;
            ++sta_rows;
            sta_sum_r += r(row);
            // One division per swept data row.  Fed before every usability screen
            // below, so the rider's independent recount of "data rows" and "rows
            // below eps" covers the set the census counts; the join is a check
            // only if both walk the same domain.
            if (mdb_on)
                mdb_feed->add(sat[static_cast<std::size_t>(row)], k,
                              (row < R.w.size()) ? R.w(row) : 1.0, r(row));
            const double s = pc.s[static_cast<std::size_t>(row)];
            if (!(r(row) < eps)) continue;
            ++sta_unchk;                     // uncheckable: counted, never acted on
            if ((ctx.knobs.pc_event_mask & dataClassBit(k)) == 0) {
                ++counters.redun_unchk_class_skipped;   // outside the prefit census's event classes
                continue;
            }
            if (!std::isfinite(s)) continue;
            if (s > ep_unchk_max_s) ep_unchk_max_s = s;
            // ---- the cross-flag -------------------------------------------
            if (isUncheckableHotCell(r(row), s, eps, hot_sigma)) {
                ++counters.redun_uncheckable_hot;
                if (s > counters.redun_max_hot_s) {
                    counters.redun_max_hot_s = s;
                    counters.redun_max_hot_id = fmt::format(
                        "{}/{}/{} @tow {:.1f}", sname,
                        sat[static_cast<std::size_t>(row)].empty()
                            ? "?" : sat[static_cast<std::size_t>(row)],
                        rowClassName(k), se.time.tow);
                }
                // Rate limit per (station, satellite, class), holdoff counted in
                // census passes: a parked cell logs its identity periodically
                // instead of every epoch (120 times an hour at 30 s cadence).
                // The line of sight's holdoff clock of the class (an empty satellite is the
                // station's own row, SatId{}).
                const std::optional<LosId> hid = net::losOf(
                    ctx.entities, static_cast<int>(i), sat[static_cast<std::size_t>(row)]);
                const std::string cls = rowClassName(k);
                const long long* lit =
                    hid ? net::get(ctx.entities.los, *hid, &net::LosState::events, cls,
                                   &net::LosEventState::redun_event_last)
                        : nullptr;
                if (lit == nullptr || (ep - *lit) >= holdoff) {
                    if (hid)
                        net::put(los_rows, *hid, &net::LosState::events, cls,
                                 &net::LosEventState::redun_event_last) = ep;
                    emit("uncheckable_hot_cell", sat[static_cast<std::size_t>(row)],
                         sname, s, hot_sigma,
                         fmt::format("class={};r={:.3e};eps={:g};y={:.4e};w={:.4e};row={}",
                                     rowClassName(k), r(row), eps, R.y(row),
                                     (row < R.w.size()) ? R.w(row) : 1.0, row));
                }
            } else if (s > counters.redun_max_cold_s) {
                // Control for the fallback directive: an uncheckable row that is
                // not hot is counted and never emitted as an event (a healthy
                // single-frequency riser falls here).  Keeping the largest such s
                // makes "counted, and none was hot" checkable at run end.
                counters.redun_max_cold_s = s;
                counters.redun_max_cold_id = fmt::format(
                    "{}/{}/{} @tow {:.1f}", sname,
                    sat[static_cast<std::size_t>(row)].empty()
                        ? "?" : sat[static_cast<std::size_t>(row)],
                    rowClassName(k), se.time.tow);
            }
        }
        if (mdb_on) mdb_feed->finish();   // commit this station's event candidates
        ep_rows_data += sta_rows;
        ep_unchk     += sta_unchk;
        counters.redun_rows        += sta_rows;
        counters.redun_uncheckable += sta_unchk;
        counters.redun_mass        += sta_sum_r;

        // ---- BlockFormal rider: the (station, satellite) LOS blocks ---------
        // docs/record/SPEC_redundancy_census.md BB-INC-1.  It uses the station, rows,
        // hoisted covariance and kernel slot the row census just used, so the added cost
        // is two GEMVs for the residual and, per block (b ≤ 8), one residual cofactor (which
        // solves N_rr against every shared column again) and one or two b×b factorizations.
        if (bb_on || cg_on || vcf_on) {
            // The post-fit residual.  The census statistic itself does not need it
            // (r_i depends on the geometry alone), but T_B does, and
            // StationAssembly::y is the prefit innovation.  The estimator wrapper
            // is used instead of the raw kernel method so this cost is booked in
            // the D0 cov_consumers_ms line and SPEC §5's budget stays checkable.
            //
            // Three riders read the residual (the blocks, the congruence screen, the variance
            // factor).  It is formed here once per station from the local solution the estimator
            // holds since the solve (networkHoldStationSolutions; reconstructStation returns it
            // without a new solve).  Where the parallel pre-pass formed it for the two riders' cofactors,
            // from the same block, solution and locals, its residual is taken.
            Eigen::VectorXd x_r;
            if (p && p->xr_called) {
                // Booked as the estimator wrapper books it (one covariance-consumer call).
                if (kernel.perfTiming()) kernel.accumulateCovConsumer(p->xr_ms);
                x_r = p->x_r;
            } else {
                try { x_r = est.reconstructStation(slot, x_s); }
                catch (...) { x_r.resize(0); }
            }
            if (x_r.size() != R.A_r.cols()) {
                if (bb_on) ++ctx.counters.bb.no_resid;
                if (cg_on) ++ctx.counters.cg.no_resid;
                if (vcf_on) ++ctx.counters.vcf_no_resid;
            } else {
                const bool resid_held = p && p->xr_called && p->resid.size() == m;
                Eigen::VectorXd resid_now;   // stays empty when the pre-pass holds it
                if (!resid_held) resid_now = R.y - R.A_s * x_s - R.A_r * x_r;
                const Eigen::VectorXd& resid = resid_held ? p->resid : resid_now;
                if (vcf_on)
                    censusFeedVcf(ctx.carry.vcf.ep, se.time.tow, stations[i], R, resid, r);
                // Source of the RESPONDED label, built once per station.  It is an
                // estimator-side signal (the post-fit RAIM pass or the gross line-of-sight
                // screen has marked the arc for reseeding this epoch), kept separate from the
                // raw slip-QC verdict that INC-2 corroborates against: if the label and the
                // corroboration shared a source, SPEC §8.2's positive control (the
                // RESPONDED ladder against the CLEAN one) would be circular and
                // could not fail.
                //
                // The marks are read live: the screens write them after the split.
                //
                // This depends on seam order.  The assembly's births (LocalBirth.cpp) and
                // SB_LEVELING's carry harvest (LevelingCarry.cpp) clear the marks that stood before
                // them, those of this epoch's slip scan included, and SB_RAIM then marks this
                // epoch's refloats, so at SB_FRAMEDIAG the set holds the arcs those two screens
                // responded to in this epoch; an arc refloated for a slip alone is not in it.
                // If this feed moved above SB_RAIM, every
                // block would read CLEAN without any warning.
                const std::size_t bb_hits_before = census_ev.bb_hits.size();
                if (bb_on) {
                    std::set<std::string> responded;
                    for (const auto& kv : stations[i].params.amb) {
                        if (!pendingReseed(stations[i].params, kv.first)) continue;
                        responded.insert(net::satKey(kv.first.sat));
                    }
                    networkBlockBaardaSweepStation(
                        ctx.carry.bb, kernel, slot, static_cast<int>(i), R, cls, sat,
                        resid, cov_free, responded, ctx.carry.last_datum_changed,
                        ctx.counters.bb, census_ev.bb_hits,
                        (p && p->xr_called) ? &p->bb : nullptr);
                }

                // ---- Congruence rider: the station's coordinates -------------
                // docs/record/SPEC_redundancy_census.md CG-INC-1.  Runs after the block
                // sweep: INC-3's separability join needs to know whether the
                // per-LOS tier flagged anything at this station in this epoch, and
                // the growth of bb_hits across the block sweep is that verdict.
                // The list holds every station's hits and stays whole to the epoch's end (the emission
                // only reads it); the growth across this station's block sweep is this station's part.
                if (cg_on)
                    networkCongruenceSweepStation(
                        ctx.carry.cg, kernel, slot, static_cast<int>(i), R, cls,
                        resid, cov_free, mdb_delta0, ctx.carry.last_datum_changed,
                        /*block_known=*/bb_on,
                        /*block_flagged=*/bb_on
                            && census_ev.bb_hits.size() > bb_hits_before,
                        ctx.counters.cg, census_ev.cg_hits,
                        (p && p->xr_called) ? &p->cg : nullptr);
            }
        }

        // ---- unobservable local columns (INC-2) ---------------------------
        Eigen::VectorXd piv;
        try { piv = kernel.stationLocalPivots(slot); }
        catch (...) { piv.resize(0); }
        if (piv.size() > 0) {
            counters.redun_pivot_cols += static_cast<long long>(piv.size());
            const std::vector<Eigen::Index> bad = unobservableLocalColumns(piv, pivot_eps);
            ep_unobs += static_cast<long long>(bad.size());
            counters.redun_pivot_flagged += static_cast<long long>(bad.size());
            std::set<std::string> now;
            std::map<Eigen::Index, std::string> labels;
            if (!bad.empty()) labels = localColumnLabels(R, stations[i].params);
            for (Eigen::Index col : bad) now.insert(localLabel(labels, col));
            // Both edges (invariant #7): entry into the set (the decoupling edge)
            // emits an event with the column's identity; exit (the re-coupling
            // edge) is counted.  The per-station set is rebuilt each sweep, so a
            // column that recovers emits again if it becomes unobservable again.
            std::set<std::string>& prev =
                net::put(station_tbl, StationId{static_cast<int>(i)},
                         &net::StationState::redun_unobs_active);
            for (const std::string& kkey : now) {
                if (prev.find(kkey) != prev.end()) continue;
                ++counters.redun_unobs_entered;
                emit("unobservable_local", "", sname, std::nullopt, pivot_eps,
                     fmt::format("key={};n_local={}", kkey, piv.size()));
            }
            for (const std::string& kkey : prev)
                if (now.find(kkey) == now.end()) ++counters.redun_unobs_cleared;
            prev = std::move(now);
        }
    }

    if (swept_any) {
        ++counters.redun_sweeps;
        if (sweep_all) ++counters.redun_sweeps_full;
        else           ++counters.redun_sweeps_targeted;
        if (trip)      ++counters.redun_sweeps_trip;
        counters.redun_r_clamped += ep_clamped;

        // Closure: trace(H) over the swept rows must not exceed the free
        // parameter count they can possibly span.  See the file banner.
        const double n_free = static_cast<double>(n_shared_free)
                            + static_cast<double>(n_local_swept);
        const double slack = n_free - trace_h;
        if (!counters.redun_closure_any || slack < counters.redun_closure_min_slack) {
            counters.redun_closure_any = true;
            counters.redun_closure_min_slack = slack;
        }
        if (slack < -1e-6 * std::max(1.0, n_free)) {
            ++counters.redun_closure_neg;
            if (!counters.redun_closure_warned) {
                counters.redun_closure_warned = true;
                log->warn("Network (redundancy census): CLOSURE VIOLATED at TOW {:.1f} — "
                          "trace(H) = {:.4f} over {} swept row(s) exceeds the {:.0f} free "
                          "parameter(s) they span (slack {:.3e}).  The redundancy numbers "
                          "this run are UNTRUSTED: the covariance or the row stack does "
                          "not describe the system that was solved.",
                          se.time.tow, trace_h, counters.redun_rows_all, n_free, slack);
            }
        }

        // The epoch-status scalars (L1), valid for this epoch only: the writer
        // compares the stamp, so a non-sweep epoch leaves the columns blank
        // instead of repeating an older sweep's numbers.
        census_ev.redun_ep_tow          = se.time.tow;
        census_ev.ep_redun_rows         = ep_rows_data;
        census_ev.ep_uncheckable_rows   = ep_unchk;
        census_ev.ep_uncheckable_max_s  = ep_unchk_max_s;
        census_ev.ep_unobservable_local = ep_unobs;
        // The per-epoch worst identity is not carried: a hot cell reaches
        // network_events.csv with its full identity and the run's worst is in
        // the counters, so a third copy would be state nothing reads.
    }

    counters.redun_wall_ms += std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
}

// ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

// Run-end report: the redundancy and testability census.
int networkRedundancyCensusRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    const NetworkConfig& nc = v.config.getNetworkConfig();

    // --- Redundancy / testability census run-end telemetry --------------------
    // (docs/record/SPEC_redundancy_census.md).  The census claims that the cross-flag has
    // essentially zero false-positive surface, and a reader can check that only with
    // the denominators next to the findings (invariant #4): passes, sweeps, rows,
    // uncheckable rows, and uncheckable rows that were also hot.  Zero hot cells over
    // zero swept rows says nothing about the network; zero hot cells over 400k swept
    // rows with 2k uncheckable is a real negative result.  The lines follow that order.
    if (!ctx.knobs.redun_census_on) return 0;
    const auto& q = ctx.counters;
    if (nc.parallel_redundancy_census)
        log->info("Network (redundancy census): parallel pre-pass ARMED (card PES): {} of {} "
                  "swept (station, epoch) pair(s) computed in parallel ahead of the walk",
                  q.redun_pre_stations, q.redun_station_sweeps);
    log->info("Network (redundancy census): {} seam pass(es), {} sweep epoch(s) "
              "({} full / {} targeted, {} forced by a flight-recorder trip), {} "
              "station-sweep(s), {} escalation(s) taken; {:.1f} ms total wall "
              "({:.2f} ms per station-sweep).",
              q.redun_passes, q.redun_sweeps, q.redun_sweeps_full,
              q.redun_sweeps_targeted, q.redun_sweeps_trip, q.redun_station_sweeps,
              q.redun_escalations, q.redun_wall_ms,
              (q.redun_station_sweeps > 0)
                  ? q.redun_wall_ms / static_cast<double>(q.redun_station_sweeps)
                  : 0.0);
    log->info("Network (redundancy census INC-1): {} DATA row(s) examined ({} rows "
              "total incl. pins/coupling), redundancy mass {:.1f} (mean r = {:.4f}); "
              "{} UNCHECKABLE row(s) at r < {:g} ({:.3f}% of data rows), of which {} "
              "ALSO exceeded s > {:g} — the CROSS-FLAG.  {} event(s) emitted after "
              "the {}-pass per-cell holdoff.",
              q.redun_rows, q.redun_rows_all, q.redun_mass,
              (q.redun_rows > 0) ? q.redun_mass / static_cast<double>(q.redun_rows)
                                 : 0.0,
              q.redun_uncheckable, nc.redundancy_eps,
              (q.redun_rows > 0) ? 100.0 * static_cast<double>(q.redun_uncheckable)
                                         / static_cast<double>(q.redun_rows)
                                 : 0.0,
              q.redun_uncheckable_hot, nc.redundancy_hot_sigma, q.redun_events,
              std::max(0, nc.redundancy_event_holdoff_ep));
    if (q.redun_uncheckable_hot > 0)
        log->warn("Network (redundancy census): WORST cross-flagged cell was {} at "
                  "s = {:.4e} — an UNCHECKABLE row carrying a {:.0f}-sigma centred "
                  "prefit deviation.  Its misfit is invisible to post-fit RAIM, to "
                  "sigma0 and to robust weighting by construction (MDB ~ 1/sqrt(r)), "
                  "so nothing downstream would have flagged it.  This is the parked-"
                  "garbage signature; read it against the topology at that epoch.",
                  q.redun_max_hot_id, q.redun_max_hot_s, q.redun_max_hot_s);
    // Prefer-fallback control.  Uncheckable rows that stay quiet are the
    // single-frequency risers the prefer-fallback directive keeps; naming the worst
    // of them makes "counted, and none was hot" a claim a reader can check.
    if (q.redun_unchk_class_skipped > 0)
        log->info("Network (redundancy census): {} uncheckable row(s) are of a class "
                  "outside network.prefit_event_classes ({}) and were counted, never "
                  "cross-flagged.",
                  q.redun_unchk_class_skipped, nc.prefit_event_classes);
    if (q.redun_uncheckable > q.redun_uncheckable_hot + q.redun_unchk_class_skipped)
        log->info("Network (redundancy census): {} uncheckable row(s) stayed BELOW "
                  "the cross-flag and were counted, never evented and never "
                  "weight-touched (prefer-fallback directive).  Worst of them: {} at "
                  "s = {:.4e}.",
                  q.redun_uncheckable - q.redun_uncheckable_hot - q.redun_unchk_class_skipped,
                  q.redun_max_cold_id.empty() ? std::string("(none finite)")
                                              : q.redun_max_cold_id,
                  q.redun_max_cold_s);
    log->info("Network (redundancy census INC-2): {} local column(s) examined, {} "
              "column-epoch(s) below the {:g} x median pivot floor; {} DECOUPLING "
              "edge(s) evented and {} RE-COUPLING edge(s) counted.",
              q.redun_pivot_cols, q.redun_pivot_flagged, nc.redundancy_pivot_eps,
              q.redun_unobs_entered, q.redun_unobs_cleared);
    // Closure: trace(H) over the swept rows can never exceed the number of free
    // parameters they span.  A negative slack means the covariance or the row stack
    // does not describe the system that was solved, which invalidates every r_i
    // above, so a violation is logged as a warning.
    if (q.redun_closure_any)
        log->info("Network (redundancy census): closure worst slack "
                  "n_free - trace(H) = {:.4e} over {} sweep(s) (must be >= 0); {} "
                  "row(s) hit the kernel's r in [0,1] clamp at 0, and {} centring "
                  "pool(s) were skipped for population < {}.",
                  q.redun_closure_min_slack, q.redun_sweeps, q.redun_r_clamped,
                  q.redun_pool_skips, kCensusMinPoolRows);
    if (q.redun_closure_neg > 0)
        log->warn("Network (redundancy census): {} sweep(s) VIOLATED the closure "
                  "bound.  Every redundancy number in this run is untrusted — do not "
                  "grade the cross-flag on it.", q.redun_closure_neg);
    // --- invariant #4: separate "ran and found nothing" from "never ran" ---
    if (q.redun_passes == 0)
        log->warn("Network (redundancy census): ARMED but the seam ran on ZERO "
                  "epochs — the wiring never executed.  Nothing in this run is "
                  "evidence about the redundancy census.");
    else if (q.redun_sweeps == 0)
        log->warn("Network (redundancy census): ARMED and the seam ran on {} "
                  "epoch(s), but NOT ONE sweep completed — with stride {} and "
                  "escalation {}, either no epoch matched the stride phase or every "
                  "rowRedundancy call threw.  The census is INERT despite looking "
                  "live.", q.redun_passes, nc.redundancy_census_stride,
                  (nc.redundancy_escalate_sigma > 0.0) ? "armed" : "off");
    else if (q.redun_rows == 0)
        log->warn("Network (redundancy census): ARMED, {} sweep(s) ran and ZERO DATA "
                  "rows were examined — every row classified as a pin or a coupling "
                  "row, or every station was skipped on a dimension mismatch.  The "
                  "statistic has no domain.", q.redun_sweeps);
    else if (q.redun_uncheckable == 0)
        log->info("Network (redundancy census): {} data row(s) swept and NOT ONE was "
                  "uncheckable at r < {:g}.  That is a genuine negative result — this "
                  "network's topology cross-checked everything it folded — and it is "
                  "the state in which the cross-flag CANNOT fire, so do not read a "
                  "quiet run as validation of the alarm.",
                  q.redun_rows, nc.redundancy_eps);
    // The escalation path needs both numbers to be readable.  "0 escalations" alone
    // is ambiguous, and under stride 1 it is guaranteed: the scheduled sweep already
    // covers every station, so no latch ever needs acting on.  Reporting only the
    // action would claim more than the counters support (the reverse of live
    // counters over dead wiring).
    if (nc.redundancy_escalate_sigma > 0.0) {
        if (q.redun_escalate_flagged == 0)
            log->info("Network (redundancy census): the free tier ran and NEVER "
                      "flagged a station — no station's centred prefit deviation "
                      "reached {:g} all run.  The targeted path had ZERO "
                      "opportunity, which is NOT evidence that it works.",
                      nc.redundancy_escalate_sigma);
        else if (q.redun_escalations == 0)
            log->info("Network (redundancy census): the free tier raised {} "
                      "station-epoch latch(es) over {:g} and NONE became a targeted "
                      "sweep — expected at stride {} , where the scheduled sweep "
                      "already covers every station.  Grade the targeted path only "
                      "on a stride-0 arm.",
                      q.redun_escalate_flagged, nc.redundancy_escalate_sigma,
                      nc.redundancy_census_stride);
        else
            log->info("Network (redundancy census): the free tier raised {} "
                      "station-epoch latch(es) over {:g}, of which {} became a "
                      "targeted single-station sweep the stride would have missed.",
                      q.redun_escalate_flagged, nc.redundancy_escalate_sigma,
                      q.redun_escalations);
    }
    return 0;
}

// ---- End of the run-end reports ----

}  // namespace GnssProcessor
