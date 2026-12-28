/**
 * @file CovarianceIdentity.cpp
 * @brief Implementation of the covariance identity check (network/diag/CovarianceIdentity.hpp).
 */

#include "network/diag/CovarianceIdentity.hpp"

#include "common/GnssTypes.hpp"           // GnssTime
#include "common/ParamRef.hpp"
#include "network/carry/CouplingExact.hpp"
#include "network/diag/CovarianceIdentityCounters.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"       // NetworkEpoch
#include "network/driver/Run.hpp"         // NetworkRun
#include "network/driver/RunTypes.hpp"    // StationAssembly, NetStation
#include "network/driver/SetupResult.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/solve/Estimator.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"       // SyncedEpoch

#include <Eigen/Dense>
#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace GnssProcessor {

namespace {

constexpr double kCviNaN = std::numeric_limits<double>::quiet_NaN();
/// Border noise at or below this enters no common step (m^2): 0.1 mm.
constexpr double kCviMinNoiseM2 = 1e-8;
/// Directions of the common step at or below this variance are dropped (m^2): 0.01 mm.
constexpr double kCviMinStepM2 = 1e-10;
/// A clock whose noise in one epoch is above this counts as folded loose (m^2): 1 cm.  A held clock
/// gets about 1e-6 at 30 s, a loose one 3e-2.
constexpr double kCviLooseM2 = 1e-4;
/// The names of a carried position offset's components.
constexpr const char* kCviAxis[3] = {"east", "north", "up"};
/// The bars the run-end report counts below, and the bar below which a station is named.
constexpr double kCviLow = 0.8;
constexpr double kCviVeryLow = 0.5;
constexpr double kCviHigh = 1.25;
/// Stations named per epoch, and links named per station.
constexpr std::size_t kCviNamedStations = 5;
constexpr std::size_t kCviNamedLinks = 4;
/// Relative slack before an entering variance counts as smaller than the one left.
constexpr double kCviShrinkTol = 1e-6;
/// Two times within this are one epoch (s), the tolerance the row update uses.
constexpr double kCviSameEpochS = 1e-6;

/// The inverse of a symmetric positive definite matrix through a factor in correlation scaling.
/// @return false when a diagonal entry or a pivot is not positive, or an entry is not finite.
bool cviInverse(const Eigen::MatrixXd& a, Eigen::MatrixXd& inv) {
    const Eigen::Index n = a.rows();
    if (n == 0) { inv.resize(0, 0); return true; }
    if (a.cols() != n || !a.allFinite() || !(a.diagonal().minCoeff() > 0.0)) return false;
    const Eigen::VectorXd s = a.diagonal().cwiseSqrt().cwiseInverse();
    Eigen::MatrixXd c = s.asDiagonal() * a * s.asDiagonal();
    c = 0.5 * (c + c.transpose()).eval();
    const Eigen::LDLT<Eigen::MatrixXd> f(c);
    if (f.info() != Eigen::Success || !(f.vectorD().minCoeff() > 0.0)) return false;
    inv = f.solve(Eigen::MatrixXd::Identity(n, n));
    inv = (s.asDiagonal() * inv * s.asDiagonal()).eval();
    inv = 0.5 * (inv + inv.transpose()).eval();
    return inv.allFinite();
}

/// The inverse over the columns @p keep of @p a, zero in every other row and column.
bool cviInverseOver(const Eigen::MatrixXd& a, const std::vector<Eigen::Index>& keep, Eigen::MatrixXd& out) {
    const Eigen::Index k = static_cast<Eigen::Index>(keep.size());
    Eigen::MatrixXd sub(k, k), inv;
    for (Eigen::Index q = 0; q < k; ++q)
        for (Eigen::Index p = 0; p < k; ++p) sub(p, q) = a(keep[static_cast<std::size_t>(p)], keep[static_cast<std::size_t>(q)]);
    if (!cviInverse(sub, inv)) return false;
    out = Eigen::MatrixXd::Zero(a.rows(), a.cols());
    for (Eigen::Index q = 0; q < k; ++q)
        for (Eigen::Index p = 0; p < k; ++p) out(keep[static_cast<std::size_t>(p)], keep[static_cast<std::size_t>(q)]) = inv(p, q);
    return true;
}

/// Add @p sign times X N^-1 X' to the lower triangle of the leading corner of @p border, with N the
/// factored local normals of a station and X its border block.
void cviAddReduction(Eigen::MatrixXd& border, const Eigen::MatrixXd& x, const Eigen::LDLT<Eigen::MatrixXd>& f, double sign) {
    Eigen::MatrixXd z = f.transpositionsP() * x.transpose();
    f.matrixL().solveInPlace(z);
    z = (f.vectorD().cwiseSqrt().cwiseInverse().asDiagonal() * z).eval();
    auto corner = border.topLeftCorner(x.rows(), x.rows());
    corner.selfadjointView<Eigen::Lower>().rankUpdate(z.transpose(), sign);
}

/// One station inside @ref covarianceStepCompare: both factors of its local normals, its honest
/// border block and the inverses of its two row blocks.
struct CviStationWork {
    Eigen::LDLT<Eigen::MatrixXd> f_engine;
    Eigen::LDLT<Eigen::MatrixXd> f_honest;
    Eigen::MatrixXd x_honest;   // (border + common) x local
    Eigen::MatrixXd w_in, w_honest;
    bool replaced{false};
};

/// Replace a station's carried rows by the honest ones in its own normals and in the border's
/// (lower triangle).
/// @return false when a block or the local normals do not factor (nothing is changed then).
bool cviReplaceRows(const CovarianceStepStation& s, Eigen::Index ns, Eigen::Index nc,
                    Eigen::MatrixXd& border, CviStationWork& w) {
    const Eigen::Index n = static_cast<Eigen::Index>(s.cols.size());
    if (s.sigma_in.rows() != n || s.sigma_honest.rows() != n || s.m_in.cols() != n
        || s.m_honest.cols() != n || s.load.rows() != n || s.load.cols() != nc)
        return false;
    if (!cviInverse(s.sigma_in, w.w_in) || !cviInverse(s.sigma_honest, w.w_honest)) return false;
    // The change of the rows' weight, formed without the difference of two large inverses.
    Eigen::MatrixXd dw = -(w.w_honest * (s.sigma_honest - s.sigma_in) * w.w_in);
    dw = 0.5 * (dw + dw.transpose()).eval();
    Eigen::MatrixXd n_honest = s.n_rr;
    for (Eigen::Index b = 0; b < n; ++b)
        for (Eigen::Index a = 0; a < n; ++a)
            n_honest(s.cols[static_cast<std::size_t>(a)], s.cols[static_cast<std::size_t>(b)]) += dw(a, b);
    w.f_honest.compute(n_honest);
    if (w.f_honest.info() != Eigen::Success || !(w.f_honest.vectorD().minCoeff() > 0.0)) return false;

    const Eigen::MatrixXd dmw = (s.m_honest - s.m_in) * w.w_honest + s.m_in * dw;   // border x rows
    const Eigen::MatrixXd lw  = s.load.transpose() * w.w_honest;                    // common x rows
    w.x_honest = Eigen::MatrixXd::Zero(ns + nc, s.n_rr.rows());
    w.x_honest.topRows(ns) = s.n_sr;
    for (Eigen::Index a = 0; a < n; ++a) {
        const Eigen::Index c = s.cols[static_cast<std::size_t>(a)];
        w.x_honest.col(c).head(ns) += dmw.col(a);
        w.x_honest.col(c).tail(nc) -= lw.col(a);
    }
    cviAddReduction(border, s.n_sr, w.f_engine, 1.0);
    const Eigen::MatrixXd mw_honest = s.m_honest * w.w_honest, mw_in = s.m_in * w.w_in;
    border.topLeftCorner(ns, ns).triangularView<Eigen::Lower>() += mw_honest * s.m_honest.transpose();
    border.topLeftCorner(ns, ns).triangularView<Eigen::Lower>() -= mw_in * s.m_in.transpose();
    if (nc > 0) {
        border.bottomLeftCorner(nc, ns) -= lw * s.m_honest.transpose();
        border.bottomRightCorner(nc, nc) += lw * s.load;
    }
    cviAddReduction(border, w.x_honest, w.f_honest, -1.0);
    w.replaced = true;
    return true;
}

/// The covariance of one station's target with everything, in one of the two systems: the target's
/// own local column of the inverse, and its border part.
struct CviDirection {
    Eigen::VectorXd local;    // N_rr^-1 e_t
    Eigen::VectorXd border;   // -(border covariance) (border block) local, over every border column
    double var{kCviNaN};
};

CviDirection cviDirection(const Eigen::LDLT<Eigen::MatrixXd>& f, const Eigen::MatrixXd& x,
                          const Eigen::MatrixXd& cov, Eigen::Index target) {
    CviDirection d;
    Eigen::VectorXd e = Eigen::VectorXd::Zero(x.cols());
    e(target) = 1.0;
    d.local = f.solve(e);
    const Eigen::VectorXd g = x * d.local;
    d.border = -(cov.leftCols(g.size()) * g);   // every border and common column
    d.var = d.local(target) - g.dot(d.border.head(g.size()));
    return d;
}

/// The local part of a direction at one station.
Eigen::VectorXd cviLocalPart(const Eigen::LDLT<Eigen::MatrixXd>& f, const Eigen::MatrixXd& x,
                             const Eigen::VectorXd& border, const Eigen::VectorXd* own) {
    Eigen::VectorXd l = -f.solve(x.transpose() * border.head(x.rows()));
    if (own != nullptr) l += *own;
    return l;
}

}  // namespace

