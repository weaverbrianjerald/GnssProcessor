#pragma once
/**
 * @file StudentT.hpp
 * @brief Student's t distribution: two-sided tail probability, two-sided quantile, and the degrees of freedom whose
 *        ratio of two quantiles matches a given value (the robust estimate of a cross-section's tail).
 *
 * The tail is the regularized incomplete beta function, P(|T| > x) = I_{nu/(nu+x^2)}(nu/2, 1/2), evaluated by its
 * continued fraction; quantiles are found by bisection. Degrees of freedom above kStudentTNormalNu stand for the
 * normal distribution. The logarithm of the incomplete beta function is public for the tails of other distributions.
 */

namespace GnssProcessor {
namespace StudentT {

/// Degrees of freedom treated as the normal distribution.
inline constexpr double kStudentTNormalNu = 1.0e6;
/// The smallest degrees of freedom the ratio estimate returns (the Cauchy distribution).
inline constexpr double kStudentTMinNu = 1.0;

/**
 * @brief The natural logarithm of the regularized incomplete beta function I_x(a, b): finite where the function itself
 *        is under the smallest double. The upper tail of F with n1 and n2 degrees of freedom at f is
 *        I_{n2 / (n2 + n1 f)}(n2 / 2, n1 / 2).
 * @param a First parameter (> 0).
 * @param b Second parameter (> 0).
 * @param x The argument; at or under 0 the result is minus infinity, at or over 1 it is 0.
 * @return ln I_x(a, b), at most 0.
 */
double logIncompleteBeta(double a, double b, double x);

/**
 * @brief The two-sided tail probability P(|T| > x) of Student's t with @p nu degrees of freedom.
 * @param x  The value (its absolute value is used).
 * @param nu Degrees of freedom (> 0; at or above kStudentTNormalNu the normal distribution).
 * @return The probability, in [0, 1].
 */
double twoSidedTail(double x, double nu);

/**
 * @brief The logarithm of the incomplete beta function's normalizer that twoSidedTail uses at @p nu:
 *        lgamma(a + b) - lgamma(a) - lgamma(b) with a = nu / 2 and b = 1 / 2, the same expression in the same order.
 *        A caller that evaluates many tails at one @p nu computes it once and passes it to the three-argument
 *        twoSidedTail; the probabilities are the same doubles as the two-argument form's.
 * @param nu Degrees of freedom (> 0).
 * @return The log normalizer (unused at or above kStudentTNormalNu).
 */
double tailLogNorm(double nu);

/**
 * @brief twoSidedTail(@p x, @p nu) with the log normalizer given: the same double as the two-argument form when
 *        @p log_norm is tailLogNorm(@p nu).
 * @param x        The value (its absolute value is used).
 * @param nu       Degrees of freedom (> 0; at or above kStudentTNormalNu the normal distribution).
 * @param log_norm tailLogNorm(@p nu).
 * @return The probability, in [0, 1].
 */
double twoSidedTail(double x, double nu, double log_norm);

/**
 * @brief The two-sided quantile: the x >= 0 with P(|T| > x) = @p p2.
 * @param p2 The two-sided tail probability, in (0, 1).
 * @param nu Degrees of freedom.
 * @return The quantile.
 */
double twoSidedQuantile(double p2, double nu);

/**
 * @brief The critical value of a two-sided test at level @p alpha, in units of the median of |T|:
 *        twoSidedQuantile(alpha, nu) / twoSidedQuantile(0.5, nu). A cross-section standardized by its median absolute
 *        deviation (median of |v| = 1) is compared with this value directly.
 * @param alpha The two-sided level.
 * @param nu    Degrees of freedom.
 * @return The critical value over the median of |T|.
 */
double criticalOverMedian(double alpha, double nu);

/**
 * @brief The degrees of freedom whose ratio twoSidedQuantile(@p p2_fit, nu) / twoSidedQuantile(0.5, nu) equals
 *        @p ratio (the ratio falls as nu rises). A ratio at or below the normal's returns kStudentTNormalNu; one at or
 *        above the Cauchy's returns kStudentTMinNu.
 * @param ratio  The observed ratio of the cross-section's quantile at 1 - @p p2_fit to its median, both of |v|.
 * @param p2_fit The two-sided tail probability of the fitted quantile (0.05 for the 95 % point, 0.01 for 99 %).
 * @return The degrees of freedom.
 */
double nuFromQuantileRatio(double ratio, double p2_fit);

}  // namespace StudentT
}  // namespace GnssProcessor
