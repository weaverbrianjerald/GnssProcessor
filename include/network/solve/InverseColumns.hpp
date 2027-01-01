#pragma once
/**
 * @file InverseColumns.hpp
 * @brief The inverse of a symmetric matrix from its one LDLT factor, its columns solved in blocks
 *        over threads, bit for bit the whole solve; and the count of the inverses split and taken whole.
 */

#include <Eigen/Dense>

namespace GnssProcessor {

/// Run-cumulative count of one stage's inverses, by the path @ref ldltInverseColumns took.
struct InverseColumnCounts {
    long long split{0};   ///< inverses split over column blocks
    long long whole{0};   ///< inverses taken by the whole solve (the guard declined, or one thread)

    /// @brief Count one inverse.
    /// @param was_split What @ref ldltInverseColumns reported.
    void note(bool was_split) { ++(was_split ? split : whole); }
};

/**
 * @brief The inverse @c f.solve(Identity) with its columns split over blocks, one thread per block,
 *        bit for bit the whole solve.
 *
 * Each column of the triangular solves is computed independently of the others.  Its arithmetic in
 * Eigen's blocked kernel depends on the depth panels (@c kc), the row panels (@c mc) and the 4-column
 * tile it falls in; it does not depend on which block of columns holds it.  The blocks therefore have
 * a width that is a multiple of 4, every block is at least 8 wide (a one-column right-hand side takes
 * the vector path), and the split is taken only where Eigen's own heuristic gives the blocks the same
 * panels as the whole solve; otherwise, and inside a parallel region or with Eigen on more than one
 * thread, this is the whole solve.
 *
 * Three stages take their inverse here: the exact coupling update's preparation
 * (@ref GnssProcessor::couplingExactFactor "couplingExactFactor"), the dense fold of the carried
 * prior (@ref GnssProcessor::NetworkEstimator::addSharedPriorDense "NetworkEstimator::addSharedPriorDense")
 * and the primary solve (@ref GnssProcessor::NetworkNormalEquations::solveSharedConstrained
 * "NetworkNormalEquations::solveSharedConstrained").  The guard decides, never the caller.
 *
 * @param f         The factorization.
 * @param n         Its order.
 * @param n_threads Threads to split over; 1 or less takes the whole solve.
 * @param split     Receives whether the split was taken; may be null.
 * @return The inverse (n x n).
 */
Eigen::MatrixXd ldltInverseColumns(const Eigen::LDLT<Eigen::MatrixXd>& f, Eigen::Index n,
                                   int n_threads, bool* split = nullptr);

}  // namespace GnssProcessor
