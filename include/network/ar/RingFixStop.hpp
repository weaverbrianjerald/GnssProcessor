#pragma once
/**
 * @file RingFixStop.hpp
 * @brief The held integers across a stop of the whole network (@c network.ring_fix.network_stop_s).
 *
 * A held integer is valid while its arc is tracked without a break.  The response to a tracking
 * break (@c network.ring_fix.resume_response) learns of a break from the slip layer's resumption
 * records, and a record needs at least one missed PROCESSED epoch.  When no epoch reaches the
 * network at all (the file of the station that sets the epochs has a hole, the stream stops, the
 * process is down before a warm resume) the epoch index goes on by one and no record exists.  The
 * wind-up restart is measured in seconds and is seen, but its response stands down past the
 * leveling carry's horizon, and the carry itself is let go after the ring fix's release step (float vehicle: dropped to
 * its birth variance; leveling vehicle: not folded).  So the held integers entered the first solve after the stop.
 *
 * With the key above 0, the first epoch more than that many seconds after the last one is a
 * tracking gap for every arc: each held link takes the reading "unmeasured" (@c RingFixResumeClass)
 * and goes through @c ringFixResumeStep, the one response to a tracking break.  Unmeasured whatever
 * the level comparison says: an accumulated wind-up that restarts moves both bands by the same
 * cycles, which neither the geometry-free nor the wide-lane level sees.  The held cascade links are
 * released with their pair links, and the last epoch's tree targets are forgotten, so a former tree
 * edge is not held at them.
 *
 * The stage runs before the phase-datum election, so that no reader of a held link (the held-first
 * walk, keep-carry, the cut's entry, the move to the tree) takes one across the stop.
 *
 * It keeps its own clock of the last epoch it saw: an epoch skipped before it does not hide the
 * stop.  On its first epoch (a resumed leg) the step since the last processed epoch stands in.
 *
 * With @c network.ring_fix.network_stop_test_level above 0 the answer is the second one: the held
 * integers are kept through the stop and tested together (network/ar/RingFixStopTest.hpp).  At the
 * stop this stage then releases only the links whose arc ended (no wind-up walked through the
 * stop, network/slip/StopReturn.hpp) and the cascade links; it forgets the tree targets of the
 * ended arcs alone.  Every other held link waits for the test (@c NetworkRingFix::stop_pending), its
 * carried entries re-opened.  No float crosses a stop longer than the leveling carry's horizon beside
 * the integers: the float vehicle folds an entry past that horizon at its birth variance, about its old
 * value, and an entry from before the stop is left out instead (@ref ringFixStopEntryEnded, read by
 * networkAmbiguityCarryColumns).  Otherwise the joint test would read floats drawn towards the integers it
 * tests, and a rejected integer would stay as a prior.  No carried satellite phase bias is folded in
 * this epoch either, since the clocks beside it do not cross a stop; the keys go through the set of
 * the re-referenced phase biases (@c phase_anchor_reref).
 *
 * Events: RINGFIX @c network_stop (one per stop: its length against the key, the links answered),
 * RINGFIX @c release or @c resume_suspend (cause resume) per link, @c cascade_release (cause
 * resume) per cascade link; a run-end line.  Off (0, default): nothing is read or written.
 */

#include "network/slip/HeldSide.hpp"   // HeldSideFit

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;
struct NetworkRingFix;                       // network/ar/RingFix.hpp
struct RingFixLinkId;                        // network/ar/RingFix.hpp
struct RingFixResumeEdge;                    // network/ar/RingFix.hpp
enum class RingFixResumeClass : std::uint8_t;   // network/ar/RingFix.hpp

