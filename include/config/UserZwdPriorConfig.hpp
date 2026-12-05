#pragma once
/**
 * @file UserZwdPriorConfig.hpp
 * @brief The user's wet-delay prior from the network's station wet delays (the @c network.closed_loop.zwd_prior*
 *        keys).
 *
 * Held in its own header, behind a pointer in @c ClosedLoopConfig, so that a change to these keys recompiles the
 * loader, the prior and its test, not every reader of the network section.  Read by
 * @c realtime/NetworkZwdPrior and @c RealTimeEngine (initNetworkZwdPrior_, applyNetworkZwdPrior_).
 */
#include <string>

namespace GnssProcessor {

    /**
     * @brief Settings of the user's wet-delay seed from a network run's station wet delays.
     *
     * Form A (the seed): at the birth of the user's zenith wet delay state, and again at every re-birth (its standard
     * deviation back at half its birth value or more), one pseudo-observation row on that state carries the network's
     * value interpolated to the user: the three nearest network stations, each reduced to the user's height with the
     * epoch's fitted exponential height slope, weighted by inverse squared distance (the secondary form of the
     * leave-one-out reading, card UWD2).  No state is added and no row is applied at other epochs.
     */
    struct UserZwdPriorConfig {
        /// @c network.closed_loop.zwd_prior: @c "off" (default, byte-identical) or @c "seed".
        std::string mode{ "off" };
        /// @c network.closed_loop.zwd_prior_logs: the network run's logs folder (its @c network_zwd.csv,
        /// @c network_stations.csv and @c gnss_config.log); required with @c "seed".
        std::string logs;
        /// @c network.closed_loop.zwd_prior_sigma_m (default 0.009 m): the seed's standard deviation, the
        /// leave-one-out rms of the secondary form in the 50 to 75 km bin (8.1 mm on the Oregon bed) rounded up.
        double sigma_m{ 0.009 };
        /// @c network.closed_loop.zwd_prior_max_km (default 75 km): no seed when the nearest network station is
        /// farther from the user (the 75 to 110 km bin of the reading carries a +6 to +9 mm bias).
        double max_km{ 75.0 };
        /// @c network.closed_loop.zwd_prior_neighbour_m (default 0.020 m): a neighbour whose own leave-one-out
        /// residual exceeds this, at the seed epoch or at any of the ten network epochs before it, is not used
        /// (0.020 m is about 2.7 robust standard deviations of the leave-one-out residual, 7.4 mm).
        double neighbour_m{ 0.020 };

        /// True when the seed is armed.
        bool seed() const { return mode == "seed"; }
    };

}  // namespace GnssProcessor
