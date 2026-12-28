#pragma once
/**
 * @file ClockFollow.hpp
 * @brief The held satellite clock follows the step that the network reads from its phases (@c network.clock_anchor_follow).
 *
 * The clock anchor ties each satellite clock to its value of the epoch before, with one rate for all.  Beside an a priori clock
 * product that holds the clocks' motion that rate is right.  Beside one that does not, a restless clock is held back: the
 * satellite's ambiguities take the rest of its motion, and wrong integers follow.  The tie cannot be loosened for all, because
 * the tight tie of the quiet clocks carries the integers, and a list of restless satellites is wrong a year later.
 *
 * ## The rule, for each constellation and epoch
 *
 * 1. **Read.**  Each satellite's step since the last epoch from the stations' phase differences (network/slip/SatelliteStep.hpp),
 *    after all slip tests and without the arcs they flagged, with its standard error s from the stations' scatter.
 * 2. **Center** (@ref clockFollowCenter).  What the clocks have in common cannot be read.  It is set so that quiet clocks do not
 *    move: the weighted median of the readings, each weighted by one over the size it may have.
 * 3. **Own motion** (@ref clockOwnMotion).  The mean square of the satellite's last readings less the mean of their s^2, m^2.  It
 *    counts only where the ratio of the two is beyond the F distribution at @ref kClockFollowLevel.  Otherwise the satellite is
 *    quiet and nothing changes for it: today's tie, and today's answer to a single large step (network/solve/ClockStepMove.hpp).
 * 4. **Answer** (@ref clockFollowAnswer), for a restless one:
 *    - form @c own: the value stays, the tie's noise is m^2;
 *    - form @c step: the value moves by g times the reading, g = m^2 / (m^2 + s^2), and the tie's noise is what is left, g s^2.
 * 5. **No reading** (too few stations without a flagged arc; a large step of a clock can flag most of its arcs).  A quiet clock keeps
 *    today's tie.  A restless one gets a tie of its own motion for that epoch in both forms, for today's is known to be too tight
 *    for it.  So does one whose step its stations do not share (@ref kSatelliteStepShare).  All are counted for the run's end.
 *
 * The reference clock (the pivot) is pinned.  In the form @c step its pinned value moves the same way, and what is left of its
 * motion in either form goes into all the others together (networkCarryPivotFrame, network/state/CarryDisposition.hpp).
 *
 * The two forms differ in what they claim.  The reading is made of the phases of this epoch and the one before, and the solve uses
 * those of this epoch again, so the noise that @c step claims is not independent of the data it meets.  @c own claims only the
 * freedom the clock has shown to need.
 *
 * The single moves of network/solve/ClockStepMove.hpp stay in force for every clock that this rule has not moved in the epoch.  The
 * values move by the same machinery, and the rule needs what that needs
 * (@ref GnssProcessor::clockStepMoveOffReason "clockStepMoveOffReason").  Card CFS.
 */

#include "config/NetworkConfigTypes.hpp"   // ClockFollowForm
#include "network/state/Entities.hpp"      // net::ClockFollowPast, net::SatTable

#include <string>
#include <vector>

