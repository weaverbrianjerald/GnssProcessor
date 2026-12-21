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
 * leveling carry's horizon, and the carry itself ends in PASS B, after the ring fix's release step.
 * So the held integers entered the first solve after the stop.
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
 * Events: RINGFIX @c network_stop (one per stop: its length against the key, the links answered),
 * RINGFIX @c release or @c resume_suspend (cause resume) per link, @c cascade_release (cause
 * resume) per cascade link; a run-end line.  Off (0, default): nothing is read or written.
 */

#include <optional>
#include <string>

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;

/// The stage's clock and counters (NetworkRingFix::stop).
struct RingFixStopState {
    double    last_epoch_s{-1.0};   ///< The last epoch the stage saw (continuous GPS seconds; -1: none yet).
    long long stops{0};             ///< Stops of the whole network longer than the key.
    double    longest_s{0.0};       ///< The longest of them (s).
    double    last_stop_s{-1.0};    ///< The first epoch after the last of them (continuous GPS seconds).
    long long links{0};             ///< Held pair links answered (released or suspended).
    long long cascade_links{0};     ///< Held cascade links released.
    long long targets{0};           ///< Tree targets forgotten (per station, satellite and signal).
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
 * @return The line: the number of stops, the longest, the last, and what was answered.
 */
std::string ringFixStopRunEndText(double stop_s, const RingFixStopState& s);

/**
 * @brief The response of the held links to a stop of the whole network (network.ring_fix.network_stop_s).
 *
 * Serial, after PASS A (the slip latch) and before the phase-datum election.  Gate: the run state exists and the key
 * is above 0.
 *
 * @param run The run. Written: the ring fix's links, cascade links, tree targets, counters and clock; the carried
 *            entries of the answered links (@ref networkRingFixReopenCarry); run.traces (events). Read: the carried
 *            entries' last epochs, run.log.
 * @param ep  The epoch: ep.se.time, ep.clock.pl_now_s, ep.clock.dt.
 */
void networkRingFixNetworkStop(NetworkRun& run, const NetworkEpoch& ep);

}  // namespace GnssProcessor
