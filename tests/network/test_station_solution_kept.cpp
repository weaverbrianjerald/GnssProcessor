/**
 * @file test_station_solution_kept.cpp
 * @brief A station's @f$N_{rr}^{-1}N_{rs}@f$ kept from the reduction: the readers that would solve for it again give
 *        the same values, bit for bit, and what changes the station ends the keeping
 *        (@ref GnssProcessor::NetworkNormalEquations::stationLocalSolutionKept
 *        "NetworkNormalEquations::stationLocalSolutionKept").
 *
 * The reference is a system with the same stations that was never reduced: it keeps nothing, so its readers solve.
 *
 * The cases:
 *   - after a reduction, on each of its three paths, the row redundancies, the residual cofactor of a block and of the
 *     whole station, and the station's covariance equal the reference's; a station without local columns too;
 *   - a prior folded into one station ends the keeping of that station only, and its readers then see the prior;
 *   - a reduction after that prior keeps the station as it now stands;
 *   - after a reset the stations that take the old places, of other sizes, more of them and over another number of
 *     shared columns, are read as they are, before and after their own reduction, whether they were added or formed
 *     and committed; a station added behind a reduction is solved for, the others stay kept.
 *
 * Suite name @c StationSolutionKept is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "network/solve/NormalEquations.hpp"

#include <Eigen/Dense>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <random>
#include <string>
#include <vector>

using GnssProcessor::NetworkNormalEquations;

namespace {

constexpr Eigen::Index kShared = 40;   // enough for the column split of the reduction

/// Eigen on one thread for the scope of a case, as in the epoch loop: the column split declines otherwise.
struct OneEigenThread {
    int saved = Eigen::nbThreads();
    OneEigenThread() { Eigen::setNbThreads(1); }
    ~OneEigenThread() { Eigen::setNbThreads(saved); }
};

struct Observations {
    Eigen::MatrixXd A_s, A_r;
    Eigen::VectorXd w, y;
};

Eigen::MatrixXd random(std::mt19937_64& rng, Eigen::Index rows, Eigen::Index cols) {
    std::normal_distribution<double> d(0.0, 1.0);
    Eigen::MatrixXd m(rows, cols);
    for (Eigen::Index j = 0; j < cols; ++j)
        for (Eigen::Index i = 0; i < rows; ++i) m(i, j) = d(rng);
    return m;
}

/// Stations with the given numbers of local columns.
std::vector<Observations> stationsOf(const std::vector<Eigen::Index>& locals, unsigned seed,
                                     Eigen::Index n_shared = kShared) {
    std::mt19937_64 rng(seed);
    std::vector<Observations> out;
    for (const Eigen::Index n : locals) {
        Observations s;
        const Eigen::Index m = n + 9;
        s.A_s = random(rng, m, n_shared);
        s.A_r = random(rng, m, n);
        s.w = random(rng, m, 1).cwiseAbs() + Eigen::VectorXd::Constant(m, 0.5);
        s.y = random(rng, m, 1);
        out.push_back(std::move(s));
    }
    return out;
}

void add(NetworkNormalEquations& neq, const std::vector<Observations>& stations) {
    const Eigen::Index n = stations.front().A_s.cols();
    neq.addSharedInfo(0.5 * Eigen::MatrixXd::Identity(n, n), Eigen::VectorXd::Zero(n));
    for (const Observations& s : stations) neq.addStationObservations(s.A_s, s.A_r, s.w, s.y);
}

/// The same stations by the producer's way: formed into the pool, then committed one after the other.
void addCommitted(NetworkNormalEquations& neq, const std::vector<Observations>& stations) {
    const Eigen::Index n = stations.front().A_s.cols();
    neq.addSharedInfo(0.5 * Eigen::MatrixXd::Identity(n, n), Eigen::VectorXd::Zero(n));
    std::vector<NetworkNormalEquations::StationObservations> in;
    for (const Observations& s : stations) {
        NetworkNormalEquations::StationObservations o;
        o.A_s = &s.A_s;
        o.A_r = &s.A_r;
        o.w = &s.w;
        o.y = &s.y;
        in.push_back(o);
    }
    neq.formStations(in, 1);
    for (std::size_t k = 0; k < stations.size(); ++k) neq.commitStation(k);
}

/// Number of values of two matrices that differ in a bit, or -1 when their sizes differ.
long long bitsApart(const Eigen::MatrixXd& a, const Eigen::MatrixXd& b) {
    if (a.rows() != b.rows() || a.cols() != b.cols()) return -1;
    long long n = 0;
    for (Eigen::Index j = 0; j < a.cols(); ++j)
        for (Eigen::Index i = 0; i < a.rows(); ++i) {
            std::uint64_t x = 0, y = 0;
            std::memcpy(&x, &a(i, j), sizeof x);
            std::memcpy(&y, &b(i, j), sizeof y);
            n += x != y;
        }
    return n;
}

/// A covariance of the shared states small enough that a row redundancy stays inside its bounds.  The reader clamps
/// it to [0, 1], and with a covariance of size one every row would read 0 whatever the station's solution is.
Eigen::MatrixXd sharedCovariance(Eigen::Index n = kShared) {
    std::mt19937_64 rng(5);
    const Eigen::MatrixXd c = random(rng, n, n);
    return 0.002 / static_cast<double>(n) * (c * c.transpose());
}

/// Number of values strictly between 0 and 1: the redundancies that no bound has replaced.
Eigen::Index insideTheBounds(const Eigen::VectorXd& r) { return ((r.array() > 0.0) && (r.array() < 1.0)).count(); }

/// Every reader of station @p k gives the same bits in both systems.
void expectSameReadings(const NetworkNormalEquations& kept, const NetworkNormalEquations& solved, std::size_t k,
                        const Observations& s, const std::string& at) {
    const Eigen::MatrixXd cov = sharedCovariance(s.A_s.cols());
    ASSERT_FALSE(solved.stationLocalSolutionKept(k)) << at;
    const auto redundancy = [&](const NetworkNormalEquations& n) { return n.rowRedundancy(k, s.A_s, s.A_r, s.w, cov); };
    const auto whole = [&](const NetworkNormalEquations& n) {
        return n.blockResidualCofactor(k, s.A_s, s.A_r, s.w, cov);
    };
    const auto block = [&](const NetworkNormalEquations& n) {   // three rows, as one satellite's
        return n.blockResidualCofactor(k, s.A_s.middleRows(2, 3), s.A_r.middleRows(2, 3), s.w.segment(2, 3), cov);
    };
    const auto covariance = [&](const NetworkNormalEquations& n) {
        return n.reconstructStationCovariance(k, cov, false);
    };
    EXPECT_EQ(bitsApart(redundancy(kept), redundancy(solved)), 0) << at;
    EXPECT_GT(2 * insideTheBounds(redundancy(solved)), s.w.size()) << at << ": the comparison sees clamped rows";
    EXPECT_EQ(bitsApart(whole(kept), whole(solved)), 0) << at;
    EXPECT_EQ(bitsApart(block(kept), block(solved)), 0) << at;
    EXPECT_EQ(bitsApart(covariance(kept), covariance(solved)), 0) << at;
}

const std::vector<Eigen::Index> kLocals = {7, 13, 0, 21, 5};

}  // namespace

TEST(StationSolutionKept, TheReadersGiveTheSameBitsOnEveryPathOfTheReduction) {
    const OneEigenThread one;
    const std::vector<Observations> stations = stationsOf(kLocals, 1);
    NetworkNormalEquations solved(kShared);
    add(solved, stations);
    struct Path { const char* name; int columns; int threads; };
    for (const Path& p : {Path{"serial", 1, 1}, Path{"column split", 4, 1}, Path{"stations over threads", 1, 3}}) {
        NetworkNormalEquations kept(kShared);
        kept.setSchurColumnThreads(p.columns);
        add(kept, stations);
        for (std::size_t k = 0; k < stations.size(); ++k) EXPECT_FALSE(kept.stationLocalSolutionKept(k)) << p.name;
        kept.reduce(p.threads);
        if (p.columns > 1) EXPECT_EQ(kept.parallelStageCounts().schur_split, 1) << "the split was declined";
        for (std::size_t k = 0; k < stations.size(); ++k) {
            EXPECT_EQ(kept.stationLocalSolutionKept(k), kLocals[k] > 0) << p.name << ", station " << k;
            expectSameReadings(kept, solved, k, stations[k], std::string(p.name) + ", station " + std::to_string(k));
        }
        EXPECT_FALSE(kept.stationLocalSolutionKept(stations.size())) << p.name;   // no such station
    }
}

TEST(StationSolutionKept, APriorEndsTheKeepingOfItsStationOnly) {
    const OneEigenThread one;
    const std::vector<Observations> stations = stationsOf(kLocals, 2);
    NetworkNormalEquations kept(kShared), solved(kShared);
    kept.setSchurColumnThreads(4);
    add(kept, stations);
    add(solved, stations);
    kept.reduce(1);
    const std::vector<Eigen::Index> cols = {1, 4};
    const Eigen::VectorXd info = Eigen::VectorXd::Constant(2, 3.0), rhs = Eigen::VectorXd::Constant(2, 0.7);
    const auto redundancy = [&] {
        return kept.rowRedundancy(1, stations[1].A_s, stations[1].A_r, stations[1].w, sharedCovariance());
    };
    const Eigen::MatrixXd before = redundancy();
    kept.addStationPrior(1, cols, info, rhs);
    solved.addStationPrior(1, cols, info, rhs);
    EXPECT_TRUE(kept.stationLocalSolutionKept(0));
    EXPECT_FALSE(kept.stationLocalSolutionKept(1));
    EXPECT_TRUE(kept.stationLocalSolutionKept(3));
    for (std::size_t k = 0; k < stations.size(); ++k)
        expectSameReadings(kept, solved, k, stations[k], "after the prior, station " + std::to_string(k));
    EXPECT_GT(bitsApart(before, redundancy()), 0);   // the prior is seen
    kept.reduce(1);
    EXPECT_EQ(kept.parallelStageCounts().schur_split, 2) << "the split was declined";
    EXPECT_TRUE(kept.stationLocalSolutionKept(1));
    for (std::size_t k = 0; k < stations.size(); ++k)
        expectSameReadings(kept, solved, k, stations[k], "reduced again, station " + std::to_string(k));
}

TEST(StationSolutionKept, AResetAndNewStationsEndIt) {
    const OneEigenThread one;
    const std::vector<Observations> first = stationsOf(kLocals, 3);
    struct Next { std::vector<Eigen::Index> locals; Eigen::Index n_shared; bool committed; };
    for (const Next& c : {Next{{13, 7, 9}, kShared, false}, Next{{13, 7, 9}, kShared, true},
                          Next{{7, 13, 4, 21, 5, 8, 11}, 33, false}, Next{{7, 13, 4, 21, 5, 8, 11}, 47, true}}) {
        const std::vector<Observations> next = stationsOf(c.locals, 4, c.n_shared);
        const bool committed = c.committed;
        const std::string way = (committed ? "committed, " : "added, ") + std::to_string(c.n_shared) + " shared, ";
        NetworkNormalEquations kept(kShared), solved(c.n_shared);
        kept.setSchurColumnThreads(4);
        add(kept, first);
        kept.reduce(1);
        ASSERT_TRUE(kept.stationLocalSolutionKept(0));
        kept.reset(c.n_shared);
        EXPECT_FALSE(kept.stationLocalSolutionKept(0));
        committed ? addCommitted(kept, next) : add(kept, next);
        committed ? addCommitted(solved, next) : add(solved, next);
        for (std::size_t k = 0; k < next.size(); ++k) {
            EXPECT_FALSE(kept.stationLocalSolutionKept(k)) << way << k;
            expectSameReadings(kept, solved, k, next[k], way + "before the reduction, station " + std::to_string(k));
        }
        kept.reduce(1);
        EXPECT_EQ(kept.parallelStageCounts().schur_split, 2) << "the split was declined";
        for (std::size_t k = 0; k < next.size(); ++k) {
            EXPECT_TRUE(kept.stationLocalSolutionKept(k)) << way << k;
            expectSameReadings(kept, solved, k, next[k], way + "after it, station " + std::to_string(k));
        }
    }
}

// A station added behind a reduction, with no reset: the others stay kept, the new one is solved for.
TEST(StationSolutionKept, AStationAddedLaterIsSolvedFor) {
    const std::vector<Observations> stations = stationsOf(kLocals, 6), more = stationsOf({11}, 7);
    NetworkNormalEquations kept(kShared), solved(kShared);
    add(kept, stations);
    add(solved, stations);
    kept.reduce(1);
    kept.addStationObservations(more[0].A_s, more[0].A_r, more[0].w, more[0].y);
    solved.addStationObservations(more[0].A_s, more[0].A_r, more[0].w, more[0].y);
    EXPECT_TRUE(kept.stationLocalSolutionKept(0));
    EXPECT_FALSE(kept.stationLocalSolutionKept(stations.size()));
    expectSameReadings(kept, solved, 0, stations[0], "an old station");
    expectSameReadings(kept, solved, stations.size(), more[0], "the new station");
}
