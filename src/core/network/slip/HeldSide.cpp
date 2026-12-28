/**
 * @file HeldSide.cpp
 * @brief The held side's common displacement over a stop and the ratio of the two answers (network/slip/HeldSide.hpp).
 */
#include "network/slip/HeldSide.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <utility>

namespace GnssProcessor {
namespace {

constexpr int    kReweights   = 6;      ///< Rounds of weighing the slipped arcs down.
constexpr double kBeyond      = 3.0;    ///< An arc further out than this many middle spreads counts by its distance.
constexpr double kLeastSpread = 1e-6;   ///< Below this the arcs agree to rounding (m).
constexpr int    kSpreadSteps = 40;     ///< Rounds of reading the satellites' spread.
constexpr double kTakenUp     = 1e-6;   ///< Below this share a direction of a station's residuals is its own offsets'.
constexpr double kRidge       = 1e-9;   ///< Ties the constant a constellation's offsets and parts share (relative).

double middle(std::vector<double> v) {
    const auto mid = v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2);
    std::nth_element(v.begin(), mid, v.end());
    if (v.size() % 2 != 0) return *mid;
    return 0.5 * (*mid + *std::max_element(v.begin(), mid));
}

/// The arcs that take part, with the places of their unknowns: the displacement, the offsets, the satellites' parts.
struct Arcs {
    std::vector<const HeldSideValue*> of;
    std::vector<int> offset, part, station;
    int offsets{0}, parts{0}, stations{0}, constellations{0};
};

Arcs arcsOf(const std::vector<HeldSideValue>& values) {
    std::map<std::pair<int, char>, int> n;
    for (const HeldSideValue& v : values) ++n[{v.station, v.sat.empty() ? '?' : v.sat.front()}];
    Arcs out;
    std::map<std::pair<int, char>, int> offset;
    std::map<std::string, int> part;
    std::map<int, int> station;
    std::set<char> constellation;
    for (const HeldSideValue& v : values) {
        const char c = v.sat.empty() ? '?' : v.sat.front();
        if (n[{v.station, c}] < 2 || !std::isfinite(v.value_m) || !v.los.allFinite() || !(v.elev_map > 0.0)) continue;
        out.of.push_back(&v);
        out.offset.push_back(offset.try_emplace({v.station, c}, static_cast<int>(offset.size())).first->second);
        out.part.push_back(part.try_emplace(v.sat, static_cast<int>(part.size())).first->second);
        out.station.push_back(station.try_emplace(v.station, static_cast<int>(station.size())).first->second);
        constellation.insert(c);
    }
    out.offsets = static_cast<int>(offset.size());
    out.parts = static_cast<int>(part.size());
    out.stations = static_cast<int>(station.size());
    out.constellations = static_cast<int>(constellation.size());
    return out;
}

}  // namespace

