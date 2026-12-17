#pragma once
/**
 * @file PaceClock.hpp
 * @brief The shared clock of a live rehearsal: data time against wall time, the wait for it and the age of an output.
 *
 * Data time t (continuous GPS seconds) is reached at wall time anchor_wall + (t - anchor_data) / speed.  The producer
 * waits for the clock before each epoch (@ref paceWaitUntil); the user passes each observation block on when the clock
 * reaches its time (@c realtime/PacedFrames) and writes the age of each position it puts out (@ref paceAgeOf).  The
 * wall clock and the sleep are parameters, so the unit cases run on a fake clock.  Keys: @c network.pace.*
 * (config/PaceConfig.hpp).
 */
#include <functional>

namespace GnssProcessor {

    struct NetworkPaceConfig;

    /// The clock of a rehearsal: a speed and one anchor (a wall time and the data time it reads then).
    struct PaceClock {
        double speed{ 0.0 };           ///< Data seconds per wall second; 0: no clock (nothing waits).
        double anchor_wall_s{ 0.0 };   ///< Wall time of the anchor (seconds since 1970 UTC).
        double anchor_data_s{ 0.0 };   ///< Data time the clock reads at the anchor (continuous GPS seconds).

        /// @return True when the clock paces the run.
        bool armed() const { return speed > 0.0; }
        /// @param wall_s A wall time (seconds since 1970 UTC).  @return The data time the clock reads then.
        double dataAt(double wall_s) const { return anchor_data_s + (wall_s - anchor_wall_s) * speed; }
        /// @param data_s A data time (continuous GPS seconds).  @return The wall time at which the clock reaches it.
        double wallAt(double data_s) const { return anchor_wall_s + (data_s - anchor_data_s) / speed; }
    };

    /**
     * @brief The clock of the @c network.pace.* keys.
     * @param cfg The keys (null: no clock).
     * @return The clock; not armed when @p cfg is null or its speed is 0.
     */
    PaceClock paceClockOf(const NetworkPaceConfig* cfg);

    /// @return The system clock now, in seconds since 1970 UTC (the wall time of a rehearsal).
    double paceWallNow();

    /**
     * @brief Wait until the clock reaches a data time.
     *
     * Sleeps in steps of at most @p max_step_s wall seconds (so a long wait stays interruptible by its caller's
     * loop), and returns at once when the clock is already past @p data_s.
     *
     * @param clock      The clock (armed).
     * @param data_s     The data time to wait for.
     * @param now        The wall clock (seconds since 1970 UTC).
     * @param sleep      Sleeps for the given wall seconds.
     * @param max_step_s The longest single sleep (wall seconds).
     * @return The data seconds by which the clock was already past @p data_s when called (0 when it waited).
     */
    double paceWaitUntil(const PaceClock& clock, double data_s, const std::function<double()>& now,
                         const std::function<void(double)>& sleep, double max_step_s = 0.2);

    /**
     * @brief The age of an output at a wall time: the data time the clock reads then, less the output's epoch.
     * @param clock    The clock (armed).
     * @param epoch_s  The output's epoch (continuous GPS seconds).
     * @param wall_s   The wall time of the output.
     * @return The age in data seconds (negative when an output is put out before the clock reaches its epoch).
     */
    inline double paceAgeOf(const PaceClock& clock, double epoch_s, double wall_s) {
        return clock.dataAt(wall_s) - epoch_s;
    }

}  // namespace GnssProcessor