// ---- The arithmetic ----

CovarianceStepResult covarianceStepCompare(const Eigen::MatrixXd& reduced,
                                           const std::vector<Eigen::Index>& pinned,
                                           Eigen::Index n_common,
                                           const std::vector<CovarianceStepStation>& stations,
                                           double name_below, std::size_t max_named) {
    CovarianceStepResult out;
    const Eigen::Index ns = reduced.rows();
    const Eigen::Index nc = std::max<Eigen::Index>(0, n_common);
    const std::size_t n_sta = stations.size();
    out.var_engine.assign(n_sta, kCviNaN);
    out.var_honest.assign(n_sta, kCviNaN);
    out.as_entered.assign(n_sta, 0);

    // The honest border: the engine's, each station's part exchanged, the common step beside it.
    Eigen::MatrixXd honest = Eigen::MatrixXd::Zero(ns + nc, ns + nc);
    honest.topLeftCorner(ns, ns) = 0.5 * (reduced + reduced.transpose());
    honest.bottomRightCorner(nc, nc).setIdentity();
    std::vector<CviStationWork> work(n_sta);
    for (std::size_t j = 0; j < n_sta; ++j) {
        const CovarianceStepStation& s = stations[j];
        if (s.n_rr.rows() == 0) continue;
        work[j].f_engine.compute(s.n_rr);
        if (s.cols.empty()) continue;
        if (!cviReplaceRows(s, ns, nc, honest, work[j])) out.as_entered[j] = 1;
    }
    honest = Eigen::MatrixXd(honest.selfadjointView<Eigen::Lower>());

    std::vector<char> is_pinned(static_cast<std::size_t>(ns), 0);
    for (const Eigen::Index c : pinned)
        if (c >= 0 && c < ns) is_pinned[static_cast<std::size_t>(c)] = 1;
    std::vector<Eigen::Index> keep;
    for (Eigen::Index c = 0; c < ns; ++c)
        if (!is_pinned[static_cast<std::size_t>(c)]) keep.push_back(c);
    Eigen::MatrixXd cov_engine, cov_honest;
    if (!cviInverseOver(0.5 * (reduced + reduced.transpose()), keep, cov_engine)) return out;
    for (Eigen::Index c = 0; c < nc; ++c) keep.push_back(ns + c);
    if (!cviInverseOver(honest, keep, cov_honest)) return out;
    out.ok = true;
    out.border_engine = cov_engine.diagonal();
    out.border_honest = cov_honest.diagonal().head(ns);

    const auto honestFactor = [&](std::size_t j) -> const Eigen::LDLT<Eigen::MatrixXd>& {
        return work[j].replaced ? work[j].f_honest : work[j].f_engine;
    };
    const auto honestBlock = [&](std::size_t j) -> const Eigen::MatrixXd& {
        return work[j].replaced ? work[j].x_honest : stations[j].n_sr;
    };
    std::vector<std::pair<double, int>> low;
    for (std::size_t j = 0; j < n_sta; ++j) {
        const CovarianceStepStation& s = stations[j];
        if (s.target < 0 || s.target >= s.n_rr.rows()) continue;
        out.var_engine[j] = cviDirection(work[j].f_engine, s.n_sr, cov_engine, s.target).var;
        out.var_honest[j] = cviDirection(honestFactor(j), honestBlock(j), cov_honest, s.target).var;
        const double ratio = out.var_engine[j] / out.var_honest[j];
        if (std::isfinite(ratio) && ratio < name_below) low.emplace_back(ratio, static_cast<int>(j));
    }

    // The rows behind a low ratio.  With y_e and y_h the columns of the two inverses at the target,
    // honest - engine = y_h' (N_engine - N_honest) y_e, and the two normals differ in the carried
    // rows alone, so the difference splits exactly over them.
    std::sort(low.begin(), low.end());
    if (low.size() > max_named) low.resize(max_named);
    for (const auto& [ratio, i] : low) {
        const std::size_t t = static_cast<std::size_t>(i);
        const CviDirection de = cviDirection(work[t].f_engine, stations[t].n_sr, cov_engine, stations[t].target);
        const CviDirection dh = cviDirection(honestFactor(t), honestBlock(t), cov_honest, stations[t].target);
        std::vector<CovarianceStepShare> shares;
        for (std::size_t j = 0; j < n_sta; ++j) {
            if (!work[j].replaced) continue;
            const CovarianceStepStation& s = stations[j];
            const Eigen::VectorXd le = cviLocalPart(work[j].f_engine, s.n_sr, de.border, j == t ? &de.local : nullptr);
            const Eigen::VectorXd lh = cviLocalPart(work[j].f_honest, work[j].x_honest, dh.border, j == t ? &dh.local : nullptr);
            const Eigen::Index n = static_cast<Eigen::Index>(s.cols.size());
            Eigen::VectorXd ce(n), ch(n);
            for (Eigen::Index a = 0; a < n; ++a) {
                ce(a) = le(s.cols[static_cast<std::size_t>(a)]);
                ch(a) = lh(s.cols[static_cast<std::size_t>(a)]);
            }
            const Eigen::VectorXd be = de.border.head(ns), bh = dh.border.head(ns);
            const Eigen::VectorXd in_h  = ch + s.m_in.transpose() * bh;
            const Eigen::VectorXd in_e  = work[j].w_in * (ce + s.m_in.transpose() * be);
            Eigen::VectorXd ho_h = ch + s.m_honest.transpose() * bh;
            if (nc > 0) ho_h -= s.load * dh.border.tail(nc);
            const Eigen::VectorXd ho_e  = work[j].w_honest * (ce + s.m_honest.transpose() * be);
            for (Eigen::Index a = 0; a < n; ++a)
                shares.push_back({static_cast<int>(j), static_cast<int>(a),
                                  (in_h(a) * in_e(a) - ho_h(a) * ho_e(a)) / dh.var});
        }
        std::stable_sort(shares.begin(), shares.end(),
                         [](const CovarianceStepShare& a, const CovarianceStepShare& b) { return a.share > b.share; });
        out.named.emplace_back(i, std::move(shares));
    }
    return out;
}

