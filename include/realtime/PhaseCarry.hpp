#pragma once
/**
 * @file PhaseCarry.hpp
 * @brief The user's 1 s carry between two network epochs: types, the solve and the trace formats (card U1S).
 *
 * Under the cadence "network_epochs" (network.closed_loop.cadence) the user's filter runs only at the network's
 * epochs.  Between two of them the position of every second is the last update's position (the anchor) plus a
 * displacement solved from the ionosphere-free carrier phase differenced against the anchor epoch, satellite by
 * satellite:
 *
 *     y_s = [Phi_IF(s, t) - M(s, t, x0)] - [Phi_IF(s, t_a) - M(s, t_a, x_a)] = -los_s . (x - x0) + c dT_sys + v_s
 *
 * where M is the model of the filter's own functions without the receiver clock and the ambiguity (geometry,
 * satellite clock with the network's correction as it stands in the store, relativity, troposphere with the anchor's
 * wet delay, tides and loading, antenna offsets and variations, wind-up), x0 the linearization point and dT_sys one
 * receiver clock change per system.  The ambiguity and every constant bias cancel in the difference; the model is
 * evaluated at both ends with the store as it stands now, so a correction that changed between them cancels too
 * (but for the satellite clocks of a product that brings them every second, CarryClock.hpp).
 * The carry is anchored, never chained from second to second, and never feeds the filter.
 *
 * This header holds the parts that need no engine: the rows and the weighted least-squares solve with its residual
 * test, the geometry-free bound by elevation, the per-second output row, the run-end counters, and the run state the
 * engine keeps (UserCadenceState, UserCarryState).  The engine's seam (RealTimeEngineCarry.cpp) builds the rows from its model.
 */

#include "common/GnssTypes.hpp"
#include "config/UserCarryConfig.hpp"
#include "realtime/CarryClock.hpp"
#include "realtime/ObsEpochBuffer.hpp"
#include "rinex/RinexParser.hpp"

