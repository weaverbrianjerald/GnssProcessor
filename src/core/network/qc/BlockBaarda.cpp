/**
 * @file BlockBaarda.cpp
 * @brief BlockFormal: the (station, satellite) LOS block sweep and its emission
 *        ("SPEC §n" here: docs/record/attic/SPEC_block_baarda.md).  BlockBaarda.hpp holds
 *        the design and the two corrections to SPEC §3's recipe.
 *
 * Measure-only.  Nothing here writes a weight, a state or a decision; this
 * translation unit reads the solved system and emits counters, ladders and events.
 * SPEC §9 row 1 assigns any response to a loud block (a deweight, a refloat, an
 * exclusion) to a different mechanism, and §11 states that this census does not act on a
 * block "including the loud ones".
 *
 * ## Cost
 *
 * The sweep runs inside the redundancy census's swept branch, so it inherits that
 * census's schedule and adds no scheduler (SPEC §4).  Per swept station the census forms the
 * post-fit residual (the local solution held since the solve, and two GEMVs) for this rider, the
 * congruence rider and the variance-factor rider.  Per block the cost is one @f$b\times b@f$
 * cofactor and one eigendecomposition (the estimable form) or two @f$b\times b@f$ LDLᵀ (the
 * whole-block form); with @f$b\le 8@f$ that is bounded by the @c rowRedundancy call the census
 * already made for the same station.  SPEC §5's budget is "≤ 2× the census sweep it rides".
 * @c tallies.wall_ms times the sweep and the emission.  Under network.parallel_redundancy_census the
 * cofactors are computed ahead of the sweep: their time, like the residual's, is in the census's own
 * total (@c redun_wall_ms) and not in @c wall_ms, which alone does not check the budget.
 */

#include "network/qc/BlockBaarda.hpp"

#include <chrono>
#include <cstddef>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <fmt/format.h>

#include "network/state/RunContext.hpp"
#include "network/solve/NormalEquations.hpp"
#include "network/diag/RunTraces.hpp"

// The run-end reports at the end of this file:
#include "network/driver/SetupResult.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/driver/RunTypes.hpp"
#include <memory>
#include <spdlog/spdlog.h>
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "rinex/MultiRinexSync.hpp"
#include "network/carry/CarryVce.hpp"
#include "network/slip/RawObservables.hpp"
#include <algorithm>

