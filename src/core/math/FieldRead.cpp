/**
 * @file FieldRead.cpp
 * @brief A smooth field of displacements read over a stop (math/FieldRead.hpp).
 */
#include "math/FieldRead.hpp"

#include "math/PatchScan.hpp"   // patchBeyond, kPatchToleranceM

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <utility>

namespace GnssProcessor {
namespace {

constexpr std::array<double, 6> kSizesM   = {0.01, 0.02, 0.04, 0.08, 0.16, 0.32};
constexpr std::array<double, 5> kLengthsM = {5.0e4, 1.0e5, 2.0e5, 4.0e5, 8.0e5};
constexpr double kUpShare     = 0.5;      ///< The field's size up over its size across.
constexpr double kPlaceM      = 0.008;    ///< The network's own place across after an hour (one sigma), growing with the root of time.
constexpr double kPlaceUp     = 2.0;      ///< ... and up, over that.
constexpr double kHourS       = 3600.0;
constexpr double kAloneM      = 1.0;      ///< The sigma of a station alone.
constexpr int    kKept        = 6;        ///< Shapes asked again once the noise is read.
constexpr int    kRounds      = 3;        ///< Rounds of answers and noise before the last answers.
constexpr double kSigmas      = 3.09;     ///< The normal deviate of 0.001.
constexpr double kShownSigmas = 1.645;    ///< ... of 0.05: a place shown within a tolerance.
constexpr double kBesideTimes = 5.0;      ///< A station alone is a part of the field up to this many times its neighbours' displacement ...
constexpr double kBesideLeastM = 0.1;     ///< ... or this, where theirs is smaller.
constexpr double kVarianceFloor = 1e-10;  ///< Added to a variance before it is inverted (m^2; 0.01 mm).
constexpr double kSureShare   = 0.99;     ///< A station that cannot be worth this share of its price is not worked out.
constexpr double kNone        = -1e9;

/// A size and a length of the field.
struct Shape {
    double size_m{0.0}, length_m{0.0};
};

std::vector<Shape> allShapes() {
    std::vector<Shape> out;
    for (const double l : kLengthsM)
        for (const double s : kSizesM) out.push_back({s, l});
    return out;
}

/// The stations that count, with what the averaged model says of them.  Unknowns by axis: all east, all north, all up.
struct Asked {
    std::vector<int> station;     ///< Their places in the model.
    Eigen::MatrixXd  distance_m;
    Eigen::VectorXd  a;
    Eigen::MatrixXd  B;
    std::vector<Eigen::Matrix3d> spread;   ///< Each station's block of B^-1; empty where B has no inverse.
    double           place_m{0.0};   ///< One sigma across of the network's own place.

