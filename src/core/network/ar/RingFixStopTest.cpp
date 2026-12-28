/**
 * @file RingFixStopTest.cpp
 * @brief The held integers tested together after a stop of the whole network: the joint test and the stage of the solve
 *        (include/network/ar/RingFixStopTest.hpp).
 */
#include "network/ar/RingFixStopTest.hpp"

#include "filter/InnovationIdentification.hpp"   // chiSquareUpperQuantile
#include "network/ar/FixedCycles.hpp"          // fcyc::chi2Quantile
#include "network/ar/RingFix.hpp"              // NetworkRingFix, ringFixStationName
#include "network/ar/RingFixStop.hpp"          // networkRingFixStopRelease
#include "network/ar/RingFixStopStation.hpp"   // the stations asked whether they moved, their opening
#include "network/assembly/Contributions.hpp"  // RowTag, ContributionKind
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/RaimWithinEpoch.hpp"      // networkReplayEpoch
#include "network/solve/ChainChordTable.hpp"   // chainAmbColumns
#include "network/solve/ChainFrame.hpp"        // ChainEpochObs
#include "network/solve/Estimator.hpp"
#include "network/solve/SolveGlue.hpp"         // SolveDatum
#include "network/slip/StopReturn.hpp"         // StopReturnState
#include "network/state/Entities.hpp"          // net::signalKey
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"            // SyncedEpoch

#include <Eigen/Dense>

#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>

