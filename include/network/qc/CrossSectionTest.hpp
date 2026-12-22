#pragma once
/**
 * @file CrossSectionTest.hpp
 * @brief The network's same-epoch cross-sectional outlier test: a robust standardization of one epoch's values against
 *        the other values of that epoch, and a critical value from Student's t with its degrees of freedom estimated
 *        from the same cross-section.
 *
 * Standardization: v_i = |x_i - median| / MAD over the values of x_i's elevation band at the epoch (MAD the median
 * absolute deviation, so the median of v is 1), or over every band together when the band holds fewer than the
 * band minimum. Tail: the post-fit cross-sections of the network are heavy-tailed (the normal critical value flags
 * 8 to 100 times its stated rate on the 2026 reference runs); the degrees of freedom nu are those whose quantile ratio
 * matches the cross-section's ratio of the (1 - p_fit) quantile of v to its median, and the critical value is
 * t(nu; 1 - alpha / 2) / t(nu; 0.75). The test exists from the first epoch with kCrossSectionMin values: below
 * kCrossSectionNuMin values nu is fixed at kCrossSectionColdNu (a gross-error test); from kCrossSectionNuMin it is
 * estimated on the 95 % point, and from max(kCrossSectionFitMin, 2 / p_fit) on the caller's fit point (at least
 * two values beyond it), never below
 * kCrossSectionColdNu: the tail estimate reads the upper tail, which a few bad values occupy (6 bad links in a
 * cross-section of 320 raise an unbounded critical value by half), so the floor caps what they can mask at the gross
 * test's critical value; on the 2026 reference runs it changes no flag on clean data.
 */

#include <cstddef>
#include <deque>
#include <string>
#include <vector>

