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
#include <vector>

namespace GnssProcessor {

/// Values a cross-section needs for any test.
inline constexpr std::size_t kCrossSectionMin = 8;
/// Values a cross-section needs to estimate its degrees of freedom (on the 95 % point).
inline constexpr std::size_t kCrossSectionNuMin = 100;
/// Values a cross-section needs to estimate its degrees of freedom on the caller's fit point.
inline constexpr std::size_t kCrossSectionFitMin = 200;
/// The degrees of freedom of a small cross-section (a gross-error test: critical 36.6 MAD at alpha 1e-4), and the
/// floor of the estimated ones (the heaviest t with a finite variance).
inline constexpr double kCrossSectionColdNu = 3.0;

/// Epochs whose standardized values the tail estimate pools (this epoch and the previous ones of the same run): the
/// smallest number for which the critical value's epoch-to-epoch change stays under log(2) / nu on 95 % of epochs on
/// the 2026 reference days (the per-epoch tail probability moves by at most a factor 2), for the held tiers and the
/// float step alike (card PSF, the second round of E1).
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
 * @param p2_fit The two-sided tail probability of the fit point used from kCrossSectionFitMin values (0.05 or 0.01).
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
 * @param p2_fit The fit point used from kCrossSectionFitMin pooled values.
 * @param alpha  The two-sided level.
 * @param epochs The pooled epochs (kCrossSectionPoolEpochs).
 * @param replace_last This call is a later pass of the epoch already pooled: its values replace that epoch's.
 * @return The tail; @c n is the pooled count; formed false with fewer than kCrossSectionMin values this epoch.
 */
CrossSectionTail crossSectionTailPooled(CrossSectionPool& pool, const std::vector<double>& v, double p2_fit,
                                        double alpha, std::size_t epochs = kCrossSectionPoolEpochs,
                                        bool replace_last = false);

}  // namespace GnssProcessor
