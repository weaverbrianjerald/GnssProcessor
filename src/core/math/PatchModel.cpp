/**
 * @file PatchModel.cpp
 * @brief The values of a stop as one model (math/PatchModel.hpp).
 */
#include "math/PatchModel.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <numeric>
#include <set>
#include <utility>

namespace GnssProcessor {
namespace {

// The noise after an hour, growing with the root of time.  Read from stations at rest on nine days: 5 to 7 mm across where the
// arcs' own noise states 4 to 5, and 8 to 10 mm of wet delay.
constexpr double kFloorM         = 0.004;   ///< A station's floor east and north (gradients, its antenna).
constexpr double kGrowthM        = 0.007;   ///< The wet delay's growth of a station's own.
constexpr double kSharedGrowthM  = 0.007;   ///< ... and the one it shares with the stations near by.
constexpr double kSharedOverM    = 1.0e6;   ///< The distance over which the shared one fades.
constexpr double kHourS          = 3600.0;

constexpr double kSpreadM        = 0.004;   ///< The satellites' spread before it is read.
constexpr double kSpreadLeastM   = 0.0015, kSpreadMostM = 0.5;
constexpr double kPartDof        = 3.0;     ///< Student's degrees of freedom of a satellite's part.
constexpr double kPartFreeM      = 0.03;    ///< The parts' sigma while the slipped arcs are sought.
constexpr double kPartFar        = 6.0;     ///< A part this many middle spreads off is free from the start.
constexpr double kPartFarFloorM  = 0.002;

constexpr double kScale          = 1.3;     ///< The arcs' variance factor before it is read.
constexpr double kScaleLeast = 0.3, kScaleMost = 6.0;
constexpr double kOutWeight      = 1e-6;    ///< The weight of an arc that slipped.
constexpr double kStandsOff      = 3.0;     ///< An arc beyond this many sigmas counts by its distance, beyond twice this not at all.
constexpr double kNotAtAll       = 1e-4;
constexpr double kLeastSpread    = 0.3;     ///< The middle spread an arc's distance is divided by is not taken smaller.
constexpr double kNoFit          = 8.0;     ///< Left over per degree of freedom at which a station takes no part.
constexpr int    kScreenRounds = 6, kSpreadRounds = 6;
constexpr double kMiddleToSigma  = 1.4826;
constexpr double kRidge          = 1e-9;
constexpr double kSeen           = 1e-6;    ///< Below this share of the largest an arc's residual is its station's unknowns' alone.
constexpr double kOpenedM        = 0.2;     ///< A displacement's sigma while the slipped arcs are sought.

double middle(std::vector<double> v) {
    if (v.empty()) return 0.0;
    const auto mid = v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2);
    std::nth_element(v.begin(), mid, v.end());
    return v.size() % 2 != 0 ? *mid : 0.5 * (*mid + *std::max_element(v.begin(), mid));
}

/// The inverse covariance of a station's values with weights @p w, the offsets (and with @p free a displacement) taken out.
Eigen::MatrixXd precisionOf(const PatchModel& m, const PatchStation& s, const Eigen::VectorXd& w, bool free) {
    Eigen::MatrixXd P = (m.scale * s.sigma.cwiseAbs2().cwiseQuotient(w)).asDiagonal();
    P += m.growth_m * m.growth_m * s.mapping * s.mapping.transpose();
    P += m.floor_m * m.floor_m * s.design.leftCols<2>() * s.design.leftCols<2>().transpose();
    const Eigen::MatrixXd W = P.llt().solve(Eigen::MatrixXd::Identity(P.rows(), P.cols()));
    Eigen::MatrixXd U(P.rows(), s.offsets.cols() + (free ? 3 : 0));
    U.leftCols(s.offsets.cols()) = s.offsets;
    if (free) U.rightCols<3>() = s.design;
    const Eigen::MatrixXd WU = W * U;
    Eigen::MatrixXd N = U.transpose() * WU;
    N.diagonal().array() += kRidge;
    return W - WU * N.ldlt().solve(WU.transpose());
}

/// What leaving arcs out takes off a station's weighted squares: each arc by itself and each pair.
struct Gains {
    double              all{0.0};        ///< The squares with none left out.
    double              one{0.0}, two{0.0};   ///< The most one and two arcs take off.
    int                 of_one{-1};
    std::pair<int, int> of_two{-1, -1};