namespace GnssProcessor {

/// Values a cross-section needs for any test.
inline constexpr std::size_t kCrossSectionMin = 8;
/// Values a cross-section needs to estimate its degrees of freedom (on the 95 % point).
inline constexpr std::size_t kCrossSectionNuMin = 100;
/// Values a cross-section needs to estimate its degrees of freedom on the caller's fit point p (or 2 / p, if more).
inline constexpr std::size_t kCrossSectionFitMin = 200;
/// The degrees of freedom of a small cross-section (a gross-error test: critical 36.6 MAD at alpha 1e-4), and the
/// floor of the estimated ones (the heaviest t with a finite variance).
inline constexpr double kCrossSectionColdNu = 3.0;

/// Epochs whose standardized values the tail estimate pools (this epoch and the previous ones of the same run): the
/// smallest number for which the critical value's epoch-to-epoch change stays under log(2) / nu on 95 % of epochs on
/// the 2026 reference days (the per-epoch tail probability moves by at most a factor 2), for the held-link monitor's
/// tests (src/core/network/ar/RingFixPostfit.cpp) and the step of the post-fit slip flag alike.
inline constexpr std::size_t kCrossSectionPoolEpochs = 10;

/// The recent epochs' standardized values of one test, for its tail estimate (run state; plain values).
struct CrossSectionPool {
    std::deque<std::vector<double>> epochs;   ///< Oldest first; at most the pooled number of epochs.
};

/// The tail of one cross-section: its degrees of freedom and the critical value over its MAD.
struct CrossSectionTail {
    bool        formed{false};   ///< At least kCrossSectionMin values.
    std::size_t n{0};            ///< Values in the cross-section.
    double      nu{0.0};         ///< Degrees of freedom (kCrossSectionColdNu below kCrossSectionNuMin values).
    double      crit{0.0};       ///< The critical value of v at the caller's level.
    bool        cold{false};     ///< nu was fixed, not estimated (fewer than kCrossSectionNuMin values).
};

/**
 * @brief The robust standardization of one epoch's values: v_i = |x_i - median| / MAD over x_i's band (every band
 *        together when the band holds fewer than @p band_min values).
 * @param x        The values (non-finite ones are skipped and stay NaN).
 * @param band     Each value's band, in [0, @p n_bands).
 * @param n_bands  The number of bands.
 * @param band_min Values a band needs for its own centre and scale.
 * @return v, NaN where the value is not finite, the MAD is zero, or the cross-section holds fewer than
 *         kCrossSectionMin values.
 */
std::vector<double> crossSectionStandardize(const std::vector<double>& x, const std::vector<int>& band, int n_bands,
                                            std::size_t band_min);

/**
 * @brief The tail of a standardized cross-section and its critical value at two-sided level @p alpha.
 * @param v      The standardized values (NaN skipped).
 * @param p2_fit Two-sided tail probability of the fit point, used from max(kCrossSectionFitMin, 2 / p2_fit) values.
 * @param alpha  The two-sided level of the test.
 * @return The tail (formed false below kCrossSectionMin values).
 */
CrossSectionTail crossSectionTail(const std::vector<double>& v, double p2_fit, double alpha);

/**
 * @brief The tail estimated on this epoch's standardized values pooled with the previous ones of @p pool (at most
 *        @p epochs epochs in all), so that one parameter, the degrees of freedom, rests on enough values to be steady;
 *        the test exists from the first epoch (a single epoch's estimate until the pool fills). The test itself still
 *        needs kCrossSectionMin values in this epoch.
 * @param pool   The test's pool (this epoch's values appended, the oldest dropped).
 * @param v      This epoch's standardized values (NaN skipped).
 * @param p2_fit The fit point, used from max(kCrossSectionFitMin, 2 / p2_fit) pooled values.
 * @param alpha  The two-sided level.
 * @param epochs The pooled epochs (kCrossSectionPoolEpochs).
 * @param replace_last This call is a later pass of the epoch already pooled: its values replace that epoch's.
 * @return The tail; @c n is the pooled count; formed false with fewer than kCrossSectionMin values this epoch.
 */
CrossSectionTail crossSectionTailPooled(CrossSectionPool& pool, const std::vector<double>& v, double p2_fit,
                                        double alpha, std::size_t epochs = kCrossSectionPoolEpochs,
                                        bool replace_last = false);

// ---------------------------------------------------------------------------------------------------------------
// The small cross-section: one value against the others, the scale from the pooled epochs.
//
// The median and MAD of a cross-section of fewer than kCrossSectionMin values do not hold the level: in a null
// simulation of Gaussian values at alpha 1e-3, one value tested against the median and MAD of its own epoch flags
// 3.2e-2 of the time at 3 values, 4.8e-3 at 4, 6.3e-3 at 5 and 1.5e-3 at 7, and against a MAD pooled over 10 epochs
// of deviations from each epoch's median 1.1e-2 to 8.4e-2 (the median value's own zero deviation and the changing
// spread of a deviation from a median of few values both enter the scale). A receiver sees 3 to 8 values of one
// constellation at an epoch, so its test is the externally studentized form, exact under independent Gaussian values:
//
//   d = x_id - mean(x_j, j != id) over this epoch's other values (m of them),
//   s^2 = the pooled variance of every epoch's other values about their own epoch mean (the tested id left out of
//         every epoch, so a value that stays wrong cannot widen its own scale), with nu = sum over epochs of
//         (m_e - 1) degrees of freedom,
//   T = d / (s sqrt(1 + 1 / m)) ~ t(nu), refused when |T| > twoSidedQuantile(alpha, nu).
//
// The degrees of freedom are those of the pool, used as they are: from 2 others in one epoch (nu 1, a critical value
// of 636 at alpha 1e-3) to nu 60 after 10 epochs of 7 others. The unit case CrossSectionSmall proves the false-alarm
// rate at or under the level for 3 to 8 values and for every pool fill.
//
// Known, unequal variances (relative weights w_j^2 per value, the epoch's @c w2): the weighted least-squares analogue,
// exact under independent Gaussian values with those relative variances and one common scale,
//
//   centre = sum(x_j / w_j^2) / sum(1 / w_j^2) over this epoch's others,
//   s^2 = the pooled sum of (x_j - centre_e)^2 / w_j^2 over the pool's epochs (the tested id left out), over nu,
//   T = (x_id - centre) / (s sqrt(w_id^2 + 1 / sum(1 / w_j^2))) ~ t(nu).
//
// A value whose variance is far above the others' (a state not yet converged) is then judged against its own spread
// and not refused for it (null simulation, one 0.8 m value among 2.5 cm values, alpha 1e-3: equal weights refuse it
// 2.6e-2 to 0.91 of the time, the weighted form 0.92e-3 to 1.1e-3). Correlation between the values (for instance
// through a common reference) is not in the form. An empty @c w2 is the equal-weight form, bit for bit.
//
// A full covariance (the epoch's @c cov, relative, row-major m x m in the order of @c ids) brings the correlation in:
// the generalised least-squares centre of the others and the best linear prediction of the tested value from them,
//
//   L = 1' S_oo^-1 x_o / 1' S_oo^-1 1,   g = S_ko S_oo^-1,
//   d = x_id - L - g (x_o - 1 L),   V = S_kk - g S_ok + (1 - g 1)^2 / (1' S_oo^-1 1),
//   s^2 = the pooled whitened residuals r' S_oo^-1 r of the others over the pool's epochs, over nu,
//   T = d / (s sqrt(V)) ~ t(nu),
//
// exact under Gaussian values with that covariance up to one common scale (d is independent of the others' residuals).
// With @p scale_floor the scale never falls below 1 (the stated covariance may be widened by the data, never narrowed);
// the result reports the scale before the floor and whether it bound.
// ---------------------------------------------------------------------------------------------------------------

/// Values (the tested one included) the small cross-section needs in this epoch: the tested value and two others,
/// so that the others' centre rests on two values and this epoch alone gives the scale one degree of freedom. The
/// network's own tests keep kCrossSectionMin.
inline constexpr std::size_t kCrossSectionSmallMin = 3;

/// One epoch of a small cross-section: each value with its identity (a satellite, an arc).
struct CrossSectionSmallEpoch {
    std::vector<std::string> ids;   ///< The identities, one per value.
    std::vector<double>      x;     ///< The values (non-finite ones are skipped).
    std::vector<double>      w2;    ///< Relative variances, one per value (> 0); empty: equal weights.
    std::vector<double>      cov;   ///< Full relative covariance, row-major m x m (takes precedence over w2); or empty.
};

/// The recent epochs of one small cross-section test, for its pooled scale (run state; plain values).
struct CrossSectionSmallPool {
    std::deque<CrossSectionSmallEpoch> epochs;   ///< Oldest first; at most the pooled number of epochs.
};

/// The result of one value's small cross-section test.
struct CrossSectionSmallTest {
    bool        formed{false};   ///< The tested value is present with at least min_values - 1 others and nu > 0.
    std::size_t n{0};            ///< Values in this epoch (the tested one included).
    double      nu{0.0};         ///< The pooled degrees of freedom of the scale.
    double      scale{0.0};      ///< s: the others' pooled standard deviation [the values' unit], or with w2 the factor on sqrt(w2).
    double      t{0.0};          ///< T, the studentized difference of the tested value from the others' mean.
    double      crit{0.0};       ///< twoSidedQuantile(alpha, nu).
    bool        refused{false};  ///< |T| > crit.
    double      scale_raw{0.0};  ///< The pooled scale before any floor.
    bool        floored{false};  ///< The floor at 1 bound (the scale was below 1).
};

/**
 * @brief Appends this epoch's values to the pool (the oldest epoch dropped beyond @p epochs).
 * @param pool   The test's pool.
 * @param epoch  This epoch's identities and values.
 * @param epochs The pooled epochs (kCrossSectionPoolEpochs).
 */
void crossSectionSmallPush(CrossSectionSmallPool& pool, CrossSectionSmallEpoch epoch,
                           std::size_t epochs = kCrossSectionPoolEpochs);

/**
 * @brief Tests the value of @p id in the pool's last epoch against that epoch's other values, the scale pooled over
 *        the pool's epochs without @p id (see the block above).
 * @param pool       The test's pool, this epoch pushed last.
 * @param id         The identity of the tested value.
 * @param alpha      The two-sided level.
 * @param min_values Values this epoch needs, the tested one included (kCrossSectionSmallMin; at least 3).
 * @param scale_floor The pooled scale is not allowed below 1 (for absolute variances in @c w2 or @c cov).
 * @return The test; formed false when @p id is absent, the epoch has fewer than @p min_values values or the pool
 *         gives no degree of freedom.
 */
CrossSectionSmallTest crossSectionSmallTest(const CrossSectionSmallPool& pool, const std::string& id, double alpha,
                                            std::size_t min_values = kCrossSectionSmallMin, bool scale_floor = false);

}  // namespace GnssProcessor
