/**
 * @file FastSolve.cpp
 * @brief The fast solve of one epoch's satellite clocks (include/network/solve/FastSolve.hpp).
 */
#include "network/solve/FastSolve.hpp"

#include <algorithm>
#include <cmath>

namespace GnssProcessor {
namespace FastSolve {

namespace {

/// The pull of each clock towards its held value, as a share of what the rows know of it: it sets the level, which no row
/// sees, and is too weak to move what the rows see.
constexpr double kLevelPull = 1e-8;

/// The covariance of a line of sight's rows: their noise and everything known to within a variance.
Eigen::MatrixXd rowCovariance(const LineOfSight& l) {
    const Eigen::Index m = static_cast<Eigen::Index>(l.rows.size());
    Eigen::MatrixXd S(m, m);
    for (Eigen::Index a = 0; a < m; ++a) {
        const Row& ra = l.rows[static_cast<std::size_t>(a)];
        for (Eigen::Index b = 0; b <= a; ++b) {
            const Row& rb = l.rows[static_cast<std::size_t>(b)];
            double v = a == b ? 1.0 / ra.w : 0.0;
            for (const auto& [i, pi] : ra.own)
                for (const auto& [j, pj] : rb.own) v += pi * pj * l.cov(i, j);
            S(a, b) = S(b, a) = v;
        }
    }
    return S;
}

/// The columns of a line of sight's rows, whitened: satellite clock, receiver clock, the station's values, ionosphere,
/// innovation.
struct Whitened {
    Eigen::MatrixXd X;
    Eigen::LLT<Eigen::MatrixXd> factor;
};

Whitened whiten(const LineOfSight& l, Eigen::Index n_wide) {
    const Eigen::Index m = static_cast<Eigen::Index>(l.rows.size());
    Whitened out;
    out.X = Eigen::MatrixXd::Zero(m, n_wide + 4);
    for (Eigen::Index a = 0; a < m; ++a) {
        const Row& r = l.rows[static_cast<std::size_t>(a)];
        out.X(a, 0) = r.clock;
        out.X(a, 1) = r.receiver;
        for (const auto& [k, v] : r.wide) out.X(a, 2 + k) += v;
        out.X(a, n_wide + 2) = r.iono;
        out.X(a, n_wide + 3) = r.y;
    }
    out.factor.compute(rowCovariance(l));
    out.factor.matrixL().solveInPlace(out.X);
    return out;
}

}  // namespace

StationNormals reduceStation(const Station& s) {
    const Eigen::Index n_wide = static_cast<Eigen::Index>(s.wide_var.size()), n_own = n_wide + 1;
    StationNormals out;
    std::vector<const LineOfSight*> seen;
    for (const LineOfSight& l : s.los) {
        out.clock.push_back(l.clock);
        seen.push_back(&l);
    }
    const Eigen::Index n = static_cast<Eigen::Index>(seen.size());
    out.N = Eigen::MatrixXd::Zero(n, n);
    out.u = Eigen::VectorXd::Zero(n);
    out.coupling = Eigen::MatrixXd::Zero(n, n_own);
    out.own_u = Eigen::VectorXd::Zero(n_own);
    Eigen::MatrixXd own = Eigen::MatrixXd::Zero(n_own, n_own);
    for (Eigen::Index j = 0; j < n; ++j) {
        const LineOfSight& l = *seen[static_cast<std::size_t>(j)];
        if (l.clock < 0 || l.rows.empty()) continue;
        Eigen::MatrixXd X = whiten(l, n_wide).X;
        const Eigen::VectorXd iono = X.col(n_wide + 2);
        const double n_iono = iono.squaredNorm();
        if (n_iono > 0.0) X -= iono * ((iono.transpose() * X) / n_iono);   // free: what the ionosphere can take is gone
        const auto clock = X.col(0);
        const auto own_cols = X.middleCols(1, n_own);
        const auto y = X.col(n_wide + 3);
        out.N(j, j) = clock.squaredNorm();
        out.u(j) = clock.dot(y);
        out.coupling.row(j) = clock.transpose() * own_cols;
        own.noalias() += own_cols.transpose() * own_cols;
        out.own_u.noalias() += own_cols.transpose() * y;
    }
    if (!(own(0, 0) > 0.0)) return out;
    for (Eigen::Index k = 0; k < n_wide; ++k) {
        const double var = s.wide_var[static_cast<std::size_t>(k)];
        if (var > 0.0) { own(k + 1, k + 1) += 1.0 / var; continue; }
        own.row(k + 1).setZero();   // held exactly: its change is zero
        own.col(k + 1).setZero();
        own(k + 1, k + 1) = 1.0;
        out.coupling.col(k + 1).setZero();
        out.own_u(k + 1) = 0.0;
    }
    out.own.compute(own);
    if (out.own.info() != Eigen::Success || !(out.own.vectorD().minCoeff() > 0.0)) return out;
    out.N.noalias() -= out.coupling * out.own.solve(out.coupling.transpose());
    out.u.noalias() -= out.coupling * out.own.solve(out.own_u);
    out.used = true;
    return out;
}

Clocks solveClocks(const std::vector<StationNormals>& stations, int n_clocks) {
    Clocks out;
    const Eigen::Index n = n_clocks;
    out.change = Eigen::VectorXd::Zero(n);
    out.sigma = Eigen::VectorXd::Zero(n);
    out.solved.assign(static_cast<std::size_t>(std::max(n_clocks, 0)), 0);
    Eigen::MatrixXd N = Eigen::MatrixXd::Zero(n, n);
    Eigen::VectorXd u = Eigen::VectorXd::Zero(n);
    for (const StationNormals& s : stations) {
        if (!s.used) continue;
        for (std::size_t a = 0; a < s.clock.size(); ++a) {
            const Eigen::Index ka = s.clock[a];
            if (ka < 0) continue;
            u(ka) += s.u(static_cast<Eigen::Index>(a));
            for (std::size_t b = 0; b < s.clock.size(); ++b)
                if (s.clock[b] >= 0) N(ka, s.clock[b]) += s.N(static_cast<Eigen::Index>(a), static_cast<Eigen::Index>(b));
        }
    }
    std::vector<Eigen::Index> at;   // the clocks some row reads
    for (Eigen::Index k = 0; k < n; ++k)
        if (N(k, k) > 0.0) at.push_back(k);
    const Eigen::Index m = static_cast<Eigen::Index>(at.size());
    if (m < 2) return out;
    Eigen::MatrixXd M(m, m);
    Eigen::VectorXd r(m);
    for (Eigen::Index a = 0; a < m; ++a) {
        r(a) = u(at[static_cast<std::size_t>(a)]);
        for (Eigen::Index b = 0; b < m; ++b) M(a, b) = N(at[static_cast<std::size_t>(a)], at[static_cast<std::size_t>(b)]);
    }
    const Eigen::VectorXd share = M.diagonal() / M.diagonal().sum();   // each clock's part in the level
    M.diagonal() *= 1.0 + kLevelPull;
    const Eigen::LLT<Eigen::MatrixXd> factor(M);
    if (factor.info() != Eigen::Success) return out;
    const Eigen::VectorXd x = factor.solve(r);
    // The variance against the level: the level itself is known by no row.
    const Eigen::MatrixXd C = factor.solve(Eigen::MatrixXd::Identity(m, m));
    const Eigen::VectorXd with_level = C * share;
    const double level = share.dot(with_level);
    for (Eigen::Index a = 0; a < m; ++a) {
        const Eigen::Index k = at[static_cast<std::size_t>(a)];
        out.change(k) = x(a);
        out.sigma(k) = std::sqrt(std::max(C(a, a) - 2.0 * with_level(a) + level, 0.0));
        out.solved[static_cast<std::size_t>(k)] = 1;
    }
    out.ok = true;
    return out;
}

StationStates stationStates(const Station& s, const StationNormals& n, const Clocks& c) {
    StationStates out;
    if (!n.used) return out;
    Eigen::VectorXd clocks(static_cast<Eigen::Index>(n.clock.size()));
    for (std::size_t j = 0; j < n.clock.size(); ++j)
        clocks(static_cast<Eigen::Index>(j)) = n.clock[j] >= 0 ? c.change(n.clock[j]) : 0.0;
    const Eigen::VectorXd own = n.own.solve(n.own_u - n.coupling.transpose() * clocks);
    out.receiver = own(0);
    for (Eigen::Index k = 1; k < own.size(); ++k) out.wide.push_back(own(k));
    const Eigen::Index n_wide = own.size() - 1;
    for (std::size_t j = 0; j < s.los.size(); ++j) {
        const LineOfSight& l = s.los[j];
        out.residual.emplace_back();
        out.iono.push_back(0.0);
        out.own.push_back(Eigen::VectorXd::Zero(l.cov.rows()));
        out.chi2.push_back(0.0);
        out.freedom.push_back(0);
        if (l.clock < 0 || l.rows.empty()) continue;
        const Whitened w = whiten(l, n_wide);
        Eigen::VectorXd e = w.X.col(n_wide + 3) - w.X.col(0) * clocks(static_cast<Eigen::Index>(j)) - w.X.middleCols(1, n_wide + 1) * own;
        const Eigen::VectorXd iono = w.X.col(n_wide + 2);
        const double n_iono = iono.squaredNorm();
        if (n_iono > 0.0) {
            out.iono.back() = iono.dot(e) / n_iono;
            e -= iono * out.iono.back();
        }
        out.chi2.back() = e.squaredNorm();
        out.freedom.back() = static_cast<int>(l.rows.size()) - (n_iono > 0.0 ? 1 : 0);
        const Eigen::VectorXd in_m = w.factor.matrixL() * e;                        // the residuals in meters
        const Eigen::VectorXd weighted = w.factor.matrixU().solve(e);               // S^-1 times them
        for (Eigen::Index a = 0; a < in_m.size(); ++a) {
            out.residual.back().push_back(in_m(a));
            for (const auto& [k, p] : l.rows[static_cast<std::size_t>(a)].own) out.own.back() += l.cov.col(k) * (p * weighted(a));
        }
    }
    return out;
}

}  // namespace FastSolve
}  // namespace GnssProcessor
