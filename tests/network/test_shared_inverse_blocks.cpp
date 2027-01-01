/**
 * @file test_shared_inverse_blocks.cpp
 * @brief The two inverses of the shared solve over column blocks, against the whole solve.
 *
 * The carried prior's dense fold (`NetworkEstimator::addSharedPriorDense`) and the primary solve
 * (`NetworkNormalEquations::solveSharedConstrained`) take their inverse through
 * `ldltInverseColumns`.  That may not change a bit:
 *
 *  1. **Each site, split against whole.**  Equal to the byte at the orders of the record's networks (192
 *     and 342 shared columns) and of eight bands (591), at 1, 2, 4 and 10 threads; the counts say that
 *     the split was taken, so a case cannot pass by declining.
 *  2. **A call from inside a parallel region**, and one with Eigen's own threads not pinned to one,
 *     takes the whole solve and is counted so.
 *  3. **A factor that fails** throws the same exception with the split armed as without, and no inverse
 *     is counted.
 *
 * A case that compares thread counts is skipped where the machine grants one thread only.
 */

#include <gtest/gtest.h>
#include <Eigen/Dense>

#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _OPENMP
#include <omp.h>
#endif

#include "network/solve/Estimator.hpp"
#include "network/solve/NormalEquations.hpp"

namespace GnssProcessor {
namespace {

constexpr std::array<int, 3> kOrders  = {192, 342, 591};
constexpr std::array<int, 3> kThreads = {2, 4, 10};

/// Eigen's threads for the scope of a case (the network's epoch loop pins them to one).
struct EigenThreads {
    int saved;
    explicit EigenThreads(int n) : saved(Eigen::nbThreads()) { Eigen::setNbThreads(n); }
    ~EigenThreads() { Eigen::setNbThreads(saved); }
};

/// The threads a region of @p asked threads really gets here.
int threadsGranted(int asked) {
    int got = 1;
#ifdef _OPENMP
    #pragma omp parallel num_threads(asked)
    {
        #pragma omp single
        got = omp_get_num_threads();
    }
#else
    (void)asked;
#endif
    return got;
}

template <class A, class B>
bool sameBytes(const A& a, const B& b) {
    return a.rows() == b.rows() && a.cols() == b.cols() && a.size() > 0
           && std::memcmp(a.data(), b.data(), sizeof(double) * static_cast<std::size_t>(a.size())) == 0;
}

/// A full symmetric positive definite matrix whose standard deviations span @p decades decades: a few
/// common directions on a diagonal, scaled on both sides.
Eigen::MatrixXd spreadMatrix(unsigned seed, Eigen::Index n, double decades) {
    std::mt19937_64 rng(seed);
    std::normal_distribution<double> N(0.0, 1.0);
    std::uniform_real_distribution<double> U(0.0, 1.0);
    Eigen::MatrixXd A(n, 24);
    for (Eigen::Index c = 0; c < A.cols(); ++c)
        for (Eigen::Index r = 0; r < n; ++r) A(r, c) = N(rng);
    Eigen::MatrixXd S = A * A.transpose();
    Eigen::VectorXd d(n);
    for (Eigen::Index r = 0; r < n; ++r) {
        S(r, r) += 0.5 + U(rng);
        d(r) = std::pow(10.0, -decades * U(rng));
    }
    S = (d.asDiagonal() * S * d.asDiagonal()).eval();
    return (0.5 * (S + S.transpose())).eval();
}

Eigen::VectorXd someVector(unsigned seed, Eigen::Index n) {
    std::mt19937_64 rng(seed);
    std::normal_distribution<double> N(0.0, 1.0);
    Eigen::VectorXd v(n);
    for (Eigen::Index r = 0; r < n; ++r) v(r) = N(rng);
    return v;
}

/// What a solve and its covariance give at one thread count.
struct Primary {
    Eigen::VectorXd x;
    Eigen::MatrixXd cov;
    InverseColumnCounts counts;
};

Primary primarySolve(const Eigen::MatrixXd& N, const Eigen::VectorXd& u, int threads) {
    NetworkNormalEquations neq(N.rows());
    neq.setInverseThreads(threads);
    Primary p;
    p.x = neq.solveSharedConstrained(N, u, &p.cov);
    p.counts = neq.inverseCounts();
    return p;
}

/// A carried border of @p n keys: a clock, a code bias and a phase bias for each of n / 3 satellites.
struct Border {
    std::vector<NetworkEstimator::SharedPrior> keys;
    Eigen::MatrixXd cov;
};

Border borderOf(int n) {
    Border b;
    const Eigen::VectorXd value = someVector(11, n);
    for (int k = 0; k < n; ++k) {
        const int s = k / 3;
        const std::string prn = std::to_string(s % 50 + 1);
        NetworkEstimator::SharedPrior p;
        p.sat    = std::string(1, "GECJ"[s / 50]) + (prn.size() == 1 ? "0" : "") + prn;
        p.kind   = k % 3 == 0 ? SharedParamKind::Clock : k % 3 == 1 ? SharedParamKind::CodeBias : SharedParamKind::PhaseBias;
        p.signal = k % 3 == 0 ? "" : k % 3 == 1 ? "C1C" : "L1C";
        p.value  = value(k);
        b.keys.push_back(p);
    }
    b.cov = spreadMatrix(12, n, 2.0);
    return b;
}

/// An estimator with the border's columns and an open epoch.
std::unique_ptr<NetworkEstimator> estimatorFor(const Border& b, int threads) {
    auto est = std::make_unique<NetworkEstimator>();
    est->setInverseThreads(threads);
    for (const NetworkEstimator::SharedPrior& p : b.keys) {
        if (p.kind == SharedParamKind::Clock) est->registerClock(p.sat);
        else if (p.kind == SharedParamKind::CodeBias) est->registerCodeBias(p.sat, p.signal);
        else est->registerPhaseBias(p.sat, p.signal);
    }
    est->beginEpoch();
    return est;
}

/// The fold of a border and the solve behind it: both sites in one epoch.
struct Folded {
    Eigen::VectorXd lambda_diag, x;
    Eigen::MatrixXd info, cov;
    InverseColumnCounts prior, solve;
};

Folded foldAndSolve(const Border& b, int threads, bool gauge_free) {
    const std::unique_ptr<NetworkEstimator> est = estimatorFor(b, threads);
    Folded f;
    EXPECT_EQ(est->addSharedPriorDense(b.keys, b.cov, &f.lambda_diag, gauge_free), b.keys.size());
    f.info = est->normals().sharedNormals();
    // With the clock gauge taken out of the prior, one clock a constellation is pinned.
    NetworkEstimator::Datum datum;
    for (const NetworkEstimator::SharedPrior& p : b.keys)
        if (p.kind == SharedParamKind::Clock && p.sat.substr(1) == "01") datum.push_back({est->clockColumn(p.sat), 0.0});
    f.x     = est->solve(datum);
    f.cov   = est->sharedCovariance();
    f.prior = est->priorInverseCounts();
    f.solve = est->normals().inverseCounts();
    return f;
}

TEST(SharedInverseBlocks, ThePrimarySolveEqualsTheWholeSolveToTheByte) {
    const EigenThreads pin(1);
    for (const int n : kOrders) {
        const Eigen::MatrixXd N = spreadMatrix(7, n, 3.0);
        const Eigen::VectorXd u = someVector(8, n);
        const Primary whole = primarySolve(N, u, 1);
        EXPECT_EQ(whole.counts.split, 0);
        EXPECT_EQ(whole.counts.whole, 1);
        // One thread is the library's own call of before.
        const Eigen::LDLT<Eigen::MatrixXd> f(N);
        EXPECT_TRUE(sameBytes(whole.cov, Eigen::MatrixXd(f.solve(Eigen::MatrixXd::Identity(n, n))))) << n;
        for (const int threads : kThreads) {
            if (threadsGranted(threads) < 2) GTEST_SKIP() << "one thread only: nothing to compare";
            const Primary split = primarySolve(N, u, threads);
            EXPECT_EQ(split.counts.split, 1) << n << " columns, " << threads << " threads: the guard declined";
            EXPECT_EQ(split.counts.whole, 0);
            EXPECT_TRUE(sameBytes(split.cov, whole.cov)) << n << " columns, " << threads << " threads";
            EXPECT_TRUE(sameBytes(split.x, whole.x)) << n << " columns, " << threads << " threads";
        }
    }
}

TEST(SharedInverseBlocks, TheCarriedPriorsFoldEqualsTheWholeSolveToTheByte) {
    const EigenThreads pin(1);
    for (const int n : kOrders) {
        const Border b = borderOf(n);
        const bool gauge_free = n == 342;   // the downdate behind the inverse, once
        const Folded whole = foldAndSolve(b, 1, gauge_free);
        EXPECT_EQ(whole.prior.split, 0);
        EXPECT_EQ(whole.prior.whole, 1);
        EXPECT_GT(whole.info.cwiseAbs().maxCoeff(), 0.0) << "nothing was folded";
        for (const int threads : kThreads) {
            if (threadsGranted(threads) < 2) GTEST_SKIP() << "one thread only: nothing to compare";
            const std::string at = std::to_string(n) + " columns, " + std::to_string(threads) + " threads";
            const Folded split = foldAndSolve(b, threads, gauge_free);
            EXPECT_EQ(split.prior.split, 1) << at << ": the guard declined";
            EXPECT_EQ(split.prior.whole, 0) << at;
            EXPECT_EQ(split.solve.split, 1) << at << ": the guard declined";
            EXPECT_TRUE(sameBytes(split.info, whole.info)) << at;
            EXPECT_TRUE(sameBytes(split.lambda_diag, whole.lambda_diag)) << at;
            EXPECT_TRUE(sameBytes(split.x, whole.x)) << at;
            EXPECT_TRUE(sameBytes(split.cov, whole.cov)) << at;
        }
    }
}

TEST(SharedInverseBlocks, InsideAParallelRegionBothSitesTakeTheWholeSolve) {
    if (threadsGranted(2) < 2) GTEST_SKIP() << "one thread only: no region to be inside of";
    const EigenThreads pin(1);
    const Border b = borderOf(192);
    const Eigen::MatrixXd N = spreadMatrix(7, 192, 3.0);
    const Eigen::VectorXd u = someVector(8, 192);
    const Primary whole = primarySolve(N, u, 1);
    const Folded folded = foldAndSolve(b, 1, false);
    std::array<Primary, 2> p;
    std::array<Folded, 2> f;
    #pragma omp parallel for num_threads(2) schedule(static)
    for (int k = 0; k < 2; ++k) {
        p[static_cast<std::size_t>(k)] = primarySolve(N, u, 4);
        f[static_cast<std::size_t>(k)] = foldAndSolve(b, 4, false);
    }
    for (std::size_t k = 0; k < 2; ++k) {
        EXPECT_EQ(p[k].counts.split, 0);
        EXPECT_EQ(p[k].counts.whole, 1);
        EXPECT_EQ(f[k].prior.split, 0);
        EXPECT_EQ(f[k].prior.whole, 1);
        EXPECT_TRUE(sameBytes(p[k].cov, whole.cov));
        EXPECT_TRUE(sameBytes(f[k].info, folded.info));
    }
}

TEST(SharedInverseBlocks, WithTheLibrarysOwnThreadsUnpinnedTheWholeSolveIsTaken) {
    const EigenThreads two(2);
    if (Eigen::nbThreads() != 2) GTEST_SKIP() << "the library runs on one thread in this build";
    const Primary p = primarySolve(spreadMatrix(7, 192, 3.0), someVector(8, 192), 4);
    EXPECT_EQ(p.counts.split, 0);
    EXPECT_EQ(p.counts.whole, 1);
}

/// The type and the text of what @p call throws; empty when it throws nothing.
template <class Call>
std::string thrownBy(Call&& call) {
    try {
        call();
    } catch (const std::invalid_argument& e) {
        return std::string("invalid_argument: ") + e.what();
    } catch (const std::runtime_error& e) {
        return std::string("runtime_error: ") + e.what();
    }
    return {};
}

TEST(SharedInverseBlocks, AFactorThatFailsThrowsTheSameExceptionAndCountsNoInverse) {
    const EigenThreads pin(1);
    Eigen::MatrixXd N = spreadMatrix(7, 192, 1.0);
    N(50, 50) = -N(50, 50);   // indefinite
    Border b = borderOf(192);
    b.cov(3, 4) = b.cov(4, 3) = 2.0 * std::sqrt(b.cov(3, 3) * b.cov(4, 4));   // a correlation of 2
    std::array<std::string, 2> primary, prior;
    for (std::size_t k = 0; k < 2; ++k) {
        const int threads = k == 0 ? 1 : 4;
        NetworkNormalEquations neq(192);
        neq.setInverseThreads(threads);
        Eigen::MatrixXd cov;
        primary[k] = thrownBy([&] { neq.solveSharedConstrained(N, someVector(8, 192), &cov); });
        EXPECT_EQ(neq.inverseCounts().split + neq.inverseCounts().whole, 0);
        const std::unique_ptr<NetworkEstimator> est = estimatorFor(b, threads);
        prior[k] = thrownBy([&] { est->addSharedPriorDense(b.keys, b.cov); });
        EXPECT_EQ(est->priorInverseCounts().split + est->priorInverseCounts().whole, 0);
    }
    EXPECT_EQ(primary[0].rfind("invalid_argument: ", 0), 0u) << primary[0];
    EXPECT_EQ(prior[0].rfind("runtime_error: ", 0), 0u) << prior[0];
    EXPECT_EQ(primary[1], primary[0]);
    EXPECT_EQ(prior[1], prior[0]);
}

}  // namespace
}  // namespace GnssProcessor