namespace GnssProcessor {

// ---- The joint test ----

double ringFixStopLogTail(double T, int dof) {
    if (!(T > 0.0)) return 0.0;
    if (dof == 2) return -0.5 * T;
    // erfc underflows near 38 standard deviations; its leading asymptotic term stands in well before that.
    constexpr double kAsymptoticAboveT = 1000.0;
    constexpr double kPi = 3.14159265358979323846;
    if (dof == 3) {   // the tail of one degree and the density's term beside it
        if (T > kAsymptoticAboveT) return -0.5 * T + 0.5 * std::log(2.0 * T / kPi) + std::log1p(1.0 / T);
        return std::log(std::erfc(std::sqrt(0.5 * T)) + std::sqrt(2.0 * T / kPi) * std::exp(-0.5 * T));
    }
    if (T > kAsymptoticAboveT) return -0.5 * T - 0.5 * std::log(0.5 * 3.14159265358979323846 * T);
    return std::log(std::erfc(std::sqrt(0.5 * T)));
}

double ringFixStopPower(double level, int dof, double lambda) {
    if (!(lambda > 0.0)) return level;
    const double bound = fcyc::chi2Quantile(dof, 1.0 - level);
    if (dof == 1) {   // the two tails of a normal deviate shifted by sqrt(lambda)
        const auto above = [](double x) { return 0.5 * std::erfc(x / std::sqrt(2.0)); };
        return above(std::sqrt(bound) - std::sqrt(lambda)) + above(std::sqrt(bound) + std::sqrt(lambda));
    }
    // Far beyond the bound the probability is 1 to every digit kept, and the series' first term would underflow.
    if (std::sqrt(lambda) - std::sqrt(bound) > 8.0) return 1.0;
    // The Poisson mixture of central tails: weight j has mean lambda / 2, its tail the first j + 1 Poisson terms of bound / 2.
    const double a = 0.5 * lambda, b = 0.5 * bound;
    double weight = std::exp(-a), term = std::exp(-b), tail = term, power = 0.0;
    const int n = static_cast<int>(a + 12.0 * std::sqrt(a + 1.0) + 60.0);
    for (int j = 0; j <= n; ++j) {
        power += weight * tail;
        weight *= a / (j + 1.0);
        term *= b / (j + 1.0);
        tail += term;
    }
    return std::min(power, 1.0);
}

namespace {

/// One arc's statistic.
struct ArcStatistic {
    double       T{0.0};
    int          dof{0};
    Eigen::Index band{0};   ///< One degree of freedom: the band whose column carries it.
};

/// An arc's columns against the links: its two projections C'Pw and the 2 x 2 block C'PC (11, 12, 22; a band the arc is not
/// in has a zero column).
struct ArcProjection {
    std::array<double, 2> g{0.0, 0.0};
    std::array<double, 3> M{0.0, 0.0, 0.0};
};

ArcProjection arcProjection(const std::vector<RingFixStopTerm>& terms, const Eigen::MatrixXd& P, const Eigen::VectorXd& Pw) {
    ArcProjection out;
    for (const RingFixStopTerm& t : terms) {
        out.g[static_cast<std::size_t>(t.band)] += t.coeff * Pw(2 * t.link + t.band);
        for (const RingFixStopTerm& u : terms)
            if (t.band <= u.band)
                out.M[static_cast<std::size_t>(t.band + u.band)] +=
                    static_cast<double>(t.coeff) * u.coeff * P(2 * t.link + t.band, 2 * u.link + u.band);
    }
    return out;
}

/// The arc's statistic.  Two proportional columns count as one, and a column the arcs named so far have used up as none:
/// what is left of its information, against @p at_start, is rounding.
ArcStatistic arcStatistic(const ArcProjection& p, const ArcProjection& at_start) {
    constexpr double kNothingLeft = 1e-9;
    ArcStatistic out;
    const std::array<double, 2>& g = p.g;
    const double m11 = p.M[0] > kNothingLeft * at_start.M[0] ? p.M[0] : 0.0;
    const double m22 = p.M[2] > kNothingLeft * at_start.M[2] ? p.M[2] : 0.0;
    const double m12 = p.M[1];
    const double det = m11 * m22 - m12 * m12;
    if (m11 > 0.0 && m22 > 0.0 && det > kNothingLeft * m11 * m22) {
        out.dof = 2;
        out.T = (m22 * g[0] * g[0] - 2.0 * m12 * g[0] * g[1] + m11 * g[1] * g[1]) / det;
    } else if (m11 > 0.0 || m22 > 0.0) {
        const std::size_t b = m11 > 0.0 ? 0 : 1;
        out.dof = 1;
        out.band = static_cast<Eigen::Index>(b);
        out.T = g[b] * g[b] / (b == 0 ? m11 : m22);
    }
    return out;
}

/// Some columns made unknowns: they leave the inverse covariance @p P and the weighted misfit @p Pw.
void projectOutColumns(const Eigen::MatrixXd& C, Eigen::MatrixXd& P, Eigen::VectorXd& Pw) {
    const Eigen::MatrixXd PC = P * C;
    const Eigen::LDLT<Eigen::MatrixXd> S((C.transpose() * PC).eval());
    Pw -= PC * S.solve(C.transpose() * Pw);
    P -= PC * S.solve(PC.transpose());
    P = (0.5 * (P + P.transpose())).eval();
}

/// Columns made unknowns so far, for the one estimate at the end.
struct UnknownColumns {
    Eigen::MatrixXd C;                                         ///< The columns.
    int             station{-1};                               ///< The station named; -1: an arc.
    Eigen::Matrix3d direction{Eigen::Matrix3d::Zero()};        ///< Its directions, one a column.
    double          bar{0.0};                                  ///< What its statistic had to exceed; 0: known to have moved.
    int             arc{-1};                                   ///< The arc named; -1: a station.
};

/// The arc's shift made an unknown.
Eigen::MatrixXd projectOut(const std::vector<RingFixStopTerm>& terms, const ArcStatistic& st, Eigen::MatrixXd& P, Eigen::VectorXd& Pw) {
    Eigen::MatrixXd C = Eigen::MatrixXd::Zero(P.rows(), 2);
    for (const RingFixStopTerm& t : terms) C(2 * t.link + t.band, t.band) += t.coeff;
    if (st.dof == 1) C = C.col(st.band).eval();   // one band, or two proportional columns
    projectOutColumns(C, P, Pw);
    return C;
}

/// A station's displacement against the links: per entry its arcs are in, the cycles a metre east, north and up adds.
struct MoveColumns {
    int station{-1};
    std::vector<std::pair<Eigen::Index, Eigen::Vector3d>> at;
};

/// A station's columns: the sum of its arcs' columns, each times what the move adds to that arc's range over the wavelength.
/// Empty when an arc of it has no line of sight or no wavelength: the station is not asked.
MoveColumns moveColumns(const RingFixStopTestInput& in, int station, int links) {
    MoveColumns out;
    out.station = station;
    std::map<Eigen::Index, Eigen::Vector3d> at;
    for (const RingFixStopTerm& t : in.terms) {
        if (t.arc < 0 || static_cast<std::size_t>(t.arc) >= in.station.size() || in.station[static_cast<std::size_t>(t.arc)] != station
            || t.link < 0 || t.link >= links || (t.band != 0 && t.band != 1) || t.coeff == 0) continue;
        const Eigen::Index entry = 2 * static_cast<Eigen::Index>(t.link) + t.band;
        if (t.arc >= in.move.rows() || in.move.cols() != 3 || entry >= in.lambda.size() || !(in.lambda(entry) > 0.0)
            || !in.move.row(t.arc).allFinite()) return out;
        at.try_emplace(entry, Eigen::Vector3d::Zero()).first->second +=
            (static_cast<double>(t.coeff) / in.lambda(entry)) * in.move.row(t.arc).transpose();
    }
    out.at.assign(at.begin(), at.end());
    return out;
}

/// One station's statistic.
struct StationStatistic {
    double          T{0.0};
    int             dof{0};
    Eigen::Matrix3d direction{Eigen::Matrix3d::Zero()};   ///< The directions asked about, its first @ref dof columns.
    Eigen::Vector3d offset{Eigen::Vector3d::Zero()};      ///< The displacement along them (m).
};

/// The station's statistic over the directions in which its displacement is known better than @p known_m.
StationStatistic stationStatistic(const MoveColumns& c, const Eigen::MatrixXd& P, const Eigen::VectorXd& Pw, double known_m) {
    StationStatistic out;
    if (c.at.empty() || !(known_m > 0.0)) return out;
    Eigen::Vector3d g = Eigen::Vector3d::Zero();
    Eigen::Matrix3d M = Eigen::Matrix3d::Zero();
    for (const auto& [i, a] : c.at) {
        g += a * Pw(i);
        Eigen::Vector3d row = Eigen::Vector3d::Zero();   // the station's columns times P, at this entry
        for (const auto& [j, b] : c.at) row += P(i, j) * b;
        M += a * row.transpose();
    }
    const Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d> es((0.5 * (M + M.transpose())).eval());
    if (es.info() != Eigen::Success) return out;
    const double least = 1.0 / (known_m * known_m);
    for (int k = 0; k < 3; ++k) {
        const double info = es.eigenvalues()(k);
        if (!(info > least) || !std::isfinite(info)) continue;
        const Eigen::Vector3d v = es.eigenvectors().col(k);
        const double along = v.dot(g) / info;
        out.T += info * along * along;
        out.offset += along * v;
        out.direction.col(out.dof++) = v;
    }
    return out;
}

/// The displacement along the directions asked about made an unknown.
Eigen::MatrixXd projectOut(const MoveColumns& c, const StationStatistic& st, Eigen::MatrixXd& P, Eigen::VectorXd& Pw) {
    Eigen::MatrixXd C = Eigen::MatrixXd::Zero(P.rows(), st.dof);
    for (const auto& [i, a] : c.at) C.row(i) = a.transpose() * st.direction.leftCols(st.dof);
    projectOutColumns(C, P, Pw);
    return C;
}

/// One estimate with every column made unknown.
struct JointEstimate {
    Eigen::VectorXd x;   ///< The unknowns, in the columns' order.
    Eigen::MatrixXd V;   ///< Their covariance.
};

/// The estimate on the inverse covariance @p P and the weighted misfit @p Pw as they were before the first column went.
JointEstimate jointEstimate(const std::vector<UnknownColumns>& unknown, const Eigen::MatrixXd& P, const Eigen::VectorXd& Pw) {
    JointEstimate out;
    Eigen::Index n = 0;
    for (const UnknownColumns& u : unknown) n += u.C.cols();
    if (n == 0) return out;
    Eigen::MatrixXd C(P.rows(), n);
    Eigen::Index at = 0;
    for (const UnknownColumns& u : unknown) {
        C.middleCols(at, u.C.cols()) = u.C;
        at += u.C.cols();
    }
    // Cycles beside metres: each column in its own scale.  A direction the links do not know is left at zero.
    static constexpr double kNothingKnown = 1e-9;
    const Eigen::MatrixXd S = C.transpose() * P * C;
    const Eigen::VectorXd scale = S.diagonal().unaryExpr([](double d) { return d > 0.0 ? 1.0 / std::sqrt(d) : 0.0; });
    const Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es((scale.asDiagonal() * S * scale.asDiagonal()).eval());
    if (es.info() != Eigen::Success) return out;
    const Eigen::VectorXd inverse = es.eigenvalues().unaryExpr([](double l) { return l > kNothingKnown ? 1.0 / l : 0.0; });
    const Eigen::MatrixXd half = scale.asDiagonal() * es.eigenvectors();
    out.V = half * inverse.asDiagonal() * half.transpose();
    out.x = out.V * (C.transpose() * Pw);
    return out;
}

/// The place of the station's name that is least over its bar and no longer over it, everything else named; -1: none.
int nameToTakeBack(const std::vector<UnknownColumns>& unknown, const JointEstimate& e) {
    int    least = -1;
    double least_ratio = 1.0;
    Eigen::Index at = 0;
    for (std::size_t k = 0; k < unknown.size() && e.x.size() > 0; ++k) {
        const Eigen::Index n = unknown[k].C.cols();
        if (unknown[k].station >= 0 && unknown[k].bar > 0.0) {
            const Eigen::VectorXd x = e.x.segment(at, n);
            const double ratio = x.dot(e.V.block(at, at, n, n).ldlt().solve(x)) / unknown[k].bar;
            if (std::isfinite(ratio) && ratio < least_ratio) {
                least_ratio = ratio;
                least = static_cast<int>(k);
            }
        }
        at += n;
    }
    return least;
}

/// What the stations named as moved give up: every link and every tree edge where an arc of the station is named as well, else
/// the links whose own arc is unproven with the displacement unknown.  An arc without a power counts as unproven here: at a
/// station of few arcs the displacement and the clock explain them all.
void releaseOfMoved(const RingFixStopTestInput& in, RingFixStopTestResult& r) {
    if (r.moved.empty()) return;
    std::map<int, RingFixStopMoved*> moved;
    for (RingFixStopMoved& s : r.moved) moved[s.station] = &s;
    for (const RingFixStopNamed& e : r.named)
        if (const auto s = moved.find(in.station[static_cast<std::size_t>(e.arc)]); s != moved.end()) s->second->slipped = true;
    std::set<int> with, unproven;
    for (std::size_t a = 0; a < std::min({in.own_link.size(), in.station.size(), r.power.size()}); ++a) {
        const int j = in.own_link[a];
        const auto s = moved.find(in.station[a]);
        if (s == moved.end() || j < 0 || static_cast<std::size_t>(j) >= r.kept.size() || r.kept[static_cast<std::size_t>(j)] == 0) continue;
        if (s->second->slipped) with.insert(j);
        else if (r.power[a] < kRingFixStopProvenPower) unproven.insert(j);
    }
    for (const std::set<int>* gone : {&with, &unproven})
        for (const int j : *gone) r.kept[static_cast<std::size_t>(j)] = 0;
    r.with_station.assign(with.begin(), with.end());
    r.moved_unproven.assign(unproven.begin(), unproven.end());
    std::set<int> named;
    for (const RingFixStopNamed& e : r.named) named.insert(e.arc);
    for (std::size_t a = 0; a < std::min(in.own_link.size(), in.station.size()); ++a)
        if (const auto s = moved.find(in.station[a]); s != moved.end() && s->second->slipped && in.own_link[a] < 0
                                                      && named.count(static_cast<int>(a)) == 0)
            r.edges_with_station.push_back(static_cast<int>(a));
}

/// The accepted links whose own arc is unproven, at the stations of the named arcs: released with them.  An arc without a power
/// (the named ones have used its columns up) says nothing against its link, which stands in for a named tree edge.
void releaseDoubted(const RingFixStopTestInput& in, RingFixStopTestResult& r) {
    std::set<int> stations;
    for (const RingFixStopNamed& e : r.named)
        if (static_cast<std::size_t>(e.arc) < in.station.size()) stations.insert(in.station[static_cast<std::size_t>(e.arc)]);
    if (stations.empty()) return;
    std::set<int> doubted;
    for (std::size_t a = 0; a < std::min({in.own_link.size(), in.station.size(), r.power.size()}); ++a) {
        const int j = in.own_link[a];
        if (j < 0 || static_cast<std::size_t>(j) >= r.kept.size() || r.kept[static_cast<std::size_t>(j)] == 0) continue;
        if (stations.count(in.station[a]) != 0 && r.power[a] >= 0.0 && r.power[a] < kRingFixStopProvenPower) doubted.insert(j);
    }
    for (const int j : doubted) r.kept[static_cast<std::size_t>(j)] = 0;
    r.doubted.assign(doubted.begin(), doubted.end());
}

/// The accepted links whose loops run through an arc.
int linksThrough(const std::vector<RingFixStopTerm>& terms, int arc, const std::vector<char>& kept) {
    std::set<int> through;
    for (const RingFixStopTerm& t : terms)
        if (t.arc == arc && kept[static_cast<std::size_t>(t.link)] != 0) through.insert(t.link);
    return static_cast<int>(through.size());
}

/// The accepted links whose loops run through each named tree edge.  None is left only where every one was doubted: an arc is
/// named only while its columns, less those of the arcs named before it, carry information, so the edges' columns are independent
/// on the links not named.
void countLinksThrough(const std::vector<std::vector<RingFixStopTerm>>& of_arc, RingFixStopTestResult& r) {
    for (RingFixStopNamed& e : r.named)
        if (e.link < 0) e.links_through = linksThrough(of_arc[static_cast<std::size_t>(e.arc)], e.arc, r.kept);
}

}  // namespace

RingFixStopTestResult ringFixStopJointTest(const RingFixStopTestInput& in) {
    RingFixStopTestResult out;
    const Eigen::Index n = in.w.size();
    const int m = static_cast<int>(n / 2);
    const std::size_t n_arcs = static_cast<std::size_t>(std::max(in.n_arcs, 0));
    out.kept.assign(static_cast<std::size_t>(m), 1);
    out.power.assign(n_arcs, -1.0);
    if (n == 0 || n % 2 != 0 || in.Q.rows() != n || in.Q.cols() != n || !in.Q.allFinite() || !in.w.allFinite()) return out;
    const Eigen::MatrixXd Q = 0.5 * in.sigma_scale * in.sigma_scale * (in.Q + in.Q.transpose());
    const Eigen::LLT<Eigen::MatrixXd> llt(Q);
    if (llt.info() != Eigen::Success) return out;
    out.valid = true;
    const double log_level = std::log(in.level);

    std::vector<std::vector<RingFixStopTerm>> of_arc(n_arcs);
    for (const RingFixStopTerm& t : in.terms)
        if (t.arc >= 0 && t.arc < in.n_arcs && t.link >= 0 && t.link < m && (t.band == 0 || t.band == 1) && t.coeff != 0)
            of_arc[static_cast<std::size_t>(t.arc)].push_back(t);
    const auto ownLink = [&in, m](std::size_t a) {
        const int j = a < in.own_link.size() ? in.own_link[a] : -1;
        return j < m ? j : -1;
    };
    // The links' own arcs first, so that a tie names the link and not the tree edge.
    std::vector<std::size_t> order;
    for (const bool own : {true, false})
        for (std::size_t a = 0; a < n_arcs; ++a)
            if ((ownLink(a) >= 0) == own) order.push_back(a);

    Eigen::MatrixXd P = llt.solve(Eigen::MatrixXd::Identity(n, n));
    P = (0.5 * (P + P.transpose())).eval();
    Eigen::VectorXd Pw = P * in.w;
    std::vector<ArcProjection> at_start(n_arcs);
    for (std::size_t a = 0; a < n_arcs; ++a) at_start[a] = arcProjection(of_arc[a], P, Pw);
    std::vector<char> named(n_arcs, 0);
    std::vector<UnknownColumns> unknown;   // in the order they were made so; kept only where stations are asked
    const bool asks = !in.asked.empty() || !in.opened.empty();
    const Eigen::MatrixXd P_start = asks ? P : Eigen::MatrixXd();
    const Eigen::VectorXd Pw_start = asks ? Pw : Eigen::VectorXd();
    std::vector<MoveColumns> stations;   // those asked that are not named yet
    for (const int s : std::set<int>(in.asked.begin(), in.asked.end()))
        if (MoveColumns c = moveColumns(in, s, m); !c.at.empty()) stations.push_back(std::move(c));
    std::array<double, 4> bar{};   // a station's bar, by its degrees of freedom
    if (in.station_level > 0.0 && in.station_level < 1.0)
        for (int k = 1; k <= 3; ++k) bar[static_cast<std::size_t>(k)] = chiSquareUpperQuantile(in.station_level, k);
    else
        stations.clear();
    // The stations that are known to have moved: their displacement is made unknown before anything is named.
    for (const int s : std::set<int>(in.opened.begin(), in.opened.end())) {
        const MoveColumns c = moveColumns(in, s, m);
        // Every direction with any information: the position of an opened station is loose in the covariance already.
        const StationStatistic st = stationStatistic(c, P, Pw, kRingFixStopPinSigmaM);
        if (st.dof == 0) continue;
        RingFixStopMoved e;
        e.station = s;
        e.T = st.T;
        e.dof = st.dof;
        e.offset_enu = st.offset;
        e.known = true;
        out.moved.push_back(e);
        unknown.push_back({projectOut(c, st, P, Pw), s, st.direction, 0.0});
    }
    // Names what is over its bar, the worst first, until nothing is.
    const auto nameWhatIsOver = [&] {
        const std::size_t rounds = n_arcs + stations.size();
        for (std::size_t round = 0; round <= rounds; ++round) {
            constexpr double kTie = 1e-9;   // relative: two arcs in the same loops differ by rounding alone
            int worst = -1;                 // the arc of the smallest tail probability
            ArcStatistic worst_stat;
            double worst_log = 0.0;
            out.max_T_kept = 0.0;
            std::fill(out.power.begin(), out.power.end(), -1.0);
            for (const std::size_t a : order) {
                if (named[a] != 0) continue;
                const ArcProjection p = arcProjection(of_arc[a], P, Pw);
                const ArcStatistic st = arcStatistic(p, at_start[a]);
                if (st.dof == 0) continue;
                // One cycle on both bands: the columns' sum.
                out.power[a] = ringFixStopPower(in.level, st.dof, p.M[0] + 2.0 * p.M[1] + p.M[2]);
                out.max_T_kept = std::max(out.max_T_kept, st.T);
                const double lp = ringFixStopLogTail(st.T, st.dof);
                if (worst < 0 || lp < worst_log - kTie * std::abs(worst_log)) {
                    worst = static_cast<int>(a);
                    worst_stat = st;
                    worst_log = lp;
                }
            }
            const bool arc_over = worst >= 0 && worst_log < log_level;
            // The stations: the one of the smallest tail probability, over its bar.  It is named before an arc when its own
            // probability is the smaller one; a tie names the arc.
            out.max_station = 0.0;
            std::size_t moved = stations.size();
            StationStatistic moved_stat;
            double moved_log = 0.0;
            for (std::size_t s = 0; s < stations.size(); ++s) {
                const StationStatistic st = stationStatistic(stations[s], P, Pw, in.known_m);
                if (st.dof == 0) continue;
                const double over = st.T / bar[static_cast<std::size_t>(st.dof)];
                out.max_station = std::max(out.max_station, over);
                const double lp = ringFixStopLogTail(st.T, st.dof);
                if (over > 1.0 && (moved == stations.size() || lp < moved_log - kTie * std::abs(moved_log))) {
                    moved = s;
                    moved_stat = st;
                    moved_log = lp;
                }
            }
            if (moved < stations.size() && (!arc_over || moved_log < worst_log - kTie * std::abs(worst_log))) {
                RingFixStopMoved e;
                e.station = stations[moved].station;
                e.T = moved_stat.T;
                e.dof = moved_stat.dof;
                e.bar = bar[static_cast<std::size_t>(moved_stat.dof)];
                e.offset_enu = moved_stat.offset;
                out.moved.push_back(e);
                unknown.push_back({projectOut(stations[moved], moved_stat, P, Pw), e.station, moved_stat.direction, e.bar});
                stations.erase(stations.begin() + static_cast<std::ptrdiff_t>(moved));
                continue;
            }
            if (!arc_over) break;
            const std::size_t a = static_cast<std::size_t>(worst);
            RingFixStopNamed e;
            e.arc = worst;
            e.T = worst_stat.T;
            e.dof = worst_stat.dof;
            e.link = ownLink(a);
            if (e.link >= 0) out.kept[static_cast<std::size_t>(e.link)] = 0;
            named[a] = 1;
            out.named.push_back(e);
            Eigen::MatrixXd C = projectOut(of_arc[a], worst_stat, P, Pw);
            if (asks) unknown.push_back({std::move(C), -1, Eigen::Matrix3d::Zero(), 0.0, worst});
        }
    };
    nameWhatIsOver();

    // A station named while others that moved were still held may stand at rest once they are not: with everything named unknown
    // the name least over its bar is taken back while it is no longer over it, one after the other.  Then the rest is read again.
    // An arc named beside a station was given the columns that the station's displacement had left it.  Without the name it has
    // both bands again: else what slipped on the other band would be put down to an arc beside it.  A station named after the
    // one taken back keeps the directions it was given: beside another's displacement it knows its own nearly as well as alone.
    const auto unknownsFromTheStart = [&] {
        P = P_start;
        Pw = Pw_start;
        for (UnknownColumns& u : unknown) {
            if (u.arc < 0) {
                projectOutColumns(u.C, P, Pw);
                continue;
            }
            const std::size_t a = static_cast<std::size_t>(u.arc);
            const ArcStatistic st = arcStatistic(arcProjection(of_arc[a], P, Pw), at_start[a]);
            u.C = st.dof > 0 ? projectOut(of_arc[a], st, P, Pw) : Eigen::MatrixXd(P.rows(), 0);
        }
    };
    JointEstimate joint = jointEstimate(unknown, P_start, Pw_start);
    for (int k = nameToTakeBack(unknown, joint); k >= 0; k = nameToTakeBack(unknown, joint)) {
        const int station = unknown[static_cast<std::size_t>(k)].station;
        out.taken_back.push_back(station);
        out.moved.erase(std::find_if(out.moved.begin(), out.moved.end(), [station](const RingFixStopMoved& e) { return e.station == station; }));
        unknown.erase(unknown.begin() + k);
        unknownsFromTheStart();
        joint = jointEstimate(unknown, P_start, Pw_start);
    }
    if (!out.taken_back.empty()) {
        nameWhatIsOver();   // those taken back are not asked again, and names given here are not looked at a second time
        joint = jointEstimate(unknown, P_start, Pw_start);
    }
    Eigen::Index at = 0;
    for (const UnknownColumns& u : unknown) {
        for (RingFixStopMoved& e : out.moved)
            if (e.station == u.station && joint.x.size() > 0) e.joint_enu = u.direction.leftCols(u.C.cols()) * joint.x.segment(at, u.C.cols());
        at += u.C.cols();
    }
    releaseOfMoved(in, out);
    releaseDoubted(in, out);
    countLinksThrough(of_arc, out);
    return out;
}

// ---- The stage of the solve ----

namespace {

using ArcSignal = std::tuple<int, std::string, std::string>;   // (station, satellite, signal)

/// The hold rows PASS B put in a station's block, by (satellite, signal).
std::set<std::pair<std::string, std::string>> holdRowsOf(const StationAssembly& R) {
    std::set<std::pair<std::string, std::string>> out;
    for (const std::vector<RowTag>* tags : {&R.carry_tags, &R.carry_merged})
        for (const RowTag& t : *tags)
            if (t.kind == ContributionKind::PriorAmbiguityRingHold && t.sat.valid())
                out.insert({t.sat.str(), net::signalKey(t.signal)});
    return out;
}

/// The links under test and their loops.
struct StopLinks {
    std::vector<RingFixLinkId>               ids;     ///< The waiting links whose two rows are in this epoch's system.
    std::vector<RingFixStopTerm>             terms;   ///< Their loops.
    std::vector<std::pair<int, std::string>> arcs;    ///< The arcs of the loops, by first appearance.
    std::vector<std::array<std::string, 2>>  signals; ///< Per arc, its signal in the loops of either band ("" in none).
    std::vector<int>                         own_link; ///< Per arc, the link whose own arc it is (-1: a tree edge).
    std::map<RingFixLinkId, std::pair<int, std::string>> broken;   ///< Links released untested: the ended arc in their loop.
};

/// The waiting links present in this epoch's system, with their loops from the chain's record (a link without a loop on
/// record stands for its own arc).
/// @param through The arcs whose wind-up was walked through the stop that ends at this epoch; null at a later epoch and
///                without a walk.  A loop through any other arc breaks its link.
StopLinks linksUnderTest(const NetworkRingFix& rf, const ChainEpochObs* chain, const std::vector<StationAssembly>& asm_res,
                         const std::vector<int>& est_index_of, const std::set<std::pair<int, std::string>>* through) {
    StopLinks out;
    std::map<int, std::set<std::pair<std::string, std::string>>> rows;
    for (const RingFixLinkId& id : rf.stop_pending) {
        const std::size_t i = static_cast<std::size_t>(id.station);
        if (i >= asm_res.size() || i >= est_index_of.size() || est_index_of[i] < 0) continue;
        const auto it = rows.try_emplace(id.station).first;
        if (it->second.empty()) it->second = holdRowsOf(asm_res[i]);
        if (it->second.count({id.sat, id.sig1}) != 0 && it->second.count({id.sat, id.sig2}) != 0) out.ids.push_back(id);
    }
    if (through != nullptr && chain != nullptr) {
        const std::set<RingFixLinkId> present(out.ids.begin(), out.ids.end());
        for (const ChainChordCycle& c : chain->chords)
            for (const RingFixLinkId& id : present) {
                if (id.station != c.station || id.sat != c.sat || (id.sig1 != c.signal && id.sig2 != c.signal)) continue;
                for (const arcgraph::CycleTerm& t : c.cycle.terms) {
                    std::pair<int, std::string> arc{t.arc.station.index, t.arc.sat.str()};
                    if (through->count(arc) == 0) out.broken.emplace(id, std::move(arc));
                }
            }
        out.ids.erase(std::remove_if(out.ids.begin(), out.ids.end(),
                                     [&out](const RingFixLinkId& id) { return out.broken.count(id) != 0; }),
                      out.ids.end());
    }
    std::map<ArcSignal, std::pair<int, int>> want;   // the link's arc on a signal -> (link, band)
    for (std::size_t j = 0; j < out.ids.size(); ++j) {
        const RingFixLinkId& id = out.ids[j];
        want[{id.station, id.sat, id.sig1}] = {static_cast<int>(j), 0};
        want[{id.station, id.sat, id.sig2}] = {static_cast<int>(j), 1};
    }
    std::map<std::pair<int, std::string>, int> arc_of;
    const auto arcIndex = [&](int station, const std::string& sat, const std::string& signal, int band) {
        const auto [it, fresh] = arc_of.try_emplace({station, sat}, static_cast<int>(out.arcs.size()));
        if (fresh) {
            out.arcs.emplace_back(station, sat);
            out.signals.emplace_back();
        }
        out.signals[static_cast<std::size_t>(it->second)][static_cast<std::size_t>(band)] = signal;
        return it->second;
    };
    std::set<std::pair<int, int>> looped;
    if (chain != nullptr)
        for (const ChainChordCycle& c : chain->chords) {
            const auto it = want.find({c.station, c.sat, c.signal});
            if (it == want.end() || !looped.insert(it->second).second) continue;
            for (const arcgraph::CycleTerm& t : c.cycle.terms)
                out.terms.push_back({it->second.first, it->second.second,
                                     arcIndex(t.arc.station.index, t.arc.sat.str(), net::signalKey(t.arc.signal), it->second.second),
                                     t.coeff});
        }
    for (const auto& [arc, lb] : want)
        if (looped.count(lb) == 0)
            out.terms.push_back({lb.first, lb.second, arcIndex(std::get<0>(arc), std::get<1>(arc), std::get<2>(arc), lb.second), 1});
    out.own_link.assign(out.arcs.size(), -1);
    for (std::size_t j = 0; j < out.ids.size(); ++j) {
        const auto it = arc_of.find({out.ids[j].station, out.ids[j].sat});
        if (it != arc_of.end()) out.own_link[static_cast<std::size_t>(it->second)] = static_cast<int>(j);
    }
    return out;
}

/// The links' misfits and joint covariance from the solve without their rows (cycles).
/// @return False when a column is missing or the kernel refuses.
bool jointFloats(const NetworkRingFix& rf, const NetworkEstimator& est, const NetworkEstimator::Datum& datum,
                 const std::vector<StationAssembly>& asm_res, const std::vector<int>& est_index_of,
                 const Eigen::VectorXd& x_s, const std::vector<RingFixLinkId>& ids, RingFixStopTestInput& in,
                 std::string& why) {
    const Eigen::Index n = static_cast<Eigen::Index>(2 * ids.size());
    in.w.resize(n);
    in.lambda.resize(n);
    std::vector<std::pair<std::size_t, Eigen::Index>> requests;
    requests.reserve(static_cast<std::size_t>(n));
    Eigen::VectorXd inv_lambda(n);
    try {
        int station = -1;
        ChainAmbColumns cols;
        Eigen::VectorXd xr;
        for (std::size_t j = 0; j < ids.size(); ++j) {   // the ids are in station order
            const RingFixLinkId& id = ids[j];
            const std::size_t i = static_cast<std::size_t>(id.station);
            const std::size_t slot = static_cast<std::size_t>(est_index_of[i]);
            if (id.station != station) {
                station = id.station;
                cols = chainAmbColumns(asm_res[i]);
                xr = est.reconstructStation(slot, x_s);
            }
            const RingFixLink& L = rf.links.at(id);
            for (int b = 0; b < 2; ++b) {
                const auto c = cols.find({id.sat, b == 0 ? id.sig1 : id.sig2});
                const double lambda = b == 0 ? L.lambda1 : L.lambda2;
                if (c == cols.end() || c->second.first >= xr.size() || !(lambda > 0.0)) { why = "no column"; return false; }
                const Eigen::Index r = static_cast<Eigen::Index>(2 * j) + b;
                inv_lambda(r) = 1.0 / lambda;
                in.lambda(r) = lambda;
                in.w(r) = (c->second.second + xr(c->second.first)) / lambda - static_cast<double>(b == 0 ? L.n1 : L.n2);
                requests.emplace_back(slot, c->second.first);
            }
        }
        in.Q = est.jointConditionalCovariance(requests, datum);
    } catch (const std::exception& ex) {
        why = ex.what();
        return false;
    }
    if (in.Q.rows() != n || in.Q.cols() != n) { why = "no covariance"; return false; }
    in.Q = (inv_lambda.asDiagonal() * in.Q * inv_lambda.asDiagonal()).eval();
    return true;
}

/// A tree edge's pins on its two signals, in cycles; none when a pin is missing or not a whole number.
std::optional<std::pair<long long, long long>> pinnedIntegers(const ChainEpochObs* chain, int station, const std::string& sat,
                                                              const std::array<std::string, 2>& signals) {
    std::array<std::optional<double>, 2> k;
    if (chain != nullptr)
        for (const ChainEdgeObs& e : chain->edges)
            for (std::size_t b = 0; b < 2; ++b)
                if (e.station == station && e.sat == sat && e.signal == signals[b] && e.lambda_m > 0.0)
                    k[b] = e.target_m / e.lambda_m;
    if (!k[0] || !k[1]) return std::nullopt;
    for (const std::optional<double>& x : k)
        if (std::abs(*x - std::round(*x)) > 1e-6) return std::nullopt;
    return std::make_pair(std::llround(*k[0]), std::llround(*k[1]));
}

/// The re-coupling edge of the named tree edges the election unseated: each arc's return as an ordinary link, and how its story
/// ends (held again through the ring fix's gate, or a tree edge again by a later election).  Reads the chain's record and the
/// links; writes the edges' record, the counters and the events.
void followUnseatedEdges(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the named edges' record, the counters
    NetworkRunTraces& traces = run.traces;          // written: the RINGFIX stop_edge_returned and stop_edge_decided events
    const std::vector<NetStation>& stations = run.setup.stations;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    const ChainEpochObs* chain = ep.events.phase_datum.chain.get();
    // ---- End of the bindings ----
    if (chain == nullptr || !chain->armed) return;
    std::set<ArcSignal> tree, chords;
    for (const ChainEdgeObs& e : chain->edges) tree.insert({e.station, e.sat, e.signal});
    for (const ChainChordCycle& c : chain->chords) chords.insert({c.station, c.sat, c.signal});
    for (auto it = rf.stop_edges.begin(); it != rf.stop_edges.end();) {
        const auto& [station, sat, sig1] = it->first;
        RingFixStopEdge& E = it->second;
        if (E.outcome != RingFixTreeEdgeCutOutcome::Deseated) { ++it; continue; }   // not yet answered
        const std::string name = ringFixStationName(stations, station);
        const std::string since = fmt::format("sig1={} sig2={} after_s={:.0f}", sig1, E.sig2, now_s - E.unseated_s);
        if (!E.returned && chords.count(it->first) != 0) {
            E.returned = true;
            ++rf.stop.edges_returned;
            traces.emitEvent(t, "RINGFIX", "stop_edge_returned", sat, name, std::nullopt, std::nullopt, "link", since);
        }
        const auto L = rf.links.find(RingFixLinkId{station, sat, sig1, E.sig2});
        const bool decided = L != rf.links.end() && L->second.held && L->second.decided_s > E.unseated_s;
        if (!decided && tree.count(it->first) == 0) { ++it; continue; }
        const bool same = decided && E.have_pins && L->second.n1 == E.n1 && L->second.n2 == E.n2;
        ++(!decided ? rf.stop.edges_tree_again : same ? rf.stop.edges_decided_same : rf.stop.edges_decided_other);
        traces.emitEvent(t, "RINGFIX", "stop_edge_decided", sat, name, std::nullopt, std::nullopt,
                         !decided ? "tree_again" : same ? "same_integers" : "other_integers",
                         since + (decided ? fmt::format(" n1={} n2={}", L->second.n1, L->second.n2) : std::string())
                             + (E.have_pins ? fmt::format(" pins={}/{}", E.n1, E.n2) : std::string(" pins=none")));
        it = rf.stop_edges.erase(it);
    }
}

/// The hold rows of some links, by (station, satellite, signal).
void leaveOut(EpochWorkspace& ws, const std::vector<RingFixLinkId>& ids) {
    for (const RingFixLinkId& id : ids) {
        ws.hold_rows_out.insert({id.station, id.sat, id.sig1});
        ws.hold_rows_out.insert({id.station, id.sat, id.sig2});
    }
}

}  // namespace

void networkRingFixStopEdgeAnswered(NetworkRun& run, const NetworkEpoch& ep, const std::tuple<int, std::string, std::string>& edge,
                                    RingFixTreeEdgeCutOutcome outcome) {
    if (!run.ctx.carry.ring_fix) return;   // the gate, before the bindings read the ring fix's state
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the named edges' record, the counters
    NetworkRunTraces& traces = run.traces;          // written: the RINGFIX stop_edge_unseated event
    const std::vector<NetStation>& stations = run.setup.stations;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    const ChainEpochObs* chain = ep.events.phase_datum.chain.get();
    // ---- End of the bindings ----
    const auto it = rf.stop_edges.find(edge);
    if (it == rf.stop_edges.end()) return;
    const auto& [station, sat, sig1] = edge;
    RingFixStopEdge& E = it->second;
    E.outcome = outcome;
    E.unseated_s = now_s;
    std::string where;   // the old child's new parent, or how many links the release in place reaches
    if (chain != nullptr) {
        for (const ChainDeseatObs& d : chain->deseats)
            if (d.station == station && d.sat == sat && d.signal == sig1) where = " child=" + d.child + " new_parent=" + d.new_parent;
        for (const ChainReleaseObs& r : chain->releases)
            if (r.station == station && r.sat == sat && r.signal == sig1)
                where = fmt::format(" moved_sats={} moved_stations={}", r.sats.size(), r.stations.size());
    }
    ++(outcome == RingFixTreeEdgeCutOutcome::Deseated  ? rf.stop.edges_unseated
       : outcome == RingFixTreeEdgeCutOutcome::InPlace ? rf.stop.edges_in_place
                                                       : rf.stop.edges_gone);
    traces.emitEvent(t, "RINGFIX", "stop_edge_unseated", sat, ringFixStationName(stations, station), E.T, E.bound,
                     ringFixTreeEdgeCutOutcomeName(outcome),
                     fmt::format("sig1={} sig2={} named_s={:.0f}{}", sig1, E.sig2, now_s - E.named_s, where));
    if (outcome == RingFixTreeEdgeCutOutcome::InPlace)
        log->warn("Network (ring fix): TOW {:.1f} the tree edge {}-{} the stop test named could not be unseated: no other route to "
                  "its child, so the chain keeps it in place and releases the held links across it.",
                  t.tow, ringFixStationName(stations, station), sat);
    if (outcome != RingFixTreeEdgeCutOutcome::Deseated) rf.stop_edges.erase(it);   // nothing to follow
}

EpochAction networkRingFixStopTest(NetworkRun& run, const NetworkEpoch& ep, const SolveDatum& datum, EpochWorkspace& ws,
                                   std::vector<int>& est_index_of, EpochDdBuild& dd_build, Eigen::VectorXd& x_s) {
    if (!run.ctx.carry.ring_fix || !(run.ctx.carry.ring_fix->network_stop_test_level > 0.0)) return EpochAction::Proceed;   // the gate
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the links, the waiting set, the counters, the named edges and their requests
    NetworkEstimator& est = run.engines.est;        // written: rebuilt by the replays
    NetworkRunTraces& traces = run.traces;          // written: the RINGFIX events
    const StopReturnState& walk = run.ctx.carry.stop_return;
    const std::vector<NetStation>& stations = run.setup.stations;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const ChainEpochObs* chain = ep.events.phase_datum.chain.get();
    const NetworkKnobs& knobs = run.ctx.knobs;
    // ---- End of the bindings ----
    RingFixStopState& S = rf.stop;
    if (!rf.stop_edges.empty()) followUnseatedEdges(run, ep);
    // At the first epoch solved after the stop every held link waits, those the hold step took over from the last tree
    // among them.  The latch closes when this stage is done with the epoch; a skipped epoch leaves it open.
    const bool first_back = S.first_test_open;
    if (first_back)
        for (const auto& [id, L] : rf.links)
            if (L.held) rf.stop_pending.insert(id);
    for (auto it = rf.stop_pending.begin(); it != rf.stop_pending.end();) {
        const auto L = rf.links.find(*it);
        it = (L == rf.links.end() || !L->second.held) ? rf.stop_pending.erase(it) : std::next(it);
    }
    if (rf.stop_pending.empty()) {   // no held integer from before the stop is in this solve
        if (first_back) S.last_tested = true;
        S.first_test_open = false;
        return EpochAction::Proceed;
    }
    const bool walked = walk.last_stop_s == S.last_stop_s;   // the last stop is one the wind-up was walked through
    const StopLinks under = linksUnderTest(rf, chain, asm_res, est_index_of, first_back && walked ? &walk.through : nullptr);
    if (under.ids.empty() && under.broken.empty()) {   // none is seen again yet
        if (first_back) S.last_tested = true;
        S.first_test_open = false;
        return EpochAction::Proceed;
    }
    std::vector<RingFixLinkId> broken;
    for (const auto& [id, arc] : under.broken) broken.push_back(id);

    // ---- Suspended: the epoch solved without their rows, and the joint test on their floats ----
    ++S.tests;
    leaveOut(ws, broken);
    leaveOut(ws, under.ids);
    RingFixStopTestInput in;
    in.sigma_scale = rf.sigma_scale;
    in.level = rf.network_stop_test_level;
    in.terms = under.terms;
    in.n_arcs = static_cast<int>(under.arcs.size());
    in.own_link = under.own_link;
    for (const auto& [station, sat] : under.arcs) in.station.push_back(station);
    const RingFixStopAsk ask = networkRingFixStopStationsToAsk(run, ep, under.arcs);   // none with the key off
    networkRingFixStopAskStations(run, ep, ask, under.arcs, in);
    std::string why;
    RingFixStopTestResult res;
    if (networkReplayEpoch(run, ep, datum, ws, est_index_of, dd_build, x_s, why)
        && jointFloats(rf, est, datum.plan.shared_datum, asm_res, est_index_of, x_s, under.ids, in, why)) {
        res = ringFixStopJointTest(in);
        if (!res.valid && !under.ids.empty()) why = "the joint covariance is not positive definite";
    }
    const bool tested = res.valid || under.ids.empty();
    // A named tree edge leaves the tree when the election can unseat it, which takes an edge of a pair family on both bands.
    // One that is in the loops of a single band stays, and every accepted link through it is released; those may be the links
    // that were to take the places of the other named edges, so with such an edge named none of them leaves.
    const auto onBothBands = [&under](const RingFixStopNamed& e) {
        const std::array<std::string, 2>& s = under.signals[static_cast<std::size_t>(e.arc)];
        return !s[0].empty() && !s[1].empty();
    };
    const bool can_leave = std::all_of(res.named.begin(), res.named.end(),
                                       [&](const RingFixStopNamed& e) { return e.link >= 0 || onBothBands(e); });
    const auto leaves = [can_leave](const RingFixStopNamed& e) { return e.link < 0 && can_leave; };
    std::vector<std::pair<std::size_t, const RingFixStopNamed*>> released_by;   // (link, the arc that released it)
    for (const RingFixStopNamed& e : res.named) {
        if (e.link >= 0) released_by.emplace_back(static_cast<std::size_t>(e.link), &e);
        if (e.link >= 0 || leaves(e)) continue;
        for (const RingFixStopTerm& term : under.terms) {
            char& kept = res.kept[static_cast<std::size_t>(term.link)];
            if (term.arc != e.arc || kept == 0) continue;
            kept = 0;
            released_by.emplace_back(static_cast<std::size_t>(term.link), &e);
        }
    }
    std::vector<RingFixLinkId> rejected, doubted;   // every link not accepted; those of them released for their station's sake
    if (res.valid)
        for (std::size_t j = 0; j < under.ids.size(); ++j)
            if (res.kept[j] == 0) rejected.push_back(under.ids[j]);
    for (const int j : res.doubted) doubted.push_back(under.ids[static_cast<std::size_t>(j)]);
    // The stations named as moved: opened in the last solve below, each keeping the integers the test left it.  One the frame's
    // floor refuses stays where it is held, so its links cannot take the move up: they are released.
    // The integers hold the move of one side against the other and not which side it was: a station is opened only where the
    // stations that stay held are far likelier at rest than moved by the same the other way.  The others keep their positions
    // and give up their links, as where the floor refuses.
    const RingFixStopSides sides = networkRingFixStopAskSides(run, ep, res.moved, in.level, S.held_side);
    std::vector<RingFixStopMoved> cleared;
    std::copy_if(res.moved.begin(), res.moved.end(), std::back_inserter(cleared),
                 [&sides](const RingFixStopMoved& s) { return sides.verdict.count(s.station) == 0 || sides.cleared(s.station); });
    const StationOpenDecision opening = ringFixStopOpenings(ask, cleared, knobs.open_frame_floor);
    const std::size_t route_d = static_cast<std::size_t>(
        std::count_if(res.moved.begin(), res.moved.end(), [](const RingFixStopMoved& s) { return s.known; }));
    std::set<int> refused_stations;
    for (const auto& [station, why_not] : opening.refused) refused_stations.insert(station);
    for (const auto& [station, v] : sides.verdict)
        if (!sides.cleared(station)) refused_stations.insert(station);
    std::map<std::size_t, const char*> of_moved;   // link -> why it goes with its station
    for (const int j : res.with_station) of_moved[static_cast<std::size_t>(j)] = "moved_slipped";
    for (const int j : res.moved_unproven) of_moved[static_cast<std::size_t>(j)] = "moved_unproven";
    if (!refused_stations.empty())
        for (std::size_t j = 0; j < under.ids.size(); ++j)
            if (res.kept[j] != 0 && refused_stations.count(under.ids[j].station) != 0) {
                res.kept[j] = 0;
                rejected.push_back(under.ids[j]);
                of_moved[j] = "moved_refused";
            }
    std::sort(rejected.begin(), rejected.end());
    // The tree edges that go: those named, and the others of a station of whose integers none stays.  Where the frame's floor
    // refused the station its integers are right and its position is not, and a second edge would hold it there all the same.
    std::vector<RingFixStopNamed> edges_out;
    std::vector<int> edges_staying;
    for (const RingFixStopNamed& e : res.named)
        if (e.link < 0) edges_out.push_back(e);
    std::set<int> with_station(res.edges_with_station.begin(), res.edges_with_station.end());
    for (std::size_t a = 0; a < under.arcs.size(); ++a)
        if (under.own_link[a] < 0 && refused_stations.count(under.arcs[a].first) != 0
            && std::none_of(res.named.begin(), res.named.end(), [a](const RingFixStopNamed& e) { return e.arc == static_cast<int>(a); }))
            with_station.insert(static_cast<int>(a));
    for (const int a : with_station) {
        RingFixStopNamed e;
        e.arc = a;
        e.with_station = true;
        if (leaves(e) && onBothBands(e)) edges_out.push_back(e);
        else edges_staying.push_back(a);   // no request can unseat it, or a named edge beside it cannot leave
    }
    if (!with_station.empty() || !refused_stations.empty())
        for (RingFixStopNamed& e : edges_out) e.links_through = linksThrough(under.terms, e.arc, res.kept);
    std::vector<RingFixLinkId> gone_with_station;
    for (const auto& [j, reason] : of_moved) gone_with_station.push_back(under.ids[j]);
    std::sort(gone_with_station.begin(), gone_with_station.end());

    // ---- Taken back: the epoch solved with the accepted links' rows (all of them when nothing was tested), and with the
    //      leaving edges' pins loosened, so that those links place what the edges had attached, and with the positions of the
    //      stations that moved opened, so that those links place the stations ----
    ws.hold_rows_out.clear();
    for (const int station : opening.open)
        ws.positions_opened[station] = {knobs.open_sigma_h_m, knobs.open_sigma_u_m};
    leaveOut(ws, broken);
    leaveOut(ws, rejected);
    for (const RingFixStopNamed& e : edges_out)
        if (leaves(e))
            for (const std::string& signal : under.signals[static_cast<std::size_t>(e.arc)])
                ws.pins_loosened.insert({under.arcs[static_cast<std::size_t>(e.arc)].first, under.arcs[static_cast<std::size_t>(e.arc)].second, signal});
    std::string why_not_solved;
    if (!networkReplayEpoch(run, ep, datum, ws, est_index_of, dd_build, x_s, why_not_solved)) {
        ++S.not_solved;
        log->error("Network (ring fix): TOW {:.1f} the epoch could not be solved again after the test of the held integers "
                   "({}); skipping it, and the links wait for the next one.", t.tow, why_not_solved);
        return EpochAction::SkipEpoch;
    }

    S.first_test_open = false;
    S.last_tested = tested && (first_back || S.last_tested);
    if (res.valid && !in.asked.empty()) {
        S.stations_asked.insert(in.asked.begin(), in.asked.end());
        S.last_asked_s = now_s;
    }

    // ---- The two edges, as events ----
    const std::set<RingFixLinkId> out(rejected.begin(), rejected.end());
    long long accepted = 0, unproven_links = 0, unproven_edges = 0;
    std::set<std::pair<int, std::string>> own;   // the accepted links' own arcs
    for (const RingFixLinkId& id : under.ids) {
        rf.stop_pending.erase(id);
        if (out.count(id) != 0) continue;
        rf.links.at(id).rebase_stamps = true;   // its carried entries are created again by this epoch's harvest
        own.insert({id.station, id.sat});
        ++accepted;
    }
    for (const RingFixLinkId& id : broken) rf.stop_pending.erase(id);
    const auto arcName = [&stations](const std::pair<int, std::string>& arc) {
        return ringFixStationName(stations, arc.first) + "-" + arc.second;
    };
    if (res.valid)
        for (std::size_t a = 0; a < under.arcs.size(); ++a) {
            if (!(res.power[a] >= 0.0 && res.power[a] < kRingFixStopProvenPower)) continue;
            const bool link = under.own_link[a] >= 0;
            if (link && own.count(under.arcs[a]) == 0) continue;   // a released link's own arc
            ++(link ? unproven_links : unproven_edges);
            traces.emitEvent(t, "RINGFIX", "stop_unproven", under.arcs[a].second, ringFixStationName(stations, under.arcs[a].first),
                             res.power[a], kRingFixStopProvenPower, link ? "link" : "edge",
                             fmt::format("arc={}", arcName(under.arcs[a])));
        }
    const auto releaseEvent = [&](const RingFixLinkId& id, std::optional<double> T, std::optional<double> bound,
                                  const char* verdict, const std::string& detail) {
        const RingFixLink& L = rf.links.at(id);
        traces.emitEvent(t, "RINGFIX", "stop_test_released", id.sat, ringFixStationName(stations, id.station), T, bound,
                         verdict,
                         fmt::format("sig1={} sig2={} n1={} n2={} {}", id.sig1, id.sig2, L.n1, L.n2, detail));
    };
    for (const auto& [link, e] : released_by)
        releaseEvent(under.ids[link], e->T, fcyc::chi2Quantile(e->dof, 1.0 - in.level), "test",
                     fmt::format("arc={} dof={}", arcName(under.arcs[static_cast<std::size_t>(e->arc)]), e->dof));
    for (std::size_t a = 0; a < under.own_link.size(); ++a)
        if (std::find(res.doubted.begin(), res.doubted.end(), under.own_link[a]) != res.doubted.end())
            releaseEvent(under.ids[static_cast<std::size_t>(under.own_link[a])], res.power[a], kRingFixStopProvenPower, "unproven",
                         fmt::format("arc={}", arcName(under.arcs[a])));
    for (const auto& [j, reason] : of_moved)
        releaseEvent(under.ids[j], std::nullopt, std::nullopt, reason, fmt::format("station={}", ringFixStationName(stations, under.ids[j].station)));
    if (S.held_side.stations > 0 && !ep.events.slip.stop_values.empty() && !in.asked.empty()) {
        const HeldSideFit& f = S.held_side;
        traces.emitEvent(t, "RINGFIX", "stop_held_side", std::string(), std::string(), f.move_m.norm(), std::sqrt(f.cov.trace() / 3.0),
                         f.solved ? "read" : "not_read",
                         fmt::format("stations={} arcs={} dof={} sat_spread_m={:.4f} at_rest={} moved={} undecided={}", f.stations, f.arcs, f.dof,
                                     f.sat_spread_m, sides.count(RingFixStopSide::HeldSideAtRest), sides.count(RingFixStopSide::HeldSideMoved),
                                     sides.count(RingFixStopSide::Undecided)));
    }
    for (const int station : res.taken_back)
        traces.emitEvent(t, "RINGFIX", "stop_name_taken_back", std::string(), ringFixStationName(stations, station), std::nullopt, std::nullopt,
                         "held", std::string());
    for (const RingFixStopMoved& s : res.moved) {
        const long long out_with = std::count_if(gone_with_station.begin(), gone_with_station.end(),
                                                 [&s](const RingFixLinkId& id) { return id.station == s.station; });
        const long long left = std::count_if(under.ids.begin(), under.ids.end(), [&](const RingFixLinkId& id) {
            return id.station == s.station && std::binary_search(rejected.begin(), rejected.end(), id) == false;
        });
        traces.emitEvent(t, "RINGFIX", "stop_station_moved", std::string(), ringFixStationName(stations, s.station), s.T,
                         s.known ? std::nullopt : std::optional<double>(s.bar),
                         s.known ? "route_d" : !sides.cleared(s.station) ? sides.name(s.station)
                                 : refused_stations.count(s.station) != 0 ? "refused" : "open",
                         fmt::format("dof={} offset_enu_m={:.3f},{:.3f},{:.3f} arc_named={} links_kept={} links_released={} "
                                     "joint_enu_m={:.3f},{:.3f},{:.3f}{}", s.dof,
                                     s.offset_enu.x(), s.offset_enu.y(), s.offset_enu.z(), s.slipped ? 1 : 0, left, out_with,
                                     s.joint_enu.x(), s.joint_enu.y(), s.joint_enu.z(),
                                     s.known ? std::string() : fmt::format(" held_side_lg={:.1f}", sides.lg(s.station))));
    }
    long long edges = 0, refused = 0;
    for (const RingFixStopNamed& e : edges_out) {
        const double bound = e.with_station ? 0.0 : fcyc::chi2Quantile(e.dof, 1.0 - in.level);
        const std::pair<int, std::string>& arc = under.arcs[static_cast<std::size_t>(e.arc)];
        // A tree edge: the decoupling edge of its event.  The request is read by the next election.
        ++edges;
        const std::array<std::string, 2>& s = under.signals[static_cast<std::size_t>(e.arc)];
        const std::optional<std::pair<long long, long long>> pins = pinnedIntegers(chain, arc.first, arc.second, s);
        const bool leaving = leaves(e);
        if (leaving) {
            const std::tuple<int, std::string, std::string> key{arc.first, arc.second, s[0]};
            RingFixTreeEdgeCut cut;
            cut.group = ringFixGroupOf(arc.second, s[0]);
            cut.sig2 = s[1];
            cut.request_s = now_s;
            cut.stop_test = true;
            rf.tree_edge.requests[key] = cut;
            RingFixStopEdge E;
            E.sig2 = s[1];
            E.T = e.T;
            E.bound = bound;
            E.named_s = now_s;
            E.have_pins = pins.has_value();
            if (pins) std::tie(E.n1, E.n2) = *pins;
            rf.stop_edges[key] = E;
        } else {
            ++refused;
        }
        traces.emitEvent(t, "RINGFIX", "stop_edge_named", arc.second, ringFixStationName(stations, arc.first),
                         e.with_station ? std::nullopt : std::optional<double>(e.T),
                         e.with_station ? std::nullopt : std::optional<double>(bound), leaving ? "unseat" : "links_released",
                         fmt::format("sig1={} sig2={} dof={} links_through={} pins={}{}", s[0], s[1], e.dof, e.links_through,
                                     pins ? fmt::format("{}/{}", pins->first, pins->second) : std::string("none"),
                                     e.with_station ? " with_station=1" : ""));
    }
    for (const int a : edges_staying)
        traces.emitEvent(t, "RINGFIX", "stop_edge_stays", under.arcs[static_cast<std::size_t>(a)].second,
                         ringFixStationName(stations, under.arcs[static_cast<std::size_t>(a)].first), std::nullopt, std::nullopt, "pinned",
                         fmt::format("sig1={} sig2={}", under.signals[static_cast<std::size_t>(a)][0], under.signals[static_cast<std::size_t>(a)][1]));
    for (const auto& [id, arc] : under.broken)
        releaseEvent(id, std::nullopt, std::nullopt, "arc_ended", fmt::format("arc={}", arcName(arc)));
    networkRingFixStopRelease(run, ep, broken, RingFixResumeClass::Unmeasured);
    std::vector<RingFixLinkId> named_links, shifted;
    std::set_difference(rejected.begin(), rejected.end(), doubted.begin(), doubted.end(), std::back_inserter(named_links));
    std::set_difference(named_links.begin(), named_links.end(), gone_with_station.begin(), gone_with_station.end(), std::back_inserter(shifted));
    networkRingFixStopRelease(run, ep, shifted, RingFixResumeClass::Shifted);
    networkRingFixStopRelease(run, ep, doubted, RingFixResumeClass::Unmeasured);
    networkRingFixStopRelease(run, ep, gone_with_station, RingFixResumeClass::Unmeasured);
    // The openings, as route A's: written at the epoch's time, since the solve above holds the step.
    if (!opening.open.empty() || !opening.refused.empty()) {
        std::map<int, double> stat, needed;
        for (const RingFixStopMoved& s : res.moved) {
            if (s.known) continue;
            stat[s.station] = s.T;
            needed[s.station] = s.bar;
        }
        networkStationOpenRouteALanded(run, ep, opening, stat, needed,
                                       /*window=*/static_cast<int>(opening.open.size()) >= knobs.open_group_min);
    }
    const long long n = static_cast<long long>(under.ids.size()), n_out = static_cast<long long>(rejected.size());
    S.loops_ended += static_cast<long long>(broken.size());
    if (tested) {
        S.accepted += accepted;
        S.released += n_out;
        S.doubted += static_cast<long long>(doubted.size());
        S.edges_named += edges;
        S.edges_refused += refused;
        S.unproven_links += unproven_links;
        S.unproven_edges += unproven_edges;
        S.station_readings += static_cast<long long>(in.asked.size());
        S.stations_moved += static_cast<long long>(res.moved.size() - route_d);
        S.stations_route_d += static_cast<long long>(route_d);
        S.stations_slipped += std::count_if(res.moved.begin(), res.moved.end(), [](const RingFixStopMoved& s) { return s.slipped; });
        S.stations_opened += static_cast<long long>(opening.open.size());
        S.stations_refused += static_cast<long long>(opening.refused.size());
        S.stations_taken_back += static_cast<long long>(res.taken_back.size());
        S.stations_undecided += sides.count(RingFixStopSide::Undecided);
        S.stations_side_moved += sides.count(RingFixStopSide::HeldSideMoved);
        S.moved_unproven += static_cast<long long>(res.moved_unproven.size());
        S.moved_edges_staying += static_cast<long long>(edges_staying.size());
        S.moved_edges += std::count_if(edges_out.begin(), edges_out.end(), [](const RingFixStopNamed& e) { return e.with_station; });
        S.moved_released += static_cast<long long>(gone_with_station.size() - res.moved_unproven.size());
    } else {
        S.untested += n;
    }
    traces.emitEvent(t, "RINGFIX", "stop_test", std::string(), std::string(),
                     res.valid ? std::optional<double>(res.max_T_kept) : std::nullopt, -2.0 * std::log(in.level),
                     tested ? "tested" : "not_tested",
                     fmt::format("links={} accepted={} released={} edges_named={} edges_refused={} loops_ended={} "
                                 "unproven_links={} unproven_edges={} doubted={} waiting={}{}", n, accepted, n_out, edges, refused,
                                 broken.size(), unproven_links, unproven_edges, doubted.size(), rf.stop_pending.size(),
                                 tested ? std::string() : " why=" + why)
                         + (in.asked.empty() && in.opened.empty() ? std::string()
                                             : fmt::format(" stations_asked={} of {} moved={} opened={} route_d={} max_station={:.2f} station_level={:.3g}",
                                                           in.asked.size(), ask.share, res.moved.size() - route_d,
                                                           opening.open.size(), route_d, res.max_station,
                                                           in.station_level)));
    if (tested)
        log->warn("Network (ring fix): TOW {:.1f} {} held link(s) tested together after the stop at the level {:g}: {} "
                  "accepted, {} released ({} of them unproven at a station with a named arc), {} more released with a loop through "
                  "an ended arc; {} tree edge(s) named, {} of them "
                  "kept with their links released; one cycle would have been missed too often on {} accepted link(s) and {} "
                  "tree edge(s); {} link(s) wait to be seen again.",
                  t.tow, n, in.level, accepted, n_out, doubted.size(), broken.size(), edges, refused, unproven_links, unproven_edges,
                  rf.stop_pending.size());
    else
        log->error("Network (ring fix): TOW {:.1f} {} held link(s) kept through the stop WITHOUT a test ({}).", t.tow, n, why);
    return EpochAction::Proceed;
}

}  // namespace GnssProcessor