    int size() const { return static_cast<int>(station.size()); }
};

Asked askedOf(const PatchModel& m, double length_s) {
    Asked q;
    for (int s = 0; s < m.stations(); ++s)
        if (m.station[static_cast<std::size_t>(s)].counts) q.station.push_back(s);
    const int n = q.size();
    q.place_m = kPlaceM * std::sqrt(std::max(0.0, length_s) / kHourS);
    q.distance_m.resize(n, n);
    q.a.resize(3 * n);
    q.B.resize(3 * n, 3 * n);
    for (int i = 0; i < n; ++i) {
        const int s = q.station[static_cast<std::size_t>(i)];
        for (int k = 0; k < 3; ++k) q.a(k * n + i) = m.a(s, k);
        for (int j = 0; j < n; ++j) {
            const int t = q.station[static_cast<std::size_t>(j)];
            q.distance_m(i, j) = m.distance_m(s, t);
            for (int k = 0; k < 3; ++k)
                for (int l = 0; l < 3; ++l) q.B(k * n + i, l * n + j) = 0.5 * (m.B(3 * s + k, 3 * t + l) + m.B(3 * t + l, 3 * s + k));
        }
    }
    if (const Eigen::LLT<Eigen::MatrixXd> root(q.B); root.info() == Eigen::Success) {
        const Eigen::MatrixXd half = root.matrixL().solve(Eigen::MatrixXd::Identity(3 * n, 3 * n));
        q.spread.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i)
            for (int k = 0; k < 3; ++k)
                for (int l = 0; l < 3; ++l) q.spread[static_cast<std::size_t>(i)](k, l) = half.col(k * n + i).dot(half.col(l * n + i));
    }
    return q;
}

/// A field of size 1 m and one length: a root R of its covariance (R R' = K), and what the answers of every size need of it.
struct Unit {
    double          length_m{0.0};
    Eigen::MatrixXd correlation;   ///< Between the stations.
    Eigen::MatrixXd RB, RBR;       ///< R' B and R' B R.
    Eigen::VectorXd Ra;            ///< R' a.
};

Unit unitOf(const Asked& q, double length_m) {
    const int n = q.size();
    Unit u;
    u.length_m = length_m;
    u.correlation = (-q.distance_m / length_m).array().exp().matrix();
    Eigen::MatrixXd with_floor = u.correlation;
    with_floor.diagonal().array() += kVarianceFloor;   // two stations at one place
    const Eigen::MatrixXd C = with_floor.llt().matrixL();
    // R holds C for east and north and half of it for up.
    u.RB.resize(3 * n, 3 * n);
    u.RBR.resize(3 * n, 3 * n);
    u.Ra.resize(3 * n);
    const std::array<double, 3> share = {1.0, 1.0, kUpShare};
    for (int k = 0; k < 3; ++k) {
        u.RB.middleRows(k * n, n).noalias() = C.transpose().triangularView<Eigen::Upper>() * q.B.middleRows(k * n, n);
        u.RB.middleRows(k * n, n) *= share[static_cast<std::size_t>(k)];
        u.Ra.segment(k * n, n) = share[static_cast<std::size_t>(k)] * (C.transpose() * q.a.segment(k * n, n));
    }
    for (int l = 0; l < 3; ++l) {
        u.RBR.middleCols(l * n, n).noalias() = u.RB.middleCols(l * n, n) * C.triangularView<Eigen::Lower>();
        u.RBR.middleCols(l * n, n) *= share[static_cast<std::size_t>(l)];
    }
    return u;
}

/// One answer under way.  With K the covariance of what is taken in, W = B - B (K^-1 + B)^-1 B is what is left of B, g of a, and
/// the evidence is what the squares of a give less ln det(1 + B K) / 2.  The field is taken in by its root (S = 1 + R' B R = L L');
/// the network's own place and each station alone by three columns E: W E (1 + E' W E)^-1 E' W goes off W, and so on.  Of W only the
/// columns that are asked for are worked out.
class Answer {
public:
    /// @p unit null: everybody at rest.
    Answer(const Asked& q, const Unit* unit, double size_m) : q_(q), n_(q.size()), unit_(unit), size_m_(size_m), g_(q.a), taken_(0, 3 * n_) {
        if (unit != nullptr) {
            Eigen::MatrixXd S = size_m * size_m * unit->RBR;
            S.diagonal().array() += 1.0;
            root_.compute(S);
            const Eigen::VectorXd z = root_.matrixL().solve(size_m * unit->Ra);
            squares_ = z.squaredNorm();
            log_det_ = root_.matrixLLT().diagonal().array().log().sum();
            g_.noalias() -= size_m * (unit->RB.transpose() * root_.matrixU().solve(z));
        }
        place_ = Eigen::Vector3d(q.place_m, q.place_m, kPlaceUp * q.place_m);
        Eigen::MatrixXd E = Eigen::MatrixXd::Zero(3 * n_, 3), BE(3 * n_, 3);
        for (int k = 0; k < 3; ++k) {
            E.block(k * n_, k, n_, 1).setConstant(place_(k));
            BE.col(k) = place_(k) * q.B.middleCols(k * n_, n_).rowwise().sum();
        }
        take(E, leftOfField(BE, E));
    }

    /// Stations that no answer bears, each at its price, the most telling one first.
    void takeAlone(double price) {
        while (static_cast<int>(alone_.size()) < kFieldAlone) {
            double best = kNone;
            int    at = -1;
            for (int i = 0; i < n_; ++i) {
                if (std::find(alone_.begin(), alone_.end(), i) != alone_.end() || mostAlone(i) < kSureShare * price) continue;
                if (const double gain = gainAlone(i); gain > best) { best = gain; at = i; }
            }
            if (at < 0 || best < price) return;
            take(kAloneM * columnsOf(at), kAloneM * leftOfFieldAt(at));
            alone_.push_back(at);
            worth_.push_back(best);
            paid_ += price;
        }
    }

    double evidence() const { return 0.5 * squares_ - log_det_ - paid_; }
    const std::vector<int>& alone() const { return alone_; }
    /// What each station alone was worth when it was taken in (ln).
    const std::vector<double>& worth() const { return worth_; }

