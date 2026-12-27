#pragma once
/**
 * @file WanderTerm.hpp
 * @brief The satellite's wander on the wire, one number per satellite (@c network.emit_wander_term, the C record's
 *        @c wnd= token).
 *
 * ## What it measures
 *
 * The level a user reads of a satellite through its ionosphere-free phase is the clock correction less the
 * ionosphere-free combination of the phase biases of its pair:
 *
 *     level = c0 - (a1 pb1 + a2 pb2),   a1 = f1^2 / (f1^2 - f2^2),   a2 = -f2^2 / (f1^2 - f2^2)
 *
 * A user that carries its position between two network epochs holds the correction of the epoch it started from, so
 * what the level does over the span is an error of the carried phase.  On a broadcast-clock a priori the level follows
 * the broadcast clock's wander, which differs by satellite far more than by system (20 to 25 mm over 30 s on the GPS
 * IIR, 2 to 3 mm on the IIF, the IIIA and the Galileo FOC, 5 to 6 mm on the Galileo IOV; single satellites of a quiet
 * family wander like the loud ones).  The term is read from the wire's own levels:
 *
 *     step_k(t) = level_k(t) - level_k(t - 30 s) - record_step_k(t)     (the 30 s step, read across a record change)
 *     d_k(t)    = step_k(t) - median over the constellation's satellites of step(t)   (4 or more satellites)
 *     wnd_k(t)  = sqrt(mean of d_k^2 over the steps of the trailing 30 minutes)       (10 steps or more)
 *
 * The median takes out what is common to the constellation (the network's clock level, which a user's receiver clock
 * absorbs).  The token is an rms, not a robust spread: the steps are heavy-tailed, and the carry pays for the tail.
 *
 * ## Which steps are kept
 *
 * A step is formed between two emissions of the satellite 30 s apart (a longer gap forms none) and kept only when the
 * wire declares nothing between them: no datum change of the satellite's constellation and no per-satellite mark (the
 * E and R records), no change of the pair's integer flags, of its phase-bias or clock counters or of the pair's signals
 * (one string, @ref WanderSample::marks), and no change of the stamped broadcast record without a known step.  A
 * record change with a known step is read across: the step is the level's move less the record's.  Below 4 kept steps
 * in a constellation at an epoch none of them is kept (the common part cannot be taken out).
 *
 * ## Life
 *
 * The state is the run's: a warm restart starts it again, and the satellites write no token until 10 steps are kept
 * again (5 minutes).  Nothing in the solve reads it.
 */

#include <cstddef>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

/// The step the token describes (s): the network's 30 s interval.  A user scales the token's variance by its span over
/// this step.
inline constexpr double kWanderStepS = 30.0;
/// Tolerance on the step's length (s): two emissions of a satellite 30 +/- 0.5 s apart form a step.
inline constexpr double kWanderStepTolS = 0.5;
/// The trailing window of the token (s): the steps of the last 30 minutes.
inline constexpr double kWanderWindowS = 1800.0;
/// The fewest kept steps in the window for a token.
inline constexpr std::size_t kWanderMinSteps = 10;
/// The fewest kept steps of a constellation at an epoch for its median to be taken out.
inline constexpr std::size_t kWanderMinMedianSats = 4;

/// One satellite at one emission, as the wire gives it.
struct WanderSample {
    std::string sat;                ///< RINEX satellite id ("G05").
    double      level_m{ 0.0 };     ///< c0 less the ionosphere-free combination of the pair's phase biases (m).
    double      record_step_m{ 0.0 };   ///< The known step of this emission's clock (NetworkSatSolution::record_step_m, m); 0 when none or unknown.
    int         record{ -1 };       ///< The stamped broadcast record (IODE); -1 when the clock is not stamped.
    /// The pair's signals, integer flags and phase-bias counters and the clock counter, as one string: any change
    /// between two emissions keeps their step out.
    std::string marks;
    bool        declared{ false };  ///< The wire declares a datum change or a mark of this satellite at this emission.
};

/// What happened to the steps over the run (the run-end report).
struct WanderCounters {
    long long epochs{ 0 };            ///< Emissions fed.
    long long samples{ 0 };           ///< Satellite samples fed.
    long long kept{ 0 };              ///< Steps kept (the median taken out).
    long long first{ 0 };             ///< Samples without an earlier emission (a first sighting or a restart).
    long long gap{ 0 };               ///< Samples whose earlier emission is not 30 s back.
    long long declared{ 0 };          ///< Steps under a declared datum change or mark.
    long long marks{ 0 };             ///< Steps across a change of flags, counters or signals.
    long long record_unknown{ 0 };    ///< Steps across a record change without a known step.
    long long few_sats{ 0 };          ///< Steps of a constellation with fewer than 4 at the epoch.
    long long rebased{ 0 };           ///< Kept steps read across a record change.
    long long tokens{ 0 };            ///< Tokens given (satellite-emissions).
    double    max_token_m{ 0.0 };     ///< The largest token given (m).
    std::map<std::string, double> last_token_m;   ///< Each satellite's last token (m), for the report.
};

/**
 * @brief The wander term of every satellite (see the file comment).
 */
class WanderTerm {
public:
    /**
     * @brief Feed one emission and give each sample's satellite its token.
     *
     * @param t_s      The emission's epoch (continuous GPS seconds).
     * @param samples  One sample per satellite with a clock and both signals of its pair.
     * @return Satellite -> token (m), for the samples' satellites that have one (10 or more kept steps in the window).
     */
    std::map<std::string, double> update(double t_s, const std::vector<WanderSample>& samples);

    /// @brief The tallies over the run.
    /// @return The counters.
    const WanderCounters& counters() const { return counters_; }

private:
    /// A satellite's last emission.
    struct Last {
        double      t_s{ 0.0 };
        double      level_m{ 0.0 };
        int         record{ -1 };
        std::string marks;
    };
    std::map<std::string, Last> last_;                                       ///< Satellite -> its last emission.
    std::map<std::string, std::deque<std::pair<double, double>>> steps_;     ///< Satellite -> (t, d) in the window.
    WanderCounters counters_;
};

/// The two signals of a satellite's level (@ref wanderPair).
struct WanderPairSignals {
    std::string s1;   ///< The first band's phase signal ("L1C").
    std::string s2;   ///< The second band's phase signal ("L2W", "L5Q").
};

/**
 * @brief The pair of a satellite's level among the phase-bias signals the wire carries for it: for each band the first
 *        signal held of a fixed list, GPS L1C with L2W, Galileo L1C or L1X with L5Q or L5X (the pairs of the network's
 *        integer fixing).  Other constellations have none.
 * @param constellation The RINEX letter ('G', 'E').
 * @param held          The satellite's phase-bias signals on the wire.
 * @return The pair; both strings empty when a band has none of its signals.
 */
WanderPairSignals wanderPair(char constellation, const std::set<std::string>& held);

/**
 * @brief The median of @p v (the mean of the two middle values for an even count); 0 for an empty vector.
 * @param v The values (copied and partly sorted).
 * @return The median.
 */
double wanderMedian(std::vector<double> v);

}  // namespace GnssProcessor
