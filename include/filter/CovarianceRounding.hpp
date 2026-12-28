#pragma once
/**
 * @file CovarianceRounding.hpp
 * @brief What an update's rounding does to a covariance, and the judgment of a whole matrix.
 *
 * An update of Joseph's form keeps a covariance valid (positive semidefinite) in exact arithmetic only.  In double
 * precision it leaves an error of about @ref updateRounding of the largest variance it reads, in every element that
 * variance reaches.  Held ambiguity pairs stand at 1e-9 to 1e-8 m^2 against each other.  Where several of them share a
 * variance of 1e6 m^2 (a satellite started anew that becomes the reference in the same epoch), the error is as large as
 * what they hold: the matrix can lose its validity, and the variances of the pairs' differences are wrong by tens of
 * percent before it does.
 *
 * Two users: @c PivotManager does not hand the reference to a satellite that would bring such a variance, and the
 * real-time engine judges the matrix at the end of every epoch (@c RealTimeEngine::guardCovariance_).
 *
 * Pure functions without state or log.  Card: docs/cards/filter/CVG-COVARIANCE-VALIDITY.md.
 */

#include <Eigen/Dense>

#include <limits>
#include <vector>

namespace GnssProcessor {

/// The error of an update relative to the largest variance it reads: 10 to 39 times the machine precision where eight
/// pairs share the variance, 20 in the middle.
inline constexpr double kUpdateRoundingFactor = 20.0;

/**
 * @brief The error that an update leaves in the elements a variance reaches.
 * @param variance The largest variance the update reads (m^2).
 * @return The size of the error (m^2).
 */
inline double updateRounding(double variance) {
    return kUpdateRoundingFactor * std::numeric_limits<double>::epsilon() * variance;
}

/**
 * @brief Whether a covariance is valid, but for the rounding of its own elements.
 *
 * Judged is the matrix scaled to unit variances: beside a variance of 1e6 m^2 the raw matrix would hide a loss of
 * 1e-9 m^2 in the solver's noise.  It is valid when the scaled matrix with n^2 times the machine precision on its
 * diagonal has a Cholesky factor.  A state whose variance is exactly zero is a frozen reference and is left out.
 *
 * @param P The covariance; symmetric.
 * @return False for a negative variance, an element that is not finite, or a negative eigenvalue beyond the bound.
 */
bool covarianceIsValid(const Eigen::MatrixXd& P);

/**
 * @brief The state to start anew first in a covariance that is not valid.
 *
 * A state with a negative variance, the lowest first; otherwise the one with the largest part in the eigenvector of the
 * scaled matrix's smallest eigenvalue.
 *
 * @param P The covariance; symmetric and finite.
 * @return The state's index; -1 when every variance is zero.
 */
Eigen::Index weakestState(const Eigen::MatrixXd& P);

/**
 * @brief Add the same variance to several states.
 * @param[in,out] P  The covariance.
 * @param states     Indices of the states; one with a variance of exactly zero (a frozen reference) is left alone.
 * @param variance   What is added to each (m^2).
 */
void addVariance(Eigen::MatrixXd& P, const std::vector<Eigen::Index>& states, double variance);

} // namespace GnssProcessor
