/**
 * @file FrameDiag.cpp
 * @brief Network producer trigger instrumentation and the datum-direction
 *        information ratio.
 *
 * See FrameDiag.hpp for the derivation and the row-classification rules.
 * All three functions only read the normals or the solved system and write CSV rows, events and counters.  The station
 * verdict's rule V, when armed, acts on one of the results: the variance windows networkPostfitSigma0 fills.
 */

#include "network/diag/FrameDiag.hpp"

#include "network/state/RunContext.hpp"
#include "common/GnssIdentity.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/assembly/RowClassify.hpp"   // sharedColumnFamily, rowClassOfKind, rowTagAt
#include "network/diag/RunTraces.hpp"
#include "network/qc/StationVerdict.hpp"   // stationVerdictNetVarianceEpoch (the network variance ratio)

#include <Eigen/Dense>
#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <map>
#include <numeric>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// The run-end reports at the end of this file:
#include "network/runend/RunEnd.hpp"
#include <memory>
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "network/driver/SetupResult.hpp"
#include "rinex/MultiRinexSync.hpp"

namespace GnssProcessor {

namespace {

/// Shared-column families the eigenvector mass is partitioned over.  Order is
/// the CSV column order; kFamilyCount is the array bound.
enum Family { kClk = 0, kCb = 1, kPb = 2, kSh = 3, kFamilyCount = 4 };

/// The bucket of one shared column: its family by the one column classifier
/// (@ref sharedColumnFamily: clock, code bias, phase bias, or an SH-VTEC coefficient of
/// either shell).  A column of no family (a clone, a shared-history column, an
/// index outside the layout) is charged to the phase-bias bucket instead of being
/// dropped, so the four masses always sum to 1 and a future family stays in the
/// partition.
Family familyOfColumn(const NetworkEstimator& est, Eigen::Index c) {
    switch (sharedColumnFamily(est, c)) {
        case NetColFam::Clk:   return kClk;
        case NetColFam::Cb:    return kCb;
        case NetColFam::Pb:    return kPb;
        case NetColFam::Sh:    return kSh;
        case NetColFam::Other: return kPb;
    }
    return kPb;
}

/// Number of smallest directions written to the mode-detail file.
constexpr int kModesReported = 3;
/// Per-column participation entries kept per reported mode.
constexpr std::size_t kTopColumns = 8;
/// A column counts toward span_* when it carries at least this share of the mode.
constexpr double kSpanShare = 0.01;

}  // namespace

void networkShSpectrum(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch.  Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkRunTraces& traces = run.traces;
    const SyncedEpoch& se = ep.se;
    NetworkEstimator& est = run.engines.est;
    // ---- End of the bindings ----
    if (!ctx.knobs.trace_sh_spectrum) return;   // arming gate
    if (!traces.sh_spectrum_trace.is_open()) return;

    // reducedSharedNormals() is the cached Schur complement of the accepted solve: what the rank gate tested plus the
    // priors folded after it (networkPostGatePriors), added by addSharedInfo to the cached reduction in place.  By the
    // post-solve call site the reduction has already happened, so this is a cache read, not a second reduce.
    const Eigen::MatrixXd& Nss = est.reducedSharedNormals();
    const Eigen::Index n = Nss.rows();
    if (n <= 0) return;

    Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(Nss, Eigen::ComputeEigenvectors);
    if (es.info() != Eigen::Success) {
        // Logged once per run: a failed eigensolve is a diagnostic gap, not a solve
        // problem (the solution is untouched), but it is reported.
        if (ctx.counters.sh_spectrum_fail_logged == false) {
            ctx.counters.sh_spectrum_fail_logged = true;
            log->warn("Network (P1-3): SelfAdjointEigenSolver did not converge on the "
                      "{}x{} reduced shared normals (TOW {:.1f}); network_sh_spectrum.csv "
                      "will be missing this and any similarly-failing epoch.",
                      Nss.rows(), Nss.cols(), se.time.tow);
        }
        return;
    }
    const Eigen::VectorXd& ev = es.eigenvalues();      // ascending
    const Eigen::MatrixXd& V  = es.eigenvectors();

    // Per-column family map, built once per epoch: the shared layout is rebuilt
    // every epoch, so it cannot be cached across epochs.
    std::vector<Family> fam(static_cast<std::size_t>(n), kPb);
    int n_fam[kFamilyCount] = {0, 0, 0, 0};
    for (Eigen::Index c = 0; c < n; ++c) {
        const Family f = familyOfColumn(est, c);
        fam[static_cast<std::size_t>(c)] = f;
        ++n_fam[f];
    }

    const double ev_min = ev(0);
    const double ev_max = ev(n - 1);
    const double cond   = (ev_min > 0.0) ? (ev_max / ev_min)
                                         : std::numeric_limits<double>::infinity();

    // Mass partition of the smallest direction.  L1 (not L2) mass: the question
    // is how much of this direction lives in the clocks versus the field, and the
    // L1 share of |v| answers it without over-weighting one dominant column the
    // way squared mass would.
    double mass[kFamilyCount] = {0.0, 0.0, 0.0, 0.0};
    int    span[kFamilyCount] = {0, 0, 0, 0};
    {
        const Eigen::VectorXd v0 = V.col(0).cwiseAbs();
        const double l1 = v0.sum();
        if (l1 > 0.0) {
            for (Eigen::Index c = 0; c < n; ++c) {
                const double share = v0(c) / l1;
                mass[fam[static_cast<std::size_t>(c)]] += share;
                if (share >= kSpanShare) ++span[fam[static_cast<std::size_t>(c)]];
            }
        }
    }

    auto& o = traces.sh_spectrum_trace;
    o << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow) << ','
      << n << ',' << n_fam[kClk] << ',' << n_fam[kCb] << ',' << n_fam[kPb] << ','
      << n_fam[kSh] << ','
      << fmt::format("{:.9e}", ev_min) << ',' << fmt::format("{:.9e}", ev_max) << ','
      << fmt::format("{:.9e}", cond);
    for (Eigen::Index k = 0; k < 5; ++k) {
        o << ',';
        if (k < n) o << fmt::format("{:.9e}", ev(k));
    }
    for (int f = 0; f < kFamilyCount; ++f) o << ',' << fmt::format("{:.6f}", mass[f]);
    for (int f = 0; f < kFamilyCount; ++f) o << ',' << span[f];
    // An absolute null-space cutoff in the rank gate's form (rankGateTol · max(λmax,1)), with the λmax of this matrix,
    // which holds the priors folded after the gate; the gate's own cutoff used the λmax before them.
    // Without it ev_min cannot be interpreted: these are pre-datum normals (solve() applies the datum to a copy),
    // so the smallest eigenvalues can include declared gauge freedoms.  A small
    // λ_min is meaningful only relative to this cutoff.
    o << ',' << fmt::format("{:.9e}", est.rankGateTol() * std::max(ev_max, 1.0));
    o << '\n';