#include <Eigen/Dense>
#include <deque>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

    /// One satellite's row of the carry at one second.
    struct CarryRow {
        std::string     satellite;                              ///< Satellite identifier, e.g. "G05".
        char            system_letter{ 'G' };                   ///< The clock column it belongs to (one per system).
        double          y_m{ 0.0 };                             ///< The differenced residual at the linearization point (m).
        Eigen::Vector3d los{ Eigen::Vector3d::Zero() };         ///< Unit vector receiver to satellite at t (ECEF).
        double          var_m2{ 0.0 };                          ///< Variance of y_m (m^2).
        double          elevation_deg{ 0.0 };                   ///< Elevation at t (degrees).
    };

    /// The solve of one second (or one iteration of it).
    struct CarrySolution {
        bool            ok{ false };                            ///< A position was solved.
        Eigen::Vector3d dx{ Eigen::Vector3d::Zero() };          ///< Step from the linearization point (m).
        Eigen::Matrix3d cov_dx{ Eigen::Matrix3d::Zero() };      ///< Position block of the solve's covariance (m^2).
        int             n_rows{ 0 };                            ///< Rows offered.
        int             n_used{ 0 };                            ///< Rows in the final solve.
        int             n_clocks{ 0 };                          ///< Clock columns of the final solve.
        double          pdop{ 0.0 };                            ///< sqrt(trace) of the unit-weight position cofactor.
        double          sigma0{ 0.0 };                          ///< sqrt(r'Wr / redundancy), 0 without redundancy.
        double          max_w{ 0.0 };                           ///< Largest |normalized residual| of the final solve.
        std::vector<std::string> dropped;                       ///< Satellites the residual test took out, in order.
    };

    /**
     * @brief Weighted least squares for the displacement and one clock change per system, with the residual test.
     *
     * Columns: the three position components and one clock column per system letter present among the rows.
     * While the redundancy is 1 or more and the largest normalized residual |r_i| / sqrt(Qr_ii) exceeds
     * @p residual_k, that row is removed and the solve repeats.  Not solved (ok false) with fewer rows than columns.
     *
     * @param rows        The rows of the second.
     * @param residual_k  The bound on the normalized residual.
     * @return The solution; @c dropped names the rows removed.
     */
    CarrySolution solveCarry(const std::vector<CarryRow>& rows, double residual_k);

    /**
     * @brief The variance of one row of the carry (m^2): the measured model of UserCarryConfig.
     *
     *     var = 2 w(sys, el)^2 + (growth_v0 + growth_per_s * span) / sin(el)^2 + bridge(t_a) + bridge(t)
     *
     * with w by elevation bin (cfg.white_*_m on cfg.gf_elev_deg), sin(el) floored at 5 degrees, and bridge(t) =
     * c(sys)^2 * (4 u (T - u) / T^2)^2 the a priori clock's interpolation error u = tow mod T seconds into its knot
     * interval T (cfg.clock_interp_*; none when T is 0): 0 at a knot, c^2 in the middle.
     *
     * @param cfg            The carry settings.
     * @param system_letter  'G' or 'E' (any other letter reads the GPS values).
     * @param elevation_deg  The satellite's elevation at t.
     * @param span_s         Seconds from the anchor to t.
     * @param tow_anchor     The anchor's time of week.
     * @param tow            The second's time of week.
     * @return The variance.
     */
    double carryRowVariance(const UserCarryConfig& cfg, char system_letter, double elevation_deg, double span_s,
                            double tow_anchor, double tow);

    /**
     * @brief The variance the wire's wander term adds to a carry row (m^2): max(0, wnd^2 - floor^2) * span / 30 s,
     *        the satellite's level as a random walk from the anchor, less the part the row's model already holds
     *        (@c network.closed_loop.carry.wander_term and @c wander_floor_m; products/WanderTerm.hpp).
     * @param cfg       The carry settings.
     * @param wander_m  The satellite's token (SsrClockCorrection::wander_m, the bare rms); 0 without one.
     * @param span_s    Seconds from the anchor to t.
     * @return The variance; 0 with the key off, without a token or with a token at or under the floor.
     */
    double carryWanderVariance(const UserCarryConfig& cfg, double wander_m, double span_s);

    /// Why the whole-solve test refused a second.
    enum class CarryRefusal { None = 0, Sigma0 = 1, Rows = 2 };

    /**
     * @brief The whole-solve test of one second: its sigma0 over cfg.sigma0_max (when positive), or the residual test
     *        having removed more than a third of the rows offered.  A refused second gives no position, and the carry
     *        stays refused until the next update re-anchors.
     * @param cfg  The carry settings.
     * @param sol  The second's solve (solved).
     * @return Why it is refused, None when it stands.
     */
    CarryRefusal carryRefuses(const UserCarryConfig& cfg, const CarrySolution& sol);

    /**
     * @brief The bound on the 1 s change of the geometry-free phase at an elevation.
     * @param cfg            The carry settings (gf_elev_deg ascending lower edges, gf_max_m bounds).
     * @param elevation_deg  The satellite's elevation; below the first edge the first bound applies.
     * @return The bound (m).
     */
    double carryGfBound(const UserCarryConfig& cfg, double elevation_deg);

    /**
     * @brief The cadence's rule for the filter: under "network_epochs" the filter runs only at a network epoch, a time
     *        of week that is a multiple of the network's interval within @p tol.  Every other second is carried or, in
     *        an outage, gives no position; it never reaches the filter.
     * @param tow         Time of week (s).
     * @param interval_s  The network's interval (network.closed_loop.network_interval_s).
     * @param tol         Seconds within which @p tow is a multiple of the interval.
     * @return True at a network epoch.
     */
    bool isNetworkEpochTow(double tow, double interval_s, double tol);

    /// Why a satellite left the carry at one second (the exit counters' causes).
    enum class CarryBreak { None = 0, LossOfLock = 1, Gap = 2, GeometryFree = 3 };

    /// One satellite at one second, as the continuity test reads it.
    struct CarrySecond {
        std::string satellite;
        double      gf_m{ 0.0 };                                ///< lambda1 L1 - lambda2 L2 of its pair (m).
        bool        lli{ false };                               ///< A loss-of-lock bit of the slip mask on either carrier.
    };

    /// The continuity test's memory across seconds: run state of the engine (it lives across every anchor).
    struct CarryContinuity {
        std::map<std::string, std::pair<double, double>> prev_gf;   ///< Per satellite: (continuous s, GF in m) when last seen.
        std::map<std::string, double> last_break_s;                  ///< Per satellite: the time of its last break.
        std::map<std::string, double> elevation_deg;                 ///< Per satellite: its last model elevation (degrees).
        double    min_dt_s{ 0.0 };                                   ///< The smallest positive spacing of the seconds.
        double    prev_t_s{ -1.0 };                                  ///< The previous second's time (continuous s).
        long long gap_bridged{ 0 };                                  ///< Returns over a short gap kept continuous.
    };

    /// The continuity of one second.
    struct CarryContinuityStep {
        /// Satellites that stay in the anchors: seen without a break, or unseen and still within the bridge.
        std::set<std::string> continuing;
        /// Satellites seen this second with a break, and why.
        std::map<std::string, CarryBreak> breaks;
    };

    /**
     * @brief The continuity test of one second (the carry differences a satellite only while it holds).
     *
     * A seen satellite breaks on a loss-of-lock bit; on a first sighting or a return after more than
     * cfg.gap_bridge_max_s since it was last seen (a gap); or on a change of its geometry-free phase since it was last
     * seen over the bound at its elevation (@ref carryGfBound), times cfg.gf_bridge_factor when it returns after more
     * than 1.5 spacings (the bridge, counted in @c gap_bridged when it holds).  A satellite unseen this second continues
     * while its last sighting is within cfg.gap_bridge_max_s; with the bridge off (a bound at or under 1.5 spacings)
     * it leaves at the first second it is missing, as before.  The time of every break is kept for
     * @ref carryStartsAlive.
     *
     * @param c     The memory (updated).
     * @param cfg   The carry settings.
     * @param t_s   The second's time (continuous s).
     * @param seen  The satellites seen this second with the carry's pair.
     * @return The continuing satellites and the breaks.
     */
    CarryContinuityStep carryContinuityStep(CarryContinuity& c, const UserCarryConfig& cfg, double t_s,
                                            const std::vector<CarrySecond>& seen);

    /**
     * @brief Whether a satellite starts alive in an anchor at @p anchor_t_s, given its last break.
     *
     * An update applied late (its network epoch's records arrived after later seconds) builds its anchor at t_n.  A
     * satellite whose last break (loss of lock, a missing second, the geometry-free step) is after t_n was already
     * out of the old anchor, and differencing it from t_n would carry the slip: it starts out.  A break at or
     * before t_n is behind the anchor (the filter took the flag at t_n): it starts alive.
     *
     * @param break_t_s   The satellite's last break (continuous s).
     * @param anchor_t_s  The anchor's time (continuous s).
     * @param tol         Seconds within which the two times are one.
     * @return True when the satellite starts alive.
     */
    bool carryStartsAlive(double break_t_s, double anchor_t_s, double tol);

    /// @copybrief carryStartsAlive(double, double, double)  A satellite without a break so far starts alive.
    bool carryStartsAlive(const CarryContinuity& c, const std::string& satellite, double anchor_t_s, double tol);

    /// The two phase signals the carry combines for one satellite, with their ionosphere-free coefficients.
    struct CarryPair {
        std::string sig1, sig2;                                 ///< Phase codes, e.g. "L1C", "L2W".
        double      a1{ 0.0 }, a2{ 0.0 };                       ///< f1^2/(f1^2-f2^2) and -f2^2/(f1^2-f2^2).
        double      lambda1{ 0.0 }, lambda2{ 0.0 };             ///< Wavelengths (m).
    };

    /**
     * @brief The carry's pair of phase signals for a satellite, the first of a fixed list present in @p obs.
     *
     * GPS: L1C with L2W, L2L or L5Q; Galileo: L1C with L5Q or L7Q.  Other systems are not carried.
     *
     * @param obs  The satellite's observation.
     * @return The two codes, or empty strings when no pair is present.
     */
    std::pair<std::string, std::string> carryPairCodes(const RinexObservation& obs);

    /// One anchor: an epoch at which the filter ran, with what the carry needs of it.
    struct CarryAnchor {
        GnssTime        time{};                                 ///< The network epoch.
        double          t_s{ 0.0 };                             ///< Continuous GPS seconds of @ref time.
        Eigen::Vector3d x{ Eigen::Vector3d::Zero() };           ///< The filter's position after its update (ECEF, m).
        Eigen::Matrix3d P{ Eigen::Matrix3d::Zero() };           ///< Its covariance (m^2).
        double          zwd_m{ 0.0 };                           ///< The filter's zenith wet delay (m), held over the span.
        std::map<std::string, RinexObservation> obs;            ///< The anchor epoch's observations, by satellite.
        std::map<std::string, CarryPair>        pairs;          ///< The pair of each satellite carried.
        std::set<std::string>                   alive;          ///< Satellites still continuous since the anchor.
        Eigen::Vector3d last_x{ Eigen::Vector3d::Zero() };      ///< The last carried position (the next linearization).
        bool            has_last{ false };
        bool            held{ false };                          ///< The update's integer fix succeeded.
        std::map<std::string, CarryClock> clocks;               ///< The clock corrections the update used (carry.clock_each_second).
        std::map<std::string, bool>       own_clock;            ///< Per satellite: its last second took its own clock's motion.
    };

    /// The output of one second: an update, a carried position, or none.
    struct CarryOutputRow {
        int             week{ 0 };
        double          tow{ 0.0 };
        std::string     source{ "none" };                       ///< "update", "carry", "outage" or "none".
        double          anchor_tow{ -1.0 };                     ///< The anchor's time of week, -1 without one.
        double          span_s{ 0.0 };                          ///< Seconds since the anchor.
        int             n_alive{ 0 };                           ///< Satellites continuous since the anchor and seen now.
        int             n_used{ 0 };
        int             n_clocks{ 0 };
        Eigen::Vector3d x{ Eigen::Vector3d::Zero() };           ///< Position (ECEF, m); unset unless source is update or carry.
        double          sig_anchor_3d_m{ 0.0 };                 ///< sqrt(trace) of the anchor's covariance.
        double          sig_carry_3d_m{ 0.0 };                  ///< sqrt(trace) of the displacement's covariance.
        double          sig_3d_m{ 0.0 };                        ///< sqrt(trace) of their sum: the stated accuracy.
        std::string     dominant;                               ///< "anchor" or "carry": the larger of the two.
        double          pdop{ 0.0 };
        double          sigma0{ 0.0 };
        double          max_w{ 0.0 };
        std::string     marks;                                  ///< '|'-joined: low_sats, pdop, no_redundancy, outage.
        int             out_lli{ 0 }, out_gap{ 0 }, out_gf{ 0 }, out_residual{ 0 }, out_model{ 0 };  ///< Exits this second.
    };

    /// The header line of closed_loop_carry.csv (with its newline).
    extern const char* const kCarryTraceHeader;
    /// One row of closed_loop_carry.csv (with its newline).
    std::string formatCarryRow(const CarryOutputRow& r);

    /// One row of closed_loop_carry_spans.csv: a position carried from an older anchor to an update epoch.
    struct CarrySpanRow {
        int             week{ 0 };
        double          tow{ 0.0 };
        int             anchors_back{ 0 };                      ///< 1 = the previous update; 1 to 4, 6, 10, 20.
        double          anchor_tow{ 0.0 };
        double          span_s{ 0.0 };
        int             n_used{ 0 };
        Eigen::Vector3d x_carry{ Eigen::Vector3d::Zero() };
        Eigen::Vector3d x_update{ Eigen::Vector3d::Zero() };
        double          sig_carry_3d_m{ 0.0 };                  ///< Of the displacement alone.
        double          sig_anchor_3d_m{ 0.0 };
        double          sig_update_3d_m{ 0.0 };
    };
    /// The header line of closed_loop_carry_spans.csv (with its newline).
    extern const char* const kCarrySpanTraceHeader;
    /// One row of closed_loop_carry_spans.csv (with its newline).
    std::string formatCarrySpanRow(const CarrySpanRow& r);

    /// Run-end counters of the cadence and the carry.
    struct CarryCounters {
        long long seconds{ 0 };            ///< Observation epochs submitted.
        long long updates{ 0 };            ///< Network epochs at which the filter ran and re-anchored.
        long long update_refused{ 0 };     ///< Network epochs at which processEpoch returned false (no new anchor).
        long long carried{ 0 };            ///< Seconds with a carried position.
        long long no_anchor{ 0 };          ///< Seconds before the first update.
        long long outage_seconds{ 0 };     ///< Seconds past outage_after_s.
        long long outage_entries{ 0 };     ///< Edges into an outage.
        long long outage_exits{ 0 };       ///< Edges out of one (an update after it).
        long long not_solved{ 0 };         ///< Seconds with an anchor but too few rows.
        long long mark_low_sats{ 0 }, mark_pdop{ 0 }, mark_no_redundancy{ 0 };
        long long exit_lli{ 0 }, exit_gap{ 0 }, exit_gf{ 0 }, exit_residual{ 0 };
        long long model_failed{ 0 };       ///< Satellite-seconds whose model failed (not an exit).
        long long dominant_anchor{ 0 }, dominant_carry{ 0 };
        long long span_rows{ 0 };
        long long late_updates{ 0 };       ///< Updates applied after later seconds (a handover that waits).
        long long gap_bridged{ 0 };        ///< Satellite returns over a short gap kept continuous (the bridge).
        long long refused_seconds{ 0 };    ///< Seconds the whole-solve test refused (latched to the next update).
        long long refused_by_sigma0{ 0 };  ///< Edges into a refusal by sigma0 ...
        long long refused_by_rows{ 0 };    ///< ... and by the rows the residual test removed.
        long long refused_exits{ 0 };      ///< Edges out of one (the update that re-anchors).
        long long anchor_broken_after{ 0 };///< Satellites of a late anchor left out: a break after its time.
        /// The output's step at each change of anchor (m, 3D): the first position from the new anchor less the
        /// old anchor's carry of the same second.  Split by the new anchor's update: float, or held (fixed).
        std::vector<double> step_float_m, step_held_m;
        long long step_unmeasured{ 0 };    ///< Changes of anchor whose old carry of that second did not solve.
        /// The wire's wander term (network.closed_loop.carry.wander_term), over every carry solve (the carry, the span
        /// trace and the step at a change of anchor): rows that took a token, those of them above the floor (widened),
        /// rows whose record carried none, the largest token taken (m) and each satellite's last token (m, bare rms).
        long long wander_rows{ 0 }, wander_rows_above{ 0 }, wander_rows_none{ 0 };
        double    wander_max_m{ 0.0 };
        std::map<std::string, double> wander_last_m;
        /// The clocks of every second (network.closed_loop.carry.clock_each_second), over the carried seconds: rows that
        /// took their satellite's own motion, rows with their system's common part, rows as by default; the changes of a
        /// satellite from its own motion to either of the others and back within an anchor's span; and the largest motion
        /// of a satellite less its system's common part (m).
        long long clock_own{ 0 }, clock_common{ 0 }, clock_default{ 0 };
        long long clock_lost{ 0 }, clock_back{ 0 };
        double    clock_max_m{ 0.0 };
    };

    /// The carry's run state in the engine (network.closed_loop.cadence "network_epochs").
    struct UserCarryState {
        /// The carry's anchors, newest first: one, or the last 21 with carry.trace_spans (kSpanAnchorsBack).  Run
        /// state, not epoch context: an anchor lives across the seconds of its span.
        std::deque<CarryAnchor> anchors;
        /// The run-end counters of the cadence and the carry.
        CarryCounters counters;
        /// The continuity test's memory across seconds: each satellite's last sighting and geometry-free phase, its last
        /// break (an anchor at t_n starts alive only the satellites without a break after t_n), its last elevation,
        /// the spacing of the seconds.
        CarryContinuity cont;
        /// The cadence is past outage_after_s since its last anchor (an edge counter on both sides).
        bool in_outage{ false };
        /// The whole-solve test refused a second since the last anchor: every second until the next update is refused
        /// (an edge counter on both sides).
        bool refused{ false };
        /// The last row written gave a position (an update or a carried second).
        bool last_had_position{ false };
        /// At a change of anchor: a copy of the old anchor, kept until the first position from the new one, whose
        /// carry of that second gives the output's step (run-end only; continuity breaks still reach it).
        std::optional<CarryAnchor> step_old;
        /// closed_loop_carry.csv and closed_loop_carry_spans.csv ("network_epochs" only).
        std::ofstream trace, span_trace;
    };

    /// Run state of the user's cadence (network.closed_loop.cadence): what decides which epochs the filter runs.
    struct UserCadenceState {
        /// The cadence and carry settings (network.closed_loop.cadence, carry.*); null before initialize.
        std::shared_ptr<const UserCarryConfig> config;
        /// The observation epochs since the last one handed to the filter, with their pending flags ("network_epochs").
        ObsEpochBuffer buffer;
        /// The every_epoch guard: the previous epoch's time and whether its one warning has gone out.
        double guard_prev_s{ -1.0 };
        bool guard_warned{ false };
    };

}  // namespace GnssProcessor