    /// The cost with none, one or two left out at their price, and how many that is.
    std::pair<double, int> best() const {
        const double c[3] = {all, all - one + 2.0 * kPatchSlipPrice, all - two + 4.0 * kPatchSlipPrice};
        const int k = static_cast<int>(std::min_element(c, c + 3) - c);
        return {c[k], k};
    }
};

Gains gainsOf(const Eigen::MatrixXd& M, const Eigen::VectorXd& v) {
    Gains g;
    const Eigen::VectorXd w = M * v;
    g.all = v.dot(w);
    const double least = kSeen * std::max(M.diagonal().maxCoeff(), 1e-30);
    const int n = static_cast<int>(v.size());
    for (int i = 0; i < n; ++i) {
        if (!(M(i, i) > least)) continue;
        if (const double q = w(i) * w(i) / M(i, i); q > g.one) { g.one = q; g.of_one = i; }
        for (int j = i + 1; j < n; ++j) {
            if (!(M(j, j) > least)) continue;
            const double both = M(i, i) * M(j, j), det = both - M(i, j) * M(i, j);
            if (!(det > kSeen * both)) continue;
            const double q = (M(j, j) * w(i) * w(i) - 2.0 * M(i, j) * w(i) * w(j) + M(i, i) * w(j) * w(j)) / det;
            if (q > g.two) { g.two = q; g.of_two = {i, j}; }
        }
    }
    return g;
}

/// The values of a station less the parts and its shared growth.
Eigen::VectorXd lessOthers(const PatchModel& m, int s, const Eigen::VectorXd& others) {
    const PatchStation& st = m.station[static_cast<std::size_t>(s)];
    Eigen::VectorXd y = st.value - others(m.satellites() + s) * st.mapping;
    for (Eigen::Index k = 0; k < y.size(); ++k) y(k) -= others(st.satellite[static_cast<std::size_t>(k)]);
    return y;
}

/// The parts and shared growths beside displacements @p d (stations x 3).
Eigen::VectorXd othersBeside(const PatchModel& m, const Eigen::MatrixXd& d) {
    const Eigen::MatrixXd rows = d.transpose();
    return m.others.solve(m.others_rhs - m.coupling.transpose() * Eigen::Map<const Eigen::VectorXd>(rows.data(), rows.size()));
}

/// Every station's displacement (stations x 3) from those of its set; the others at rest.
Eigen::MatrixXd displacementsOf(const std::vector<PatchSet>& sets, const Eigen::MatrixXd& x, int stations) {
    Eigen::MatrixXd d = Eigen::MatrixXd::Zero(stations, 3);
    for (std::size_t j = 0; j < sets.size(); ++j)
        for (int s = 0; s < stations; ++s)
            if (sets[j][static_cast<std::size_t>(s)]) d.row(s) = x.row(static_cast<Eigen::Index>(j));
    return d;
}

void arrange(PatchModel& m, const PatchInput& in) {
    const int n = static_cast<int>(in.position.size());
    std::vector<std::vector<const PatchArc*>> of(static_cast<std::size_t>(n));
    int satellites = 0;
    for (const PatchArc& a : in.arcs) satellites = std::max(satellites, a.satellite + 1);
    m.constellation.assign(static_cast<std::size_t>(satellites), -1);
    std::set<int> all;
    for (const PatchArc& a : in.arcs) {
        of[static_cast<std::size_t>(a.station)].push_back(&a);
        m.constellation[static_cast<std::size_t>(a.satellite)] = a.constellation;
        all.insert(a.constellation);
    }
    m.constellations = static_cast<int>(all.size());
    m.station.resize(static_cast<std::size_t>(n));
    for (int s = 0; s < n; ++s) {
        std::map<int, int> count, column;
        for (const PatchArc* a : of[static_cast<std::size_t>(s)]) ++count[a->constellation];
        std::vector<const PatchArc*> arcs;   // a constellation with one arc says nothing beside its offset
        for (const PatchArc* a : of[static_cast<std::size_t>(s)])
            if (count[a->constellation] >= 2) arcs.push_back(a);
        for (const PatchArc* a : arcs) column.try_emplace(a->constellation, static_cast<int>(column.size()));
        PatchStation& st = m.station[static_cast<std::size_t>(s)];
        const Eigen::Index k = static_cast<Eigen::Index>(arcs.size());
        st.value.resize(k); st.sigma.resize(k); st.mapping.resize(k); st.design.resize(k, 3);
        st.offsets.setZero(k, static_cast<Eigen::Index>(column.size()));
        st.weight.setOnes(k);
        for (Eigen::Index i = 0; i < k; ++i) {
            const PatchArc& a = *arcs[static_cast<std::size_t>(i)];
            st.satellite.push_back(a.satellite);
            st.value(i) = a.value_m; st.sigma(i) = a.sigma_m; st.mapping(i) = a.mapping; st.design.row(i) = a.design.transpose();
            st.offsets(i, column.at(a.constellation)) = 1.0;
        }
        st.dof = static_cast<int>(k) - static_cast<int>(column.size()) - 3;
        st.counts = st.dof >= 1;
    }
}

}  // namespace

