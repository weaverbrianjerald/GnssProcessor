/**
 * @file PatchScan.cpp
 * @brief Which stations moved alike during a stop, and which were at rest (math/PatchScan.hpp).
 */
#include "math/PatchScan.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <numeric>
#include <utility>

namespace GnssProcessor {
namespace {

constexpr int    kMostSets    = 6;       ///< Sets sought one after the other.
constexpr int    kStarts      = 5;       ///< Patches improved in each scan.
constexpr int    kStartsRead  = 3000;    ///< Patches looked at to find them.
constexpr double kStartsApart = 0.25;    ///< Two starts differ by more than this share of the smaller one.
constexpr int    kRounds      = 4;       ///< Rounds of scan and noise.
constexpr double kScanOpenedM = 0.2;     ///< A displacement's sigma before it is read, in the scan.
constexpr double kGroupOpenedM = 0.5;    ///< ... where the groups are compared with each other.
constexpr double kDisplacementPrice = 1.5 * 2.9444389791664403;   ///< Three numbers read to a twentieth: 3/2 ln 19.
constexpr double kSigmas      = 3.09;    ///< The normal deviate of 0.001.
constexpr double kOtherMove   = 16.27;   ///< Chi-square of three degrees at 0.001.
constexpr double kNone        = -1e9;

int sizeOf(const PatchSet& s) { return static_cast<int>(std::count(s.begin(), s.end(), char{1})); }

// ---- What a set pays ----------------------------------------------------------------------------------------------------

/// The prices, and for every patch (a centre and its k nearest stations that count) how many of a set are in it.
struct Price {
    std::vector<int> counting;            ///< The stations that count.
    std::vector<std::vector<int>> order;  ///< Per centre (by place in @ref counting), the counting stations by distance.
    double base{0.0}, hole{0.0}, extra{0.0};
};

Price priceOf(const PatchModel& m, double level) {
    Price p;
    for (int s = 0; s < m.stations(); ++s)
        if (m.station[static_cast<std::size_t>(s)].counts) p.counting.push_back(s);
    for (const int c : p.counting) {
        std::vector<int> o;
        for (const int s : m.nearest[static_cast<std::size_t>(c)])
            if (m.station[static_cast<std::size_t>(s)].counts) o.push_back(s);
        p.order.push_back(std::move(o));
    }
    p.hole  = std::log(std::max<double>(1.0, static_cast<double>(p.counting.size())));
    p.extra = p.hole - std::log(level);
    p.base  = 2.0 * p.hole + kDisplacementPrice;
    return p;
}

/// The cheapest patch of a set, and what the set pays with each station taken in or out.
struct Paid {
    double              set{0.0};
    std::pair<int, int> patch{0, 0};    ///< Its centre (place in Price::counting) and size.
    std::vector<double> changed;        ///< Per station: the price with that station's membership turned.
};

/// Taking a station in or out changes a patch's price by one amount where the patch holds it and by another where not, so the
/// cheapest of each kind is the least before and after its rank.
Paid paidFor(const PatchModel& m, const Price& p, const PatchSet& set) {
    const int size = sizeOf(set), n = static_cast<int>(p.counting.size());
    Paid out;
    out.set = std::numeric_limits<double>::infinity();
    out.changed.assign(static_cast<std::size_t>(m.stations()), std::numeric_limits<double>::infinity());
    std::vector<double> cost(static_cast<std::size_t>(n)), before(cost), after(cost);
    for (int c = 0; c < n; ++c) {
        const std::vector<int>& o = p.order[static_cast<std::size_t>(c)];
        for (int k = 0, in = 0; k < n; ++k) {
            in += set[static_cast<std::size_t>(o[static_cast<std::size_t>(k)])];
            cost[static_cast<std::size_t>(k)] = p.hole * (k + 1 - in) + p.extra * (size - in);
            if (cost[static_cast<std::size_t>(k)] < out.set) { out.set = cost[static_cast<std::size_t>(k)]; out.patch = {c, k + 1}; }
        }
        std::partial_sum(cost.begin(), cost.end(), before.begin(), [](double a, double b) { return std::min(a, b); });
        std::partial_sum(cost.rbegin(), cost.rend(), after.rbegin(), [](double a, double b) { return std::min(a, b); });
        for (int k = 0; k < n; ++k) {
            const std::size_t s = static_cast<std::size_t>(o[static_cast<std::size_t>(k)]);
            const double sign = set[s] ? -1.0 : 1.0;
            const double holds = after[static_cast<std::size_t>(k)] - sign * p.hole;
            const double not_holds = k > 0 ? before[static_cast<std::size_t>(k - 1)] + sign * p.extra : std::numeric_limits<double>::infinity();
            out.changed[s] = std::min({out.changed[s], holds, not_holds});
        }
    }
    out.set += p.base;
    for (double& v : out.changed) v += p.base;
    return out;
}

// ---- The scan -----------------------------------------------------------------------------------------------------------

/// What is left of the stations after the sets found so far: the model's a and B.
struct Left {
    Eigen::MatrixXd a, B;
    Eigen::Matrix3d of(int s, int t) const { return B.block<3, 3>(3 * s, 3 * t); }
};

const Eigen::Matrix3d kPrior = Eigen::Matrix3d::Identity() / (kScanOpenedM * kScanOpenedM);

double gainOf(const Eigen::Vector3d& A, const Eigen::Matrix3d& S) { return A.dot(S.ldlt().solve(A)); }

/// The patches worth improving: the largest gains, no two nearly alike.
std::vector<PatchSet> startsOf(const PatchModel& m, const Price& p, const Left& left) {
    struct Start { double gain; int centre, size; };
    const int n = static_cast<int>(p.counting.size());
    std::vector<Start> all;
    all.reserve(static_cast<std::size_t>(n) * static_cast<std::size_t>(n));
    for (int c = 0; c < n; ++c) {
        const std::vector<int>& o = p.order[static_cast<std::size_t>(c)];
        Eigen::Vector3d A = Eigen::Vector3d::Zero();
        Eigen::Matrix3d S = kPrior;
        for (int k = 0; k < n; ++k) {
            const int s = o[static_cast<std::size_t>(k)];
            A += left.a.row(s).transpose();
            S += left.of(s, s);
            Eigen::Matrix3d cross = Eigen::Matrix3d::Zero();
            for (int j = 0; j < k; ++j) cross += left.of(s, o[static_cast<std::size_t>(j)]);
            S += cross + cross.transpose();
            all.push_back({gainOf(A, S), c, k + 1});
        }
    }
    const std::size_t look = std::min<std::size_t>(all.size(), kStartsRead);
    std::partial_sort(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(look), all.end(), [](const Start& x, const Start& y) {
        return x.gain != y.gain ? x.gain > y.gain : std::make_pair(x.centre, x.size) < std::make_pair(y.centre, y.size);
    });
    std::vector<PatchSet> out;
    for (std::size_t i = 0; i < look && out.size() < kStarts; ++i) {
        PatchSet set(static_cast<std::size_t>(m.stations()), 0);
        const std::vector<int>& o = p.order[static_cast<std::size_t>(all[i].centre)];
        for (int k = 0; k < all[i].size; ++k) set[static_cast<std::size_t>(o[static_cast<std::size_t>(k)])] = 1;
        const bool apart = std::all_of(out.begin(), out.end(), [&](const PatchSet& t) {
            int differ = 0;
            for (std::size_t s = 0; s < t.size(); ++s) differ += t[s] != set[s] ? 1 : 0;
            return differ > kStartsApart * std::min(sizeOf(t), sizeOf(set));
        });
        if (apart) out.push_back(std::move(set));
    }
    return out;
}

/// A set, what it is worth over twice its price, and what it is worth without the station it needs most.
struct Found {
    PatchSet set;
    double   worth{kNone}, weakest{kNone};
};

/// The set improved by taking the one station in or out that helps most, until none does.
Found improved(const PatchModel& m, const Price& p, const Left& left, PatchSet set) {
    const int n = m.stations();
    const auto change = [&](int s) { return set[static_cast<std::size_t>(s)] ? -1.0 : 1.0; };
    Eigen::Vector3d A = Eigen::Vector3d::Zero();
    Eigen::Matrix3d S = kPrior;
    std::vector<Eigen::Matrix3d> with(static_cast<std::size_t>(n), Eigen::Matrix3d::Zero());   // sum of B(s, t) over the set's t
    for (int t = 0; t < n; ++t) {
        if (!set[static_cast<std::size_t>(t)]) continue;
        A += left.a.row(t).transpose();
        for (int s = 0; s < n; ++s) {
            with[static_cast<std::size_t>(s)] += left.of(s, t);
            if (set[static_cast<std::size_t>(s)]) S += left.of(s, t);
        }
    }
    Found out;
    for (int step = 0; step <= 3 * n; ++step) {
        const Paid paid = paidFor(m, p, set);
        out.worth = gainOf(A, S) - 2.0 * paid.set;
        out.weakest = kNone;
        const int size = sizeOf(set);
        double best = kNone, least = std::numeric_limits<double>::infinity();
        int which = -1;
        for (const int s : p.counting) {
            const double sign = change(s);
            if (size + sign <= 0) continue;
            const Eigen::Matrix3d& w = with[static_cast<std::size_t>(s)];
            const Eigen::Vector3d A2 = A + sign * left.a.row(s).transpose();
            const Eigen::Matrix3d S2 = S + sign * (w + w.transpose()) + left.of(s, s);
            const double worth = gainOf(A2, S2) - 2.0 * paid.changed[static_cast<std::size_t>(s)];
            if (sign < 0) least = std::min(least, worth);
            if (worth > best) { best = worth; which = s; }
        }
        if (size > 1) out.weakest = least;
        if (which < 0 || best <= out.worth + 1e-6 || step == 3 * n) break;
        const double sign = change(which);
        const Eigen::Matrix3d w = with[static_cast<std::size_t>(which)];
        A += sign * left.a.row(which).transpose();
        S += sign * (w + w.transpose()) + left.of(which, which);
        for (int s = 0; s < n; ++s) with[static_cast<std::size_t>(s)] += sign * left.of(s, which);
        set[static_cast<std::size_t>(which)] = sign > 0 ? 1 : 0;
    }
    out.set = std::move(set);
    return out;
}

/// Takes a set's displacement out of what is left.
void takeOut(Left& left, const PatchSet& set) {
    const Eigen::Index n = left.a.rows();
    Eigen::MatrixXd U = Eigen::MatrixXd::Zero(3 * n, 3);
    Eigen::Vector3d A = Eigen::Vector3d::Zero();
    Eigen::Matrix3d S = kPrior;
    for (Eigen::Index t = 0; t < n; ++t)
        if (set[static_cast<std::size_t>(t)]) { U += left.B.middleCols<3>(3 * t); A += left.a.row(t).transpose(); }
    for (Eigen::Index s = 0; s < n; ++s)
        if (set[static_cast<std::size_t>(s)]) S += U.middleRows<3>(3 * s);
    const Eigen::MatrixXd US = U * S.inverse();
    const Eigen::VectorXd back = US * A;
    left.B -= US * U.transpose();
    for (Eigen::Index s = 0; s < n; ++s) left.a.row(s) -= back.segment<3>(3 * s).transpose();
}

/// The sets that moved alike, one after the other, each paid for and none carried by a single station.
std::vector<PatchSet> setsOf(const PatchModel& m, const Price& p, double least_worth) {
    Left left{m.a, m.B};
    std::vector<PatchSet> out;
    for (int round = 0; round < kMostSets; ++round) {
        Found best;
        for (PatchSet& start : startsOf(m, p, left))
            if (Found f = improved(m, p, left, std::move(start)); f.worth > best.worth) best = std::move(f);
        if (best.worth < least_worth) break;
        if (best.weakest >= least_worth) out.push_back(best.set);
        takeOut(left, best.set);
    }
    return out;
}

// ---- The groups ---------------------------------------------------------------------------------------------------------

void largestFirst(std::vector<PatchSet>& g) {
    std::stable_sort(g.begin(), g.end(), [](const PatchSet& a, const PatchSet& b) { return sizeOf(a) > sizeOf(b); });
}

/// Stations of the same sets are a group; those of none are left out.
std::vector<PatchSet> groupsOf(const std::vector<PatchSet>& sets, const Price& p, int stations) {
    std::map<std::vector<char>, PatchSet> by;
    std::vector<PatchSet> out;
    for (const int s : p.counting) {
        std::vector<char> in;
        for (const PatchSet& set : sets) in.push_back(set[static_cast<std::size_t>(s)]);
        if (std::count(in.begin(), in.end(), char{1}) == 0) continue;
        by.try_emplace(in, static_cast<std::size_t>(stations), char{0}).first->second[static_cast<std::size_t>(s)] = 1;
    }
    for (auto& [in, g] : by) out.push_back(std::move(g));
    largestFirst(out);
    return out;
}

/// The stations of no group.
PatchSet restOf(const std::vector<PatchSet>& groups, const Price& p, int stations) {
    PatchSet rest(static_cast<std::size_t>(stations), 0);
    for (const int s : p.counting)
        rest[static_cast<std::size_t>(s)] = std::none_of(groups.begin(), groups.end(), [s](const PatchSet& g) { return g[static_cast<std::size_t>(s)] != 0; });
    return rest;
}

/// Groups that are not shown to be further apart than the tolerance become one, the nearest two first.
std::vector<PatchSet> joined(const PatchModel& m, std::vector<PatchSet> g) {
    while (g.size() > 1) {
        const PatchSolution sol = patchSolve(m, g, kGroupOpenedM);
        const auto cov = [&sol](std::size_t i, std::size_t j) {
            return Eigen::Matrix3d(sol.covariance.block<3, 3>(3 * static_cast<Eigen::Index>(i), 3 * static_cast<Eigen::Index>(j)));
        };
        double nearest = std::numeric_limits<double>::infinity();
        std::pair<std::size_t, std::size_t> pair{0, 1};
        for (std::size_t i = 0; i < g.size(); ++i)
            for (std::size_t j = i + 1; j < g.size(); ++j) {
                const Eigen::Vector3d d = (sol.x.row(static_cast<Eigen::Index>(i)) - sol.x.row(static_cast<Eigen::Index>(j))).transpose();
                const double z = patchBeyond(d, cov(i, i) + cov(j, j) - cov(i, j) - cov(j, i), kPatchToleranceM);
                if (z < nearest) { nearest = z; pair = {i, j}; }
            }
        if (nearest >= kSigmas) break;
        for (std::size_t s = 0; s < g[pair.first].size(); ++s) g[pair.first][s] = g[pair.first][s] || g[pair.second][s];
        g.erase(g.begin() + static_cast<std::ptrdiff_t>(pair.second));
    }
    largestFirst(g);
    return g;
}

/// Averages with the noise read beside the sets.
void readNoise(PatchModel& m, const std::vector<PatchSet>& sets) {
    patchReweigh(m, sets);
    patchAverage(m);
}

/// The weight of each answer "this group is at rest": Student's t in three dimensions.  A group under @p least is none.
std::vector<double> restWeights(const PatchModel& m, const std::vector<PatchSet>& g, int least, double dof) {
    const PatchSolution sol = patchSolve(m, g, kGroupOpenedM);
    std::vector<double> ln(g.size(), kNone);
    for (std::size_t j = 0; j < g.size(); ++j) {
        if (sizeOf(g[j]) < least) continue;
        const Eigen::Index k = static_cast<Eigen::Index>(j);
        const Eigen::Vector3d x = sol.x.row(k).transpose();
        ln[j] = -0.5 * (dof + 3.0) * std::log1p(x.dot(sol.covariance.block<3, 3>(3 * k, 3 * k).ldlt().solve(x)) / dof);
    }
    const double top = *std::max_element(ln.begin(), ln.end());
    double sum = 0.0;
    for (double& v : ln) sum += v = std::exp(v - top);
    for (double& v : ln) v /= sum;
    return ln;
}

// ---- The stations -------------------------------------------------------------------------------------------------------

/// What each station of a group says by itself, before its neighbours of the group are asked.
std::vector<PatchStationRead> askedOf(const PatchModel& m, const PatchSolution& sol, const PatchGroup& g, int group, double needed) {
    std::vector<PatchStationRead> out;
    for (int s = 0; s < m.stations(); ++s) {
        if (!g.stations[static_cast<std::size_t>(s)]) continue;
        const PatchStation& st = m.station[static_cast<std::size_t>(s)];
        const PatchAsked q = patchAsk(m, sol, s);
        const double there = patchCostAt(st, q, g.move);
        PatchStationRead r;
        r.station = s;
        r.group = group;
        r.evidence = 0.5 * (patchCostAt(st, q, Eigen::Vector3d::Zero()) - there);
        r.other = there - patchCostFree(q);
        int near = 0, moved = 0;
        for (const int t : m.nearest[static_cast<std::size_t>(s)]) {
            if (t == s || !m.station[static_cast<std::size_t>(t)].counts) continue;
            if (near++ == kPatchNear) { --near; break; }
            moved += g.stations[static_cast<std::size_t>(t)];
        }
        r.odds = std::log((moved + 0.5) / (near - moved + 0.5));
        r.verdict = r.evidence + r.odds <= needed ? PatchStationVerdict::OwnValues
                    : r.other > kOtherMove        ? PatchStationVerdict::OtherMove
                                                  : PatchStationVerdict::Moved;
        out.push_back(r);
    }
    return out;
}

/// A station without another of its group near by is not named.
void askForNeighbours(const PatchModel& m, std::vector<PatchStationRead>& read) {
    std::vector<int> says;
    for (const PatchStationRead& r : read)
        if (r.verdict == PatchStationVerdict::Moved) says.push_back(r.station);
    for (PatchStationRead& r : read)
        if (r.verdict == PatchStationVerdict::Moved
            && std::none_of(says.begin(), says.end(), [&](int t) { return t != r.station && m.distance_m(r.station, t) < kPatchNeighbourM; }))
            r.verdict = PatchStationVerdict::NoNeighbour;
}

/// The verdict on a group whose stations have been asked.
PatchVerdict verdictOn(const PatchModel& m, const Price& p, const PatchGroup& g, const std::vector<PatchStationRead>& read, double level, int least) {
    if (g.rest_weight >= level) return PatchVerdict::SideOpen;
    if (g.beyond < kSigmas) return PatchVerdict::Small;
    if (2.0 * g.sigma_across_m > kPatchToleranceM) return PatchVerdict::NotKnown;
    const auto [centre, size] = paidFor(m, p, g.stations).patch;
    const std::vector<int>& o = p.order[static_cast<std::size_t>(centre)];
    int inside = 0;
    for (const PatchStationRead& r : read)
        inside += r.verdict == PatchStationVerdict::Moved && std::find(o.begin(), o.begin() + size, r.station) != o.begin() + size;
    return inside >= least ? PatchVerdict::Moved : PatchVerdict::FewStations;
}

// ---- The steps ----------------------------------------------------------------------------------------------------------

/// The groups that moved alike, beside those of no set: the scan and the noise in turn, until the sets repeat.
std::vector<PatchSet> soughtGroups(PatchModel& m, const Price& price, double level) {
    std::vector<PatchSet> groups;
    for (int round = 0; round < kRounds; ++round) {
        patchAverage(m);
        std::vector<PatchSet> now = groupsOf(setsOf(m, price, -2.0 * std::log(level)), price, m.stations());
        const bool same = now == groups;
        groups = std::move(now);
        if (same && round > 0) break;
        readNoise(m, groups);
        patchReweigh(m, groups);
    }
    return groups;
}

/// Those groups and the stations of none, as far as they are shown to stand apart; the largest first.
std::vector<PatchSet> standingApart(PatchModel& m, const Price& price, std::vector<PatchSet> groups) {
    PatchSet rest = restOf(groups, price, m.stations());
    if (sizeOf(rest) > 0) groups.insert(groups.begin(), std::move(rest));
    patchAverage(m);
    readNoise(m, groups);
    groups = joined(m, std::move(groups));
    readNoise(m, groups);
    return groups;
}

/// The groups @p out holds beside the one at rest: their displacements from it, their stations, their verdicts.
void readMoved(PatchModel& m, const Price& price, double level, int least, PatchReading& out) {
    std::vector<PatchSet> moved;
    for (std::size_t j = 1; j < out.groups.size(); ++j) moved.push_back(out.groups[j].stations);
    readNoise(m, moved);
    const PatchSolution sol = patchSolve(m, moved, kScanOpenedM), wide = patchSolve(m, moved, kGroupOpenedM);
    for (std::size_t j = 1; j < out.groups.size(); ++j) {
        const Eigen::Index k = static_cast<Eigen::Index>(j) - 1;
        PatchGroup& g = out.groups[j];
        g.move = sol.x.row(k).transpose();
        const Eigen::Matrix3d C = wide.covariance.block<3, 3>(3 * k, 3 * k);
        g.beyond = patchBeyond(g.move, C, kPatchToleranceM);
        g.sigma_across_m = std::sqrt(Eigen::SelfAdjointEigenSolver<Eigen::Matrix2d>(C.topLeftCorner<2, 2>()).eigenvalues()(1));
        std::vector<PatchStationRead> read = askedOf(m, sol, g, static_cast<int>(j), out.needed);
        askForNeighbours(m, read);
        g.verdict = verdictOn(m, price, g, read, level, least);
        for (PatchStationRead& r : read)
            if (g.verdict != PatchVerdict::Moved && r.verdict == PatchStationVerdict::Moved) r.verdict = PatchStationVerdict::Group;
        out.read.insert(out.read.end(), read.begin(), read.end());
    }
}

}  // namespace

const char* patchVerdictName(PatchVerdict v) {
    switch (v) {
        case PatchVerdict::AtRest:      return "at_rest";
        case PatchVerdict::Moved:       return "moved";
        case PatchVerdict::SideOpen:    return "side_open";
        case PatchVerdict::Small:       return "small";
        case PatchVerdict::NotKnown:    return "not_known";
        case PatchVerdict::FewStations: return "few_stations";
    }
    return "?";
}

const char* patchStationVerdictName(PatchStationVerdict v) {
    switch (v) {
        case PatchStationVerdict::Moved:       return "moved";
        case PatchStationVerdict::OwnValues:   return "own_values";
        case PatchStationVerdict::OtherMove:   return "other_move";
        case PatchStationVerdict::NoNeighbour: return "no_neighbour";
        case PatchStationVerdict::Group:       return "group";
    }
    return "?";
}

double patchBeyond(const Eigen::Vector3d& x, const Eigen::Matrix3d& covariance, double radius_m) {
    if (x.norm() <= radius_m) return 0.0;
    // The nearest point of the ball is (I + l 1)^-1 I x for the l that puts it on the surface.
    const Eigen::Matrix3d information = covariance.inverse();
    const auto on = [&](double l) -> Eigen::Vector3d {
        return (information + l * Eigen::Matrix3d::Identity()).ldlt().solve(information * x);
    };
    double low = 0.0, high = 1e12;
    for (int step = 0; step < 80; ++step) {
        const double l = std::sqrt(std::max(low, 1e-6) * high);
        (on(l).norm() > radius_m ? low : high) = l;
    }
    const Eigen::Vector3d d = x - on(high);
    return std::sqrt(d.dot(information * d));
}

PatchReading patchScan(const PatchInput& in, double level, int least) {
    PatchModel m = patchModel(in);
    PatchReading out;
    if (std::none_of(m.station.begin(), m.station.end(), [](const PatchStation& s) { return s.counts; })) return out;
    patchScreen(m);
    const Price price = priceOf(m, level);
    std::vector<PatchSet> groups = soughtGroups(m, price, level);
    out.stations = static_cast<int>(price.counting.size());
    for (const int s : price.counting) out.arcs += static_cast<int>(m.station[static_cast<std::size_t>(s)].satellite.size());
    out.needed = std::log(out.stations / level);
    if (!groups.empty()) groups = standingApart(m, price, std::move(groups));
    out.part_spread_m = m.part_spread_m;

    if (groups.size() < 2 || sizeOf(groups.front()) < least) {   // everyone is one group at rest
        PatchGroup all;
        all.stations = restOf({}, price, m.stations());
        all.rest_weight = 1.0;
        out.groups.push_back(std::move(all));
        return out;
    }
    const double dof = std::max(2.0, m.part_weight.cwiseMin(1.0).sum() - m.constellations - 3.0);
    out.dof = static_cast<int>(dof);
    const std::vector<double> weight = restWeights(m, groups, least, dof);
    const std::size_t at_rest = static_cast<std::size_t>(std::max_element(weight.begin(), weight.end()) - weight.begin());
    const auto add = [&](std::size_t j) {
        out.groups.emplace_back();
        out.groups.back().stations = std::move(groups[j]);
        out.groups.back().rest_weight = weight[j];
    };
    add(at_rest);
    for (std::size_t j = 0; j < groups.size(); ++j)
        if (j != at_rest) add(j);
    readMoved(m, price, level, least, out);
    return out;
}

}  // namespace GnssProcessor
