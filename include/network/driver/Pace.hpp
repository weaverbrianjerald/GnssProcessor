#pragma once
/**
 * @file Pace.hpp
 * @brief The producer's side of a live rehearsal: the batch epoch source waits for the shared clock before each epoch
 *        (@c network.pace.*), stalls once when asked, and reports how late each epoch was written.
 *
 * Off (speed 0, the default) nothing waits and nothing is read from the clock: every output is unchanged to the byte.
 * The streaming epoch source paces itself (its lanes); the loader refuses the pace together with it.
 */
#include "realtime/PaceClock.hpp"

#include <functional>
#include <string>
#include <vector>

namespace GnssProcessor {

    struct NetworkPaceConfig;

    /// The pace of the producer's epoch source over one run.
    struct NetworkPace {
        PaceClock clock;                  ///< The shared clock (not armed: nothing waits).
        double start_s{ 0.0 };            ///< The first epoch paced: the later of the clock's anchor and the run's start.
        double stall_at_s{ 0.0 };         ///< The stall's data time (0: none).
        double stall_s{ 0.0 };            ///< The stall's length in data seconds.
        bool stalled{ false };            ///< The stall has happened.
        double stalled_at_s{ 0.0 };       ///< The epoch at which it happened.
        long long before_start{ 0 };      ///< Epochs before @ref start_s: not paced.
        long long epochs{ 0 };            ///< Epochs paced.
        long long waited{ 0 };            ///< Epochs that waited for the clock.
        long long behind{ 0 };            ///< Epochs the clock had already passed (the producer behind it).
        double largest_behind_s{ 0.0 };   ///< The largest of those, in data seconds.
        std::vector<double> written_after_s;   ///< Per epoch: the clock, in data time, when written, less the epoch.
    };

    /**
     * @brief The pace of a run from its keys.
     * @param cfg         The @c network.pace.* keys (null: off).
     * @param run_start_s The run's own first epoch (the first synced epoch plus @c network.start_offset_hours;
     *                    a producer restarted inside the window starts there); 0: the clock's anchor alone.
     * @return The pace; its clock is not armed when off.
     */
    NetworkPace networkPaceOf(const NetworkPaceConfig* cfg, double run_start_s = 0.0);

    /**
     * @brief Before an epoch: wait until the clock reaches it (and, once, for the stall).  An epoch before
     *        @ref NetworkPace::start_s (the rehearsal's first epoch, or the run's start offset) is not paced: counted
     *        apart, it runs at once.
     * @param pace     The pace (written).
     * @param epoch_s  The epoch (continuous GPS seconds).
     * @param now      The wall clock (seconds since 1970 UTC).
     * @param sleep    Sleeps for the given wall seconds.
     */
    void networkPaceBefore(NetworkPace& pace, double epoch_s, const std::function<double()>& now,
                           const std::function<void(double)>& sleep);

    /**
     * @brief After an epoch is written: how late, in data time.
     * @param pace     The pace (written).
     * @param epoch_s  The epoch.
     * @param wall_s   The wall time after the epoch was written.
     */
    void networkPaceAfter(NetworkPace& pace, double epoch_s, double wall_s);

    /**
     * @brief The run-end line of the pace (empty when off).
     * @param pace The pace.
     * @return The line.
     */
    std::string networkPaceRunEndLine(const NetworkPace& pace);

}  // namespace GnssProcessor
