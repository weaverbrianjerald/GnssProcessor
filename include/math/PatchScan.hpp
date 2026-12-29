#pragma once
/**
 * @file PatchScan.hpp
 * @brief Which stations moved alike during a stop, and which were at rest: neighbours asked together.
 *
 * One station's values over a stop of an hour do not show a move of 5 cm: the satellites' own parts hide it.  Its neighbours
 * see the same parts.  Read together (math/PatchModel.hpp) a station at rest is known to 5 to 7 mm across, and nobody has to say
 * which stations belong together or which side of a network moved.
 *
 * ## The rule
 *
 * 1. **The scan.**  Every station with its k nearest, for every k, is asked whether they moved alike: what a common displacement
 *    takes off the values' weighted squares.  The best patches are improved station by station, the best of them is taken out,
 *    and the scan is repeated.
 * 2. **The price.**  A set pays for its choice: a centre and a number (2 ln N) and the three numbers of a displacement; ln N for
 *    each station of the patch that did not go along; ln N and ln(1 / level) for each station outside it that did.  It has to be
 *    worth more than that by ln(1 / level), and still without any one of its stations: no single station makes a group.
 * 3. **The groups.**  Stations of the same sets are a group.  Two groups that are not shown to be further apart than
 *    @ref kPatchToleranceM are one.
 * 4. **The side at rest.**  With a displacement for every group, the one that stands at zero by the satellites' parts is at rest:
 *    Student's t in three dimensions, the satellites' degrees of freedom.  A group moved when the answers that hold it at rest have
 *    together less than the level of the weight, and its displacement from the group at rest is shown to be over the tolerance and
 *    is known to within it.
 * 5. **The stations.**  Of a group that moved, each station has to say so by its own values, with the odds of its nearest
 *    neighbours, by ln(N / level), up to two slipped arcs allowed on both sides; must not ask for another displacement; and must have
 *    another such station of its group within @ref kPatchNeighbourM.  Fewer than the least group inside the patch: nobody.
 *
 * ## What it does not see
 *
 * A station that moved alone.  A network whose stations are far apart: there is nobody near to share an error or to contradict it.
 * A field of displacements that falls off with distance is read in part, each group with one displacement.
 */

#include "math/PatchModel.hpp"

#include <Eigen/Dense>

#include <cstdint>
#include <vector>

namespace GnssProcessor {

/// A displacement under this puts no integer in doubt and is not asked about (m): a fifth of a narrow-lane cycle.
inline constexpr double kPatchToleranceM = 0.02;
/// A neighbour is within this (m), the distance over which the model lets the wet delay's growth be shared.
inline constexpr double kPatchNeighbourM = 1.0e6;
/// The nearest stations asked for a station's odds.
inline constexpr int kPatchNear = 5;

/// What a group was found to be.
enum class PatchVerdict : std::uint8_t {
    AtRest,      ///< The likeliest group at rest.
    Moved,       ///< It moved, and stations of it are named.
    SideOpen,    ///< It may as well be the one at rest.
    Small,       ///< Its displacement is not shown to be over the tolerance.
    NotKnown,    ///< Its displacement is not known to within the tolerance.
    FewStations, ///< Too few of its stations say so themselves.
};

/// @return The verdict's name for the events.
const char* patchVerdictName(PatchVerdict v);

/// Why a station of a group that moved is named or not.
enum class PatchStationVerdict : std::uint8_t {
    Moved,          ///< It moved with its group.
    OwnValues,      ///< Its own values do not say so by enough.
    OtherMove,      ///< Its own values ask for another displacement.
    NoNeighbour,    ///< No other station of the group that says so is near.
    Group,          ///< Its group is not taken as moved.
};

/// @return The verdict's name for the events.
const char* patchStationVerdictName(PatchStationVerdict v);

/// Stations that moved alike.
struct PatchGroup {
    PatchSet        stations;
    Eigen::Vector3d move{Eigen::Vector3d::Zero()};    ///< East, north, up from the group at rest (m); zero for that one.
    double          sigma_across_m{0.0};              ///< The larger sigma of it across.
    double          rest_weight{0.0};                 ///< The weight of the answer that holds it at rest (all together 1).
    double          beyond{0.0};                      ///< Sigmas by which the displacement is over the tolerance.
    PatchVerdict    verdict{PatchVerdict::AtRest};
};

/// One station of a group that is not the one at rest.
struct PatchStationRead {
    int                 station{-1};
    int                 group{-1};       ///< Index into @ref PatchReading::groups.
    double              evidence{0.0};   ///< ln of how much likelier the group's displacement is than rest, by its own values.
    double              odds{0.0};       ///< ln of its nearest neighbours' odds.
    double              other{0.0};      ///< What a displacement of its own would take off the squares beside the group's.
    PatchStationVerdict verdict{PatchStationVerdict::Group};
};

/// What was read.
struct PatchReading {
    int    stations{0};             ///< Stations that took part.
    int    arcs{0};                 ///< Their arcs.
    double part_spread_m{0.0};      ///< The spread of the satellites' parts.
    int    dof{0};                  ///< The satellites' degrees of freedom.
    double needed{0.0};             ///< What a station's evidence and odds have to reach.
    std::vector<PatchGroup>       groups;   ///< The one at rest first; one alone when nothing was found.
    std::vector<PatchStationRead> read;     ///< The stations of the others.
};

/**
 * @brief Reads a stop.
 * @param in    The values.
 * @param level The chance of a wrong answer accepted at each step (above 0, below 1).
 * @param least The fewest stations that make a group (2 or more).
 * @return The groups and the stations; nobody named with fewer than two groups.
 */
PatchReading patchScan(const PatchInput& in, double level, int least);

/**
 * @brief By how many sigmas @p x lies outside the ball of radius @p radius_m (0 inside).
 * @param x          A displacement.
 * @param covariance Its covariance.
 * @param radius_m   The radius.
 * @return The distance to the nearest point of the ball in the measure of the covariance.
 */
double patchBeyond(const Eigen::Vector3d& x, const Eigen::Matrix3d& covariance, double radius_m);

}  // namespace GnssProcessor
