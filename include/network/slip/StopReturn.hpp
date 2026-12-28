#pragma once
/**
 * @file StopReturn.hpp
 * @brief The first epoch after a stop of the whole network: the phase wind-up walked through the stop
 *        (@c network.stop_windup_walk) and, with the test of the held integers, the slip detector's memory cleared.
 *
 * The accumulated wind-up of a receiver and satellite is unwrapped against its value at the previous epoch, and a gap of
 * @c estimation.phase_windup_max_gap_s or more restarts it from the raw angle (unless the gap bridge spans it,
 * @c estimation.phase_windup_gap_bridge).  The restart loses the whole cycles, and the arc's ambiguity on every band
 * moves by as many.  When no epoch reaches the network for that long, every accumulator restarts in the same epoch, and
 * the integers held around the loops of the chain are then wrong by those cycles.  Nothing in the measurements shows it
 * at once: the same cycles on both bands leave the wide lane alone and move the geometry-free value by centimetres.
 *
 * The angle needs no measurement.  At the first epoch after such a stop, and before any station's observation model is
 * evaluated, every accumulator that was live at the last epoch is moved through the stop in steps of
 * @ref kStopWalkStepS with PppModel::walkWindUp (the orbit products, the turn law of a modelled epoch).  It then holds
 * the value it would hold had every epoch of the stop been processed, for a stop of any length: the unwrapping only counts
 * whole turns, so the step does not enter the result as long as the angle moves by less than half a turn in it.
 *
 * An arc that cannot have been tracked through the stop is not walked further: its satellite was at or below the horizon,
 * or the orbit products do not describe the time.  The lines of sight walked through the whole stop are listed in
 * @ref StopReturnState::through; the ring fix keeps the held integers of no other (network/ar/RingFixStop.hpp).  The
 * simulator's truth follows the same rule (@ref ringFixTruthWalked): its wind-up branch goes on for exactly the time the
 * accumulator was walked.
 *
 * The length of the stop is read from the accumulators themselves (the latest epoch any of them holds), so a process
 * restarted from a snapshot, whose accumulators are restored, is served as well.
 *
 * With @c network.ring_fix.network_stop_test_level above 0 the same seam clears the memory of the stations'
 * ionosphere-free phase slip detectors when the stop is longer than both @c network.ring_fix.network_stop_s and the
 * horizon of the carried ambiguities: the detector has no gap limit of its own, and its first difference would span the
 * stop.  No carried float crosses it; the held integers that do are tested together (network/ar/RingFixStopTest.hpp).
 *
 * One reader needs that difference: route D of the earthquake response (@c network.station_open_move), which reads each
 * station's own displacement from it, over the stop as over an epoch.  Nothing else can say which side of a region moved when
 * more than half of it moved as one block.  So where the test asks the stations whether they moved
 * (@c network.ring_fix.network_stop_test_stations), a copy of each detector as it was before the stop is kept for this epoch
 * (@ref StopReturnState::detectors_before), and @ref passAStopMoveStage reads the moves from the copies.  The detectors
 * themselves start anew all the same.
 *
 * Events: WINDUP @c stop_walk (one per stop) and WINDUP @c stop_arc_ended (one per line of sight not walked to the end);
 * a run-end line.  Off (default): nothing is read or written.
 */

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>

namespace GnssProcessor {

class IfPhaseSlipDetector;   // slip/IfPhaseSlipDetector.hpp
struct NetworkRun;
struct NetworkEpoch;
struct NetworkRunEndView;

/// The largest step of the walk (s).  A half of the accumulator's continuity horizon takes its place when that is shorter.
inline constexpr double kStopWalkStepS = 30.0;

/// What one step of the walk found, and how the walk of an arc ended.
enum class StopWalkStep {
    Walked,         ///< The accumulator was moved to the step's time.
    BelowHorizon,   ///< The satellite was at or below the station's horizon: the arc ended.
    NoOrbit,        ///< The orbit products do not describe the time: the walk cannot go on.
};

/// The walk of one arc.
struct StopWalkOutcome {
    StopWalkStep end{StopWalkStep::Walked};   ///< Walked: through the whole stop; else why it ended early.
    double       last_s{0.0};                 ///< The last time the accumulator holds (continuous GPS seconds).
    long long    steps{0};                    ///< Steps walked.
};

/// The seam's memory and counters (NetworkCarryState::stop_return).
struct StopReturnState {
    double    last_stop_s{-1.0};    ///< The first epoch after the last stop walked (continuous GPS seconds; -1: none yet).
    double    last_gap_s{0.0};      ///< That stop's length (s).
    /// The lines of sight (station, satellite) whose accumulator was walked through that stop.
    std::set<std::pair<int, std::string>> through;
    /// The stations' ionosphere-free phase slip detectors as they were before the stop, by station index, for route D's reading
    /// at the first epoch back (@ref passAStopMoveStage, which empties it).
    std::map<int, std::shared_ptr<IfPhaseSlipDetector>> detectors_before;
    long long stops{0};             ///< Stops walked.
    double    longest_s{0.0};       ///< The longest of them (s).
    long long arcs{0};              ///< Accumulators live at the last epoch before a stop.
    long long arcs_through{0};      ///< ...walked through the whole stop.
    long long arcs_set{0};          ///< ...ended at the horizon.
    long long arcs_no_orbit{0};     ///< ...ended for want of an orbit.
    long long steps{0};             ///< Steps walked.
    long long detectors_cleared{0}; ///< Slip detectors whose memory was cleared.
};

/**
 * @brief The walk of one arc through a stop: @p at is called at @p from_s + k @p step_s for every k of 1 and above whose
 *        time is before @p now_s, until it answers anything but Walked.
 * @param from_s The time the accumulator holds (continuous GPS seconds).
 * @param now_s  The first epoch after the stop.
 * @param step_s The step (s; above 0).
 * @param at     Moves the accumulator to a time, or says why it cannot.
 * @return How the walk ended, the last time walked (@p from_s without a step) and the steps.
 */
StopWalkOutcome stopWalkArc(double from_s, double now_s, double step_s,
                            const std::function<StopWalkStep(double)>& at);

/**
 * @brief The step of the walk: @ref kStopWalkStepS, or half the accumulator's horizon when that is shorter.
 * @param horizon_s @c estimation.phase_windup_max_gap_s (s).
 * @return The step (s).
 */
double stopWalkStepS(double horizon_s);

/**
 * @brief The seam's run-end line, without the log's prefix.
 * @param horizon_s @c estimation.phase_windup_max_gap_s (s).
 * @param s         The seam's state at the run's end.
 * @return One line: the stops, the arcs walked and ended, the detectors cleared.
 */
std::string stopReturnRunEndText(double horizon_s, const StopReturnState& s);

/**
 * @brief The first epoch after a stop of the whole network: the wind-up walk and the slip detectors' fresh start.
 *
 * Serial, right after the epoch's clock is set and before PASS A evaluates any station's model (an accumulator moved
 * later would restart first).  Gate: @c network.stop_windup_walk.
 *
 * @param run The run. Written: the stations' wind-up accumulators and slip detectors, the seam's state, the ring fix's
 *            truth branches (simulation only), run.traces (events). Read: the configuration, the stations' coordinates.
 * @param ep  The epoch: ep.se.time, ep.clock.pl_now_s, ep.clock.dt.
 */
void networkStopReturn(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief The run-end report of the wind-up walk; gated on @c network.stop_windup_walk.
 * @param v The run-end view.
 * @return 0.
 */
int networkStopReturnRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
