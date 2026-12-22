#pragma once
/**
 * @file StationReturnConfig.hpp
 * @brief Two additions to the return of a station the verdict took out: their keys
 *        (@c network.station_verdict_up_check, @c network.station_verdict_up_bar_m,
 *        @c network.station_verdict_extend_s).
 *
 * The rules are in network/qc/StationReturnChecks.hpp.  Held in its own header, behind a pointer in
 * @c NetworkConfig, so that a change to these keys recompiles the loader, the return and its tests, not every reader
 * of the network section.
 */
#include <nlohmann/json_fwd.hpp>

#include <memory>

namespace GnssProcessor {

    /**
     * @brief Settings of the return's two additions.
     *
     * Off by default: nothing is read or written, and every output is unchanged to the byte.
     */
    struct NetworkStationReturnConfig {
        /// @c network.station_verdict_up_check (default false): a proof that settles with no horizontal move and more
        /// than @ref up_bar_m from the held height is reported with both heights, and an operator's coordinate it
        /// contradicts so is refused until the operator confirms it.  Needs @c network.station_verdict_return.
        bool up_check{ false };
        /// @c network.station_verdict_up_bar_m (default 0.05): the up check's bar on the absolute up difference (m).
        /// Of 30 proofs of 2026 field days at 22 stations with a right coordinate (LCK400IND apart) the RMS is
        /// 1.77 cm and the largest 3.80 cm; the one wrong operator's height on record (8 cm, the simulator) read
        /// 7.22 cm (gates/station_verdict_r44/UP_AT_RETURN_DESK.md).  Read with @ref up_check only.
        double up_bar_m{ 0.050 };
        /// @c network.station_verdict_extend_s (default 0: none): a proof that reaches the settle limit failing on
        /// its stated up sigma alone goes on for this long more, once (s).  Needs
        /// @c network.station_verdict_return.
        double extend_s{ 0.0 };

        /// @return True when either is armed.
        bool armed() const { return up_check || extend_s > 0.0; }
    };

    /**
     * @brief Parse the return's three keys.
     *
     * Refused (thrown): a bar that is not above 0, a negative extension, either not finite.  The interlock with the verdict's return is checked by
     * the caller, which has it loaded.
     *
     * @param json The whole configuration.
     * @return The settings (off without the keys); never null.
     */
    std::shared_ptr<const NetworkStationReturnConfig> loadNetworkStationReturnConfig(const nlohmann::json& json);

} // namespace GnssProcessor
