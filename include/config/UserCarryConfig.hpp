#pragma once
#include <string>
#include <vector>

namespace GnssProcessor {

    /**
     * @brief Settings of a user whose receiver records faster than the network's interval (card U1S).
     *
     * Under the cadence @c "network_epochs" the user's filter, and every gate in it, runs only at the network's epochs
     * (t mod @ref network_interval_s = 0 on the receiver's clock), with the receiver's own observations of those
     * epochs and the loss-of-lock flags of the seconds between OR-ed in, so at those epochs the user equals a user fed
     * the decimated file.  Between them a carry gives the position every second: the ionosphere-free carrier phase
     * differenced against the last update (the anchor), solved by least squares for the displacement and the receiver
     * clock's change.  The carry never feeds the filter.  The fields and their defaults are held apart from
     * NetworkConfigTypes.hpp so that a change to them recompiles only their readers.
     */
    struct UserCarryConfig {
        /// @c network.closed_loop.cadence: @c "every_epoch" (default: the filter runs at every observation epoch,
        /// byte-identical) or @c "network_epochs".
        std::string cadence{ "every_epoch" };
        /// @c network.closed_loop.network_interval_s (default 30 s): the network's product interval; an epoch whose
        /// time of week is a multiple of it, within the sync tolerance, is a network epoch.
        double network_interval_s{ 30.0 };
        /// @c network.closed_loop.outage_after_s (default 120 s): the age of the last update past which the carry
        /// gives no position (the network is lost).  One constant, read also by the live tail.  At least two network
        /// intervals, so that one missed network epoch is carried.  The default is the longest span measured: on COVL
        /// (14 starts, about 5,000 updates) the carry's error from an anchor 120 s back is 7.7 mm rms (p95 13.6 mm)
        /// against 4.7 mm from 30 s back, with as many satellites in the solve.
        double outage_after_s{ 120.0 };
        /// @c network.closed_loop.carry.residual_k (default 4): a satellite whose normalized residual is the
        /// largest and exceeds this leaves the carry until the next update; the solve repeats.
        double residual_k{ 4.0 };
        /// @c network.closed_loop.carry.min_sats_mark (default 5): an output on fewer satellites is marked (counted),
        /// not refused; the stated covariance carries the geometry.
        int min_sats_mark{ 5 };
        /// @c network.closed_loop.carry.pdop_mark (default 6): an output above this position dilution is marked.
        double pdop_mark{ 6.0 };
        /// @c network.closed_loop.carry.gf_elev_deg: ascending lower edges (degrees) of the elevation bins of the
        /// 1 s geometry-free test; @ref gf_max_m holds one bound per bin.  Defaults: the measurement of card U1S on
        /// COVL's 1 s files (os_gf.py of the card's gate folder).
        std::vector<double> gf_elev_deg{ 0.0, 15.0, 30.0, 45.0, 60.0 };
        /// @c network.closed_loop.carry.gf_max_m: the bound (m) on the 1 s change of the geometry-free phase, per
        /// elevation bin; a larger change takes the satellite out of the carry until the next update.  Defaults: 1.5
        /// times the 99.99th percentile of |change| of the noisier system (Galileo L1C/L5Q; GPS L1C/L2W is about half)
        /// on COVL, 2026 days 316 and 318, hours 3 to 24, 2.4 million satellite-seconds; every bound is below the
        /// smallest slip pair's step (one cycle on each carrier: 54 mm GPS, 65 mm Galileo), which no second reached.
        std::vector<double> gf_max_m{ 0.036, 0.022, 0.012, 0.007, 0.006 };
        /// @c network.closed_loop.carry.clock_rms_30s_m: the satellite clock's change against its a priori over
        /// 30 s with the network's correction held (rms, m), by system letter order G, E (C0_STEPS.md: 1.71 and
        /// 1.18 mm with the phase-bias counter quiet).  Scaled linearly with the span.
        double clock_rms_30s_gps_m{ 0.00171 };
        double clock_rms_30s_gal_m{ 0.00118 };
        /// @c network.closed_loop.carry.zwd_walk_m2_per_s (default 3e-9): the zenith wet delay's random walk taken
        /// into the carry's stated covariance (the wet delay is held at the anchor's value).
        double zwd_walk_m2_per_s{ 3e-9 };
        /// @c network.closed_loop.carry.max_iterations (default 6): Gauss-Newton iterations a second, stopping when
        /// the step is below 0.1 mm.
        int max_iterations{ 6 };
        /// @c network.closed_loop.carry.trace_spans (default false): at each update, also carry from the anchors one
        /// to four updates back to this epoch and write the carried position beside the update's
        /// (closed_loop_carry_spans.csv).  Measure-only.
        bool trace_spans{ false };

        /// @brief True under the cadence "network_epochs".
        bool atNetworkEpochs() const { return cadence == "network_epochs"; }
    };

}  // namespace GnssProcessor