    /// The field's displacements (stations x 3).
    Eigen::MatrixXd field() const {
        Eigen::MatrixXd x = Eigen::MatrixXd::Zero(n_, 3);
        if (unit_ == nullptr) return x;
        for (int k = 0; k < 3; ++k) x.col(k) = varianceOf(k) * (unit_->correlation * g_.segment(k * n_, n_));
        return x;
    }

    /// All of a station's displacement: the field, the network's own place, and its own.
    Eigen::MatrixXd total() const {
        Eigen::MatrixXd x = field();
        for (int k = 0; k < 3; ++k) {
            x.col(k).array() += place_(k) * place_(k) * g_.segment(k * n_, n_).sum();
            for (const int i : alone_) x(i, k) += kAloneM * kAloneM * g_(k * n_ + i);
        }
        return x;
    }

    /// The covariance of the field's displacement at every station: K - K W K, K the field's.
    std::vector<Eigen::Matrix3d> covariance() const {
        const auto timesK = [&](const Eigen::MatrixXd& M) {
            Eigen::MatrixXd out(M.rows(), 3 * n_);
            for (int k = 0; k < 3; ++k) out.middleCols(k * n_, n_).noalias() = varianceOf(k) * (M.middleCols(k * n_, n_) * unit_->correlation);
            return out;
        };
        const Eigen::MatrixXd BK = timesK(q_.B), VK = root_.matrixL().solve(size_m_ * timesK(unit_->RB)), TK = timesK(taken_);
        std::vector<Eigen::Matrix3d> out(static_cast<std::size_t>(n_));
        for (int i = 0; i < n_; ++i)
            for (int k = 0; k < 3; ++k)
                for (int l = 0; l < 3; ++l) {
                    const int p = k * n_ + i, r = l * n_ + i;
                    const double KBK = varianceOf(k) * unit_->correlation.col(i).dot(BK.col(r).segment(k * n_, n_));
                    out[static_cast<std::size_t>(i)](k, l) = (k == l ? varianceOf(k) : 0.0) - KBK + VK.col(p).dot(VK.col(r)) + TK.col(p).dot(TK.col(r));
                }
        return out;
    }

private:
    double varianceOf(int axis) const { return size_m_ * size_m_ * (axis == 2 ? kUpShare * kUpShare : 1.0); }

    /// The three columns of the identity that are station @p i's.
    Eigen::MatrixXd columnsOf(int i) const {
        Eigen::MatrixXd E = Eigen::MatrixXd::Zero(3 * n_, 3);
        for (int k = 0; k < 3; ++k) E(k * n_ + i, k) = 1.0;
        return E;
    }

    /// What the field alone leaves of B, on the columns @p E, given @p BE = B E.
    Eigen::MatrixXd leftOfField(const Eigen::MatrixXd& BE, const Eigen::MatrixXd& E) const {
        if (unit_ == nullptr) return BE;
        const Eigen::MatrixXd RBE = size_m_ * (unit_->RB * E);
        return BE - size_m_ * (unit_->RB.transpose() * root_.solve(RBE));
    }
    Eigen::MatrixXd leftOfFieldAt(int i) const {
        Eigen::MatrixXd BE(3 * n_, 3);
        for (int k = 0; k < 3; ++k) BE.col(k) = q_.B.col(k * n_ + i);
        return leftOfField(BE, columnsOf(i));
    }

    /// Three more columns @p E of the covariance's root, given what the field alone leaves of B on them.
    void take(const Eigen::MatrixXd& E, const Eigen::MatrixXd& left_of_field) {
        const Eigen::MatrixXd WE = left_of_field - taken_.transpose() * (taken_ * E);
        const Eigen::LLT<Eigen::Matrix3d> root(Eigen::Matrix3d(Eigen::Matrix3d::Identity() + E.transpose() * WE));
        const Eigen::Vector3d z = root.matrixL().solve(Eigen::Vector3d(E.transpose() * g_));
        const Eigen::MatrixXd rows = root.matrixL().solve(Eigen::MatrixXd(WE.transpose()));
        squares_ += z.squaredNorm();
        log_det_ += root.matrixLLT().diagonal().array().log().sum();
        g_.noalias() -= rows.transpose() * z;
        taken_.conservativeResize(taken_.rows() + 3, Eigen::NoChange);
        taken_.bottomRows<3>() = rows;
    }

    Eigen::Vector3d gOf(int i) const { return {g_(i), g_(n_ + i), g_(2 * n_ + i)}; }