    // --- Mode detail (strided) -------------------------------------------
    // Naming the columns that span the smallest directions shows along which
    // direction (for example clock+SH) λ_min dropped.  Strided because it is
    // ~kModesReported × kTopColumns rows per traced epoch.
    const int stride = config_.getNetworkConfig().trace_sh_spectrum_stride;
    if (stride > 0 && traces.sh_spectrum_mode_trace.is_open()
        && (ctx.counters.sh_spectrum_epochs % stride) == 0) {
        auto& m = traces.sh_spectrum_mode_trace;
        const Eigen::Index nmodes = std::min<Eigen::Index>(kModesReported, n);
        for (Eigen::Index j = 0; j < nmodes; ++j) {
            const Eigen::VectorXd vj = V.col(j).cwiseAbs();
            std::vector<Eigen::Index> idx(static_cast<std::size_t>(n));
            std::iota(idx.begin(), idx.end(), Eigen::Index{0});
            const std::size_t keep = std::min<std::size_t>(kTopColumns, idx.size());
            std::partial_sort(idx.begin(), idx.begin() + static_cast<std::ptrdiff_t>(keep),
                              idx.end(),
                              [&](Eigen::Index a, Eigen::Index b) { return vj(a) > vj(b); });
            for (std::size_t t = 0; t < keep; ++t) {
                std::string label;
                try { label = est.sharedColumnLabel(idx[t]); }
                catch (...) { label = "col" + std::to_string(idx[t]); }
                for (char& ch : label) if (ch == ',') ch = ';';   // keep one CSV field
                m << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow) << ','
                  << j << ',' << fmt::format("{:.9e}", ev(j)) << ','
                  << label << ',' << fmt::format("{:.6f}", vj(idx[t])) << '\n';
            }
        }
    }
    ++ctx.counters.sh_spectrum_epochs;
}

