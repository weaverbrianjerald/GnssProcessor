#pragma once

/**
 * @file PppEpochClock.hpp
 * @brief The PPP pipeline's time rules between processed epochs: the time step and the input-rate decimation, both
 *        across a GPS week's roll.
 *
 * Application::skipDecimatedEpoch_ takes its decision from @ref GnssProcessor::pppDecimationSkips "pppDecimationSkips"
 * and Application::stepEpochClock_ its time step from @ref GnssProcessor::pppEpochStepS "pppEpochStepS".  Both
 * difference two GnssTime values by week and time of week, so the step from second 604,770 of one week to second 0 of
 * the next is 30 s, where the time-of-week difference alone is -604,770 s.  They are free functions so that the rules
 * have unit cases of their own (tests/test_ppp_week_roll.cpp) without an Application.
 */

#include "math/TimeUtils.hpp"

namespace GnssProcessor {

/**
 * @brief Seconds from @p earlier to @p later, across a GPS week's roll.
 *
 * The week difference in whole weeks plus the time-of-week difference.  Inside one week the week term is zero and the
 * result equals the time-of-week difference to the bit.  The difference of TimeUtils::continuousGpsSeconds values is
 * not used here: at the week numbers of 2026 those values carry about 2.4e-7 s of rounding, which would move the step
 * of a file whose epochs fall on fractions of a second.
 *
 * @param later   The later epoch.
 * @param earlier The earlier epoch.
 * @return The elapsed time in seconds (negative when @p later precedes @p earlier).
 */
inline double pppEpochStepS(const GnssTime& later, const GnssTime& earlier) {
    return static_cast<double>(later.week - earlier.week) * static_cast<double>(TimeUtils::SECONDS_IN_WEEK)
         + (later.tow - earlier.tow);
}

/**
 * @brief Whether the input-rate decimation (@c processing.gnss_rate_s) skips the epoch at @p now.
 *
 * An epoch is skipped while less than @p gnss_rate_s has passed since the last processed epoch; 1 ms of tolerance
 * absorbs GPS-time rounding.  The spacing is @ref pppEpochStepS, so the cadence holds across a week's roll.
 *
 * @param now            The epoch being read.
 * @param last_processed The most recently processed epoch.
 * @param gnss_rate_s    The processing interval in seconds (the caller applies the decimation only when it is > 0).
 * @return True when the epoch is skipped.
 */
inline bool pppDecimationSkips(const GnssTime& now, const GnssTime& last_processed, double gnss_rate_s) {
    return pppEpochStepS(now, last_processed) + 1e-3 < gnss_rate_s;
}

} // namespace GnssProcessor
