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
#include <optional>
#include <string>
#include <vector>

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
        /// @c network.closed_loop.zwd_prior_sigma_rule: how the seed's standard deviation is set.  @c "fixed"
        /// (default) applies @c sigma_m and reads none of the three keys below; @c "distance_height" applies
        /// sqrt(s(D)^2 + (lever * slope_sd_per_km)^2) per seed (NetworkZwdPrior.hpp, zwdSeedSigma), and is refused
        /// at load unless the three keys below are all present and fit.
        std::string sigma_rule{ "fixed" };
        /// @c network.closed_loop.zwd_prior_sigma_bins_km: the ascending, positive bin edges (km) of the weighted
        /// neighbour distance D.  No built-in value: a network's own leave-one-out table supplies it.
        std::vector<double> sigma_bins_km;
        /// @c network.closed_loop.zwd_prior_sigma_bins_m: the distance term s(D) of each bin (m), one more entry than
        /// @c sigma_bins_km (the last one applies at and beyond the last edge).  No built-in value.
        std::vector<double> sigma_bins_m;
        /// @c network.closed_loop.zwd_prior_slope_sd_per_km: the spread of the network's height slope d over hours
        /// and days (per km), which multiplies the height lever (m km).  No built-in value.
        std::optional<double> slope_sd_per_km;
        /// @c network.closed_loop.zwd_prior_source (card RGW): where the network's station wet delays come from.
        /// @c "file" (default) reads @c logs (its @c network_zwd.csv, @c network_stations.csv and
        /// @c gnss_config.log); @c "wire" reads the same values from the product file the user replays (the @c K and
        /// @c W records and the @c tropo= token of @c network.emit_zwd), and @c logs is then not needed.  Both fill
        /// one table, so the seed, its neighbour test and its sigma are the same code either way.  "wire" is served
        /// on the replay path only (the built-in user and the live tail refuse it at engine start).
        std::string source{ "file" };

        /// True when the seed is armed.
        bool seed() const { return mode == "seed"; }
        /// True when the table comes from the product file (@c zwd_prior_source "wire").
        bool fromWire() const { return source == "wire"; }
        /// True when the seed's sigma follows the distance and height rule.
        bool distanceHeightRule() const { return sigma_rule == "distance_height"; }
    };

}  // namespace GnssProcessor