void networkPostfitSigma0(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch.  Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkRunTraces& traces = run.traces;
    const SyncedEpoch& se = ep.se;
    const std::vector<NetStation>& stations = run.setup.stations;
    const NetworkEstimator& est = run.engines.est;
    const Eigen::VectorXd& x_s = ep.solve.x_s;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const std::vector<std::vector<PppObservation>>* modeled = &ep.pass_a.modeled;
    // ---- End of the bindings ----
    if (!ctx.knobs.trace_postfit_on) return;   // arming gate
    (void)config_;   // toggles are expressed through which traces are open
    const std::size_t stations_n = stations.size();
    // Keyed extension: active only while its trace is open; with the trace
    // closed it adds no pool work.
    const bool keyed = traces.pf_keyed_trace.is_open();
    // Rows extension: the signed per-row dump, gated the same way.
    const bool rows_on = traces.pf_rows_trace.is_open();
    ctx.carry.ep_sigma0_pf       = 0.0;
    ctx.carry.ep_sigma0_pf_code  = 0.0;
    ctx.carry.ep_sigma0_pf_phase = 0.0;
    ctx.carry.ep_pf_rows         = 0;

    // Each row's class, satellite and signal come from its contribution tag
    // (network/assembly/RowClassify): the observation rows by their declared type
    // (code, phase), the SH ties and the coupling and block rows by their kinds.

    // Keyed pools: SAT / SIG accumulate across stations ({code, phase} pairs);
    // the STA pools are per-station locals written as each station completes.
    std::map<std::string, std::pair<std::vector<double>, std::vector<double>>> sat_pool,
        sig_pool;
    struct PoolStats { std::size_t n; double s0, rms, mx; };
    auto poolStats = [](std::vector<double>& p) -> PoolStats {
        PoolStats s{p.size(), 0.0, 0.0, 0.0};
        if (p.empty()) return s;
        double ss = 0.0;
        for (double v : p) { ss += v * v; if (v > s.mx) s.mx = v; }
        s.rms = std::sqrt(ss / static_cast<double>(p.size()));
        std::nth_element(p.begin(), p.begin() + static_cast<std::ptrdiff_t>(p.size() / 2),
                         p.end());
        s.s0 = 1.4826 * p[p.size() / 2];
        return s;
    };
    auto writeKeyedRow = [&](const char* kind, const std::string& key,
                             std::vector<double>& code, std::vector<double>& phase) {
        const PoolStats c = poolStats(code);
        const PoolStats p = poolStats(phase);
        traces.pf_keyed_trace
            << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow) << ','
            << kind << ',' << key << ','
            << c.n << ',' << fmt::format("{:.4f}", c.s0) << ','
            << fmt::format("{:.4f}", c.rms) << ',' << fmt::format("{:.4f}", c.mx) << ','
            << p.n << ',' << fmt::format("{:.4f}", p.s0) << ','
            << fmt::format("{:.4f}", p.rms) << ',' << fmt::format("{:.4f}", p.mx) << '\n';
    };

    std::vector<double> pool_all, pool_code, pool_phase;
    // The station verdict's network variance ratio reads each station's rows here; rule V, when armed, acts on it.
    const bool net_var = ctx.knobs.station_verdict;
    const double now_s = static_cast<double>(se.time.week) * 604800.0 + se.time.tow;
    // A network-wide gap starts the verdict again: rows from before it are not read with rows after it.  The verdict
    // writes this epoch after this observer, so the gap is the time since its last epoch.
    if (net_var && stationVerdictRestartDue(stationVerdictGapS(ctx.counters, now_s)))
        stationVerdictNetVarianceRestart(ctx.counters);
    // The rows trace's lines of this epoch are formatted into one buffer and written once,
    // after the station loop: the same bytes, without a temporary string per field.  The
    // rows trace has no other writer, so its line order is unchanged.
    fmt::memory_buffer rows_text;
    for (std::size_t i = 0; i < stations_n && i < asm_res.size(); ++i) {
        if (i >= est_index_of.size() || est_index_of[i] < 0) continue;
        const StationAssembly& R = asm_res[i];
        if (!R.ok || R.A_s.cols() != x_s.size() || R.y.size() == 0) continue;

        Eigen::VectorXd x_r;
        try { x_r = est.reconstructStation(static_cast<std::size_t>(est_index_of[i]), x_s); }
        catch (...) { continue; }
        if (x_r.size() != R.A_r.cols()) continue;

        const Eigen::VectorXd v = R.y - R.A_s * x_s - R.A_r * x_r;

        // Keyed: this station's own {code, phase} pools (STA row written below).
        std::vector<double> sta_code, sta_phase;
        // The network variance ratio: this station's sums of w v^2 (r squared) and row counts.
        double nv_code_z2 = 0.0, nv_phase_z2 = 0.0;
        long long nv_code_n = 0, nv_phase_n = 0;
        // Rows: this station's satellite -> elevation (deg) off the modelled set,
        // built only while the rows trace is open (no cost otherwise).
        std::map<std::string, double> sta_el;
        if (rows_on && modeled && i < modeled->size())
            for (const PppObservation& o : (*modeled)[i]) sta_el[o.satellite] = o.elevation;

        for (Eigen::Index row = 0; row < v.size(); ++row) {
            const RowTag& tag = rowTagAt(R, row);
            const double w = (row < R.w.size()) ? R.w(row) : 1.0;
            const NetRowClass cls = rowClassOfKind(tag.kind, w);
            // The SH tie rows (a documented 3-sigma artifact) and the coupling and block
            // rows (statements about the carry, not data) enter no pool.
            if (cls == NetRowClass::IonoShRow || cls == NetRowClass::CplRow) continue;

            const double r = std::abs(v(row)) * std::sqrt(std::max(0.0, w));
            if (!std::isfinite(r)) continue;

            // Code and phase by the row's declared observation type.  Any other row (a
            // pivot pin, a local prior or anchor row, an unclassified row) enters only
            // pool_all and stays unattributed instead of being misfiled.
            const bool phase_row = (cls == NetRowClass::ObsPhase);
            const bool code_row  = (cls == NetRowClass::ObsCode);
            // The row's satellite and observation code, read only by the keyed pools and
            // the rows trace (no string work while both are closed).
            const bool ids = (keyed || rows_on) && (phase_row || code_row);
            const std::string row_sat =
                (ids && tag.sat.valid()) ? tag.sat.str() : std::string();
            const std::string row_sig = ids ? rowObservationCode(tag) : std::string();

            pool_all.push_back(r);
            if (phase_row)      pool_phase.push_back(r);
            else if (code_row)  pool_code.push_back(r);
            if (net_var && phase_row) { nv_phase_z2 += r * r; ++nv_phase_n; }
            else if (net_var && code_row) { nv_code_z2 += r * r; ++nv_code_n; }
            if (keyed && (phase_row || code_row)) {
                auto& sta_pool = phase_row ? sta_phase : sta_code;
                sta_pool.push_back(r);
                if (!row_sat.empty()) {
                    auto& sp = sat_pool[row_sat];
                    (phase_row ? sp.second : sp.first).push_back(r);
                }
                if (!row_sig.empty()) {
                    auto& gp = sig_pool[row_sig];
                    (phase_row ? gp.second : gp.first).push_back(r);
                }
            }
            if (rows_on) {
                if (phase_row || code_row) {
                    // Signed v (metres), the row weight, and the LOS elevation.  The
                    // satellite and the signal are the row tag's (the observation's own
                    // code), so a row whose only shared column is the clock
                    // keeps its signal.
                    if (row_sig.empty()) ++ctx.counters.pf_rows_no_signal;
                    fmt::format_to(std::back_inserter(rows_text), "{},{:.3f},{},{},{},{},{:.5f},{:.6e},",
                                   se.time.week, se.time.tow, stations[i].name, row_sat, row_sig,
                                   phase_row ? "phase" : "code", v(row), w);
                    const auto el = row_sat.empty() ? sta_el.end() : sta_el.find(row_sat);
                    if (el != sta_el.end()) fmt::format_to(std::back_inserter(rows_text), "{:.2f}", el->second);
                    else ++ctx.counters.pf_rows_no_elev;
                    rows_text.push_back('\n');
                    ++ctx.counters.pf_rows_written;
                    ++(phase_row ? ctx.counters.pf_rows_phase : ctx.counters.pf_rows_code);
                } else {
                    ++ctx.counters.pf_rows_unattributed;
                }
            }
        }
        if (keyed && (!sta_code.empty() || !sta_phase.empty()))
            writeKeyedRow("STA", stations[i].name, sta_code, sta_phase);
        if (net_var) {
            const std::optional<StationNetVarWindow> nw = stationVerdictNetVarianceEpoch(
                ctx.counters, static_cast<int>(i), static_cast<int>(stations_n), now_s, nv_code_z2, nv_code_n,
                nv_phase_z2, nv_phase_n);
            if (nw && nw->read && nw->ratio_phase >= StationVerdictRule::kNetVarPhaseBar)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_var_net", "", stations[i].name, nw->ratio_phase,
                                 StationVerdictRule::kNetVarPhaseBar, "measure_only",
                                 fmt::format("window={};phase={:.4f};code={:.4f};base_phase={:.4f};base_code={:.4f};"
                                             "ratio_code={:.3f};n_phase={};n_code={}",
                                             nw->window, nw->phase, nw->code, nw->base_phase, nw->base_code,
                                             nw->ratio_code, nw->phase_n, nw->code_n));
        }
    }
    if (rows_text.size() > 0)
        traces.pf_rows_trace.write(rows_text.data(), static_cast<std::streamsize>(rows_text.size()));
    if (keyed) {
        for (auto& [sat, pools] : sat_pool)
            writeKeyedRow("SAT", sat, pools.first, pools.second);
        for (auto& [sig, pools] : sig_pool)
            writeKeyedRow("SIG", sig, pools.first, pools.second);
    }

    auto robust = [](std::vector<double>& p) -> double {
        if (p.empty()) return 0.0;
        std::nth_element(p.begin(), p.begin() + static_cast<std::ptrdiff_t>(p.size() / 2), p.end());
        return 1.4826 * p[p.size() / 2];
    };
    ctx.carry.ep_pf_rows         = static_cast<long long>(pool_all.size());
    ctx.carry.ep_pf_code_rows    = static_cast<long long>(pool_code.size());
    ctx.carry.ep_pf_phase_rows   = static_cast<long long>(pool_phase.size());
    ctx.carry.ep_sigma0_pf       = robust(pool_all);
    ctx.carry.ep_sigma0_pf_code  = robust(pool_code);
    ctx.carry.ep_sigma0_pf_phase = robust(pool_phase);
    if (ctx.carry.ep_pf_rows > 0) ++ctx.counters.pf_epochs_total;
    else if (ctx.counters.pf_epochs_total == 0 && !ctx.counters.pf_empty_logged) {
        // An inert diagnostic must say so, not look clean.
        ctx.counters.pf_empty_logged = true;
        log->warn("Network (P1-4): the post-fit residual pass is ON "
                  "(network.trace_postfit_sigma0, network.trace_postfit_keyed or "
                  "network.trace_postfit_rows) but the first computed epoch pooled 0 "
                  "residual rows: every station was skipped (no solve membership, dimension "
                  "mismatch, or reconstruct failure) or had no finite residual.  The "
                  "sigma0_pf columns stay blank at every such epoch.");
    }
}

