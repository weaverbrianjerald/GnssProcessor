#pragma once

/**
 * @file PairStepDetector.hpp
 * @brief The user's slip test on two phases of one frequency: the step of their difference between two epochs.
 *
 * GPS L2W and L2C ride on one carrier, so range, clocks, ionosphere and wind-up are the same in both, and their difference
 * in cycles does not move while both are tracked.  A step of it means that one of the two broke.  No model, no code and no
 * ionosphere enters, so a break of one cycle, or of half a cycle, shows where the ionosphere is too rough for the wide-lane
 * and geometry-free tests.  The step does not say which of the two broke, and a break common to both does not show.
 *
 * The pairs tested are the rows of @ref GnssProcessor::kPairSteps.  For each, at every epoch:
 *
 *     difference = phase - partner                   (cycles, as observed)
 *     step       = difference now - difference at the epoch before
 *     a break when |step| >= the bound
 *
 * | case                                                  | what happens                                              |
 * |-------------------------------------------------------|-----------------------------------------------------------|
 * | no epoch before, a gap, or a phase missing in between | an opening: not tested, tested again from the next epoch  |
 * | another partner than at the epoch before              | the same                                                  |
 * | a loss-of-lock bit on a taken phase or the partner    | not tested, the next epoch is tested against this one     |
 * | after a break                                         | tested as usual: a break that comes back is found again   |
 *
 * The detector owns the test.  The response (the reset of the taken phases) is the engine's:
 * @c RealTimeEngine::testPairSteps_, src/core/realtime/RealTimeEngineSlipQc.cpp.
 */

#include "common/GnssTypes.hpp"
#include "common/PppObservation.hpp"
#include "config/GnssConfigTypes.hpp"

#include <array>
#include <cstddef>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace GnssProcessor {

/// Two phases of one frequency, and what a break of either resets.
struct PairStepRow {
    System                     system;               ///< The constellation.
    std::array<const char*, 2> taken;                ///< The phases the user must take; a break resets both.
    const char*                phase;                ///< The one of them that is tested.
    std::array<const char*, 3> partners;             ///< The other phase: the first of these observed (nullptr: no more).
    double CycleSlipConfig::*  bound_cyc;            ///< The key with the bound (cycles); at 0 the pair is not tested.
};

/// The pairs.
inline constexpr PairStepRow kPairSteps[] = {
    { System::GPS, { "L1C", "L2W" }, "L2W", { "L2S", "L2L", "L2X" }, &CycleSlipConfig::pair_step_cyc },
};

/// How many pairs there are.
inline constexpr std::size_t kPairStepCount = sizeof(kPairSteps) / sizeof(kPairSteps[0]);

/// A step of the bound or more: one of the two phases broke.
struct PairStep {
    std::string        satellite;                 ///< The satellite.
    const PairStepRow* row{ nullptr };            ///< The pair, a row of @ref kPairSteps.
    std::string        partner;                   ///< The partner's signal.
    double             step_cyc{ 0.0 };           ///< The step (cycles).
    double             bound_cyc{ 0.0 };          ///< The bound (cycles).
    double             elevation{ 0.0 };          ///< The satellite's elevation (deg).
};

/// What became of one pair's satellite-epochs.
struct PairStepCounters {
    long long tests{ 0 };                         ///< Steps tested.
    long long openings{ 0 };                      ///< No value at the epoch before to compare with.
    long long lock_bits{ 0 };                     ///< Not tested for a loss-of-lock bit.
    long long no_partner{ 0 };                    ///< The satellite has no second phase of the frequency.
    std::map<std::string, long long> flags;       ///< Steps of the bound or more, by satellite.
};

/// The test, with the values of the epoch before.
class PairStepDetector {
public:
    /**
     * @brief Whether any pair is tested.
     * @param config The slip keys.
     * @return true when a row's bound is over 0.
     */
    static bool armed(const CycleSlipConfig& config);

    /**
     * @brief Test one epoch.
     *
     * @param observations The epoch's observations, as the user takes them.
     * @param t_s          The epoch's time (s, continuous).
     * @param dt_s         The time since the receiver's epoch before (s): an epoch that did not come here breaks the row
     *                     of epochs like a gap.
     * @param gap          A data gap lies before this epoch.
     * @param config       The slip keys (the bounds, @c lli_slip_mask).
     * @return The steps of the bound or more, pair by pair, in the order of @p observations.
     */
    std::vector<PairStep> detect(const std::vector<PppObservation>& observations, double t_s, double dt_s, bool gap,
                                 const CycleSlipConfig& config);

    /// @brief The counters of the run. @return One entry per row of @ref kPairSteps.
    const std::array<PairStepCounters, kPairStepCount>& counters() const { return counters_; }

    /**
     * @brief The counters as text, for the run-end line.
     * @param config The slip keys.
     * @return One part per tested pair, "; " between them.
     */
    std::string summary(const CycleSlipConfig& config) const;

    /**
     * @brief Whether a tested pair was never tested though the data have its partner.
     * @param config The slip keys.
     * @return true for a sign of dead wiring.
     */
    bool neverTested(const CycleSlipConfig& config) const;

private:
    /// A satellite's difference at the epoch before.
    struct Difference {
        std::string partner;       ///< The partner's signal.
        double      cycles{ 0.0 }; ///< The difference (cycles).
    };
    std::array<std::map<std::string, Difference>, kPairStepCount> before_;   ///< Pair by pair, by satellite.
    double before_t_s_{ std::numeric_limits<double>::quiet_NaN() };          ///< The time of the epoch before (s).
    std::array<PairStepCounters, kPairStepCount> counters_;
};

} // namespace GnssProcessor