PatchModel patchModel(const PatchInput& in) {
    PatchModel m;
    arrange(m, in);
    const int n = m.stations();
    const double grown = std::sqrt(std::max(0.0, in.length_s) / kHourS);
    m.growth_m = kGrowthM * grown;
    m.floor_m = kFloorM * grown;
    m.scale = kScale;
    m.part_spread_m = kSpreadM;
    m.part_weight = Eigen::VectorXd::Ones(m.satellites());
    m.distance_m.resize(n, n);
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j)
            m.distance_m(i, j) = (in.position[static_cast<std::size_t>(i)] - in.position[static_cast<std::size_t>(j)]).norm();
    m.nearest.assign(static_cast<std::size_t>(n), std::vector<int>(static_cast<std::size_t>(n)));
    for (int i = 0; i < n; ++i) {
        std::vector<int>& o = m.nearest[static_cast<std::size_t>(i)];
        std::iota(o.begin(), o.end(), 0);
        std::stable_sort(o.begin(), o.end(), [&](int p, int q) { return m.distance_m(i, p) < m.distance_m(i, q); });
    }
    Eigen::MatrixXd K = (kSharedGrowthM * grown) * (kSharedGrowthM * grown) * (-m.distance_m / kSharedOverM).array().exp().matrix();
    K.diagonal().array() += 1e-8;
    m.shared_growth_information = K.llt().solve(Eigen::MatrixXd::Identity(n, n));
    return m;
}

void patchAverage(PatchModel& m) {
    const int n = m.stations(), q = m.satellites();
    Eigen::MatrixXd H = Eigen::MatrixXd::Zero(q + n, q + n);
    H.diagonal().head(q) = m.part_weight / (m.part_spread_m * m.part_spread_m);
    H.bottomRightCorner(n, n) = m.shared_growth_information;
    m.coupling.setZero(3 * n, q + n);
    m.others_rhs.setZero(q + n);
    m.a.setZero(n, 3);
    m.B.setZero(3 * n, 3 * n);
    for (int s = 0; s < n; ++s) {
        PatchStation& st = m.station[static_cast<std::size_t>(s)];
        if (!st.counts) continue;
        st.precision = precisionOf(m, st, st.weight, /*free=*/false);
        const Eigen::MatrixXd& M = st.precision;
        const Eigen::VectorXd My = M * st.value, Mg = M * st.mapping;
        const Eigen::MatrixXd ME = M * st.design;
        const int k = static_cast<int>(st.satellite.size());
        for (int i = 0; i < k; ++i) {
            const int p = st.satellite[static_cast<std::size_t>(i)];
            for (int j = 0; j < k; ++j) H(p, st.satellite[static_cast<std::size_t>(j)]) += M(i, j);
            H(p, q + s) += Mg(i);
            H(q + s, p) += Mg(i);
            m.others_rhs(p) += My(i);
            m.coupling.col(p).segment<3>(3 * s) += ME.row(i).transpose();
        }
        H(q + s, q + s) += st.mapping.dot(Mg);
        m.others_rhs(q + s) += st.mapping.dot(My);
        m.coupling.col(q + s).segment<3>(3 * s) = st.design.transpose() * Mg;
        m.a.row(s) = (st.design.transpose() * My).transpose();
        m.B.block<3, 3>(3 * s, 3 * s) = st.design.transpose() * ME;
    }
    m.others.compute(H);
    m.others_inverse = m.others.solve(Eigen::MatrixXd::Identity(q + n, q + n));
    const Eigen::MatrixXd GH = m.coupling * m.others_inverse;
    m.B -= GH * m.coupling.transpose();
    const Eigen::VectorXd back = GH * m.others_rhs;
    for (int s = 0; s < n; ++s) m.a.row(s) -= back.segment<3>(3 * s).transpose();
}