void networkDatumInfoRatio(NetworkRunContext& ctx, NetworkRunTraces& traces,
                           const SyncedEpoch& se, NetworkEstimator& est,
                           int declared_dim,
                           const std::vector<std::string>& registered_clock_sats,
                           double ev_max, bool gate_over_withheld,
                           const Eigen::MatrixXd* N_gate) {
    // The gate writes ev_max < 0 on any exit that computed no spectrum (empty
    // normals, non-square, solver failure).  There is then nothing to measure
    // against, and a cutoff reconstructed from a guess would mislead.
    if (!(ev_max >= 0.0) || declared_dim <= 0) return;
    // The gate's own view when it judged one (the clock clones marginalized;
    // the clock columns keep their indices); the reduced normals otherwise.
    const Eigen::MatrixXd& N = N_gate ? *N_gate : est.reducedSharedNormals();
    const Eigen::Index n = N.rows();
    if (n == 0 || N.cols() != n) return;

    // The gate's own cutoff, reconstructed from its own λmax: no second
    // decomposition and no re-derived tolerance, because every consumer reads the
    // one resolved rank_gate_tol.
    const double cutoff = est.rankGateTol() * std::max(ev_max, 1.0);
    if (!(cutoff > 0.0)) return;

    // Declared datum directions, built analytically.  Plan::declared_dimension counts
    // one satellite-clock gauge per constellation in pin mode, and the direction is
    // the indicator over that constellation's clock columns: what
    // NetworkSbasis::buildSharedDatum groups (`by_const`) and what the sum-to-zero
    // branch writes out as an explicit all-ones row.  No eigensolve is involved:
    // vᵀNv needs the direction, not the spectrum.
    std::map<char, std::vector<Eigen::Index>> by_const;
    for (const std::string& sat : registered_clock_sats) {
        if (sat.empty()) continue;
        try { by_const[letterOfSat(sat)].push_back(est.clockColumn(sat)); }
        catch (...) {}   // not in this epoch's layout, so not part of this epoch's gauge
    }
    if (by_const.empty()) return;

    ++ctx.counters.ddi_epochs;
    bool any_breach = false;
    std::set<std::string> evaluated;   // what this epoch actually judged
    for (const auto& [cc, cols] : by_const) {
        // A one-member group is not a gauge direction in any useful sense (the lone
        // clock is the datum), and normalizing it would report the column's own
        // information as a gauge breach on every epoch.
        if (cols.size() < 2) continue;
        // A range error is tracked by its own flag, not by the sign of q.  N is
        // positive-semidefinite only as a whole: its off-diagonals can be negative, so
        // a partial sum of vᵀNv routinely dips below zero.  Using q's sign as the error
        // sentinel would abort the accumulation on ordinary data and report zero
        // directions on every epoch.
        bool bad = false;
        double q = 0.0;
        for (const Eigen::Index a : cols) {
            if (a < 0 || a >= n) { bad = true; break; }
            for (const Eigen::Index b : cols) {
                if (b < 0 || b >= n) { bad = true; break; }
                q += N(a, b);      // vᵀNv with v = indicator (unnormalized)
            }
            if (bad) break;
        }
        // The completed quadratic form is >= 0 because N is PSD at the gate; a negative
        // final value is rounding at the gauge and is floored to 0 instead of being
        // discarded (a gauge direction reading exactly 0 is the expected case, and
        // dropping it would make that case indistinguishable from a miswire).
        if (bad || !std::isfinite(q)) continue;
        if (q < 0.0) q = 0.0;
        // vᵀv = |cols| for the indicator, so the Rayleigh quotient is q/|cols|.
        const double rq    = q / static_cast<double>(cols.size());
        const double ratio = rq / cutoff;
        if (!std::isfinite(ratio)) continue;
        ++ctx.counters.ddi_dirs;
        const std::string id = fmt::format("CLK|{}", cc);
        evaluated.insert(id);
        if (ctx.counters.ddi_ratio_max < 0.0 || ratio > ctx.counters.ddi_ratio_max) {
            ctx.counters.ddi_ratio_max     = ratio;
            ctx.counters.ddi_ratio_max_tow = se.time.tow;
            ctx.counters.ddi_ratio_max_dir = id;
        }
        if (ctx.counters.ddi_ratio_min < 0.0 || ratio < ctx.counters.ddi_ratio_min)
            ctx.counters.ddi_ratio_min = ratio;

        // A declared gauge taking or losing information changes which information
        // flows into which states, so both edges are events.  The breach edge says a
        // declared gauge stopped being free; the clear edge says it became free again,
        // so a returning direction does not read as a first sighting.
        const bool breach = ratio >= 1.0;
        const bool was    = ctx.carry.ddi_breached.count(id) > 0;
        if (breach) any_breach = true;
        if (breach != was) {
            ++ctx.counters.ddi_breach_edges;
            if (breach) ctx.carry.ddi_breached.insert(id);
            else        ctx.carry.ddi_breached.erase(id);
            traces.emitEvent(se.time, "GATE", breach ? "ddi_breach" : "ddi_clear",
                             std::string(1, cc), "", ratio, 1.0,
                             breach ? "gauge_pinned" : "gauge_free",
                             fmt::format("{} vtNv/|v|={:.6e} cutoff={:.6e} ncol={}",
                                         id, rq, cutoff, cols.size()));
        }
    }
    // A latched direction that is no longer evaluated (its constellation dropped below
    // two registered clocks, or left the layout) emits its clear edge here.  Otherwise
    // the flag would stay latched, and when the direction returned and breached again no
    // edge would fire: the re-coupling would read as already breached (a returning
    // member mistaken for a continuing one).
    for (auto it = ctx.carry.ddi_breached.begin(); it != ctx.carry.ddi_breached.end();) {
        if (evaluated.count(*it)) { ++it; continue; }
        ++ctx.counters.ddi_breach_edges;
        traces.emitEvent(se.time, "GATE", "ddi_clear",
                         it->size() > 4 ? it->substr(4) : std::string{}, "",
                         std::nullopt, 1.0, "not_evaluated",
                         fmt::format("{} left the evaluated set (constellation below two "
                                     "registered clocks, or absent from the layout)", *it));
        it = ctx.carry.ddi_breached.erase(it);
    }
    if (any_breach) {
        ++ctx.counters.ddi_breach_epochs;
        // The coincidence that makes the run-end advice actionable: an over-specified
        // withhold on a breached epoch indicates a filled null, not a misplaced tolerance.
        if (gate_over_withheld) ++ctx.counters.ddi_over_breach;
    }
}