/// The stage's clock and counters (NetworkRingFix::stop).
struct RingFixStopState {
    double    last_epoch_s{-1.0};   ///< The last epoch the stage saw (continuous GPS seconds; -1: none yet).
    long long stops{0};             ///< Stops of the whole network longer than the key.
    double    longest_s{0.0};       ///< The longest of them (s).
    double    last_stop_s{-1.0};    ///< The first epoch after the last of them (continuous GPS seconds).
    double    last_from_s{-1.0};    ///< The last epoch before the last of them (continuous GPS seconds).
    long long links{0};             ///< Held pair links answered (released or suspended).
    long long cascade_links{0};     ///< Held cascade links released.
    long long targets{0};           ///< Tree targets forgotten (per station, satellite and signal).
    // With the joint test (network.ring_fix.network_stop_test_level above 0; network/ar/RingFixStopTest.hpp).
    /// Set at a stop, cleared when the test of the first epoch solved after it is done.  An epoch withheld or skipped in
    /// between leaves it set, so the next one is tested as the first.
    bool      first_test_open{false};
    /// The last stop is answered: its held links were tested together, or none was there to test.  False while the first
    /// test is open, and from a test that could not be made on.  Read by @ref ringFixStopReleasedClock.
    bool      last_tested{false};
    long long suspended{0};         ///< Held links kept through a stop for the test.
    long long phase_biases{0};      ///< Carried satellite phase biases left out of the first epochs back.
    long long tests{0};             ///< Epochs with a test (the first epoch back; later ones for stations back later).
    long long accepted{0};          ///< Links the test accepted.
    long long released{0};          ///< Links the test released.
    long long doubted{0};           ///< ...of those, not named themselves: unproven at a station with a named arc.
    long long loops_ended{0};       ///< Links released before it: their loop runs through an arc that ended.
    long long edges_named{0};       ///< Tree edges the test named.
    long long edges_refused{0};     ///< ...kept at the test with their links released (an edge of one band alone was among them).
    long long edges_unseated{0};    ///< ...unseated by the next election.
    long long edges_in_place{0};    ///< ...kept in place by it (no other route), the held links across them released.
    long long edges_gone{0};        ///< ...no tree edge any more at that election.
    long long edges_returned{0};    ///< Unseated edges seen again as an ordinary link.
    long long edges_decided_same{0};   ///< ...held again through the ring fix's gate at the integers of their old pins.
    long long edges_decided_other{0};  ///< ...at other integers.
    long long edges_tree_again{0};  ///< ...taken back into the tree by a later election before that.
    long long unproven_links{0};    ///< Accepted links on whose arc one cycle on both bands would have been missed too often.
    long long unproven_edges{0};    ///< Tree edges likewise.
    // The stations asked whether they moved (network.ring_fix.network_stop_test_stations; network/ar/RingFixStopStation.hpp).
    std::set<int> stations_asked;   ///< Those asked at the last stop: each is asked once.
    double    last_asked_s{-1.0};   ///< The last epoch at which a station was asked (continuous GPS seconds; -1: none yet).
    long long station_readings{0};  ///< Stations asked, over all stops.
    long long stations_moved{0};    ///< ...named as moved.
    long long stations_route_d{0};  ///< Stations route D had read as moved over the stop, taken as moved.
    long long stations_slipped{0};  ///< ...of those, with an arc of their own named beside it.
    long long stations_opened{0};   ///< ...opened.
    long long stations_refused{0};  ///< ...refused by the frame's floor, their links released.
    long long stations_taken_back{0};   ///< Names taken back after the last round: not over the bar with all others unknown.
    HeldSideFit held_side;          ///< The stations that stayed held at the last stop: their common displacement over it.
    long long stations_undecided{0};    ///< ...not opened, the held side not shown at rest; their links released.
    long long stations_side_moved{0};   ///< ...not opened, the held side shown to have moved; their links released.
    long long moved_released{0};    ///< Links released with such a station: every one (an arc of it named, or its opening refused).
    long long moved_unproven{0};    ///< Links released there because their own arc is unproven with the displacement unknown.
    long long moved_edges{0};       ///< Tree edges given up with their station, among @ref edges_named.
    long long moved_edges_staying{0};   ///< Tree edges of such a station that no request could unseat: still pinned.
    long long route_a_silent{0};    ///< Epochs at which route A did not ask because this test had.
    long long untested{0};          ///< Links kept untested (the solve without their rows, or its covariance, failed).
    long long not_solved{0};        ///< Epochs skipped because the epoch could not be solved again after the test.
};

/**
 * @brief The length of the stop of the whole network that ends at this epoch.
 * @param stop_s The key: the length above which a time without an epoch is a stop (s; 0: off).
 * @param s      The stage's clock.
 * @param now_s  The epoch (continuous GPS seconds).
 * @param dt_s   The step since the last processed epoch (s; 0 on a run's first epoch), read only when the stage has
 *               seen no epoch yet.
 * @return The time since the last epoch (s) when it is above the key; none otherwise, and none with the key off.
 */