CovarianceCommonStep covarianceCommonStep(const CouplingExactEpoch& xe, double min_noise_m2,
                                          double loose_m2) {
    CovarianceCommonStep out;
    if (!xe.ok) return out;
    const Eigen::Index n_old = xe.P.rows();
    const Eigen::Index n_s = xe.nS();
    for (Eigen::Index p = 0; p < n_old; ++p)
        if (xe.s_of_p[static_cast<std::size_t>(p)] < 0) out.departed.push_back(static_cast<int>(p));
    const Eigen::Index n_d = static_cast<Eigen::Index>(out.departed.size());
    out.p_sd = Eigen::MatrixXd(n_s, n_d);
    out.p_dd = Eigen::MatrixXd(n_d, n_d);
    for (Eigen::Index b = 0; b < n_d; ++b) {
        for (Eigen::Index s = 0; s < n_s; ++s)
            out.p_sd(s, b) = xe.P(xe.p_of_s[static_cast<std::size_t>(s)], out.departed[static_cast<std::size_t>(b)]);
        for (Eigen::Index a = 0; a < n_d; ++a)
            out.p_dd(a, b) = xe.P(out.departed[static_cast<std::size_t>(a)], out.departed[static_cast<std::size_t>(b)]);
    }

    // The carried columns whose noise is large enough to matter.
    std::vector<char> on(static_cast<std::size_t>(n_s), 0);
    for (Eigen::Index s = 0; s < n_s; ++s) {
        if (xe.q_s(s) > min_noise_m2) on[static_cast<std::size_t>(s)] = 1;
        const std::size_t p = static_cast<std::size_t>(xe.p_of_s[static_cast<std::size_t>(s)]);
        if (p < xe.clk_p.size() && xe.clk_p[p] != 0 && xe.q_s(s) > loose_m2) ++out.n_loose_clocks;
    }
    for (const auto& [a, b, v] : xe.q_off)
        if (std::abs(v) > min_noise_m2) { on[static_cast<std::size_t>(a)] = 1; on[static_cast<std::size_t>(b)] = 1; }
    std::vector<Eigen::Index> act;
    for (Eigen::Index s = 0; s < n_s; ++s)
        if (on[static_cast<std::size_t>(s)]) act.push_back(s);
    const Eigen::Index n_a = static_cast<Eigen::Index>(act.size());
    out.ok = true;
    if (n_a + n_d == 0) { out.g = Eigen::MatrixXd::Zero(n_old, 0); return out; }

    // Q over the carried rows and the active columns.
    Eigen::MatrixXd q = Eigen::MatrixXd::Zero(n_s, n_a);
    std::vector<Eigen::Index> pos(static_cast<std::size_t>(n_s), -1);
    for (Eigen::Index a = 0; a < n_a; ++a) {
        pos[static_cast<std::size_t>(act[static_cast<std::size_t>(a)])] = a;
        q(act[static_cast<std::size_t>(a)], a) = xe.q_s(act[static_cast<std::size_t>(a)]);
    }
    for (const auto& [r, c, v] : xe.q_off)
        if (pos[static_cast<std::size_t>(c)] >= 0) q(r, pos[static_cast<std::size_t>(c)]) += v;

    Eigen::MatrixXd b = Eigen::MatrixXd::Zero(n_a + n_d, n_a + n_d);
    const Eigen::MatrixXd fq = xe.F * q;
    const Eigen::MatrixXd fp = xe.F * out.p_sd;
    const Eigen::MatrixXd qfq = q.transpose() * fq;
    for (Eigen::Index c = 0; c < n_a; ++c)
        for (Eigen::Index r = 0; r < n_a; ++r) b(r, c) = q(act[static_cast<std::size_t>(r)], c) - qfq(r, c);
    if (n_a > 0 && n_d > 0) {
        const Eigen::MatrixXd cross = q.transpose() * fp;
        b.topRightCorner(n_a, n_d) = cross;
        b.bottomLeftCorner(n_d, n_a) = cross.transpose();
    }
    if (n_d > 0) b.bottomRightCorner(n_d, n_d) = out.p_dd - out.p_sd.transpose() * fp;
    b = 0.5 * (b + b.transpose()).eval();
    const Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(b);
    if (es.info() != Eigen::Success) { out.ok = false; return out; }
    std::vector<Eigen::Index> dir;
    for (Eigen::Index k = 0; k < b.rows(); ++k)
        if (es.eigenvalues()(k) > kCviMinStepM2) dir.push_back(k);
    out.g = Eigen::MatrixXd::Zero(n_old, static_cast<Eigen::Index>(dir.size()));
    for (std::size_t k = 0; k < dir.size(); ++k) {
        const Eigen::VectorXd v = es.eigenvectors().col(dir[k]) * std::sqrt(es.eigenvalues()(dir[k]));
        for (Eigen::Index a = 0; a < n_a; ++a)
            out.g(xe.p_of_s[static_cast<std::size_t>(act[static_cast<std::size_t>(a)])], static_cast<Eigen::Index>(k)) = v(a);
        for (Eigen::Index d = 0; d < n_d; ++d)
            out.g(out.departed[static_cast<std::size_t>(d)], static_cast<Eigen::Index>(k)) = v(n_a + d);
    }
    return out;
}

