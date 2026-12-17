#pragma once
/**
 * @file PaceConfig.hpp
 * @brief The shared clock of a live rehearsal (the @c network.pace.* keys).
 *
 * A live rehearsal runs the network producer and a user as two processes on one machine, both fed from stored files
 * at the pace of one clock: data time t is reached at wall time anchor_wall + (t - anchor_data) / speed.  The producer
 * waits for the clock before each epoch; the user passes each observation block on when the clock reaches its time and
 * writes each position's age at output.  Both processes read the same keys (a launcher writes them into both
 * configurations).  Held in its own header, behind a pointer in @c NetworkConfig, so that a change to these keys
 * recompiles the loader, the pace and its tests, not every reader of the network section.  Read by
 * @c realtime/PaceClock, the producer's epoch source (@c network/driver/ApplicationNetwork.cpp) and the live path
 * (@c app/ApplicationRealtime.cpp).
 */
#include <nlohmann/json_fwd.hpp>

#include <memory>

namespace GnssProcessor {

    /**
     * @brief Settings of the shared clock of a live rehearsal.
     *
     * Off by default (speed 0): nothing waits, nothing is written, every output is unchanged to the byte.  Times of
     * data are continuous GPS seconds (week x 604800 + seconds of week); the wall anchor is seconds since 1970-01-01
     * UTC, as the system clock counts them.
     */
    struct NetworkPaceConfig;

    /**
     * @brief Parse the shared clock of a live rehearsal (@c network.pace.*); read in every processing mode.
     *
     * Refused (thrown): a negative or non-finite speed; an armed clock without both anchors; a stall time without
     * a positive length, or a length without a stall time; the pace with the streaming epoch source (it paces
     * itself).
     *
     * @param json      The whole configuration.
     * @param streaming The streaming epoch source is armed.
     * @return The settings (off without the keys); never null.
     */
    std::shared_ptr<const NetworkPaceConfig> loadNetworkPaceConfig(const nlohmann::json& json, bool streaming);

    struct NetworkPaceConfig {
        /// @c network.pace.speed (default 0: off): data seconds per wall second (1: real time; 10: ten times faster).
        double speed{ 0.0 };
        /// @c network.pace.anchor_wall_unix_s: the wall time (seconds since 1970 UTC) at which the clock reads
        /// @ref anchor_data_gps_s; required when armed.
        double anchor_wall_unix_s{ 0.0 };
        /// @c network.pace.anchor_data_gps_s: the data time (continuous GPS seconds) the clock reads at
        /// @ref anchor_wall_unix_s; required when armed.
        double anchor_data_gps_s{ 0.0 };
        /// @c network.pace.stall_at_gps_s (default 0: none; a test of the rehearsal): the producer stops writing at the
        /// first epoch at or after this data time...
        double stall_at_gps_s{ 0.0 };
        /// @c network.pace.stall_s: ...for this many seconds of data time, then catches up (no wait for the clock until
        /// it has); 0 with a stall time is refused.
        double stall_s{ 0.0 };

        /// @return True when the clock paces the run.
        bool armed() const { return speed > 0.0; }
        /// @return True when the producer stalls once (a test of the rehearsal).
        bool stalls() const { return armed() && stall_at_gps_s > 0.0; }
    };

}  // namespace GnssProcessor