    /// What station @p i is worth at most with a displacement of its own.  Its block of W is not smaller than the inverse of its block
    /// of K + B^-1, so that its squares say no more than that block allows.
    double mostAlone(int i) const {
        if (q_.spread.empty()) return -kNone;
        Eigen::Matrix3d M = q_.spread[static_cast<std::size_t>(i)];
        for (int k = 0; k < 3; ++k) M(k, k) += place_(k) * place_(k) + (unit_ != nullptr ? varianceOf(k) * (1.0 + kVarianceFloor) : 0.0);
        return 0.5 * gOf(i).dot(M * gOf(i));
    }

    /// What it is worth (ln).
    double gainAlone(int i) const {
        Eigen::Matrix3d W;
        const Eigen::MatrixXd left = leftOfFieldAt(i);
        for (int k = 0; k < 3; ++k)
            for (int l = 0; l < 3; ++l) W(k, l) = left(k * n_ + i, l) - taken_.col(k * n_ + i).dot(taken_.col(l * n_ + i));
        const Eigen::LLT<Eigen::Matrix3d> root(Eigen::Matrix3d(Eigen::Matrix3d::Identity() + kAloneM * kAloneM * W));
        const Eigen::Vector3d g = gOf(i);
        return 0.5 * kAloneM * kAloneM * g.dot(root.solve(g)) - root.matrixLLT().diagonal().array().log().sum();
    }

    const Asked&     q_;
    int              n_;
    const Unit*      unit_;
    double           size_m_;
    Eigen::LLT<Eigen::MatrixXd> root_;     ///< Of S, with a field.
    Eigen::Vector3d  place_{Eigen::Vector3d::Zero()};   ///< One sigma of the network's own place.
    Eigen::VectorXd  g_;
    Eigen::MatrixXd  taken_;               ///< Rows T: beside the field, T' T has gone off W.
    std::vector<int> alone_;
    std::vector<double> worth_;
    double           squares_{0.0}, log_det_{0.0}, paid_{0.0};
};

/// One answer as it is compared: its evidence and its displacements (stations that count x 3).
struct Said {
    double          evidence{kNone};
    Eigen::MatrixXd total;
};

/// Asks "everybody at rest" (place 0) and the fields of @p shapes (from place 1).  Each answer is worked out by itself.
std::vector<Said> saidOf(const Asked& q, const std::vector<Shape>& shapes, double price, int threads) {
    std::vector<double> lengths;
    for (const Shape& s : shapes)
        if (std::find(lengths.begin(), lengths.end(), s.length_m) == lengths.end()) lengths.push_back(s.length_m);
    std::vector<Unit> units(lengths.size());
    const int n_units = static_cast<int>(units.size()), n_answers = static_cast<int>(shapes.size()) + 1;
    #pragma omp parallel for schedule(dynamic) num_threads(threads)
    for (int u = 0; u < n_units; ++u) units[static_cast<std::size_t>(u)] = unitOf(q, lengths[static_cast<std::size_t>(u)]);

    const double choice = std::log(static_cast<double>(kSizesM.size() * kLengthsM.size()));   // of a shape
    std::vector<Said> out(static_cast<std::size_t>(n_answers));
    #pragma omp parallel for schedule(dynamic) num_threads(threads)
    for (int j = 0; j < n_answers; ++j) {
        const Shape s = j > 0 ? shapes[static_cast<std::size_t>(j - 1)] : Shape{};
        const Unit* unit = nullptr;
        for (const Unit& u : units)
            if (j > 0 && u.length_m == s.length_m) unit = &u;
        Answer a(q, unit, s.size_m);
        a.takeAlone(price);
        out[static_cast<std::size_t>(j)] = {a.evidence() - (j > 0 ? choice : 0.0), a.total()};
    }
    return out;
}

/// The place of the likeliest of the answers from @p first on.
std::size_t likeliest(const std::vector<Said>& said, std::size_t first) {
    std::size_t best = first;
    for (std::size_t j = first; j < said.size(); ++j)
        if (said[j].evidence > said[best].evidence) best = j;
    return best;
}

/// The shapes worth asking again: the likeliest ones first.
std::vector<Shape> keptOf(const std::vector<Shape>& shapes, const std::vector<Said>& said) {
    std::vector<std::size_t> order(shapes.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](std::size_t i, std::size_t j) { return said[i + 1].evidence > said[j + 1].evidence; });
    std::vector<Shape> out;
    for (std::size_t k = 0; k < order.size() && k < static_cast<std::size_t>(kKept); ++k) out.push_back(shapes[order[k]]);
    return out;
}