PatchSolution patchSolve(const PatchModel& m, const std::vector<PatchSet>& sets, double opened_m) {
    const int n = m.stations(), g = static_cast<int>(sets.size());
    Eigen::MatrixXd S = Eigen::MatrixXd::Identity(3 * g, 3 * g) / (opened_m * opened_m);
    Eigen::VectorXd A = Eigen::VectorXd::Zero(3 * g);
    std::vector<int> of(static_cast<std::size_t>(n), -1);
    for (int j = 0; j < g; ++j)
        for (int s = 0; s < n; ++s)
            if (sets[static_cast<std::size_t>(j)][static_cast<std::size_t>(s)]) of[static_cast<std::size_t>(s)] = j;
    for (int s = 0; s < n; ++s) {
        const int i = of[static_cast<std::size_t>(s)];
        if (i < 0) continue;
        A.segment<3>(3 * i) += m.a.row(s).transpose();
        for (int t = 0; t < n; ++t)
            if (const int j = of[static_cast<std::size_t>(t)]; j >= 0) S.block<3, 3>(3 * i, 3 * j) += m.B.block<3, 3>(3 * s, 3 * t);
    }
    PatchSolution out;
    out.x.setZero(g, 3);
    if (g > 0) {
        out.covariance = S.ldlt().solve(Eigen::MatrixXd::Identity(3 * g, 3 * g));
        const Eigen::VectorXd x = out.covariance * A;
        for (int j = 0; j < g; ++j) out.x.row(j) = x.segment<3>(3 * j).transpose();
    }
    const Eigen::VectorXd others = othersBeside(m, displacementsOf(sets, out.x, n));
    out.part_m = others.head(m.satellites());
    out.growth_m = others.tail(n);
    return out;
}

void patchReweigh(PatchModel& m, const std::vector<PatchSet>& sets) {
    patchReweighBeside(m, displacementsOf(sets, patchSolve(m, sets, kOpenedM).x, m.stations()));
}

void patchReweighBeside(PatchModel& m, const Eigen::MatrixXd& displacement) {
    const Eigen::VectorXd others = othersBeside(m, displacement);
    std::vector<Eigen::VectorXd> off(m.station.size());
    std::vector<double> pool;
    for (int s = 0; s < m.stations(); ++s) {
        const PatchStation& st = m.station[static_cast<std::size_t>(s)];
        if (!st.counts) continue;
        const Eigen::VectorXd e = lessOthers(m, s, others) - st.design * displacement.row(s).transpose();
        const Eigen::MatrixXd M = precisionOf(m, st, Eigen::VectorXd::Ones(e.size()), /*free=*/false);
        off[static_cast<std::size_t>(s)] = (M * e).cwiseAbs().cwiseQuotient(M.diagonal().cwiseMax(1e-12).cwiseSqrt());
        const Eigen::VectorXd& z = off[static_cast<std::size_t>(s)];
        pool.insert(pool.end(), z.data(), z.data() + z.size());
    }
    const double spread = kMiddleToSigma * middle(pool);
    m.scale = std::clamp(m.scale * spread * spread, kScaleLeast, kScaleMost);
    for (std::size_t s = 0; s < off.size(); ++s)
        for (Eigen::Index k = 0; k < off[s].size(); ++k) {
            const double z = off[s](k) / std::max(spread, kLeastSpread);
            m.station[s].weight(k) = z < kStandsOff ? 1.0 : z < 2.0 * kStandsOff ? (kStandsOff / z) * (kStandsOff / z) : kNotAtAll;
        }
    // The parts' spread: their squares and what is not known of them, a satellite far off for less.
    const Eigen::VectorXd square = others.head(m.satellites()).cwiseAbs2() + m.others_inverse.diagonal().head(m.satellites());
    for (int round = 0; round < kSpreadRounds; ++round) {
        const double t2 = m.part_spread_m * m.part_spread_m;
        m.part_weight = (kPartDof + 1.0) * (kPartDof + square.array() / t2).inverse().matrix();
        m.part_spread_m = std::clamp(std::sqrt(m.part_weight.dot(square) / m.satellites()), kSpreadLeastM, kSpreadMostM);
    }
}

