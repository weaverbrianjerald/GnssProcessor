#pragma once
/**
 * @file PatchModel.hpp
 * @brief The values of a stop as one model: the stations' displacements, the satellites' parts, the wet delay's growth and
 *        the arcs that slipped (the model behind math/PatchScan.hpp).
 *
 * An arc's value over the stop is the change of its ionosphere-free phase less what the clocks, the orbits and the known wet
 * delay explain:
 *
 *     value(s, j) = design(s, j) . x(s) + offset(s, constellation of j) + part(j) + (growth(s) + own(s)) mapping(s, j) + noise,
 *
 * with x the displacement of station s (east, north, up of the station) and design the change of the value with it.  The
 * unknowns that are not asked about are averaged out:
 *   - the offset of a station and constellation is free;
 *   - a satellite's part (its clock and orbit over the stop) is common to all stations, and small.  Its spread is read from
 *     the parts themselves; a satellite far off counts for less (Student);
 *   - the wet delay grew by an amount of each station's own and by one it shares with the stations near by;
 *   - an arc that slipped is left out, up to @ref kPatchSlips a station: the arcs that explain most by it.
 *
 * What is left of a station are three numbers a(s), and of a pair of stations a 3 x 3 matrix B(s, t), so that the displacement x
 * common to a set of stations solves (sum of B over the set) x = (sum of a), whatever the set.
 */

#include <Eigen/Dense>

#include <vector>

namespace GnssProcessor {

/// Most arcs of one station taken as slipped.
inline constexpr int kPatchSlips = 2;
/// What a slipped arc costs (ln): about one arc in 400.
inline constexpr double kPatchSlipPrice = 6.0;

/// One arc's value over the stop.
struct PatchArc {
    int             station{0};         ///< Index into @ref PatchInput::position.
    int             satellite{0};       ///< Any number that is the satellite's own, 0 and up.
    int             constellation{0};   ///< Any number that is the constellation's own.
    double          value_m{0.0};       ///< The value (m), the known wet delay's change taken out.
    Eigen::Vector3d design{Eigen::Vector3d::Zero()};   ///< Its change with the station's displacement east, north and up (m per m).
    double          mapping{1.0};       ///< The wet mapping function at the end of the stop.
    double          sigma_m{0.0};       ///< The arc's own noise (m, one sigma); a scale common to all is read.
};

/// The values of a stop.
struct PatchInput {
    std::vector<Eigen::Vector3d> position;   ///< The stations, Earth-fixed (m).
    std::vector<PatchArc>        arcs;       ///< In any order.
    double                       length_s{0.0};   ///< The stop's length.
};

/// One station's arcs.
struct PatchStation {
    std::vector<int> satellite;     ///< Per arc.
    Eigen::VectorXd  value, sigma, mapping;
    Eigen::MatrixXd  design;        ///< Arcs x 3.
    Eigen::MatrixXd  offsets;       ///< Arcs x constellations of the station: 1 where the arc is of it.
    Eigen::VectorXd  weight;        ///< Per arc: 1, or less for one that stands off.
    int              dof{0};        ///< Arcs less offsets less the three numbers of a displacement.
    bool             counts{false};   ///< Takes part: enough arcs, and what is left of them fits with up to @ref kPatchSlips slipped.
    Eigen::MatrixXd  precision;     ///< The inverse covariance of the values, their offsets taken out.
};

/// The model of a stop.
struct PatchModel {
    std::vector<PatchStation> station;
    std::vector<std::vector<int>> nearest;      ///< Per station, all stations by distance, itself first.
    Eigen::MatrixXd  distance_m;                ///< Between the stations.
    std::vector<int> constellation;             ///< Per satellite.
    int              constellations{0};
    // The noise.
    double          growth_m{0.0}, floor_m{0.0};   ///< The wet delay's own growth and a station's floor across, for the stop's length.
    double          scale{1.0};                 ///< The factor on the arcs' variances.
    double          part_spread_m{0.0};         ///< The spread of the satellites' parts (one sigma).
    Eigen::VectorXd part_weight;                ///< Per satellite: about 1, or less for one far off.
    Eigen::MatrixXd shared_growth_information;  ///< Inverse covariance of the growth that near stations share.
    // Averaged (patchAverage).
    Eigen::LDLT<Eigen::MatrixXd> others;        ///< The information of parts and shared growths.
    Eigen::MatrixXd others_inverse;
    Eigen::MatrixXd coupling;                   ///< (3 stations) x (parts, shared growths).
    Eigen::VectorXd others_rhs;
    Eigen::MatrixXd a;                          ///< Stations x 3.
    Eigen::MatrixXd B;                          ///< (3 stations) x (3 stations).

    int stations() const { return static_cast<int>(station.size()); }
    int satellites() const { return static_cast<int>(constellation.size()); }
};

/// A set of stations, one entry a station.
using PatchSet = std::vector<char>;

/// The displacements of some sets that moved alike, with the satellites' parts and the shared growths beside them.
struct PatchSolution {
    Eigen::MatrixXd x;          ///< Sets x 3 (east, north, up; m).
    Eigen::MatrixXd covariance; ///< (3 sets) x (3 sets) (m^2).
    Eigen::VectorXd part_m;     ///< Per satellite.
    Eigen::VectorXd growth_m;   ///< Per station.
};

/// One station's values against known parts and growths, ready to be asked for any displacement.
struct PatchAsked {
    Eigen::VectorXd value;      ///< Per arc.
    Eigen::MatrixXd held;       ///< Inverse covariance with the offsets taken out.
    Eigen::MatrixXd free;       ///< The same with a displacement of the station's own taken out as well.
};

/**
 * @brief The model of a stop with nothing read yet: the arcs by station, the distances, the noise for the stop's length.
 * @param in The values.
 * @return The model; a station with too few arcs does not count.
 */
PatchModel patchModel(const PatchInput& in);

/**
 * @brief Finds the arcs that slipped, beside a displacement of every station's own and satellites' parts all but free.
 * @param m Written: the arcs' weights, the scale, which stations count, the satellites far off.
 */
void patchScreen(PatchModel& m);

/// @brief Averages out all but the displacements (the members from @c others to @c B).
void patchAverage(PatchModel& m);

/**
 * @brief The displacements of sets that moved alike; every other station is at rest.
 * @param m        The averaged model.
 * @param sets     The sets, without a station in common.
 * @param opened_m The sigma a displacement has before it is read (m).
 * @return The displacements with what goes with them.
 */
PatchSolution patchSolve(const PatchModel& m, const std::vector<PatchSet>& sets, double opened_m);

/**
 * @brief Reads the noise beside a solution: arcs that stand off, the scale, the spread of the satellites' parts.
 * @param m    Written; to be averaged again.
 * @param sets The sets that moved alike.
 */
void patchReweigh(PatchModel& m, const std::vector<PatchSet>& sets);

/**
 * @brief The same beside a displacement of every station.
 * @param m            Written; to be averaged again.
 * @param displacement Stations x 3 (east, north, up; m).
 */
void patchReweighBeside(PatchModel& m, const Eigen::MatrixXd& displacement);

/// @brief One station's values against the parts and growths of a solution.
PatchAsked patchAsk(const PatchModel& m, const PatchSolution& s, int station);

/// @brief -2 ln of a station's values at displacement @p x, with up to @ref kPatchSlips arcs slipped at their price.
double patchCostAt(const PatchStation& s, const PatchAsked& q, const Eigen::Vector3d& x);

/// @brief The same at the displacement that suits the station best.
double patchCostFree(const PatchAsked& q);

}  // namespace GnssProcessor