// ---- Run-end reports ----

/**
 * @brief Run-end section: the post-fit sigma0 and the post-fit rows.
 *
 * The post-fit sigma0 pool and the post-fit row trace, each under its trace knob.
 *
 * Gate: each section under its own condition:
 * `config_.getNetworkConfig().trace_postfit_sigma0`;
 * `config_.getNetworkConfig().trace_postfit_rows`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkPostfitRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;

    // Post-fit σ̂0 run-end telemetry.  An
    // instrumented run states how many epochs the instrumentation produced: "0 traced"
    // means the wiring is inert however clean the log looks, and the trigger verdict
    // would rest on an empty file.
    if (config_.getNetworkConfig().trace_postfit_sigma0)
        log->info("Network (P1-4 post-fit σ̂0): {} emitted epoch(s) pooled a post-fit "
                  "residual statistic (last epoch: {} rows, {} of them code and {} phase, "
                  "the rest pins, priors and other rows; σ̂0 "
                  "{:.4f} all / {:.4f} code / {:.4f} phase).  Where no "
                  "ambiguity is carried, every phase row is fitted exactly by its own free "
                  "ambiguity: the phase number is then zero and dilutes the pooled one (no "
                  "phase-side redundancy, so no phase fault shows), and the CODE number is "
                  "the one to read.  Where ambiguities are carried (network.phase_leveling) "
                  "the phase rows are tested, and the phase number is a measurement.  "
                  "MEASURE-ONLY — the A4 withhold ceiling still reads the within-epoch "
                  "RAIM's sigma0_adapt, so this run's emit decisions are unchanged.",
                  ctx.counters.pf_epochs_total, ctx.carry.ep_pf_rows,
                  ctx.carry.ep_pf_code_rows, ctx.carry.ep_pf_phase_rows,
                  ctx.carry.ep_sigma0_pf, ctx.carry.ep_sigma0_pf_code,
                  ctx.carry.ep_sigma0_pf_phase);
    if (config_.getNetworkConfig().trace_postfit_rows)
        // "0 rows under an armed trace" logs at warn level, not as a clean line.
        log->log(ctx.counters.pf_rows_written > 0 ? spdlog::level::info : spdlog::level::warn,
                 "Network (§24.6 post-fit rows): {} SIGNED per-row post-fit residual(s) written "
                 "to network_pf_rows.csv ({} code + {} phase; {} written with an empty "
                 "elev_deg); {} row(s) the pass visited were attributed to neither "
                 "family and NOT written (rows whose tag is not an observation: pivot pins, "
                 "local prior and anchor rows, and unclassified rows; the pass classes "
                 "every row by its contribution tag).  0 written under an ARMED trace "
                 "means the pass never pooled a station: read the P1-4 line.  {} "
                 "written with an empty signal (pf_rows_no_signal, the row tag named no "
                 "signal); 0 expected.",
                 ctx.counters.pf_rows_written, ctx.counters.pf_rows_code, ctx.counters.pf_rows_phase,
                 ctx.counters.pf_rows_no_elev, ctx.counters.pf_rows_unattributed,
                 ctx.counters.pf_rows_no_signal);
    return 0;
}

/**
 * @brief Run-end section: the shared-normal spectrum trace.
 *
 * The shared-normal spectrum trace: epochs written and the stride.
 *
 * Gate: prints under `config_.getNetworkConfig().trace_sh_spectrum`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkShSpectrumRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;

    if (config_.getNetworkConfig().trace_sh_spectrum)
        log->info("Network (P1-3 shared-normal spectrum): {} epoch(s) written to "
                  "network_sh_spectrum.csv (mode detail every {} traced epoch(s)).",
                  ctx.counters.sh_spectrum_epochs,
                  config_.getNetworkConfig().trace_sh_spectrum_stride);
    return 0;
}

// Run-end report of this subsystem: its sections in print order (
// declared in network/diag/FrameDiag.hpp).
int networkFrameDiagRunEnd(const NetworkRunEndView& v) {
    return networkRunEndSections(v, {
        networkPostfitRunEnd,
        networkShSpectrumRunEnd
    });
}

// ---- End of the run-end reports ----

}  // namespace GnssProcessor