double across(const Eigen::MatrixXd& x, int i) { return std::hypot(x(i, 0), x(i, 1)); }

/// A station that the field does not bear is a part of it all the same where two of its three nearest neighbours moved and it did
/// not go far beyond them.
bool movedBeside(const Asked& q, const std::vector<int>& alone, const std::vector<FieldStationRead>& read, const Eigen::MatrixXd& field,
                 const Eigen::MatrixXd& own, int i) {
    std::vector<int> closest;
    for (int j = 0; j < q.size(); ++j)
        if (j != i && std::find(alone.begin(), alone.end(), j) == alone.end()) closest.push_back(j);
    std::stable_sort(closest.begin(), closest.end(), [&](int j, int k) { return q.distance_m(i, j) < q.distance_m(i, k); });
    closest.resize(std::min<std::size_t>(closest.size(), 3));
    double most = kBesideLeastM;
    for (const int j : closest) most = std::max(most, across(field, j));
    const auto moved = std::count_if(closest.begin(), closest.end(), [&](int j) { return read[static_cast<std::size_t>(j)].verdict == FieldStationVerdict::Moved; });
    return moved >= 2 && across(own, i) < kBesideTimes * most;
}

/// -log10 of the normal chance beyond @p z sigmas.
double tailPower(double z) {
    constexpr double kFar = 10.0, kRootTwoPi = 2.5066282746310002;   // from there on the first term of its series
    return z < kFar ? -std::log10(0.5 * std::erfc(z / std::sqrt(2.0))) : 0.5 * z * z / std::log(10.0) + std::log10(z * kRootTwoPi);
}

/// Every station's verdict in the answer @p a; a station alone cost @p price.
std::vector<FieldStationRead> stationsOf(const Asked& q, const Answer& a, double price) {
    const Eigen::MatrixXd field = a.field(), own = a.total();
    const std::vector<Eigen::Matrix3d> covariance = a.covariance();
    std::vector<FieldStationRead> out(static_cast<std::size_t>(q.size()));
    for (int i = 0; i < q.size(); ++i) {
        FieldStationRead& r = out[static_cast<std::size_t>(i)];
        r.station = q.station[static_cast<std::size_t>(i)];
        r.move = field.row(i).transpose();
        const Eigen::Matrix3d C = covariance[static_cast<std::size_t>(i)] + kVarianceFloor * Eigen::Matrix3d::Identity();
        r.sigma_across_m = std::sqrt(std::max(0.0, Eigen::SelfAdjointEigenSolver<Eigen::Matrix2d>(C.topLeftCorner<2, 2>()).eigenvalues()(1)));
        const double beyond = patchBeyond(r.move, C, kFieldToleranceM);
        r.evidence = tailPower(beyond);
        r.needed = tailPower(kSigmas);
        if (beyond >= kSigmas) r.verdict = FieldStationVerdict::Moved;
        else if (across(field, i) + kShownSigmas * r.sigma_across_m < kPatchToleranceM) r.verdict = FieldStationVerdict::AtRest;
    }
    for (const int i : a.alone()) out[static_cast<std::size_t>(i)].verdict = FieldStationVerdict::Alone;
    for (std::size_t j = 0; j < a.alone().size(); ++j) {
        const int i = a.alone()[j];
        FieldStationRead& r = out[static_cast<std::size_t>(i)];
        if (movedBeside(q, a.alone(), out, field, own, i)) r.verdict = FieldStationVerdict::MovedBeside;
        r.move = own.row(i).transpose();
        r.sigma_across_m = 0.0;
        r.evidence = a.worth()[j] / std::log(10.0);
        r.needed = price / std::log(10.0);
    }
    return out;
}

/// The values without the stations that have no others near by.
PatchInput inReachOnly(const PatchInput& in, const PatchSet& in_reach) {
    PatchInput out = in;
    out.arcs.erase(std::remove_if(out.arcs.begin(), out.arcs.end(), [&](const PatchArc& a) { return !in_reach[static_cast<std::size_t>(a.station)]; }),
                   out.arcs.end());
    return out;
}

}  // namespace

const char* fieldVerdictName(FieldVerdict v) {
    switch (v) {
        case FieldVerdict::Moved:      return "moved";
        case FieldVerdict::Nothing:    return "nothing";
        case FieldVerdict::Satellites: return "satellites";
        case FieldVerdict::NotDense:   return "not_dense";
        case FieldVerdict::NoValues:   return "no_values";
    }
    return "?";
}