CovarianceMovedRows covarianceMoveRows(const CouplingExactEpoch& xe, const CovarianceCommonStep& common,
                                       const Eigen::MatrixXd& m_left) {
    CovarianceMovedRows out;
    const Eigen::Index n = m_left.cols();
    const Eigen::Index n_s = xe.nS();
    const Eigen::Index n_d = static_cast<Eigen::Index>(common.departed.size());
    Eigen::MatrixXd m_s(n_s, n), m_d(n_d, n);
    for (Eigen::Index s = 0; s < n_s; ++s) m_s.row(s) = m_left.row(xe.p_of_s[static_cast<std::size_t>(s)]);
    for (Eigen::Index d = 0; d < n_d; ++d) m_d.row(d) = m_left.row(common.departed[static_cast<std::size_t>(d)]);
    // M_new = (P + Q)^-1 (P M) over the carried columns, written as M + F (P_SD M_D - Q M): exact
    // where the noise is tiny.
    Eigen::MatrixXd qm = xe.q_s.asDiagonal() * m_s;
    for (const auto& [r, c, v] : xe.q_off) qm.row(r) += v * m_s.row(c);
    const Eigen::MatrixXd h = common.p_sd * m_d - qm;
    const Eigen::MatrixXd fh = xe.F * h;
    out.m_new = m_s + fh;
    out.load = m_left.transpose() * common.g;
    out.var_add = (m_s.cwiseProduct(qm).colwise().sum() - h.cwiseProduct(fh).colwise().sum()).transpose();
    if (n_d > 0) out.var_add += m_d.cwiseProduct(common.p_dd * m_d).colwise().sum().transpose();
    return out;
}

// ---- The seam ----

