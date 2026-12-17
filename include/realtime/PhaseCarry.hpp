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
 * evaluated at both ends with the store as it stands now, so a correction that changed between them cancels too.
 * The carry is anchored, never chained from second to second, and never feeds the filter.
 *
 * This header holds the parts that need no engine: the rows and the weighted least-squares solve with its residual
 * test, the geometry-free bound by elevation, the per-second output row and the run-end counters.  The engine's seam
 * (RealTimeEngineCarry.cpp) builds the rows from its model.
 */

#include "common/GnssTypes.hpp"
#include "config/UserCarryConfig.hpp"
#include "rinex/RinexParser.hpp"

#include <Eigen/Dense>
#include <map>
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
     * @brief The bound on the 1 s change of the geometry-free phase at an elevation.
     * @param cfg            The carry settings (gf_elev_deg ascending lower edges, gf_max_m bounds).
     * @param elevation_deg  The satellite's elevation; below the first edge the first bound applies.
     * @return The bound (m).
     */
    double carryGfBound(const UserCarryConfig& cfg, double elevation_deg);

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
        int             anchors_back{ 0 };                      ///< 1 = the previous update, up to 4.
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
    };

}  // namespace GnssProcessor