const char* fieldStationVerdictName(FieldStationVerdict v) {
    switch (v) {
        case FieldStationVerdict::Moved:       return "moved";
        case FieldStationVerdict::MovedBeside: return "moved_beside";
        case FieldStationVerdict::AtRest:      return "at_rest";
        case FieldStationVerdict::Between:     return "between";
        case FieldStationVerdict::Alone:       return "alone";
    }
    return "?";
}

FieldNetwork fieldNetwork(const std::vector<Eigen::Vector3d>& position) {
    FieldNetwork out;
    out.in_reach.assign(position.size(), char{1});
    for (bool left_out = true; left_out;) {
        const PatchSet asked = out.in_reach;
        for (std::size_t i = 0; i < position.size(); ++i) {
            int others = 0;
            for (std::size_t j = 0; j < position.size(); ++j)
                others += j != i && asked[j] && (position[i] - position[j]).norm() <= kFieldReachM ? 1 : 0;
            if (others < kFieldNear) out.in_reach[i] = 0;
        }
        left_out = out.in_reach != asked;
    }
    out.count = static_cast<int>(std::count(out.in_reach.begin(), out.in_reach.end(), char{1}));
    out.dense = out.count >= kFieldStations && out.count >= kFieldDenseShare * static_cast<double>(position.size());
    return out;
}

FieldAnswer fieldAnswer(const PatchModel& m, double length_s, double size_m, double length_m, double price) {
    const Asked q = askedOf(m, length_s);
    const bool  field = size_m > 0.0;
    const Unit  unit = field ? unitOf(q, length_m) : Unit{};
    Answer a(q, field ? &unit : nullptr, size_m);
    a.takeAlone(price);
    return {a.evidence(), a.field(), a.total(), field ? a.covariance() : std::vector<Eigen::Matrix3d>{}, a.alone()};
}

FieldReading fieldRead(const PatchInput& in, double level, int threads) {
    FieldReading out;
    if (in.arcs.empty()) {
        out.verdict = FieldVerdict::NoValues;
        return out;
    }
    const FieldNetwork network = fieldNetwork(in.position);
    out.in_reach = network.count;
    out.out_of_reach = static_cast<int>(in.position.size()) - network.count;
    if (!network.dense) return out;
    PatchModel m = patchModel(inReachOnly(in, network.in_reach));
    patchScreen(m);
    out.verdict = FieldVerdict::Nothing;
    out.needed = std::log(1.0 / level);
    for (const PatchStation& s : m.station) {
        out.stations += s.counts ? 1 : 0;
        out.arcs += s.counts ? static_cast<int>(s.satellite.size()) : 0;
    }
    if (out.stations <= kFieldNear) return out;

    // The answers and the noise in turn, then the answers once more.
    const double price = std::log(out.stations / level);
    std::vector<Shape> shapes = allShapes();
    for (int round = 0; round < kRounds; ++round) {
        patchAverage(m);
        const Asked q = askedOf(m, in.length_s);
        const std::vector<Said> said = saidOf(q, shapes, price, threads);
        const Eigen::MatrixXd& x = said[likeliest(said, 0)].total;
        Eigen::MatrixXd d = Eigen::MatrixXd::Zero(m.stations(), 3);
        for (int i = 0; i < q.size(); ++i) d.row(q.station[static_cast<std::size_t>(i)]) = x.row(i);
        shapes = keptOf(shapes, said);
        patchReweighBeside(m, d);
    }
    patchAverage(m);
    const Asked q = askedOf(m, in.length_s);
    const std::vector<Said> said = saidOf(q, shapes, price, threads);
    const std::size_t best = likeliest(said, 1);
    const Shape shape = shapes[best - 1];
    out.gain = said[best].evidence - said.front().evidence;
    out.size_m = shape.size_m;
    out.length_m = shape.length_m;
    out.part_spread_m = m.part_spread_m;
    if (out.part_spread_m > kFieldPartSpreadM) { out.verdict = FieldVerdict::Satellites; return out; }
    if (out.gain < out.needed) return out;

    out.verdict = FieldVerdict::Moved;
    const Unit unit = unitOf(q, shape.length_m);
    Answer answer(q, &unit, shape.size_m);
    answer.takeAlone(price);
    out.read = stationsOf(q, answer, price);
    return out;
}

}  // namespace GnssProcessor