namespace GnssProcessor {

struct NetworkEpoch;
struct NetworkRun;
struct NetworkRunEndView;

/// Earlier readings a satellite's own motion is formed from (30 minutes at 30 s).
inline constexpr std::size_t kClockFollowWindow = 60;

/// The accepted rate at which a quiet clock is taken for a restless one.  Its price is small: the motion then found is small too.
inline constexpr double kClockFollowLevel = 1.0e-3;

/// @brief What a satellite's earlier readings say of its clock.
struct ClockOwnMotion {
    double var_m2{0.0};         ///< Variance of its motion over one epoch beyond the readings' own noise (m^2); 0 for a quiet clock.
    double reading_m2{0.0};     ///< The mean of the readings' own variances (m^2).
    double tail{1.0};           ///< The probability of so large a ratio for a quiet clock.
    bool   restless{false};     ///< The ratio is beyond the F distribution at the accepted rate.
};

/**
 * @brief A satellite's own motion from its earlier readings.
 *
 * Readings that stand out (a single jump of the product) are held at three times the median-based size.
 * @param past  The earlier readings, @ref kClockFollowWindow at most.
 * @param level The accepted rate of taking a quiet clock for a restless one.
 * @return The motion; quiet without readings or without degrees of freedom.
 */
ClockOwnMotion clockOwnMotion(const std::vector<net::ClockFollowPast>& past, double level);

/// @brief One satellite's reading of the epoch with what is known of its clock.
struct ClockFollowReading {
    std::string    sat;            ///< The satellite.
    double         step_m{0.0};    ///< The step about its constellation's constant (m, in the sense of the measured range).
    double         se_m{0.0};      ///< Its standard error (m).
    double         se_free{0.0};   ///< The degrees of freedom behind that error.
    double         epochs{1.0};    ///< The epochs it runs over.
    double         since_s{0.0};   ///< The epoch it is read from (continuous-GPS s).
    int            stations{0};    ///< The stations behind it.
    ClockOwnMotion own{};          ///< The satellite's own motion, from its earlier readings.
};

/**
 * @brief What a constellation's readings have in common, set so that its quiet clocks do not move.
 * @param readings One constellation's readings.
 * @return The median of the steps weighted by 1 / sqrt(own motion + s^2) (m); 0 without readings.
 */
double clockFollowCenter(const std::vector<ClockFollowReading>& readings);

/// @brief What the rule asks for one satellite.
struct ClockFollowAnswer {
    double move_m{0.0};   ///< The step the held value moves by (m, in the sense of the range); 0 in the form own.
    double tie_m2{0.0};   ///< The noise of its tie over the span of the reading (m^2); 0: today's.
};

/**
 * @brief The answer to one reading.
 * @param reading The reading, its step about the center (@ref clockFollowCenter) taken off.
 * @param form    The form (@c network.clock_anchor_follow).
 * @return Nothing for a quiet clock; the move and the tie's noise for a restless one.
 */
ClockFollowAnswer clockFollowAnswer(const ClockFollowReading& reading, ClockFollowForm form);

/**
 * @brief The noise of a held clock's tie: today's, or the satellite's own of this epoch where it is larger.
 * @param today_m2 The rate of the anchor times the elapsed time (m^2).
 * @param sats     The satellite table (its @c clock_follow_tie_m2, written by @ref networkClockFollow).
 * @param sat      The satellite.
 * @return The noise (m^2).
 */
double clockTieNoise(double today_m2, const net::SatTable& sats, const std::string& sat);

/// @brief Whether a form changes the solve (@c read does not).
/// @param form The form.
/// @return True for own and step.
inline bool clockFollowActs(ClockFollowForm form) { return form == ClockFollowForm::Own || form == ClockFollowForm::Step; }

/**
 * @brief Apply the rule to this epoch: the satellites' own motions, the ties' noises and, in the form step, the held values.
 *
 * Called once an epoch, just before @ref GnssProcessor::networkClockStepMove "networkClockStepMove": after the slip tests, before the
 * fold decision, the coupling rows' inputs and the station rows read the carry.
 *
 * Gate: @c NetworkKnobs::clock_follow; off, it returns at once.  With @c read it writes its own history, counters and trace alone.
 * @param run The run (written: the satellites' @c clock_follow_* and @c clock_stepped_m, of an unread restless one @c clock_read_s, the constellations'
 *            @c clock_follow_pivot_m2, in the form step every reference to a moved clock, the counters, the traces).
 * @param ep  The epoch (read: its time and clock, @c events.slip.clock_follow_read).
 */
void networkClockFollow(NetworkRun& run, const NetworkEpoch& ep);

/// @brief Run-scope counters, a base of NetworkServiceCounters (network/state/RunContext.hpp).
struct ClockFollowCounters {
    long long cfs_epochs{0};          ///< Epochs with readings.
    long long cfs_read{0};            ///< Readings.
    long long cfs_restless{0};        ///< Of them, of satellites counted as restless.
    long long cfs_moved{0};           ///< Held values moved.
    long long cfs_pivot_moved{0};     ///< Of them, of a pinned reference clock.
    long long cfs_few{0};             ///< Held clocks and reference clocks without a reading in an epoch (too few stations).
    long long cfs_few_restless{0};    ///< Of them, of satellites counted as restless: a tie of their own motion, a quiet one keeps today's.
    long long cfs_split{0};           ///< Steps of a restless clock that its stations did not share: not followed.
    long long cfs_flagged_arcs{0};    ///< Arcs left out of the readings for a slip flag.
    long long cfs_edges{0};           ///< Satellites that began or ceased to count as restless.
    double    cfs_max_move_m{0.0};    ///< The largest move (m).
};

/// @brief Run-end report of the rule (one row of kNetworkRunEndReports).
/// @param v The run at its end.
/// @return 0.
int networkClockFollowRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
