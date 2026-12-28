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
        /// on COVL, 2026 days 316 and 318, hours 3 to 24, 2.4 million satellite-seconds.  Every bound is below the
        /// step of the (1,1) slip pair (one cycle on each carrier: 54 mm GPS L1/L2, 65 mm Galileo E1/E5a), which no
        /// second reached, but not below every pair: GPS (4,3) moves the geometry-free phase by 29 mm and (5,4) by
        /// 25 mm, under the 36 mm bound below 15 degrees, and (9,7) by 3 mm, under every bound (Galileo E1/E5a (4,3)
        /// by 3 mm too).  These move the ionosphere-free phase by 0.76 to 1.72 m: the carry's residual test catches
        /// them, not this bound (unit case: a (9,7) slip at 7 satellites).
        std::vector<double> gf_max_m{ 0.036, 0.022, 0.012, 0.007, 0.006 };
        /// @c network.closed_loop.carry.gap_bridge_max_s (default 6 s): the longest time since a satellite was last
        /// seen over which it stays in the carry (a gap of up to 5 missing seconds at 1 s, one whole lost second
        /// included), when it returns without a loss-of-lock bit and its geometry-free change passes the bound at
        /// its elevation times @ref gf_bridge_factor; counted as gap_bridged.  The residual test stands behind it.
        /// At or under 1.5 spacings the bridge is off (a satellite leaves at its first missing second).
        double gap_bridge_max_s{ 6.0 };
        /// @c network.closed_loop.carry.gf_bridge_factor (default 1.3): the factor on the geometry-free bound for a
        /// satellite returning over a gap: the largest ratio, over the elevation bins and the two systems, of 1.5
        /// times the 99.99th percentile of the change over 2 to 6 s on continuous data to the 1 s bound (COVL, days
        /// 316 and 318, u1s_gaps.py of card U1S: 1.02 at 2 s, 1.18 at 3 s, 1.30 at 6 s, Galileo at 45 degrees).
        double gf_bridge_factor{ 1.3 };
        // The variance of one row of the carry (the ionosphere-free phase differenced between the anchor and the
        // second t), from what is measured on COVL (card U1S, u1s_varfit.py; a static receiver, days 316 and 318):
        //
        //   var = 2 w(sys, el)^2 + (growth_v0 + growth_per_s * span) / sin(el)^2 + c(sys)^2 * (4 u (T - u) / T^2)^2
        //
        // The numbers hold for the post-processed a priori of those runs (COD0OPSRAP 05M_ORB.SP3 and 30S_CLK.CLK,
        // the clock interpolated linearly, with the network's SSR corrections).  A live a priori (broadcast, or a
        // real-time stream) needs its own set, above all of the clock term.

        /// @c network.closed_loop.carry.white_gps_m and @c white_gal_m: the white noise of the ionosphere-free phase
        /// at one end (m), per elevation bin of @ref gf_elev_deg: sqrt(a1^2 + a2^2) times the carrier noise, half
        /// the robust sigma of the 1 s change of the geometry-free phase on COVL.
        std::vector<double> white_gps_m{ 0.00206, 0.00130, 0.00071, 0.00052, 0.00043 };
        std::vector<double> white_gal_m{ 0.00448, 0.00317, 0.00178, 0.00120, 0.00097 };
        /// @c network.closed_loop.carry.growth_v0_m2 and @c growth_m2_per_s: the variance that grows with the span
        /// (multipath, the wet delay and the network's correction held), at the zenith: v0 + g * span, over
        /// sin(el)^2.  Fitted on day 316 (the ratio r of error to stated sigma 0.9 by span bin, u1s_varfit.py) and
        /// judged on day 318: r 0.86 to 0.97 in every span bin from 1 to 120 s on 318, 0.82 to 0.95 on 316.  The
        /// fit on 318 (g 1.0e-7) is wider on 316 (r 0.75 at 90 to 120 s), so the smaller of the two is the default.
        double growth_v0_m2{ 5.0e-7 };
        double growth_m2_per_s{ 7.8e-8 };
        /// @c network.closed_loop.carry.clock_interp_mid_gps_m and @c clock_interp_mid_gal_m: the a priori satellite
        /// clock's error in the middle of its knot interval (m, rms), and @c clock_interp_interval_s the interval
        /// (s; 0 = no term), u seconds into it.  Measured on the 30 s CLK (u1s_clkinterp.py: a knot predicted from
        /// its two neighbours 60 s apart, scaled to the middle of 30 s): GPS 7.39 mm, Galileo 1.91 mm, days 316 and
        /// 318 pooled.  The profile, 0 at a knot and 1 in the middle, is (4 u (T - u) / T^2)^2: of the powers 1 (a
        /// Brownian bridge), 1.5 and 2 it fits the carry's error near the knots best (u1s_varfit.py shape).  The
        /// term gives the carry's error its peak in the middle of the interval between two network epochs.
        double clock_interp_mid_gps_m{ 0.00739 };
        double clock_interp_mid_gal_m{ 0.00191 };
        double clock_interp_interval_s{ 30.0 };
        /// @c network.closed_loop.carry.sigma0_max (default 3.5; 0 = off): the whole-solve test.  A second whose
        /// sigma0 exceeds it, or whose residual test removed more than a third of the rows, gives no position
        /// ("refused"); the carry stays refused until the next update re-anchors.  Set from the healthy seconds of
        /// COVL with the variances above (run 2 of card U1S, 146,160 carried seconds of days 316 and 318: sigma0
        /// median 0.77, 99.99th percentile 1.78, largest 2.27): 1.5 times the largest, rounded up to 0.5.
        double sigma0_max{ 3.5 };
        /// @c network.closed_loop.carry.max_iterations (default 6): Gauss-Newton iterations a second, stopping when
        /// the step is below 0.1 mm.
        int max_iterations{ 6 };
        /// @c network.closed_loop.carry.trace_spans (default false): at each update, also carry from the anchors one
        /// to four, six, ten and twenty updates back (30 s to 10 min at 30 s) to this epoch and write the carried
        /// position beside the update's
        /// (closed_loop_carry_spans.csv).  Measure-only.
        bool trace_spans{ false };
        /// @c network.closed_loop.carry.wander_term (default false): a carry row of a satellite whose clock record
        /// carries the wire's wander term (the C record's @c wnd=, @c network.emit_wander_term) takes the variance
        /// max(0, wnd^2 - wander_floor_m^2) * span / 30 s on top of the model above, a random walk of the
        /// satellite's level from the anchor.  A record without the token adds nothing.  Only the carry reads it;
        /// the filter never does.
        bool wander_term{ false };
        /// @c network.closed_loop.carry.wander_floor_m (default 0.002 m): the part of the wire's token the model
        /// above already holds, taken out in quadrature.  The wire's token on quiet satellites is about 2 mm, the
        /// network's own step noise, which the white terms and the growth already carry.  The network writes the
        /// bare rms, so this floor changes without a new product.  0 or positive.
        double wander_floor_m{ 0.002 };
        /// @c network.closed_loop.carry.clock_each_second (default false): for a product that brings the satellite
        /// clocks every second (the one product of the slow and the fast network process,
        /// @c network.fast_engine.slow_product).  The anchor's end of the carry then takes the clock correction that
        /// the anchor's update used and not the second's, within one network solve and for a whole system or none
        /// (realtime/CarryClock.hpp), so the carry follows the clock's motion since the anchor.  On a product whose
        /// every epoch is a solve of its own nothing changes.  The update has to read the record of its own second:
        /// @c network.closed_loop.epoch_wait_s must cover the product's delay, or the anchor holds the solve before
        /// and its whole span is carried as by default.
        bool clock_each_second{ false };

        /// @brief True under the cadence "network_epochs".
        bool atNetworkEpochs() const { return cadence == "network_epochs"; }
    };

}  // namespace GnssProcessor
