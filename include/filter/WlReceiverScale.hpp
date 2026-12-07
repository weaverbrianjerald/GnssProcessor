#pragma once

/**
 * @file WlReceiverScale.hpp
 * @brief The receiver's own scale of the wide-lane error
 *        (@c estimation.ambiguity_resolution.wl_rounding_receiver_scale).
 *
 * How much larger the error of a wide lane is than its stated sigma, if this receiver's code errors are as large, and last
 * as long, as the post-fit residuals of its last 20 minutes show.  One number per epoch, all constellations together.
 *
 * Each satellite pair gives one value per epoch, its wide-lane residual over the stated sigma (@ref wlScaleValue).  Over the
 * window, the root mean square of the values says how large the errors are, and the correlation rho of a pair's values at
 * two epochs in a row how long they last:
 *
 *     scale = rms sqrt((1 + rho) / (1 - rho))
 *
 * The four constants below are its only settings.  Values and functions of numbers, so it is testable without a filter.
 */

#include <algorithm>
#include <deque>
#include <limits>
#include <map>
#include <optional>
#include <string>

namespace GnssProcessor {

inline constexpr double kWlScaleWindowS  = 1200.0;   ///< The window [s]: the values younger than this.
inline constexpr double kWlScaleMaxStepS = 45.0;     ///< Two epochs further apart than this [s] give no pair of values.
inline constexpr int    kWlScaleMinPairs = 21;       ///< Pairs of values under which the scale is 1.
inline constexpr double kWlScaleMaxRho   = 0.98;     ///< The largest rho used (the smallest is 0).

/// The post-fit rows of one satellite pair on its two primary signals, between the satellite and its reference [m].
struct WlPairResiduals {
    double code_hi{ 0.0 };         ///< Code residual, higher frequency.
    double code_lo{ 0.0 };         ///< Code residual, lower frequency.
    double phase_hi{ 0.0 };        ///< Phase residual, higher frequency.
    double phase_lo{ 0.0 };        ///< Phase residual, lower frequency.
    double sigma_code_hi{ 0.0 };   ///< Stated sigma of the code row, higher frequency.
    double sigma_code_lo{ 0.0 };   ///< Stated sigma of the code row, lower frequency.
};

/**
 * @brief One pair's value at one epoch: its wide-lane residual (phase minus code) over the stated sigma of the code part.
 *
 * @param f_hi  The higher frequency [Hz].
 * @param f_lo  The lower frequency [Hz].
 * @param r     The pair's post-fit rows.
 * @return The value; none when a residual is not finite or the sigma is not positive.
 */
std::optional<double> wlScaleValue(double f_hi, double f_lo, const WlPairResiduals& r);

/// The receiver's scale at one epoch, with what it was formed from.
struct WlReceiverScale {
    double    scale{ 1.0 };   ///< As formed, so it may be under 1; 1 with fewer than @ref kWlScaleMinPairs pairs of values.
    double    rms{ 0.0 };     ///< Root mean square of the window's values.
    double    rho{ std::numeric_limits<double>::quiet_NaN() };   ///< Before the cut; NaN with too few pairs of values.
    long long values{ 0 };    ///< Values in the window.
    long long pairs{ 0 };     ///< Pairs of values in the window.

    /// What a stated sigma is multiplied by: never under 1 (a quiet receiver's wide lanes are no better than stated).
    double factor() const { return std::max(1.0, scale); }
};

/// The window of one receiver.  Nothing clears it but time: a slip, a reset, a hold or a new reference does not.
class WlScaleWindow {
public:
    /**
     * @brief Add one epoch and form the scale.
     *
     * A value counts until its age reaches @ref kWlScaleWindowS.  It forms a pair of values with the same pair's value at
     * the epoch before (the last call, whatever it held) when that is at most @ref kWlScaleMaxStepS ago; a pair of values has the
     * age of the later one.  Time that does not advance starts the window anew.
     *
     * @param t_s     The epoch [continuous GPS seconds].
     * @param values  Its values by satellite pair "sat_i|sat_ref" (possibly none).
     * @return The scale at this epoch.
     */
    WlReceiverScale step(double t_s, const std::map<std::string, double>& values);

private:
    /// One epoch's sums.
    struct Epoch {
        double    t_s{ 0.0 };
        long long values{ 0 }, pairs{ 0 };
        double    square{ 0.0 };                                   ///< Of the values.
        double    product{ 0.0 }, later_sq{ 0.0 }, earlier_sq{ 0.0 };   ///< Of the pairs of values.
    };
    std::deque<Epoch>             epochs_;   ///< The window, oldest first.
    std::map<std::string, double> last_;     ///< The values of the newest epoch.
};

/// The scales of a run.
struct WlScaleCensus {
    long long                 epochs{ 0 };     ///< Epochs with a scale.
    long long                 over_one{ 0 };   ///< Of them, those whose scale is over 1.
    std::map<long, long long> hundredths;      ///< Epochs by the scale in hundredths.

    /// Add one epoch's scale.
    void add(double scale);

    /**
     * @brief The scale at a share of the sorted epochs.
     * @param share  0 the smallest, 0.5 the median, 1 the largest.
     * @return The scale to a hundredth; NaN without an epoch.
     */
    double at(double share) const;
};

} // namespace GnssProcessor