std::optional<double> ringFixStopLength(double stop_s, const RingFixStopState& s, double now_s, double dt_s);

/**
 * @brief The stage's run-end line, without the log's prefix.
 * @param stop_s The key (s).
 * @param s      The stage's state at the run's end.
 * @param level  @c network.ring_fix.network_stop_test_level (0: no test, and no word of it in the line).
 * @param waiting The links still waiting for the test at the run's end.
 * @param stations @c network.ring_fix.network_stop_test_stations: the counts of the stations asked close the line.
 * @return The line: the number of stops, the longest, the last, and what was answered; with a level, the test's counts.
 */
std::string ringFixStopRunEndText(double stop_s, const RingFixStopState& s, double level = 0.0, std::size_t waiting = 0,
                                  bool stations = false);

/**
 * @brief Release held links as at a tracking break of their own, whatever the resume response is.
 *
 * Counted with the response's releases (cause resume).  A link that is not held is passed over.
 *
 * @param rf    The run state (links and counters written).
 * @param ids   The links.
 * @param cls   The class they are counted and named under.
 * @param now_s The epoch (continuous GPS seconds).
 * @return One release edge per link.
 */
std::vector<RingFixResumeEdge> ringFixStopRelease(NetworkRingFix& rf, const std::vector<RingFixLinkId>& ids,
                                                  RingFixResumeClass cls, double now_s);

/**
 * @brief @ref ringFixStopRelease with the links' carried entries re-opened and the release events written.
 * @param run The run. Written: the links, the counters, the carried entries, run.traces (events).
 * @param ep  The epoch.
 * @param ids The links.
 * @param cls The class they are counted and named under.
 */
void networkRingFixStopRelease(NetworkRun& run, const NetworkEpoch& ep, const std::vector<RingFixLinkId>& ids,
                               RingFixResumeClass cls);

/**
 * @brief Whether a carried ambiguity entry is from before the last stop, with the joint test armed.
 *
 * Read by the ambiguity carry for an entry past its horizon: such an entry is not folded, on either vehicle.  False in a
 * run without a stop and with @c network.ring_fix.network_stop_test_level 0.
 *
 * @param rf          The run state.
 * @param last_seen_s The entry's last epoch (continuous GPS seconds).
 * @return True when the entry was last seen before the last stop's end.
 */
bool ringFixStopEntryEnded(const NetworkRingFix& rf, double last_seen_s);

/**
 * @brief Whether the last stop of the whole network, and nothing else, made a carried satellite clock too old.
 *
 * The clock anchor lets a clock go when it was not folded for longer than @c network.clock_anchor_max_gap_s.  After a stop
 * that is every clock, and none of them has an event of its own.  The time the satellite itself was away, before and after
 * the stop, has to be within the same bound, so a satellite that had set or came back late is not one of them.  With the
 * joint test only, and only once the stop is answered: an untested integer from before the stop would be held on to by the
 * clocks as well.
 *
 * @param rf          The run state.
 * @param last_fold_s The clock's last fold before the gap (continuous GPS seconds).
 * @param now_s       The epoch (continuous GPS seconds).
 * @param max_gap_s   @c network.clock_anchor_max_gap_s.
 * @return True when the stop alone let the clock go.
 */
bool ringFixStopReleasedClock(const NetworkRingFix& rf, double last_fold_s, double now_s, double max_gap_s);

/**
 * @brief The response of the held links to a stop of the whole network (network.ring_fix.network_stop_s).
 *
 * Serial, after PASS A (the slip latch) and before the phase-datum election.  Gate: the run state exists and the key
 * is above 0.
 *
 * @param run The run. Written: the ring fix's links, cascade links, tree targets, counters and clock; the carried
 *            entries of the answered links (@ref networkRingFixReopenCarry); run.traces (events); with the test, the
 *            waiting links and the set of the phase biases left out. Read: the carried entries' last epochs, the walk's
 *            arcs (StopReturnState::through), run.log.
 * @param ep  The epoch: ep.se.time, ep.clock.pl_now_s, ep.clock.dt.
 */
void networkRingFixNetworkStop(NetworkRun& run, const NetworkEpoch& ep);

}  // namespace GnssProcessor
