#pragma once
/**
 * @file StationPlaceTest.hpp
 * @brief One epoch's own word on whether a station stands somewhere else than at its held coordinate
 *        (@c network.station_verdict_place_test): the test an adoption needs, a pure function of the epoch's rows.
 *
 * A station-user (network/qc/StationReturn.hpp) that has settled states its position to 2 mm, from an hour of epochs
 * taken as independent.  They are not: a satellite's error lasts for many of them, and a slanted atmosphere looks like
 * a move for as long as it stands.  This test asks one epoch, and takes the size of the error from that same epoch.
 *
 * **The question.**  Do the epoch's held phases fit another place better than the held coordinate, by more than their
 * own misfit explains?  The rows are the ionosphere-free phases of the satellites whose integers are held on two bands.
 * Free beside the place, because each of them can look like a move:
 * - the receiver clock of each constellation,
 * - the wet delay and its two horizontal gradients (north, east),
 * - the height (only a horizontal move is adopted).
 *
 * **The statistic.**  With SSE_0 the weighted sum of squares at the held coordinate and SSE_1 the one with the
 * horizontal place free, F = ((SSE_0 - SSE_1) / 2) / (SSE_1 / dof) follows F(2, dof) when the station stands at its held
 * coordinate and the rows' errors are independent between satellites with variances in the stated proportions.  Their
 * common size is not needed: it is SSE_1 / dof, the epoch's own.  With two numerator degrees of freedom the chance of a
 * larger F has a closed form, (SSE_1 / SSE_0)^(dof / 2).
 *
 * **The level** is @ref kStationPlaceLevel, stated and not fitted to any day.  With too few satellites to leave a degree
 * of freedom the test says nothing (@ref StationPlaceReading::read false): no evidence is not evidence of a move.
 */

#include "common/GnssTypes.hpp"

#include <Eigen/Dense>

#include <vector>

namespace GnssProcessor {

struct ConsumerSatRow;   // realtime/ConsumerSatTrace.hpp

/// The chance at which one reading of a station at its held coordinate says "moved".
inline constexpr double kStationPlaceLevel = 0.001;

/// One satellite's row of the test: its ionosphere-free phase against the model at the held coordinate.
struct StationPlaceRow {
    System system{};          ///< Its constellation (one receiver clock each).
    double misfit_m = 0.0;    ///< Observed minus modelled at the held coordinate; the receiver clock and the like left in (m).
    double azim_deg = 0.0;    ///< Azimuth (deg).
    double elev_deg = 0.0;    ///< Elevation (deg).
    double mf_wet = 0.0;      ///< Wet mapping function.
    double var_m2 = 0.0;      ///< Its stated variance (m^2); only the proportions between the rows matter.
};

/// What the test read from one epoch.
struct StationPlaceReading {
    bool   read = false;      ///< A degree of freedom was left and the geometry separates the place from the free quantities.
    int    n = 0;             ///< Satellites.
    int    dof = 0;           ///< Degrees of freedom with the place free.
    double chance = 1.0;      ///< The chance of so large a statistic at the held coordinate (1 when not read).
    double scale = 0.0;       ///< The epoch's error over the stated one, sqrt(SSE_1 / dof).
    Eigen::Vector2d move_en{Eigen::Vector2d::Zero()};    ///< The epoch's own estimate of the move, east and north (m).
    Eigen::Vector2d sigma_en{Eigen::Vector2d::Zero()};   ///< Its sigma at the epoch's own scale (m).

    /// @return True when the reading says "moved" at @ref kStationPlaceLevel.
    bool moved() const { return read && chance < kStationPlaceLevel; }
};

/**
 * @brief The test's rows from the station-user's per-satellite readout: each constellation's reference satellite and the
 *        satellites held to it on two bands, the slant ionosphere eliminated between the two.  A constellation with no
 *        held satellite beside its reference has no row.
 * @param rows       The engine's rows of the epoch (@c RealTimeEngine::consumerSatRows), a satellite's rows together.
 * @param offset_enu The engine's position minus the held coordinate, east, north, up (m).
 */
std::vector<StationPlaceRow> stationPlaceRows(const std::vector<ConsumerSatRow>& rows, const Eigen::Vector3d& offset_enu);

/**
 * @brief The test (the file comment).
 * @param rows One epoch's rows.
 * @return The reading.
 */
StationPlaceReading stationPlaceTest(const std::vector<StationPlaceRow>& rows);

}  // namespace GnssProcessor
