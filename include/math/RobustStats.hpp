#pragma once

/**
 * @file RobustStats.hpp
 * @brief Robust order-statistics shared by the cycle-slip detectors, the user's keep tests and the network.
 *
 * Single implementation of the median and of the median-absolute-deviation (MAD)
 * Gaussian-equivalent sigma, used by the slip detectors (MW, GF, EWL, GRAPHIC,
 * the ionosphere-variability monitor), the IF-phase median helper and
 * TurboEditResolver; by the real-time user's keep-or-reset tests (DatumHold,
 * MarkKeep, UnsettledFloat) and its ionosphere from the network's file
 * (NetworkIonoConstraint, NetworkIonoSameEpoch); and by the network's emitted
 * phase frame (PhaseFrameHold) and integer-fixing reports (ArLattice,
 * FixedCycles).  A change here moves all of them.  Each caller keeps its own
 * minimum-sample guard and sentinel value; only the arithmetic lives here.
 *
 * Both functions take a range (or any container exposing std::begin/std::end),
 * copy it into a scratch buffer, and leave the source unmodified.
 */

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <vector>

namespace GnssProcessor {
namespace RobustStats {

    /// Scale factor converting a MAD to a Gaussian-equivalent standard
    /// deviation for normally distributed data: 1 / Φ⁻¹(3/4) ≈ 1.4826.
    constexpr double kMadToSigma = 1.4826;

    /**
     * @brief Median of the values in [first, last).
     *
     * For an even count returns the mean of the two central order statistics.
     * The source range is not modified (values are copied into a scratch
     * buffer).
     *
     * A NaN among the values has no place in their order: what comes back then
     * depends on where the NaN stands (one of the values, the mean of two, or
     * NaN) and means nothing.  Keeping NaN out is the caller's part.
     *
     * @tparam InputIt Input iterator whose elements convert to @c double.
     * @param first Iterator to the first value.
     * @param last  Iterator one past the last value.
     * @return The median, or NaN if the range is empty.
     */
    template <typename InputIt>
    inline double median(InputIt first, InputIt last) {
        std::vector<double> buf(first, last);
        if (buf.empty()) return std::numeric_limits<double>::quiet_NaN();
        std::sort(buf.begin(), buf.end());
        const std::size_t n = buf.size();
        return (n % 2 == 0) ? 0.5 * (buf[n / 2 - 1] + buf[n / 2])
                            : buf[n / 2];
    }

    /// @brief Median of any container exposing std::begin / std::end.
    /// @tparam Container Container (or array) whose elements convert to @c double.
    /// @param values Values to take the median of; not modified.
    /// @return The median, or NaN if the container is empty.
    template <typename Container>
    inline double median(const Container& values) {
        using std::begin;
        using std::end;
        return median(begin(values), end(values));
    }

    /**
     * @brief Gaussian-equivalent sigma from the median absolute deviation:
     *        @c kMadToSigma · median(|xᵢ − median(x)|).
     *
     * Robust to outliers (a minority of gross errors does not move the MAD).
     * The source range is not modified.  With a NaN among the values the result
     * means nothing, as for @ref median.
     *
     * @tparam InputIt Input iterator whose elements convert to @c double.
     * @param first Iterator to the first value.
     * @param last  Iterator one past the last value.
     * @return The MAD-based sigma, or NaN if the range is empty.
     */
    template <typename InputIt>
    inline double madSigma(InputIt first, InputIt last) {
        std::vector<double> buf(first, last);
        if (buf.empty()) return std::numeric_limits<double>::quiet_NaN();
        const double med = median(buf.begin(), buf.end());
        for (double& v : buf) v = std::abs(v - med);
        return kMadToSigma * median(buf.begin(), buf.end());
    }

    /// @brief MAD-based sigma of any container exposing std::begin / std::end.
    /// @tparam Container Container (or array) whose elements convert to @c double.
    /// @param values Values to take the MAD-based sigma of; not modified.
    /// @return The MAD-based sigma in the units of @p values, or NaN if the container is empty.
    template <typename Container>
    inline double madSigma(const Container& values) {
        using std::begin;
        using std::end;
        return madSigma(begin(values), end(values));
    }

}  // namespace RobustStats
}  // namespace GnssProcessor