namespace {

/// The carried columns of a station this epoch with their identities, in column order.  The
/// eligible columns are the ones the harvest records (an ambiguity or a receiver phase bias pinned as
/// datum is not among them: its value is a convention, not information left for the next epoch).
std::vector<std::pair<Eigen::Index, ParamRef>> cviCarriedColumns(const StationAssembly& R, const StationParams& params) {
    std::set<Eigen::Index> eligible;
    for (const PlAmb& a : R.pl_amb) eligible.insert(a.col);
    for (const PlPc& c : R.pl_pc) eligible.insert(c.col);
    for (const PlRxClk& c : R.pl_rxclk) eligible.insert(c.col);
    for (const auto& bias : R.pl_rpb) eligible.insert(std::get<1>(bias));
    for (const auto& iono : R.pl_iono) eligible.insert(std::get<1>(iono));
    for (const auto& bias : R.pl_cb) eligible.insert(std::get<1>(bias));
    if (R.pl_pos_present) for (const Eigen::Index c : R.pl_pos) eligible.insert(c);
    if (R.pl_zwd_present) eligible.insert(R.pl_zwd.col);
    std::map<Eigen::Index, ParamRef> named;
    for (const auto& [slot, col] : R.h2local)
        if (slot >= 0 && static_cast<std::size_t>(slot) < params.slots.size() && col >= 0 && col < R.A_r.cols()
            && eligible.count(static_cast<Eigen::Index>(col)) != 0)
            named.emplace(static_cast<Eigen::Index>(col), slotAt(params, slot).ref);
    return {named.begin(), named.end()};
}

/// The slot of station i in the accepted solve, or -1 when it is not in it or its block does not match.
int cviSlot(const NetworkEstimator& est, const std::vector<StationAssembly>& asm_res,
            const std::vector<int>& est_index_of, std::size_t i) {
    const int slot = i < est_index_of.size() ? est_index_of[i] : -1;
    if (slot < 0 || !asm_res[i].ok) return -1;
    const Eigen::Index nl = est.normals().numLocal(static_cast<std::size_t>(slot));
    return nl > 0 && nl == asm_res[i].A_r.cols() ? slot : -1;
}

/// What this epoch's solve leaves: each station's carried states given the border, and the identity
/// of the border columns.  A station out of this epoch keeps what it last left, with its own time.
std::shared_ptr<const CovarianceIdentityMemory> cviRemember(const NetworkEstimator& est,
                                                            const std::vector<NetStation>& stations,
                                                            const std::vector<StationAssembly>& asm_res,
                                                            const std::vector<int>& est_index_of, double now_s,
                                                            bool harvested, const CovarianceIdentityMemory* last) {
    auto mem = std::make_shared<CovarianceIdentityMemory>();
    mem->stamp_s = now_s;
    const NetworkNormalEquations& k = est.normals();
    mem->shared.resize(static_cast<std::size_t>(k.numShared()));
    for (Eigen::Index c = 0; c < k.numShared(); ++c) {
        SharedParamKind kind{};
        std::string sat, signal;
        if (!est.sharedColumnIdentity(c, kind, sat, signal)) continue;
        if (const auto ck = carryKeyOf(kind, sat, signal)) mem->shared[static_cast<std::size_t>(c)] = *ck;
    }
    mem->sta.resize(asm_res.size());
    for (std::size_t i = 0; i < asm_res.size() && i < stations.size(); ++i) {
        const int slot = cviSlot(est, asm_res, est_index_of, i);
        if (slot < 0) {
            if (last != nullptr && i < last->sta.size()) mem->sta[i] = last->sta[i];
            continue;
        }
        const std::size_t st = static_cast<std::size_t>(slot);
        auto left = std::make_shared<CovarianceIdentityStationLeft>();
        left->stamp_s = now_s;
        if (!harvested) {   // the carry's warm-up hands nothing on, so nothing of it can be missing later
            mem->sta[i] = std::move(left);
            continue;
        }
        const auto columns = cviCarriedColumns(asm_res[i], stations[i].params);
        const Eigen::Index n = static_cast<Eigen::Index>(columns.size());
        Eigen::MatrixXd e = Eigen::MatrixXd::Zero(k.numLocal(st), n);
        for (Eigen::Index a = 0; a < n; ++a) {
            e(columns[static_cast<std::size_t>(a)].first, a) = 1.0;
            left->state.push_back(columns[static_cast<std::size_t>(a)].second);
        }
        const Eigen::MatrixXd z = k.stationLocalFactor(st).solve(e);
        left->c.resize(n, n);
        for (Eigen::Index a = 0; a < n; ++a) left->c.row(a) = z.row(columns[static_cast<std::size_t>(a)].first);
        left->c = 0.5 * (left->c + left->c.transpose()).eval();
        left->m = k.stationCrossBlock(st) * z;
        mem->sta[i] = std::move(left);
    }
    return mem;
}

/// How a station's carried rows were matched with what it had left.
struct CviMatch {
    long long rows{0}, cut{0}, absent{0}, older{0}, unmatched{0}, shrunk{0};
    double older_ratio{std::numeric_limits<double>::infinity()};   ///< Smallest ratio of the older rows' covariance to the one left.
};

/// The decay of a state between two epochs: the phase colour forgets, every other state keeps its value.
double cviDecay(const ParamRef& state, double gap_s, double tau_s) {
    return state.kind == NetworkParamKind::PhaseColour && tau_s > 0.0 ? std::exp(-std::max(0.0, gap_s) / tau_s) : 1.0;
}

/// The epoch's inputs common to every station.
struct CviEpoch {
    const CouplingExactEpoch& xe;
    const CovarianceCommonStep& common;
    const std::vector<int>& p_of_left;   ///< Per border column of the last epoch: its row of P, or -1.
    double stamp_s;                      ///< Time of the last kept epoch.
    double now_s;
    double colour_tau_s;
};

/// A station that returns: its rows were left at an older epoch than the border stash, so their
/// covariance with it cannot be formed.  What must still hold is that its covariance given the border has
/// not shrunk while it was away.
/// @return The smallest ratio of the entering covariance to the one left, over the rows it had left.
double cviOlderRatio(const CovarianceStepStation& s, const std::vector<int>& from,
                     const CovarianceIdentityStationLeft& left, double gap_s, double tau_s) {
    std::vector<std::size_t> own;
    for (std::size_t a = 0; a < from.size(); ++a) if (from[a] >= 0) own.push_back(a);
    const Eigen::Index n = static_cast<Eigen::Index>(own.size());
    Eigen::MatrixXd in(n, n), was(n, n), inv;
    for (Eigen::Index a = 0; a < n; ++a)
        for (Eigen::Index b = 0; b < n; ++b) {
            const std::size_t ra = own[static_cast<std::size_t>(a)], rb = own[static_cast<std::size_t>(b)];
            in(a, b)  = s.sigma_in(static_cast<Eigen::Index>(ra), static_cast<Eigen::Index>(rb));
            was(a, b) = cviDecay(left.state[static_cast<std::size_t>(from[ra])], gap_s, tau_s)
                      * cviDecay(left.state[static_cast<std::size_t>(from[rb])], gap_s, tau_s) * left.c(from[ra], from[rb]);
        }
    if (n == 0 || !cviInverse(in, inv)) return std::numeric_limits<double>::infinity();
    // The largest eigenvalue of (entering)^-1 (left) is one over the smallest ratio.
    const Eigen::LLT<Eigen::MatrixXd> f(0.5 * (inv + inv.transpose()));
    if (f.info() != Eigen::Success) return std::numeric_limits<double>::infinity();
    const Eigen::MatrixXd u = f.matrixU();
    const Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(u * was * u.transpose(), Eigen::EigenvaluesOnly);
    const double top = es.eigenvalues().maxCoeff();
    return top > 0.0 ? 1.0 / top : std::numeric_limits<double>::infinity();
}

/// Write the honest form of the rows @p mine of a station: the covariance the last epoch left, decayed, with
/// the row's own stated noise and the border step, split into the network's common part and the rest.
/// @param cut  Per row of @p mine: an event response cleared its border coefficients.  Such a row entered as
///             a statement on the state alone, so its own noise is read against the whole variance it was
///             left with, the border's error included.
void cviHonestRows(const CviEpoch& e, const CovarianceIdentityStationLeft& left, const std::vector<int>& from,
                   const std::vector<std::size_t>& mine, const std::vector<char>& cut, const Eigen::MatrixXd& m_left,
                   CovarianceStepStation& s, CviMatch& match) {
    const CovarianceMovedRows moved = covarianceMoveRows(e.xe, e.common, m_left);
    const double gap_s = e.now_s - e.stamp_s;
    std::vector<double> phi;
    for (const std::size_t a : mine) phi.push_back(cviDecay(left.state[static_cast<std::size_t>(from[a])], gap_s, e.colour_tau_s));
    for (std::size_t a = 0; a < mine.size(); ++a) {
        const Eigen::Index ra = static_cast<Eigen::Index>(mine[a]);
        const Eigen::Index ma = static_cast<Eigen::Index>(a);
        for (std::size_t b = 0; b < mine.size(); ++b)
            if (b != a)
                s.sigma_honest(ra, static_cast<Eigen::Index>(mine[b])) =
                    phi[a] * phi[b] * left.c(from[mine[a]], from[mine[b]]);
        const double f2       = phi[a] * phi[a];
        const double kept     = f2 * left.c(from[mine[a]], from[mine[a]]);      // what the last epoch left
        const double step     = f2 * std::max(0.0, moved.var_add(ma));          // what the border step adds
        const double together = f2 * moved.load.row(ma).squaredNorm();          // ...of it, common to the network
        const double known    = cut[a] ? f2 * m_left.col(ma).dot(e.xe.P * m_left.col(ma)) : step;
        double noise = s.sigma_in(ra, ra) - kept - known;                       // the row's own stated noise
        if (noise < -kCviShrinkTol * (kept + known)) ++match.shrunk;
        noise = std::max(0.0, noise);
        s.sigma_honest(ra, ra) = kept + noise + std::max(0.0, step - together);
        s.load.row(ra) = phi[a] * moved.load.row(ma);
        for (Eigen::Index c = 0; c < e.xe.nS(); ++c) {
            const Eigen::Index col = e.xe.col_of_s[static_cast<std::size_t>(c)];
            if (col >= 0 && col < s.m_honest.rows()) s.m_honest(col, ra) = phi[a] * moved.m_new(c, ma);
        }
    }
}

/// One station's part of the comparison, its honest rows formed from what it had left.
CovarianceStepStation cviStation(const NetworkEstimator& est, const StationAssembly& R, const StationParams& params,
                                 std::size_t slot, const CovarianceIdentityStationLeft* left, const CviEpoch& e,
                                 CviMatch& match) {
    CovarianceStepStation s;
    const NetworkNormalEquations& k = est.normals();
    s.n_rr = k.stationLocalNormals(slot);
    s.n_sr = k.stationCrossBlock(slot);
    if (R.pl_zwd_present) s.target = R.pl_zwd.col;
    const std::size_t n = R.pl_blk.rows.size();
    if (left != nullptr) match.absent = static_cast<long long>(left->state.size());   // less those with a row, below
    if (n == 0 || R.pl_blk.Sigma.rows() != static_cast<Eigen::Index>(n)
        || R.pl_blk.shared.cols() != static_cast<Eigen::Index>(n)) return s;
    const Eigen::Index ns = k.numShared();

    // The rows as they entered, and the column of each in what the station had left.
    std::map<Eigen::Index, ParamRef> state;
    for (const auto& [col, ref] : cviCarriedColumns(R, params)) state.emplace(col, ref);
    s.sigma_in = R.pl_blk.Sigma;
    s.m_in = Eigen::MatrixXd::Zero(ns, static_cast<Eigen::Index>(n));
    const Eigen::Index n_terms = std::min(ns, R.pl_blk.shared.rows());
    s.m_in.topRows(n_terms) = R.pl_blk.shared.topRows(n_terms);
    std::vector<int> from(n, -1);
    for (std::size_t a = 0; a < n; ++a) {
        const CplRowRaw& row = R.pl_blk.rows[a];
        s.cols.push_back(row.local_col);
        const auto it = state.find(row.local_col);
        if (it == state.end() || left == nullptr) continue;
        const auto at = std::find(left->state.begin(), left->state.end(), it->second);
        if (at != left->state.end()) from[a] = static_cast<int>(at - left->state.begin());
    }
    s.sigma_honest = s.sigma_in;
    s.m_honest = s.m_in;
    s.load = Eigen::MatrixXd::Zero(static_cast<Eigen::Index>(n), e.common.g.cols());
    const long long known = std::count_if(from.begin(), from.end(), [](int f) { return f >= 0; });
    match.unmatched = static_cast<long long>(n) - known;
    if (left != nullptr) match.absent -= known;
    if (known == 0) return s;
    if (std::abs(left->stamp_s - e.stamp_s) > kCviSameEpochS) {
        match.older = known;
        match.older_ratio = cviOlderRatio(s, from, *left, e.now_s - left->stamp_s, e.colour_tau_s);
        return s;
    }

    Eigen::MatrixXd m_left = Eigen::MatrixXd::Zero(e.xe.P.rows(), known);
    std::vector<std::size_t> mine;
    std::vector<char> cut;
    for (std::size_t a = 0; a < n; ++a) {
        if (from[a] < 0) continue;
        const Eigen::Index at = static_cast<Eigen::Index>(mine.size());
        m_left.col(at).setZero();
        for (std::size_t c = 0; c < e.p_of_left.size(); ++c)
            if (e.p_of_left[c] >= 0) m_left(e.p_of_left[c], at) = left->m(static_cast<Eigen::Index>(c), from[a]);
        // An event response cut the row loose from the border: value kept, coefficients cleared, variance raised.
        const bool loose = (R.pl_blk.shared.col(static_cast<Eigen::Index>(a)).array() == 0.0).all()
                           && m_left.col(at).cwiseAbs().maxCoeff() > 0.0;
        if (loose) ++match.cut;
        mine.push_back(a);
        cut.push_back(loose ? 1 : 0);
    }
    match.rows = static_cast<long long>(mine.size());
    if (!mine.empty()) cviHonestRows(e, *left, from, mine, cut, m_left.leftCols(match.rows), s, match);
    return s;
}

/// The text of the links behind a low ratio: "S05 G27 0.17; S10 zwd 0.11; ...".  The rows of one
/// link (both bands and the colour) trade their shares against each other, so they are summed.
std::string cviNamedText(const std::vector<CovarianceStepShare>& shares, const std::vector<std::size_t>& roster,
                         const std::vector<StationAssembly>& asm_res, const std::vector<NetStation>& stations) {
    std::map<std::pair<std::size_t, std::string>, double> link;
    std::map<std::size_t, std::map<Eigen::Index, std::string>> label;   // station -> column -> the link's name
    for (const CovarianceStepShare& q : shares) {
        const std::size_t i = roster[static_cast<std::size_t>(q.station)];
        const auto [at, fresh] = label.try_emplace(i);
        if (fresh)
            for (const auto& [col, ref] : cviCarriedColumns(asm_res[i], stations[i].params))
                at->second[col] = ref.sat.valid()                        ? ref.sat.str()
                                  : ref.kind == NetworkParamKind::RxPosition ? std::string(kCviAxis[ref.axis % 3])
                                                                      : describe(ref);
        const auto it = at->second.find(asm_res[i].pl_blk.rows[static_cast<std::size_t>(q.row)].local_col);
        link[{i, it == at->second.end() ? std::string("other") : it->second}] += q.share;
    }
    std::vector<std::pair<double, std::pair<std::size_t, std::string>>> top;
    for (const auto& [who, share] : link) top.push_back({share, who});
    std::stable_sort(top.begin(), top.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::string s;
    for (std::size_t k = 0; k < top.size() && k < kCviNamedLinks; ++k)
        s += fmt::format("{}{} {} {:.2f}", s.empty() ? "" : "; ", stations[top[k].second.first].name,
                         top[k].second.second, top[k].first);
    return s;
}

/// One epoch's comparison: the stations handed in, how their rows were matched, and the outcome.
struct CviReading {
    std::vector<std::size_t> roster;            ///< Roster index of each station below.
    std::vector<CovarianceStepStation> in;
    std::vector<CviMatch> match;
    CviMatch all;                               ///< Summed over the stations.
    CovarianceCommonStep common;
    CovarianceStepResult r;                     ///< @c ok false when nothing was compared.
};

/// Match every station of the solve with what the last epoch left and compare the two steps.
CviReading cviRead(const NetworkEstimator& est, const std::vector<NetStation>& stations,
                   const std::vector<StationAssembly>& asm_res, const std::vector<int>& est_index_of,
                   const CovarianceIdentityMemory& mem, const CouplingExactEpoch& xe,
                   const NetworkSbasis::Plan& plan, double now_s, double colour_tau_s) {
    CviReading g;
    g.common = covarianceCommonStep(xe, kCviMinNoiseM2, kCviLooseM2);
    if (!g.common.ok) return g;
    std::vector<int> p_of_left(mem.shared.size(), -1);
    for (std::size_t c = 0; c < mem.shared.size(); ++c) {
        if (mem.shared[c].packed == 0) continue;   // a border column with no identity
        const auto it = xe.p_of_key.find(mem.shared[c]);
        if (it != xe.p_of_key.end()) p_of_left[c] = it->second;
    }
    const CviEpoch e{xe, g.common, p_of_left, mem.stamp_s, now_s, colour_tau_s};
    for (std::size_t i = 0; i < asm_res.size() && i < stations.size(); ++i) {
        const int slot = cviSlot(est, asm_res, est_index_of, i);
        if (slot < 0) continue;
        CviMatch m;
        g.in.push_back(cviStation(est, asm_res[i], stations[i].params, static_cast<std::size_t>(slot), mem.sta[i].get(), e, m));
        g.roster.push_back(i);
        g.match.push_back(m);
        g.all.rows += m.rows;
        g.all.cut += m.cut;
        g.all.absent += m.absent;
        g.all.older += m.older;
        g.all.unmatched += m.unmatched;
        g.all.shrunk += m.shrunk;
        g.all.older_ratio = std::min(g.all.older_ratio, m.older_ratio);
    }
    if (g.all.rows == 0) return g;
    std::vector<Eigen::Index> pinned;
    for (const NetworkEstimator::Pin& p : plan.shared_datum) pinned.push_back(p.column);
    g.r = covarianceStepCompare(est.normals().reducedSharedNormals(), pinned, g.common.g.cols(), g.in,
                                kCviLow, kCviNamedStations);
    return g;
}

/// The lowest ratio over the satellites' clocks in the solve's own frame, with its satellite.
std::pair<double, std::string> cviLowestClock(const NetworkEstimator& est, const CovarianceStepResult& r) {
    std::pair<double, std::string> low{kCviNaN, ""};
    for (Eigen::Index c = 0; c < r.border_engine.size(); ++c) {
        SharedParamKind kind{};
        std::string sat, signal;
        if (!(r.border_honest(c) > 0.0) || !est.sharedColumnIdentity(c, kind, sat, signal) || kind != SharedParamKind::Clock)
            continue;
        const double q = r.border_engine(c) / r.border_honest(c);
        if (!(q >= low.first)) low = {q, sat};
    }
    return low;
}

/// Count one station-epoch by its ratio.
void cviCount(CovarianceIdentityCounters& C, double ratio, bool held, const std::string& station, double tow) {
    ++C.cvi_stations;
    if (ratio < kCviLow) ++C.cvi_below_08;
    if (ratio < kCviVeryLow) ++C.cvi_below_05;
    if (ratio > kCviHigh) ++C.cvi_above_125;
    if (ratio < C.cvi_ratio_min) { C.cvi_ratio_min = ratio; C.cvi_ratio_min_station = station; C.cvi_ratio_min_tow = tow; }
    if (held && ratio < C.cvi_held_ratio_min) {
        C.cvi_held_ratio_min = ratio;
        C.cvi_held_ratio_min_station = station;
        C.cvi_held_ratio_min_tow = tow;
    }
}

/// Write one compared epoch: an event per named station, a trace row per station with a wet delay, the counters.
void cviWrite(const CviReading& g, const NetworkEstimator& est, const std::vector<NetStation>& stations,
              const std::vector<StationAssembly>& asm_res, const std::vector<int>& est_index_of,
              const NetworkSbasis::Plan& plan, const GnssTime& t, NetworkRunTraces& traces,
              CovarianceIdentityCounters& C) {
    const int loose = g.common.n_loose_clocks;
    ++C.cvi_epochs_compared;
    if (loose > 0) ++C.cvi_loose_epochs;
    std::map<std::size_t, std::string> named;
    for (const auto& [j, shares] : g.r.named) {
        const std::size_t s = static_cast<std::size_t>(j);
        named[s] = cviNamedText(shares, g.roster, asm_res, stations);
        traces.emitEvent(t, "COV_IDENTITY", "step_below", "", stations[g.roster[s]].name,
                         g.r.var_engine[s] / g.r.var_honest[s], kCviLow, "none",
                         fmt::format("std={:.4f};std_honest={:.4f};loose_clocks={};links: {}", std::sqrt(g.r.var_engine[s]),
                                     std::sqrt(g.r.var_honest[s]), loose, named[s]));
    }
    const auto [clk_ratio, clk_sat] = cviLowestClock(est, g.r);
    for (std::size_t s = 0; s < g.in.size(); ++s) {
        if (g.r.as_entered[s]) ++C.cvi_station_failed;
        const double ve = g.r.var_engine[s], vh = g.r.var_honest[s];
        if (!(ve > 0.0) || !(vh > 0.0)) continue;
        const std::string& name = stations[g.roster[s]].name;
        cviCount(C, ve / vh, loose == 0, name, t.tow);
        // The check's own reading of the engine's variance against the estimator's.
        const Eigen::VectorXd ref = est.conditionalLocalVarianceDiag(
            static_cast<std::size_t>(est_index_of[g.roster[s]]), {g.in[s].target}, plan.shared_datum);
        if (ref.size() == 1 && ref(0) > 0.0) C.cvi_engine_diff_max = std::max(C.cvi_engine_diff_max, std::abs(ve / ref(0) - 1.0));
        if (!traces.covariance_identity_trace.is_open()) continue;
        const CviMatch& m = g.match[s];
        const auto nm = named.find(s);
        traces.covariance_identity_trace << fmt::format(
            "{},{:.3f},{},{},{},{},{},{},{},{},{:.6f},{:.6f},{:.5f},{:.5f},{},{}\n", t.week, t.tow, name, m.rows, m.cut, m.absent,
            m.older, m.unmatched, m.shrunk, loose, std::sqrt(ve), std::sqrt(vh), ve / vh, clk_ratio,
            clk_sat, nm == named.end() ? std::string() : nm->second);
    }
}

}  // namespace

void networkCovarianceIdentity(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    const NetworkRunContext& ctx = run.ctx;
    CovarianceIdentityCounters& C = run.ctx.counters;   // written: the check's own counters and memory
    NetworkRunTraces& traces = run.traces;              // written: its trace rows and events
    const NetworkEstimator& est = run.engines.est;
    const std::vector<NetStation>& stations = run.setup.stations;
    const CouplingExactEpoch& xe = run.ctx.carry.cxu_epoch;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const NetworkSbasis::Plan& plan = ep.solve.plan;
    const bool datum_changed = ep.solve.datum_changed;
    const int n_adapt = ep.solve.n_adapt;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    const bool carry_warm = ep.clock.carry_warm;
    // ---- End of the bindings ----
    if (!ctx.knobs.trace_cov_identity) return;   // arming gate: network.trace_covariance_identity
    const auto wall_start = std::chrono::steady_clock::now();
    ++C.cvi_epochs;
    const std::shared_ptr<const CovarianceIdentityMemory> last = C.cvi_memory;   // held while it is replaced below
    // The border prior the engine folded stays in both systems, so an epoch on which it is not P + Q reads
    // nothing: a change of the clock pivot re-expresses it, a dense block that did not factor falls back to diagonals,
    // and the clock guard's second solve takes the tripped clocks' prior back.  A fallback of an epoch that was then
    // withheld is charged to the next kept one, which is then not compared either.
    const long long taken_back = ctx.counters.cxu_fold_diag_fallback + ctx.counters.cta_resolves;
    const bool other_border = datum_changed || taken_back != C.cvi_fallbacks_seen;
    C.cvi_fallbacks_seen = taken_back;
    try {   // an instrument never ends a run
        if (!last || !xe.ok || std::abs(last->stamp_s - xe.stash_s) > kCviSameEpochS || last->sta.size() != asm_res.size()) {
            ++C.cvi_epochs_no_memory;
        } else if (n_adapt > 0) {
            ++C.cvi_epochs_replayed;
        } else if (other_border) {
            ++C.cvi_epochs_other_border;
        } else {
            const CviReading g = cviRead(est, stations, asm_res, est_index_of, *last, xe, plan, now_s, ctx.knobs.pc_tau_s);
            C.cvi_rows += g.all.rows;
            C.cvi_rows_cut += g.all.cut;
            C.cvi_rows_absent += g.all.absent;
            C.cvi_rows_older += g.all.older;
            C.cvi_rows_unmatched += g.all.unmatched;
            C.cvi_rows_shrunk += g.all.shrunk;
            C.cvi_older_ratio_min = std::min(C.cvi_older_ratio_min, g.all.older_ratio);
            if (g.r.ok)
                cviWrite(g, est, stations, asm_res, est_index_of, plan, t, traces, C);
            else if (g.common.ok && g.all.rows == 0)
                ++C.cvi_epochs_no_rows;
            else
                ++C.cvi_epochs_failed;
        }
        C.cvi_memory = cviRemember(est, stations, asm_res, est_index_of, now_s, carry_warm, last.get());
    } catch (const std::exception&) {
        ++C.cvi_epochs_failed;
        C.cvi_memory.reset();
    }
    C.cvi_wall_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - wall_start).count();
}