namespace {

/// One round of the screen: every station with a displacement of its own, and the arcs whose leaving out explains it best.
void screenRound(PatchModel& m, Eigen::VectorXd& others) {
    const int n = m.stations();
    patchAverage(m);
    Eigen::MatrixXd S = m.B;
    S.diagonal().array() += 1.0 / (kOpenedM * kOpenedM);
    Eigen::MatrixXd rhs = m.a.transpose();
    const Eigen::VectorXd x = S.ldlt().solve(Eigen::Map<const Eigen::VectorXd>(rhs.data(), rhs.size()));
    others = othersBeside(m, Eigen::Map<const Eigen::Matrix<double, 3, Eigen::Dynamic>>(x.data(), 3, n).transpose());

    std::vector<double> per_dof;
    std::vector<double> left(static_cast<std::size_t>(n), 0.0);
    for (int s = 0; s < n; ++s) {
        PatchStation& st = m.station[static_cast<std::size_t>(s)];
        st.weight.setOnes();
        if (st.dof < 1) continue;
        const Gains g = gainsOf(precisionOf(m, st, st.weight, /*free=*/true), lessOthers(m, s, others));
        const int out = g.best().second, dof = st.dof - out;
        if (out == 1) st.weight(g.of_one) = kOutWeight;
        if (out == 2) st.weight(g.of_two.first) = st.weight(g.of_two.second) = kOutWeight;
        left[static_cast<std::size_t>(s)] = (g.all - (out == 1 ? g.one : out == 2 ? g.two : 0.0)) / std::max(1, dof);
        st.counts = dof >= 1;
        if (st.counts) per_dof.push_back(left[static_cast<std::size_t>(s)]);
    }
    m.scale = std::clamp(m.scale * middle(per_dof) * 1.1, kScaleLeast, kScaleMost);
    if (std::any_of(per_dof.begin(), per_dof.end(), [](double v) { return v < kNoFit; }))
        for (std::size_t s = 0; s < left.size(); ++s) m.station[s].counts = m.station[s].counts && left[s] < kNoFit;
}

/// The satellites whose part stands far off the others of their constellation are free from the first solve on.
void freeFarSatellites(PatchModel& m, const Eigen::VectorXd& part) {
    Eigen::VectorXd p = part;
    std::map<int, std::vector<double>> of;
    for (Eigen::Index j = 0; j < p.size(); ++j) of[m.constellation[static_cast<std::size_t>(j)]].push_back(p(j));
    for (Eigen::Index j = 0; j < p.size(); ++j) p(j) -= middle(of.at(m.constellation[static_cast<std::size_t>(j)]));
    const Eigen::VectorXd size = p.cwiseAbs();
    const double spread = kMiddleToSigma * middle(std::vector<double>(size.data(), size.data() + size.size())) + kPartFarFloorM;
    for (Eigen::Index j = 0; j < p.size(); ++j) m.part_weight(j) = size(j) > kPartFar * spread ? kOutWeight : 1.0;
}

}  // namespace

void patchScreen(PatchModel& m) {
    Eigen::VectorXd others;
    m.part_spread_m = kPartFreeM;
    m.scale = kScale;
    for (int round = 0; round < kScreenRounds; ++round) screenRound(m, others);
    m.part_spread_m = kSpreadM;
    m.scale = kScale;
    freeFarSatellites(m, others.head(m.satellites()));
}

PatchAsked patchAsk(const PatchModel& m, const PatchSolution& s, int station) {
    const PatchStation& st = m.station[static_cast<std::size_t>(station)];
    Eigen::VectorXd others(m.satellites() + m.stations());
    others << s.part_m, s.growth_m;
    PatchAsked q;
    q.value = lessOthers(m, station, others);
    const Eigen::VectorXd one = Eigen::VectorXd::Ones(q.value.size());
    q.held = precisionOf(m, st, one, /*free=*/false);
    q.free = precisionOf(m, st, one, /*free=*/true);
    return q;
}

double patchCostAt(const PatchStation& s, const PatchAsked& q, const Eigen::Vector3d& x) {
    return gainsOf(q.held, q.value - s.design * x).best().first;
}

double patchCostFree(const PatchAsked& q) { return gainsOf(q.free, q.value).best().first; }

}  // namespace GnssProcessor
