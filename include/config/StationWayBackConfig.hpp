#pragma once
/**
 * @file StationWayBackConfig.hpp
 * @brief The way back of a station the verdict holds out for good: its keys (@c network.station_verdict_retry*).
 *
 * The station verdict's return (@c network.station_verdict_return) gives a station out one proof; a station that does
 * not settle, that is named again after its return, or that goes out for the third time is out to the end of the run.
 * In a service that does not end, the end of the run never comes: these keys prove such a station again after a wait
 * (network/qc/StationWayBack.hpp).  Held in its own header, behind a pointer in @c NetworkConfig, so that a change to
 * these keys recompiles the loader, the way back and its tests, not every reader of the network section.
 */
#include <nlohmann/json_fwd.hpp>

#include <memory>
#include <string>

namespace GnssProcessor {

    /**
     * @brief Settings of the way back (@c network.station_verdict_retry*).
     *
     * Off by default: nothing is read or written, and every output is unchanged to the byte.
     */
    struct NetworkStationWayBackConfig {
        /// @c network.station_verdict_retry (default false): a station out for good is proven again after a wait that
        /// doubles with each failed retry; after the third it is reported and stays out.  Needs
        /// @c network.station_verdict_return.
        bool retry{ false };
        /// @c network.station_verdict_retry_s (default 86400, one day): the first wait (s).  At least 600.
        double retry_s{ 86400.0 };
        /// @c network.station_verdict_retry_every_s (default 0: off): after the third failed retry in a row the station
        /// is not given up but tried again this long after each failure, without end (s; 86400: once a day).  0, or
        /// at least 600.  Needs @c network.station_verdict_retry.
        double every_s{ 0.0 };
        /// @c network.station_verdict_commands (default empty: none): the file of the operator's commands, read while
        /// the network runs (network/qc/StationCommands.hpp).  Needs @c network.station_verdict_retry.  The file may
        /// be absent at the start.
        std::string commands;

        /// @return True when the way back is armed.
        bool armed() const { return retry; }
    };

    /**
     * @brief Parse the way back's keys (@c network.station_verdict_retry*).
     *
     * Refused (thrown): a wait under 600 s; a try without end without the retry, or under 600 s and not 0; a command
     * file without the retry.  The interlock with the verdict's return is checked by the caller, which
     * has it loaded.
     *
     * @param json The whole configuration.
     * @return The settings (off without the keys); never null.
     */
    std::shared_ptr<const NetworkStationWayBackConfig> loadNetworkStationWayBackConfig(const nlohmann::json& json);

} // namespace GnssProcessor
