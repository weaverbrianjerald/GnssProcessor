/**
 * @file test_held_station_solutions.cpp
 * @brief The held station solutions of @ref GnssProcessor::NetworkNormalEquations::holdStationSolutions
 *        "NetworkNormalEquations::holdStationSolutions": what @c reconstructStation returns while a hold
 *        stands, and which member functions drop it.
 *
 * The system: three shared columns, three stations with three local columns each and one station with
 * none, a sum-to-zero gauge over the three stations' third columns and a rank-2 DD prior block on their
 * first two columns (both folds at once, which the kernel allows).  Every comparison is bit for bit
 * against a twin: a copy of the system taken before the hold, which has never held and therefore takes
 * the arithmetic of @c reconstructStation on every call.
 *
 * The cases:
 *  - (a) with a hold, every slot's vector (and @c reconstructStationParts' @c x_r) equals the twin's;
 *  - (b) each member function that writes an input of the arithmetic drops the hold (a table: reset,
 *    addStation, addStationObservations, commitStation, addStationPrior, a reduce that recomputes, each
 *    fold when it folds), and the next call equals the twin after the same call; the calls that return
 *    at once or write no input keep the hold (a second table);
 *  - (c) a shared estimate with one bit changed gets the twin's result for that estimate, and the hold
 *    stands for the held estimate;
 *  - (d) the station with no local columns holds an empty vector.
 *
 * What this suite does not check: the network run (the round's identity arms compare its outputs).
 *
 * Suite name @c HeldStationSolutions is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "network/solve/NormalEquations.hpp"

#include <Eigen/Dense>

#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <random>
#include <string>
#include <vector>

using GnssProcessor::NetworkNormalEquations;

namespace {

constexpr Eigen::Index kShared = 3;
constexpr Eigen::Index kLocal = 3;
constexpr int kStationsWithLocals = 3;

/// True when @p a and @p b have the same size and the same bytes.
bool sameBits(const Eigen::VectorXd& a, const Eigen::VectorXd& b) {
    if (a.size() != b.size()) return false;
    if (a.size() == 0) return true;
    return std::memcmp(a.data(), b.data(), static_cast<std::size_t>(a.size()) * sizeof(double)) == 0;
}

/// One station's observations (rows by shared and local columns, diagonal weights, prefit residuals).
struct StationObs {
    Eigen::MatrixXd A_s, A_r;
    Eigen::VectorXd w, y;
};

/// A station with @p n_local local columns and @p m rows of deterministic pseudo-random values.
StationObs makeStation(std::mt19937& gen, Eigen::Index n_local, Eigen::Index m) {
    std::uniform_real_distribution<double> u(-1.0, 1.0), wu(0.5, 2.0);
    StationObs s;
    s.A_s.resize(m, kShared);
    s.A_r.resize(m, n_local);
    s.w.resize(m);
    s.y.resize(m);
    for (Eigen::Index i = 0; i < m; ++i) {
        for (Eigen::Index j = 0; j < kShared; ++j) s.A_s(i, j) = u(gen);
        for (Eigen::Index j = 0; j < n_local; ++j) s.A_r(i, j) = u(gen);
        s.w(i) = wu(gen);
        s.y(i) = u(gen);
    }
    return s;
}

/// The stations of the system (the same values on every call).
const std::vector<StationObs>& stations() {
    static const std::vector<StationObs> s = [] {
        std::mt19937 gen(20261206);
        std::vector<StationObs> out;
        for (int k = 0; k < kStationsWithLocals; ++k) out.push_back(makeStation(gen, kLocal, 9 + k));
        return out;
    }();
    return s;
}

/// A fifth station for the writers that add one.
const StationObs& extraStation() {
    static const StationObs s = [] {
        std::mt19937 gen(7);
        return makeStation(gen, kLocal, 8);
    }();
    return s;
}

/// Add the shared prior, the three stations with locals and the station with none.
void addStations(NetworkNormalEquations& neq) {
    neq.addSharedInfo(0.5 * Eigen::MatrixXd::Identity(kShared, kShared), Eigen::VectorXd::Zero(kShared));
    for (const StationObs& s : stations()) neq.addStationObservations(s.A_s, s.A_r, s.w, s.y);
    // The station with no local columns: its border contribution only (exactly symmetric).
    const StationObs& s0 = stations()[0];
    const Eigen::MatrixXd N = s0.A_s.transpose() * s0.A_s;
    neq.addStation(0.5 * (N + N.transpose()), Eigen::MatrixXd(kShared, 0), Eigen::MatrixXd(0, 0),
                   s0.A_s.transpose() * s0.y, Eigen::VectorXd(0));
}

NetworkNormalEquations::SumZeroGauge gauge() {
    NetworkNormalEquations::SumZeroGauge g;
    for (std::size_t r = 0; r < static_cast<std::size_t>(kStationsWithLocals); ++r) g.terms.emplace_back(r, 2);
    return g;
}

NetworkNormalEquations::DdPriorBlock ddBlock() {
    using Term = NetworkNormalEquations::DdPriorBlock::Term;
    NetworkNormalEquations::DdPriorBlock b;
    b.rows = {
        {Term{0, 0, +1.0}, Term{1, 0, -1.0}, Term{1, 1, +1.0}, Term{0, 1, -1.0}},
        {Term{1, 0, +1.0}, Term{2, 0, -1.0}},
    };
    b.Pz = (Eigen::MatrixXd(2, 2) << 0.04, 0.01, 0.01, 0.09).finished();
    b.zhat = (Eigen::VectorXd(2) << 1.5, -0.7).finished();
    return b;
}

/// The system as the solve leaves it: reduced, both folds applied; @p x_s its shared solution.
NetworkNormalEquations foldedSystem(Eigen::VectorXd& x_s) {
    NetworkNormalEquations neq(kShared);
    addStations(neq);
    neq.reduce();
    neq.foldReducedSumZeroGauges({gauge()});
    neq.foldReducedDdPriors({ddBlock()});
    x_s = neq.solveShared();
    return neq;
}

/// The system before its reduce (no fold), with a fixed shared estimate @p x_s.
NetworkNormalEquations unreducedSystem(Eigen::VectorXd& x_s) {
    NetworkNormalEquations neq(kShared);
    addStations(neq);
    x_s = (Eigen::VectorXd(kShared) << 0.25, -1.5, 3.0).finished();
    return neq;
}

/// The system reduced and not folded, with a fixed shared estimate @p x_s.
NetworkNormalEquations reducedUnfoldedSystem(Eigen::VectorXd& x_s) {
    NetworkNormalEquations neq = unreducedSystem(x_s);
    neq.reduce();
    return neq;
}

/// Every active slot of @p neq and @p twin below @p slots returns the same bytes for @p x_s; the slots
/// compared.  A writer case passes the station count from before its call: a slot added after the folds has
/// no entry in the fold lists until the next reduce and fold (its reconstruction would read past the end of
/// the sum-to-zero list), and the network engine never reconstructs a station before those.
std::size_t expectSlotsEqual(const NetworkNormalEquations& neq, const NetworkNormalEquations& twin,
                             const Eigen::VectorXd& x_s, const std::string& what,
                             std::size_t slots = std::numeric_limits<std::size_t>::max()) {
    EXPECT_EQ(neq.numStations(), twin.numStations()) << what;
    std::size_t compared = 0;
    for (std::size_t i = 0; i < slots && i < neq.numStations() && i < twin.numStations(); ++i) {
        EXPECT_TRUE(sameBits(neq.reconstructStation(i, x_s), twin.reconstructStation(i, x_s)))
            << what << ": slot " << i;
        ++compared;
    }
    return compared;
}

/// A system set-up, a call applied to it, and whether the call must drop the hold.
struct WriterCase {
    std::string name;
    std::function<NetworkNormalEquations(Eigen::VectorXd&)> setup;
    std::function<void(NetworkNormalEquations&)> call;
};

/// The formStations input of the extra station (pointers into static data).
std::vector<NetworkNormalEquations::StationObservations> extraForm() {
    const StationObs& s = extraStation();
    NetworkNormalEquations::StationObservations o;
    o.A_s = &s.A_s;
    o.A_r = &s.A_r;
    o.w = &s.w;
    o.y = &s.y;
    return {o};
}

/// The calls that write an input of the arithmetic.
std::vector<WriterCase> droppingCalls() {
    return {
        {"reset", foldedSystem, [](NetworkNormalEquations& n) { n.reset(kShared); }},
        {"addStation", foldedSystem,
         [](NetworkNormalEquations& n) {
             const StationObs& s = extraStation();
             const Eigen::MatrixXd N = s.A_s.transpose() * s.A_s;
             n.addStation(0.5 * (N + N.transpose()), Eigen::MatrixXd(kShared, 0), Eigen::MatrixXd(0, 0),
                          s.A_s.transpose() * s.y, Eigen::VectorXd(0));
         }},
        {"addStationObservations", foldedSystem,
         [](NetworkNormalEquations& n) {
             const StationObs& s = extraStation();
             n.addStationObservations(s.A_s, s.A_r, s.w, s.y);
         }},
        {"commitStation", foldedSystem,
         [](NetworkNormalEquations& n) {
             n.formStations(extraForm(), 1);
             n.commitStation(0);
         }},
        {"addStationPrior", foldedSystem,
         [](NetworkNormalEquations& n) {
             n.addStationPrior(1, {1}, (Eigen::VectorXd(1) << 2.0).finished(),
                               (Eigen::VectorXd(1) << 0.5).finished());
         }},
        {"addStationPrior with a zero increment", foldedSystem,
         [](NetworkNormalEquations& n) {
             n.addStationPrior(1, {1}, (Eigen::VectorXd(1) << 0.0).finished(),
                               (Eigen::VectorXd(1) << 0.5).finished());
         }},
        {"reduce that recomputes", unreducedSystem, [](NetworkNormalEquations& n) { n.reduce(); }},
        {"foldReducedSumZeroGauges that folds", reducedUnfoldedSystem,
         [](NetworkNormalEquations& n) { n.foldReducedSumZeroGauges({gauge()}); }},
        {"foldReducedDdPriors that folds", reducedUnfoldedSystem,
         [](NetworkNormalEquations& n) { n.foldReducedDdPriors({ddBlock()}); }},
    };
}

/// The calls that return at once or write no input of the arithmetic.
std::vector<WriterCase> keepingCalls() {
    return {
        {"reduce on a reduced system", foldedSystem, [](NetworkNormalEquations& n) { n.reduce(); }},
        {"solveShared", foldedSystem, [](NetworkNormalEquations& n) { (void)n.solveShared(); }},
        {"foldReducedSumZeroGauges already folded", foldedSystem,
         [](NetworkNormalEquations& n) { n.foldReducedSumZeroGauges({gauge()}); }},
        {"foldReducedDdPriors already folded", foldedSystem,
         [](NetworkNormalEquations& n) { n.foldReducedDdPriors({ddBlock()}); }},
        {"addStationPrior with no column", foldedSystem,
         [](NetworkNormalEquations& n) { n.addStationPrior(1, {}, Eigen::VectorXd(0), Eigen::VectorXd(0)); }},
        {"addSharedInfo", foldedSystem,
         [](NetworkNormalEquations& n) {
             n.addSharedInfo(0.25 * Eigen::MatrixXd::Identity(kShared, kShared), Eigen::VectorXd::Ones(kShared));
         }},
        {"formStations", foldedSystem, [](NetworkNormalEquations& n) { n.formStations(extraForm(), 1); }},
    };
}

}  // namespace

TEST(HeldStationSolutions, HeldEqualsTheArithmeticOnEverySlot) {
    Eigen::VectorXd x_s;
    NetworkNormalEquations neq = foldedSystem(x_s);
    const NetworkNormalEquations twin = neq;
    ASSERT_EQ(neq.numSumZeroGauges(), 1u);
    ASSERT_EQ(neq.numDdPriorBlocks(), 1u);
    EXPECT_FALSE(neq.stationSolutionsHeld());
    neq.holdStationSolutions(x_s);
    ASSERT_TRUE(neq.stationSolutionsHeld());
    EXPECT_FALSE(twin.stationSolutionsHeld());
    const std::size_t compared = expectSlotsEqual(neq, twin, x_s, "held");
    EXPECT_EQ(compared, static_cast<std::size_t>(kStationsWithLocals) + 1);
    for (std::size_t i = 0; i < neq.numStations(); ++i)
        EXPECT_TRUE(sameBits(neq.reconstructStationParts(i, x_s).x_r, twin.reconstructStationParts(i, x_s).x_r))
            << "parts, slot " << i;
}

TEST(HeldStationSolutions, StationWithoutLocalsHoldsAnEmptyVector) {
    Eigen::VectorXd x_s;
    NetworkNormalEquations neq = foldedSystem(x_s);
    neq.holdStationSolutions(x_s);
    const std::size_t last = neq.numStations() - 1;
    ASSERT_EQ(neq.numLocal(last), 0);
    EXPECT_EQ(neq.reconstructStation(last, x_s).size(), 0);
}

TEST(HeldStationSolutions, AnEstimateWithOneBitChangedGetsTheArithmetic) {
    Eigen::VectorXd x_s;
    NetworkNormalEquations neq = foldedSystem(x_s);
    const NetworkNormalEquations twin = neq;
    neq.holdStationSolutions(x_s);
    for (Eigen::Index j = 0; j < x_s.size(); ++j) {
        Eigen::VectorXd x2 = x_s;
        std::uint64_t bits = 0;
        std::memcpy(&bits, &x2(j), sizeof bits);
        bits ^= 1u;   // the lowest bit of the mantissa
        std::memcpy(&x2(j), &bits, sizeof bits);
        ASSERT_FALSE(sameBits(x2, x_s));
        expectSlotsEqual(neq, twin, x2, "one bit changed in entry " + std::to_string(j));
        EXPECT_TRUE(neq.stationSolutionsHeld());
    }
    expectSlotsEqual(neq, twin, x_s, "the held estimate after the changed ones");
}

TEST(HeldStationSolutions, EveryWriterOfTheInputsDropsTheHold) {
    const std::vector<WriterCase> cases = droppingCalls();
    std::size_t dropped = 0;
    for (const WriterCase& c : cases) {
        Eigen::VectorXd x_s;
        NetworkNormalEquations neq = c.setup(x_s);
        NetworkNormalEquations twin = neq;
        neq.holdStationSolutions(x_s);
        ASSERT_TRUE(neq.stationSolutionsHeld()) << c.name;
        const std::size_t slots_before = neq.numStations();   // a slot added by the call is not folded
        c.call(neq);
        c.call(twin);
        EXPECT_FALSE(neq.stationSolutionsHeld()) << c.name;
        dropped += neq.stationSolutionsHeld() ? 0 : 1;
        expectSlotsEqual(neq, twin, x_s, c.name, slots_before);
    }
    EXPECT_EQ(dropped, cases.size());
}

TEST(HeldStationSolutions, CallsThatWriteNoInputKeepTheHold) {
    const std::vector<WriterCase> cases = keepingCalls();
    std::size_t kept = 0;
    for (const WriterCase& c : cases) {
        Eigen::VectorXd x_s;
        NetworkNormalEquations neq = c.setup(x_s);
        NetworkNormalEquations twin = neq;
        neq.holdStationSolutions(x_s);
        c.call(neq);
        c.call(twin);
        EXPECT_TRUE(neq.stationSolutionsHeld()) << c.name;
        kept += neq.stationSolutionsHeld() ? 1 : 0;
        expectSlotsEqual(neq, twin, x_s, c.name);
    }
    EXPECT_EQ(kept, cases.size());
}

TEST(HeldStationSolutions, ASizeMismatchHoldsNothing) {
    Eigen::VectorXd x_s;
    NetworkNormalEquations neq = foldedSystem(x_s);
    EXPECT_THROW(neq.holdStationSolutions(Eigen::VectorXd::Zero(kShared + 1)), std::invalid_argument);
    EXPECT_FALSE(neq.stationSolutionsHeld());
}