// ---- Run end ----

int networkCovarianceIdentityRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const CovarianceIdentityCounters& C = ctx.counters;
    if (!ctx.knobs.trace_cov_identity) return 0;
    v.log->info("Network (covariance identity): {} epoch(s), {} compared ({} with a loose clock); not compared: {} without "
                "the last epoch's memory, {} without a carried row that continues it, {} rebuilt inside the solve, {} with "
                "another border prior (a change of the clock pivot, a diagonal fallback, a clock prior taken back), {} failed. "
                "{:.0f} ms.",
                C.cvi_epochs, C.cvi_epochs_compared, C.cvi_loose_epochs, C.cvi_epochs_no_memory, C.cvi_epochs_no_rows,
                C.cvi_epochs_replayed, C.cvi_epochs_other_border, C.cvi_epochs_failed, C.cvi_wall_ms);
    if (C.cvi_stations == 0) {
        v.log->warn("Network (covariance identity): network.trace_covariance_identity is armed but compared NO "
                    "station: inert wiring or no carried row, not a clean run.");
        return 0;
    }
    v.log->info("Network (covariance identity): engine over honest variance of the wet delay after one step, {} "
                "station-epoch(s): {} below 0.8, {} below 0.5, {} above 1.25; lowest {:.3f} at {} TOW {:.1f}; lowest with "
                "every clock held {:.3f} at {} TOW {:.1f}.",
                C.cvi_stations, C.cvi_below_08, C.cvi_below_05, C.cvi_above_125, C.cvi_ratio_min,
                C.cvi_ratio_min_station, C.cvi_ratio_min_tow, C.cvi_held_ratio_min, C.cvi_held_ratio_min_station,
                C.cvi_held_ratio_min_tow);
    v.log->info("Network (covariance identity): carried rows {} matched with the last epoch, {} rows cut loose from the "
                "border by an event, {} matched rows entered with less variance than they were left with; {} state(s) left by a "
                "station had no row (loss this check does not read); taken as entered: {} of a returning station (smallest ratio of "
                "its covariance given the border {:.3f}), {} with no counterpart; {} station-epoch(s) with no factor; the engine's "
                "variance reproduced within {:.1e}.",
                C.cvi_rows, C.cvi_rows_cut, C.cvi_rows_shrunk, C.cvi_rows_absent, C.cvi_rows_older, C.cvi_older_ratio_min,
                C.cvi_rows_unmatched, C.cvi_station_failed, C.cvi_engine_diff_max);
    return 0;
}

}  // namespace GnssProcessor