namespace GnssProcessor {

// ===========================================================================
//  Uncheckable test (the degenerate guard of SPEC §3)
// ===========================================================================

bool blockCofactorIsCheckable(const Eigen::MatrixXd& Q, double rcond_eps,
                              bool* singular, bool* nonfinite) {
    if (singular)  *singular  = false;
    if (nonfinite) *nonfinite = false;
    const Eigen::Index b = Q.rows();
    if (b <= 0 || Q.cols() != b) { if (singular) *singular = true; return false; }
    // A zero row weight puts an infinite entry on the diagonal by design (see the
    // kernel's header note), and the block fails here; a negative weight gives a
    // negative entry, which the pivot test below refuses.
    if (!Q.allFinite()) { if (nonfinite) *nonfinite = true; return false; }

    // Q is PSD by construction, so LDLᵀ is the appropriate factorization and its
    // pivots are the conditioning statistic.  The test is relative: a phase-only
    // block's cofactor entries are around 1e-6 m², and an absolute floor would
    // call every such block singular.
    const Eigen::LDLT<Eigen::MatrixXd> ldlt(Q);
    if (ldlt.info() != Eigen::Success) { if (singular) *singular = true; return false; }
    const Eigen::VectorXd d = ldlt.vectorD();
    if (d.size() != b) { if (singular) *singular = true; return false; }
    double dmax = 0.0, dmin = std::numeric_limits<double>::infinity();
    for (Eigen::Index i = 0; i < b; ++i) {
        const double v = d(i);
        if (!std::isfinite(v)) { if (nonfinite) *nonfinite = true; return false; }
        // A negative pivot is a real finding, not a small value: the cofactor of a
        // PSD quantity cannot have one, so the block's leverage path has lost
        // definiteness and its quadratic form is not a norm.
        if (v <= 0.0) { if (singular) *singular = true; return false; }
        dmax = std::max(dmax, v);
        dmin = std::min(dmin, v);
    }
    if (!(dmin > rcond_eps * dmax)) { if (singular) *singular = true; return false; }
    return true;
}

// ===========================================================================
//  The estimable form (network.block_baarda_estimable)
// ===========================================================================

BlockEstimableForm blockEstimableForm(const Eigen::MatrixXd& Q, const Eigen::VectorXd& w,
                                      const Eigen::VectorXd& e, double eps) {
    BlockEstimableForm out;
    const Eigen::Index b = Q.rows();
    if (b <= 0 || Q.cols() != b || w.size() != b || e.size() != b
        || !Q.allFinite() || !w.allFinite() || !e.allFinite() || !(w.minCoeff() > 0.0)) {
        out.nonfinite = true;
        return out;
    }
    // Whiten with the row weights.  The whitened cofactor is I - H_BB, so its
    // eigenvalues are redundancy numbers in [0, 1] on one scale for code and phase
    // rows; the unwhitened cofactor spans four decades between them, and no single
    // floor means the same thing on both.
    const Eigen::VectorXd s = w.cwiseSqrt();
    const Eigen::MatrixXd Qw = s.asDiagonal() * Q * s.asDiagonal();
    const Eigen::VectorXd ew = s.cwiseProduct(e);
    const Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(Qw);
    if (es.info() != Eigen::Success) { out.nonfinite = true; return out; }
    const Eigen::VectorXd& lam = es.eigenvalues();   // ascending
    const Eigen::MatrixXd& V = es.eigenvectors();

    out.n_lambda = static_cast<int>(std::min<Eigen::Index>(b, kBlockBaardaMaxB));
    for (int k = 0; k < out.n_lambda; ++k) out.lambda[static_cast<std::size_t>(k)] = lam(k);
    for (Eigen::Index k = 0; k < b; ++k) {
        if (!(lam(k) >= eps)) continue;
        const double c = V.col(k).dot(ew);
        out.quad += c * c / lam(k);
        ++out.dof;
    }
    // The row tier of the comparison: only a row with a redundancy number above the
    // floor is one a row test can test, so a row the block absorbed does not stand
    // for the row tier here.
    for (Eigen::Index i = 0; i < b; ++i) {
        if (!(w(i) * Q(i, i) >= eps)) continue;
        ++out.rows_testable;
        out.max_row_T = std::max(out.max_row_T, e(i) * e(i) / Q(i, i));
    }
    return out;
}

// ===========================================================================
//  Per-station block sweep (INC-1)
// ===========================================================================

namespace {

/// Whether a block yielded a statistic, and if not, why not.
struct BlockOutcome {
    bool checkable = false;   ///< @c in.T and @c in.max_row_T are set.
    bool singular  = false;   ///< no statistic: the cofactor cannot be inverted (whole-block form) or no direction passes the floor (estimable form).
    bool nonfinite = false;   ///< no statistic: a non-finite entry.
};

/// The whole-block form: invert the cofactor, and refuse the block when it cannot be
/// inverted.  @p in receives @c T and @c max_row_T.
BlockOutcome wholeBlockForm(const Eigen::MatrixXd& Q, const Eigen::VectorXd& be,
                            NetworkBlockBaarda::Input& in) {
    BlockOutcome out;
    if (!blockCofactorIsCheckable(Q, kBlockCofactorRcondEps, &out.singular, &out.nonfinite))
        return out;
    // T_B = e' Q^-1 e / b, plus the row tier's statistic on the same rows in
    // the same units (the b = 1 case), so the block-only comparison applies one
    // threshold on one scale.
    const Eigen::Index b = Q.rows();
    const Eigen::VectorXd z = Q.ldlt().solve(be);
    const double quad = be.dot(z);
    if (!(quad >= 0.0) || !std::isfinite(quad)) {
        out.singular = true;
        return out;
    }
    in.T = quad / static_cast<double>(b);
    double row_max = 0.0;
    for (Eigen::Index i = 0; i < b; ++i) {
        const double qii = Q(i, i);
        if (!(qii > 0.0) || !std::isfinite(qii)) continue;
        row_max = std::max(row_max, be(i) * be(i) / qii);
    }
    in.max_row_T = row_max;
    out.checkable = true;
    return out;
}

/// The estimable form: test the directions of the block the data constrain, and refuse
/// it only when there are none.  @p in receives @c T, @c max_row_T, @c dof and the spectrum.
BlockOutcome estimableBlockForm(const Eigen::MatrixXd& Q, const Eigen::VectorXd& bw,
                                const Eigen::VectorXd& be, double eps,
                                NetworkBlockBaarda::Input& in) {
    BlockOutcome out;
    const BlockEstimableForm f = blockEstimableForm(Q, bw, be, eps);
    if (f.nonfinite) { out.nonfinite = true; return out; }
    in.n_lambda = f.n_lambda;
    in.lambda   = f.lambda;
    in.dof      = f.dof;
    if (f.dof == 0) { out.singular = true; return out; }
    in.T         = f.quad / static_cast<double>(f.dof);
    in.max_row_T = f.max_row_T;
    out.checkable = true;
    return out;
}

}  // namespace

namespace {

/// One station's data rows by satellite, the blocks networkBlockBaardaSweepStation tests (an
/// unnamed data row is counted in @p unnamed_rows and joins no block).
std::map<std::string, std::vector<Eigen::Index>> blockBaardaRowsBySat(
    Eigen::Index m, const std::vector<NetRowClass>& cls, const std::vector<std::string>& sat,
    long long& unnamed_rows) {
    std::map<std::string, std::vector<Eigen::Index>> by_sat;
    for (Eigen::Index row = 0; row < m; ++row) {
        const NetRowClass k = cls[static_cast<std::size_t>(row)];
        if (!isDataRowClass(k)) continue;
        const std::string& s = sat[static_cast<std::size_t>(row)];
        if (s.empty()) { ++unnamed_rows; continue; }
        by_sat[s].push_back(row);
    }
    return by_sat;
}

/// One block's rows of the shared and local Jacobians, what its cofactor is formed from.
void blockBaardaBlockJacobians(const StationAssembly& R, const std::vector<Eigen::Index>& rows,
                               Eigen::MatrixXd& Bs, Eigen::MatrixXd& Br) {
    const Eigen::Index b = static_cast<Eigen::Index>(rows.size());
    Bs.resize(b, R.A_s.cols());
    Br.resize(b, R.A_r.cols());
    for (Eigen::Index i = 0; i < b; ++i) {
        const Eigen::Index row = rows[static_cast<std::size_t>(i)];
        Bs.row(i) = R.A_s.row(row);
        Br.row(i) = R.A_r.row(row);
    }
}

/// One block's weights and post-fit residuals; false when a residual is not finite (the block is then
/// not tested).
bool blockBaardaBlockRows(const StationAssembly& R, const std::vector<Eigen::Index>& rows,
                          const Eigen::VectorXd& resid, Eigen::VectorXd& bw, Eigen::VectorXd& be) {
    const Eigen::Index b = static_cast<Eigen::Index>(rows.size());
    bw.resize(b);
    be.resize(b);
    for (Eigen::Index i = 0; i < b; ++i) {
        const Eigen::Index row = rows[static_cast<std::size_t>(i)];
        bw(i) = (row < R.w.size()) ? R.w(row) : 0.0;
        be(i) = resid(row);
    }
    return be.allFinite();
}

} // namespace

std::vector<BlockBaardaCofactor> networkBlockBaardaCofactors(const NetworkBlockBaarda& acc,
                                                             const NetworkNormalEquations& kernel,
                                                             std::size_t slot,
                                                             const StationAssembly& R,
                                                             const std::vector<NetRowClass>& cls,
                                                             const std::vector<std::string>& sat,
                                                             const Eigen::VectorXd& resid,
                                                             const Eigen::MatrixXd& cov_free,
                                                             const PackedRightFactor* cov_packed) {
    std::vector<BlockBaardaCofactor> out;
    if (!acc.enabled()) return out;
    const Eigen::Index m = R.y.size();
    if (m <= 0 || resid.size() != m
        || static_cast<Eigen::Index>(cls.size()) < m
        || static_cast<Eigen::Index>(sat.size()) < m) return out;
    long long unnamed_rows = 0;   // the sweep counts these itself
    const std::map<std::string, std::vector<Eigen::Index>> by_sat =
        blockBaardaRowsBySat(m, cls, sat, unnamed_rows);
    for (const auto& kv : by_sat) {
        if (kv.second.empty() || acc.familyIndex(kv.first) < 0) continue;
        Eigen::MatrixXd Bs, Br;
        Eigen::VectorXd bw, be;
        if (!blockBaardaBlockRows(R, kv.second, resid, bw, be)) continue;
        blockBaardaBlockJacobians(R, kv.second, Bs, Br);
        BlockBaardaCofactor c;
        c.sat = kv.first;
        try {
            c.Q = kernel.blockResidualCofactor(slot, Bs, Br, bw, cov_free, cov_packed);
            c.ok = true;
        } catch (...) {
            c.ok = false;
        }
        out.push_back(std::move(c));
    }
    return out;
}

void networkBlockBaardaSweepStation(NetworkBlockBaarda& acc,
                                    const NetworkNormalEquations& kernel,
                                    std::size_t slot, int station_index,
                                    const StationAssembly& R,
                                    const std::vector<NetRowClass>& cls,
                                    const std::vector<std::string>& sat,
                                    const Eigen::VectorXd& resid,
                                    const Eigen::MatrixXd& cov_free,
                                    const std::set<std::string>& responded_sats,
                                    bool datum_changed,
                                    NetworkBlockBaardaTallies& tallies,
                                    std::vector<BlockBaardaHit>& hits,
                                    const std::vector<BlockBaardaCofactor>* cofactors) {
    if (!acc.enabled()) return;
    const Eigen::Index m = R.y.size();
    if (m <= 0 || resid.size() != m
        || static_cast<Eigen::Index>(cls.size()) < m
        || static_cast<Eigen::Index>(sat.size()) < m) return;

    const auto t0 = std::chrono::steady_clock::now();
    ++tallies.station_sweeps;

    // Group the station's data rows by satellite.  Pins and coupling rows are
    // excluded: on a within-epoch re-solve the assembly's coupling rows are
    // re-whitened in a copy before addStation, so they no longer describe the
    // system that was solved, and a pin's weight of about 1e10 would dominate any
    // block it joined.  std::map keeps the block order deterministic across runs,
    // which a hash map would not; the run-end worst-block identity must be
    // reproducible for an A/B comparison.
    const std::map<std::string, std::vector<Eigen::Index>> by_sat =
        blockBaardaRowsBySat(m, cls, sat, tallies.unnamed_rows);
    std::size_t next_cofactor = 0;   // the precomputed cofactors come in this loop's block order

    for (const auto& kv : by_sat) {
        const std::string& s = kv.first;
        const std::vector<Eigen::Index>& rows = kv.second;
        const Eigen::Index b = static_cast<Eigen::Index>(rows.size());
        if (b <= 0) continue;
        if (acc.familyIndex(s) < 0) continue;    // constellation not requested

        NetworkBlockBaarda::Input in;
        in.station = station_index;
        in.sat     = s;
        in.b       = static_cast<int>(b);
        for (Eigen::Index i = 0; i < b; ++i) {
            const NetRowClass k = cls[static_cast<std::size_t>(rows[static_cast<std::size_t>(i)])];
            if (k == NetRowClass::ObsCode)  ++in.n_code;
            if (k == NetRowClass::ObsPhase) ++in.n_phase;
        }
        // SPEC §4's union rule, in the prior-residual census's order: any Responded
        // row makes the block Responded; only otherwise does Frame apply.  Responded
        // is an estimator-side signal and the INC-2 corroboration a raw-observable
        // one, so §8.2's positive control (Responded ladder against Clean ladder)
        // is not circular.
        in.label = (responded_sats.find(s) != responded_sats.end())
                       ? PriorResidualLabel::Responded
                       : (datum_changed ? PriorResidualLabel::Frame
                                        : PriorResidualLabel::Clean);

        Eigen::VectorXd bw, be;
        if (!blockBaardaBlockRows(R, rows, resid, bw, be)) { ++tallies.unnamed_rows; continue; }

        // The residual cofactor: precomputed (network.parallel_redundancy_census, the same call
        // on the same block, in this loop's block order) or computed here.
        Eigen::MatrixXd Q;
        if (cofactors && next_cofactor < cofactors->size()
            && (*cofactors)[next_cofactor].sat == s) {
            const BlockBaardaCofactor& c = (*cofactors)[next_cofactor++];
            if (!c.ok) continue;
            Q = c.Q;
        } else {
            Eigen::MatrixXd Bs, Br;
            blockBaardaBlockJacobians(R, rows, Bs, Br);
            try { Q = kernel.blockResidualCofactor(slot, Bs, Br, bw, cov_free); }
            catch (...) { continue; }
        }
        if (Q.rows() != b) continue;

        const BlockOutcome form = acc.estimable()
            ? estimableBlockForm(Q, bw, be, acc.estimableEps(), in)
            : wholeBlockForm(Q, be, in);
        if (!form.checkable) {
            // Uncheckable: counted under its family and label (no identity is kept), never inverted.
            in.uncheckable = true;
            acc.addBlock(in);
            ++tallies.blocks; tallies.rows += b; ++tallies.uncheckable;
            if (form.singular)  ++tallies.singular;
            if (form.nonfinite) ++tallies.nonfinite;
            continue;
        }

        const NetworkBlockBaarda::BlockStat st = acc.addBlock(in);
        if (!st.accepted) continue;
        ++tallies.blocks; tallies.rows += b;
        if (st.reported) {
            ++tallies.reported;
            if (st.block_only) ++tallies.block_only;
            BlockBaardaHit h;
            h.station = station_index; h.sat = s; h.b = static_cast<int>(b);
            h.dof = in.dof;
            h.t = st.t; h.row_t = st.row_t; h.T = in.T; h.sigma0 = st.sigma0;
            h.n_code = in.n_code; h.n_phase = in.n_phase;
            h.block_only = st.block_only; h.raw_formal = st.raw_formal;
            h.label = in.label; h.corrob = st.corrob;
            hits.push_back(std::move(h));
        }
        if (st.t > tallies.max_t) {
            tallies.max_t  = st.t;
            tallies.max_id = fmt::format("#{}/{} b={} @tow {:.1f}",
                                         station_index, s, b, acc.lastTow());
        }
    }

    tallies.wall_ms += std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
}

// ===========================================================================
//  Emission
// ===========================================================================

namespace {

/// Station name for an identity string, or a positional fallback.  A finding
/// that cannot be named must still be reported (the census's discipline).
std::string stationName(const std::vector<NetStation>& stations, int idx) {
    if (idx < 0 || idx >= static_cast<int>(stations.size()))
        return (idx < 0) ? std::string("(network)") : fmt::format("#{}", idx);
    return stations[static_cast<std::size_t>(idx)].name;
}

}  // namespace

void networkBlockBaardaEmit(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch (the bindings, down to the marker that ends them, which
    //      scripts/nom_epoch_lint.py reads). Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkRunTraces& traces = run.traces;
    const SyncedEpoch& se = ep.se;
    const std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<BlockBaardaHit>& bb_hits = ep.events.census.bb_hits;
    // ---- End of the bindings ----
    net::LosTable& los_rows = ctx.entities.los;   // written
    if (!ctx.knobs.bb_on) return;   // arming gate
    (void)config_;
    (void)log;
    NetworkBlockBaarda& acc = ctx.carry.bb;
    NetworkBlockBaardaTallies& t = ctx.counters.bb;
    if (!acc.enabled()) return;

    const auto t0 = std::chrono::steady_clock::now();
    ++t.passes;

    if (acc.epochBlocks() > 0) ++t.epochs;

    // ---- the per (family x label) ladder rows -----------------------------
    if (traces.block_baarda_trace.is_open()) {
        const auto& fams = acc.families();
        const auto& lad  = NetworkBlockBaarda::ladder();
        for (std::size_t f = 0; f < fams.size(); ++f) {
            for (int li = 0; li < kPriorResidualLabels; ++li) {
                const auto lab = static_cast<PriorResidualLabel>(li);
                const NetworkBlockBaarda::Ladder& L =
                    acc.epochLadder(static_cast<int>(f), lab);
                // All-zero rows would triple the file.  The run-end report skips such a
                // label too, so "this label never happened" shows there only as a missing
                // line; a family with no block at all is named.
                if (L.n_blocks == 0) continue;
                auto& o = traces.block_baarda_trace;
                o << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow) << ','
                  << fams[f] << ',' << priorResidualLabelName(lab) << ','
                  << L.n_blocks << ',' << L.n_rows << ',' << L.n_uncheckable << ','
                  << L.n_raw_formal << ',' << L.n_reported << ',' << L.n_block_only << ','
                  << fmt::format("{:.6g}", acc.sigma0(static_cast<int>(f))) << ','
                  << (acc.sigma0Warm(static_cast<int>(f)) ? 1 : 0) << ','
                  << fmt::format("{:.6g}", acc.sigma0Neff(static_cast<int>(f))) << ','
                  << fmt::format("{:.6g}", L.geoT());
                for (int k = 0; k < NetworkBlockBaarda::kLadderBins; ++k)
                    o << ',' << L.bins[static_cast<std::size_t>(k)];
                o << ',' << fmt::format("{:.6g}", L.max_t)
                  << ',' << fmt::format("{:.6g}", L.max_T)
                  << ',' << fmt::format("{:.6g}", L.max_row_t)
                  << ',' << L.max_b
                  << ',' << stationName(stations, L.max_station)
                  << ',' << L.max_sat
                  << ',' << (L.max_block_only ? 1 : 0);
                for (int r = 0; r < 2; ++r)
                    for (int c = 0; c < kPriorResidualCorrobs; ++c)
                        o << ',' << L.contingency[static_cast<std::size_t>(r)]
                                               [static_cast<std::size_t>(c)];
                o << '\n';
                (void)lad;
            }
        }
    }

    // ---- per-block identities, rate-limited -------------------------------
    const long long now_ep = acc.epochs();
    const long long holdoff = ctx.knobs.bb_event_holdoff;
    for (const BlockBaardaHit& h : bb_hits) {
        const std::string sname = stationName(stations, h.station);
        // The line of sight's holdoff clock (the station by NAME, O3).
        const std::optional<LosId> hid = net::losOfName(ctx.entities, sname, h.sat);
        const long long* last = hid ? net::get(ctx.entities.los, *hid, &net::LosState::bb_event_last)
                                    : nullptr;
        if (last != nullptr && now_ep - *last < holdoff)
            continue;
        if (hid) net::put(los_rows, *hid, &net::LosState::bb_event_last) = now_ep;
        // The statistic goes in `detail` as well as in the typed column: emitEvent
        // formats statistic and threshold with a fixed 6 decimals, which prints a
        // small t_B from a well-conditioned block as 0.000000.
        traces.emitEvent(se.time, "BLOCKBAARDA",
                         h.block_only ? "block_only_outlier" : "block_outlier",
                         h.sat, sname, h.t, acc.reportSigma(), "observe",
                         fmt::format("t_B={:.6g};T_B={:.6g};row_t={:.6g};b={};"
                                     "n_code={};n_phase={};sigma0={:.6g};label={};"
                                     "corrob={};raw_formal={}",
                                     h.t, h.T, h.row_t, h.b, h.n_code, h.n_phase,
                                     h.sigma0, priorResidualLabelName(h.label),
                                     priorResidualCorrobName(h.corrob),
                                     h.raw_formal ? 1 : 0)
                             // The estimable form names the directions it tested.
                             + (h.dof > 0 ? fmt::format(";dof={}", h.dof) : std::string()));
        ++t.events;
    }

    t.wall_ms += std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
}

// ===========================================================================
//  Run-end readout (standing invariant #4)
// ===========================================================================

void networkBlockBaardaRunEnd(const NetworkRunContext& ctx,
                              const std::shared_ptr<spdlog::logger>& log,
                              const std::vector<NetStation>& stations) {
    const NetworkBlockBaarda& acc = ctx.carry.bb;
    const NetworkBlockBaardaTallies& t = ctx.counters.bb;
    if (!acc.enabled()) return;

    // Denominators first: this line separates "the sweep ran and found nothing"
    // from "the sweep never ran".
    log->info("Network (block-Baarda census): {} emission pass(es), {} with blocks, "
              "{} station-sweep(s), {} block(s) over {} data row(s); {} uncheckable "
              "({} singular, {} non-finite), {} unnamed row(s), {} station(s) with no "
              "post-fit residual; {} reported, {} block-only; {} event(s); {:.1f} ms.",
              t.passes, t.epochs, t.station_sweeps, t.blocks, t.rows, t.uncheckable,
              t.singular, t.nonfinite, t.unnamed_rows, t.no_resid, t.reported,
              t.block_only, t.events, t.wall_ms);

    if (t.station_sweeps == 0) {
        log->info("Network (block-Baarda census): ARMED but NO station sweep ever ran "
                  "— the redundancy census's stride/escalation never selected a station "
                  "(or every one was skipped).  This is a WIRING reading, not a finding.");
        return;
    }
    if (t.blocks == 0) {
        log->info("Network (block-Baarda census): {} station-sweep(s) produced ZERO "
                  "blocks.  Either no data row could be named with a satellite ({} "
                  "unnamed) or no requested constellation was present.  Not a finding.",
                  t.station_sweeps, t.unnamed_rows);
        return;
    }

    // The size histogram comes before any ladder.  A run whose blocks were all
    // b = 1 produces a ladder identical to the scalar w-test and an INC-3 fraction
    // of 0 by construction, which would read as "no smearing" when there was no
    // multi-row block for a fault to spread across.
    {
        const auto& hb = acc.sizeHistogram();
        std::string hist;
        for (int k = 0; k <= kBlockBaardaMaxB; ++k) {
            if (hb[static_cast<std::size_t>(k)] == 0) continue;
            hist += fmt::format("{}b={}{}:{}", hist.empty() ? "" : "  ",
                                (k == kBlockBaardaMaxB) ? ">" : "",
                                (k == kBlockBaardaMaxB) ? kBlockBaardaMaxB : k + 1,
                                hb[static_cast<std::size_t>(k)]);
        }
        log->info("Network (block-Baarda census): block sizes  {}  |  composition: "
                  "{} code+phase, {} code-only, {} phase-only.  A b=1 population "
                  "cannot smear, so the INC-3 fraction below is only interpretable "
                  "against this line.",
                  hist.empty() ? "(none)" : hist, acc.runMixedBlocks(),
                  acc.runCodeOnlyBlocks(), acc.runPhaseOnlyBlocks());
    }

    // The estimable form's own denominators: how many directions each block size kept, and
    // the typical spectrum behind that.  A block that lost a direction is not a block that
    // failed a test; the lost direction is the one a free column of the line of sight absorbs.
    if (acc.estimable()) {
        std::string kept, spectra;
        long long lost = 0, none = 0, total = 0;
        for (int b = 1; b <= kBlockBaardaMaxB + 1; ++b) {
            std::string cells;
            for (int d = kBlockBaardaMaxB; d >= 0; --d) {
                const long long n = acc.rankHistogram(b, d);
                if (n == 0) continue;
                cells += fmt::format("{}{} kept: {}", cells.empty() ? "" : ", ", d, n);
                total += n;
                if (d < std::min(b, kBlockBaardaMaxB)) lost += n;
                if (d == 0) none += n;
            }
            if (cells.empty()) continue;
            const std::string label = (b > kBlockBaardaMaxB) ? fmt::format(">{}", kBlockBaardaMaxB)
                                                             : fmt::format("{}", b);
            kept += fmt::format("{}b={} ({})", kept.empty() ? "" : "  |  ", label, cells);
            if (acc.spectrumCount(b) <= 0) continue;
            std::string lam;
            for (int k = 0; k < std::min(b, kBlockBaardaMaxB); ++k)
                lam += fmt::format("{}{:.3g}", k ? " " : "", acc.spectrumMean(b, k));
            spectra += fmt::format("{}b={} [{}]", spectra.empty() ? "" : "  |  ", label, lam);
        }
        log->info("Network (block-Baarda census): estimable form, a direction is kept at a "
                  "redundancy number of at least {:g}.  Blocks by size and directions kept: "
                  "{}.  {} of {} block(s) lost at least one direction, {} kept none.",
                  acc.estimableEps(), kept.empty() ? "(none)" : kept, lost, total, none);
        log->info("Network (block-Baarda census): estimable form, mean redundancy numbers of "
                  "the whitened block cofactor, smallest first: {}.  A value near 0 is a "
                  "direction a free column of the line of sight absorbs; near 1 is a direction "
                  "the rest of the network checks.",
                  spectra.empty() ? "(none)" : spectra);
    }

    const auto& fams = acc.families();
    const auto& lad  = NetworkBlockBaarda::ladder();
    long long tot_reported = 0, tot_block_only = 0;
    for (std::size_t f = 0; f < fams.size(); ++f) {
        const int fi = static_cast<int>(f);
        if (acc.runBlocks(fi) == 0) {
            log->info("Network (block-Baarda census) '{}': ZERO blocks over the run — "
                      "the constellation was requested but never swept.  Distinct from "
                      "'swept and quiet'.", fams[f]);
            continue;
        }
        log->info("Network (block-Baarda census) '{}': sigma0 = {:.4g} ({}, n_eff = "
                  "{:.1f}).  sigma0 is a SCALE, not a test — it is deliberately "
                  "unclamped, so a value below 1 means this family's blocks are "
                  "QUIETER than the model says and every t_B below is inflated "
                  "accordingly.",
                  fams[f], acc.sigma0(fi), acc.sigma0Warm(fi) ? "warm" : "WARM-UP",
                  acc.sigma0Neff(fi));
        for (int li = 0; li < kPriorResidualLabels; ++li) {
            const auto lab = static_cast<PriorResidualLabel>(li);
            const NetworkBlockBaarda::Ladder& L = acc.runLadder(fi, lab);
            if (L.n_blocks == 0) continue;
            std::string ladder_txt;
            for (int k = 0; k < NetworkBlockBaarda::kLadderBins; ++k)
                ladder_txt += fmt::format("{}>{:g}:{} ({:.3f}%)",
                                          k ? "  " : "", lad[static_cast<std::size_t>(k)],
                                          L.bins[static_cast<std::size_t>(k)],
                                          100.0 * L.frac(k));
            log->info("Network (block-Baarda census) '{}'/{}: n = {} block(s) / {} row(s) "
                      "({} uncheckable, {} raw-formal), geo(t_B) = {:.4g} (a "
                      "calibrated ratio, not the geometric mean of t_B: 1 where sigma0 fits "
                      "these blocks).  Ladder over "
                      "t_B (a VARIANCE RATIO, E = 1 under H0 — NOT the sigma units of the "
                      "prior-residual ladder): {}",
                      fams[f], priorResidualLabelName(lab), L.n_blocks, L.n_rows,
                      L.n_uncheckable, L.n_raw_formal, L.geoT(), ladder_txt);
            if (L.max_station >= 0 || !L.max_sat.empty())
                log->info("Network (block-Baarda census) '{}'/{}: worst block t_B = "
                          "{:.4g} (T_B = {:.4g}, loudest row t = {:.4g}, b = {}) at "
                          "{}/{} @tow {:.1f}{}",
                          fams[f], priorResidualLabelName(lab), L.max_t, L.max_T,
                          L.max_row_t, L.max_b, stationName(stations, L.max_station),
                          L.max_sat, L.max_tow,
                          L.max_block_only ? "  [BLOCK-ONLY: every row of it was "
                                             "individually quiet]" : "");
            tot_reported   += L.n_reported;
            tot_block_only += L.n_block_only;

            if (acc.corroborating()) {
                // The b-cell of the INC-2 contingency: loud block, raw observable
                // measurably flat.
                const auto& c = L.contingency;
                const long long hi_n = c[0][0] + c[0][1] + c[0][2];
                log->info("Network (block-Baarda census) '{}'/{}: contingency  "
                          "loud x [no_evidence {}, raw_flat {}, raw_stepped {}] | "
                          "quiet x [{}, {}, {}].  b-cell (loud AND raw-flat) = {} of {} "
                          "loud = {:.1f}% — the fraction of loud blocks the raw "
                          "observables do NOT corroborate.",
                          fams[f], priorResidualLabelName(lab),
                          c[0][0], c[0][1], c[0][2], c[1][0], c[1][1], c[1][2],
                          c[0][1], hi_n,
                          hi_n > 0 ? 100.0 * static_cast<double>(c[0][1])
                                              / static_cast<double>(hi_n) : 0.0);
            }
        }
    }

    // ---- block-only fraction, the census's headline number (INC-3) ----------
    if (tot_reported == 0) {
        log->info("Network (block-Baarda census): INC-3 — ZERO blocks cleared t_B > "
                  "{:.3g} over {} block(s), so the smearing fraction is UNDEFINED, not "
                  "zero.  Either the field is quiet at this threshold or sigma0 has "
                  "absorbed the tail; read the ladders above before concluding either.",
                  acc.reportSigma(), t.blocks);
    } else {
        log->info("Network (block-Baarda census): INC-3 — block_only / blocks_flagged = "
                  "{} / {} = {:.1f}%.  This is the population invisible to EVERY existing "
                  "tier: loud as a block, and every one of its rows individually below "
                  "the same threshold.  SPEC 8.4 — if this is ~0 the block tier adds "
                  "nothing here and that closes the question honestly.",
                  tot_block_only, tot_reported,
                  100.0 * static_cast<double>(tot_block_only)
                        / static_cast<double>(tot_reported));
    }
    if (!t.max_id.empty())
        log->info("Network (block-Baarda census): worst block of the run t_B = {:.4g} "
                  "at {}.", t.max_t, t.max_id);
}

// ---- The predict half (frozen text of Application::networkProcessEpoch_,
//      moved by scripts/nom_ep2_cut.py) ----
void networkBlockBaardaPredict(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch (the bindings, down to the marker that ends them, which
    //      scripts/nom_epoch_lint.py reads). Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    NetworkRunContext& ctx = run.ctx;
    const SyncedEpoch& se = ep.se;
    const double pl_now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    if (ctx.knobs.bb_on) ctx.carry.bb.beginEpoch(pl_now_s, se.time.tow);
}

// ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

// Run-end report: the BlockFormal LOS-block census.
int networkBlockBaardaRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    const NetworkSetupResult& setup = v.setup;

    // --- BlockFormal LOS-block census run-end telemetry ----------------------
    // (docs/record/SPEC_redundancy_census.md §10.4).  "The block tier found no smearing" and
    // "there was never a block to smear across" produce identical ladders
    // (invariant #4), so the block-size histogram is reported before any occupancy,
    // and INC-3's fraction comes last, with its denominator.  The body is in
    // network/qc/BlockBaarda.cpp, next to the sweep that produces the numbers.
    if (ctx.knobs.bb_on)
        networkBlockBaardaRunEnd(ctx, log, setup.stations);
    return 0;
}

// ---- End of the run-end reports ----

// Setup builder; documented at its declaration in network/qc/BlockBaarda.hpp.
void networkBlockBaardaArm(NetworkRun& run) {
    // ---- From the run (the bindings, down to the marker that ends them, which
    //      scripts/nom_epoch_lint.py reads). ----
    NetworkRunContext& ctx = run.ctx;
    const NetworkConfig& nc = run.nc;
    const SlipQcChannel& slip_qc = run.engines.slip_qc;
    // ---- End of the bindings ----
    // The block-Baarda accumulator lives in ctx.carry (its feed site is inside
    // the redundancy-census seam, which once took ctx but no run-TU reference;
    // the seam takes the run now, and moving the accumulator to the
    // run's engines is a later step), so it is seated here from config rather than
    // constructed by the context.  An
    // unarmed run keeps the default-constructed empty-family instance, whose
    // enabled() is false, and allocates nothing.
    if (ctx.knobs.bb_on) {
        ctx.carry.bb = NetworkBlockBaarda(
            NetworkCarryVce::parseComponents(nc.block_baarda_families),
            static_cast<double>(nc.block_baarda_window_epochs),
            static_cast<double>(std::max(0, nc.block_baarda_min_blocks)),
            ctx.knobs.bb_report_sigma, ctx.knobs.bb_corrob,
            ctx.knobs.bb_estimable ? ctx.knobs.bb_estimable_eps : 0.0);
        // Corroboration resolver.  A block is a (station, satellite) pair, the key
        // RawSlipEpoch::verdict is stored under, so unlike the prior-residual
        // resolver this needs no count over stations or satellites and no majority vote
        // (priorResidualConsensus), and the b-cell is meaningful at block granularity.
        //
        // `station` here is the app roster index (the census loop's `i`), not the
        // kernel slot: ep.verdict is indexed by the former, and a slot lookup
        // would silently read another station's satellites.
        if (ctx.knobs.bb_corrob) {
            ctx.carry.bb.setCorroborator(
                [&slip_qc](int station, std::string_view sat) -> PriorResidualCorrob {
                    const RawSlipEpoch& ep = slip_qc.epoch;
                    if (station < 0
                        || static_cast<std::size_t>(station) >= ep.verdict.size()
                        || sat.empty())
                        return PriorResidualCorrob::NoEvidence;
                    const auto& vmap = ep.verdict[static_cast<std::size_t>(station)];
                    const auto it = vmap.find(std::string(sat));
                    // No entry, or an entry with no adjacent-epoch predecessor to
                    // difference against, is NoEvidence, never Flat: a missing
                    // step test says nothing about a step.  A code-only or
                    // single-frequency LOS always lands here.
                    if (it == vmap.end() || !it->second.measured)
                        return PriorResidualCorrob::NoEvidence;
                    return it->second.stepped ? PriorResidualCorrob::Stepped
                                              : PriorResidualCorrob::Flat;
                });
        }
    }
}

}  // namespace GnssProcessor