HeldSideFit heldSideFit(const std::vector<HeldSideValue>& values) {
    HeldSideFit out;
    const Arcs arcs = arcsOf(values);
    const int m = static_cast<int>(arcs.of.size()), n = 3 + arcs.offsets + arcs.parts;
    out.stations = arcs.stations;
    out.arcs = m;
    out.dof = std::min(arcs.stations - 4, arcs.parts - arcs.constellations - 3);
    if (out.dof < 2 || m < arcs.offsets + arcs.parts + 4) return out;

    Eigen::MatrixXd A = Eigen::MatrixXd::Zero(m, n);
    Eigen::VectorXd y(m), w0(m);
    for (int k = 0; k < m; ++k) {
        const std::size_t u = static_cast<std::size_t>(k);
        A.block<1, 3>(k, 0) = -arcs.of[u]->los.transpose();
        A(k, 3 + arcs.offset[u]) = 1.0;
        A(k, 3 + arcs.offsets + arcs.part[u]) = 1.0;
        y(k) = arcs.of[u]->value_m;
        w0(k) = 1.0 / (arcs.of[u]->elev_map * arcs.of[u]->elev_map);
    }
    const auto normals = [&A](const Eigen::VectorXd& w) { return Eigen::MatrixXd(A.transpose() * w.asDiagonal() * A); };
    const auto tail = [&arcs](Eigen::MatrixXd& N, double add) {
        N.diagonal().tail(arcs.parts).array() += add;
    };

    // The satellites' parts free, the arcs that slipped weighed down.
    Eigen::VectorXd w = w0, x = Eigen::VectorXd::Zero(n);
    for (int round = 0; round < kReweights; ++round) {
        Eigen::MatrixXd N = normals(w);
        tail(N, kRidge * w.sum());
        x = N.ldlt().solve(A.transpose() * w.cwiseProduct(y));
        const Eigen::VectorXd r = (y - A * x).cwiseAbs().cwiseProduct(w0.cwiseSqrt());
        const double spread = std::max(kLeastSpread, 1.4826 * middle(std::vector<double>(r.data(), r.data() + r.size())));
        for (int k = 0; k < m; ++k) {
            const double far = r(k) / (kBeyond * spread);
            w(k) = w0(k) / std::max(1.0, far * far);
        }
    }
    const Eigen::VectorXd free_r = y - A * x;
    const double s2 = std::max(kLeastSpread * kLeastSpread, free_r.cwiseAbs2().dot(w) / std::max(1, m - 2 - arcs.offsets - arcs.parts));

    // The spread of the parts: their squares and what is not known of them.
    double tau2 = s2;
    Eigen::MatrixXd inverse;
    double penalty = 1.0;
    for (int step = 0; step < kSpreadSteps; ++step) {
        penalty = s2 / tau2;
        Eigen::MatrixXd N = normals(w);
        tail(N, penalty);
        inverse = N.ldlt().solve(Eigen::MatrixXd::Identity(n, n));
        x = inverse * (A.transpose() * w.cwiseProduct(y));
        const double next = std::max(kLeastSpread * kLeastSpread,
                                     (x.tail(arcs.parts).squaredNorm() + s2 * inverse.diagonal().tail(arcs.parts).sum()) / arcs.parts);
        const bool done = std::abs(next - tau2) < 1e-3 * tau2;
        tau2 = next;
        if (done) break;
    }

    // The scatter between the stations, each with the residuals it has when it is left out of the fit: with few of them every
    // station pulls the fit to itself, and its own residuals say too little.  Then the satellites' parts as noise.
    const Eigen::VectorXd r = y - A * x;
    std::vector<std::vector<Eigen::Index>> of_station(static_cast<std::size_t>(arcs.stations));
    for (int k = 0; k < m; ++k) of_station[static_cast<std::size_t>(arcs.station[static_cast<std::size_t>(k)])].push_back(k);
    const Eigen::Matrix<double, 3, Eigen::Dynamic> top = inverse.topRows(3);
    Eigen::Matrix3d between = Eigen::Matrix3d::Zero();
    for (const std::vector<Eigen::Index>& mine : of_station) {
        Eigen::MatrixXd B(static_cast<Eigen::Index>(mine.size()), n);   // its rows and residuals in the weights' scale
        Eigen::VectorXd own(B.rows());
        for (Eigen::Index q = 0; q < B.rows(); ++q) {
            const Eigen::Index k = mine[static_cast<std::size_t>(q)];
            B.row(q) = std::sqrt(w(k)) * A.row(k);
            own(q) = std::sqrt(w(k)) * r(k);
        }
        const Eigen::MatrixXd left = Eigen::MatrixXd::Identity(B.rows(), B.rows()) - B * inverse * B.transpose();
        const Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es((0.5 * (left + left.transpose())).eval());
        if (es.info() != Eigen::Success) return out;
        // What the station's own offsets take up entirely has no residual with it or without it.
        const Eigen::VectorXd back = es.eigenvalues().unaryExpr([](double l) { return l > kTakenUp ? 1.0 / l : 0.0; });
        const Eigen::VectorXd e = es.eigenvectors() * back.asDiagonal() * es.eigenvectors().transpose() * own;
        const Eigen::Vector3d pull = top * (B.transpose() * e);
        between += pull * pull.transpose();
    }
    out.cov = between * (static_cast<double>(arcs.stations - 1) / arcs.stations)
              + penalty * penalty * tau2 * top.rightCols(arcs.parts) * top.rightCols(arcs.parts).transpose();
    out.cov = (0.5 * (out.cov + out.cov.transpose())).eval();
    out.move_m = x.head<3>();
    out.sat_spread_m = std::sqrt(tau2);
    // The covariance is a sum of squares and says nothing of a fit that is all but singular; its inverse does.
    const Eigen::Matrix3d of_fit = 0.5 * (inverse.topLeftCorner<3, 3>() + inverse.topLeftCorner<3, 3>().transpose());
    out.solved = out.move_m.allFinite() && out.cov.allFinite() && Eigen::LLT<Eigen::Matrix3d>(out.cov).info() == Eigen::Success
                 && Eigen::LLT<Eigen::Matrix3d>(of_fit).info() == Eigen::Success;
    return out;
}

double heldSideLogRatio(const HeldSideFit& fit, const Eigen::Vector3d& moved_by_m) {
    if (!fit.solved || !moved_by_m.allFinite()) return 0.0;
    const Eigen::LLT<Eigen::Matrix3d> llt(fit.cov);
    const auto distance = [&llt](const Eigen::Vector3d& v) { return v.dot(llt.solve(v)); };
    return 0.5 * (fit.dof + 3)
           * std::log10((fit.dof + distance(fit.move_m - moved_by_m)) / (fit.dof + distance(fit.move_m)));
}

}  // namespace GnssProcessor
