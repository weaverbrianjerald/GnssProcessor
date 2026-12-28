#pragma once
/**
 * @file FastSolve.hpp
 * @brief The fast solve: the satellite clocks of one epoch from every station's data rows, with the nearly constant
 *        parameters held at the values of an earlier network solve.
 *
 * ### What is solved and what is held
 *
 *  - **Solved, for this epoch alone:** every satellite clock, every receiver clock, one slant ionosphere per line of
 *    sight.  They are free: nothing links them to the epoch before.
 *  - **Known to within a variance:** the held values of the station.  A line of sight's own (its ambiguities, its phase
 *    colour) enter with one joint covariance: the solve knows an ambiguity and the colour that stands on it better
 *    together than each by itself.  A value of the whole station (wet delay, inter-system bias, receiver biases,
 *    position) enters with its own variance.  An ambiguity of a young arc therefore says little, and does not pull the
 *    clock by its error.
 *  - **Held as they are:** the satellites' phase and code biases.  Their error is common to all stations, and a clock
 *    solved with them carries it; no weight here could tell the two apart.
 *
 * ### How
 *
 * A line of sight has few rows (two per signal).  What is known to within a variance goes into the rows' covariance,
 * the ionosphere is eliminated, and what is left reads the satellite's clock, the receiver's clock and the station's
 * values (@ref reduceStation).  The station's own unknowns are eliminated next, a dozen at most; the rest is a small
 * normal matrix over the satellites the station sees.  The sum over the stations is one matrix over the satellites
 * (@ref solveClocks), and the station's own values follow from the clocks (@ref stationStates).
 *
 * The stations are independent of each other but for the sum, so @ref reduceStation and @ref stationStates may run in
 * parallel.
 *
 * ### The level
 *
 * The rows see clock differences only: a shift of every clock is a shift of every receiver clock.  The solve takes the
 * clocks whose mean change from the held ones is zero, so the stream does not step where the held values change.  The mean
 * is weighted by what the rows know of each clock, so a satellite known by its codes only does not move the others.
 * Satellites that no common station links to the rest have a level of their own, set the same way.
 */

#include <Eigen/Cholesky>
#include <Eigen/Core>

#include <utility>
#include <vector>

namespace GnssProcessor {

namespace FastSolve {

/// @brief One data row, everything held already taken off its innovation.
struct Row {
    double y{0.0};             ///< The innovation at the held values (m).
    double w{0.0};             ///< Its weight, positive.
    double clock{0.0};         ///< Partial of the satellite clock.
    double receiver{1.0};      ///< Partial of the receiver clock.
    double iono{0.0};          ///< Partial of the slant ionosphere.
    std::vector<std::pair<int, double>> own;    ///< The line of sight's held states it reads: index, partial.
    std::vector<std::pair<int, double>> wide;   ///< The station's held values it reads: index, partial.
};

/// @brief One line of sight.
struct LineOfSight {
    int    clock{-1};                ///< The satellite's place among the clocks.
    Eigen::MatrixXd cov;             ///< Covariance of its held states among each other (m^2); zero: held exactly.
    std::vector<Row> rows;           ///< Its rows.
};

/// @brief One station's epoch.
struct Station {
    std::vector<double> wide_var;    ///< Variance of each of the station's held values (m^2); zero: held exactly.
    std::vector<LineOfSight> los;    ///< Its lines of sight.
};

/// @brief What a station says about the satellite clocks, its own unknowns eliminated.
struct StationNormals {
    std::vector<int> clock;          ///< The clock of each line of sight, in the station's order.
    Eigen::MatrixXd  N;              ///< Normals over them.
    Eigen::VectorXd  u;              ///< Right-hand side.
    Eigen::MatrixXd  coupling;       ///< Lines of sight by the station's own unknowns (receiver clock first).
    Eigen::LDLT<Eigen::MatrixXd> own;   ///< The factor of the own unknowns' normals.
    Eigen::VectorXd  own_u;          ///< Their right-hand side.
    bool             used{false};    ///< The station has a row and its receiver clock is determined.
};

/// @brief The satellite clocks.
struct Clocks {
    Eigen::VectorXd   change;        ///< Change of each clock from its held value (m); 0 where not solved.
    Eigen::VectorXd   sigma;         ///< Its standard deviation against the level, the weighted mean (m); 0 where not solved.
    std::vector<char> solved;        ///< Some station has a row on the satellite.
    bool              ok{false};     ///< At least two clocks were solved and the matrix could be factored.
};

/// @brief One station's own values at the solved clocks.
struct StationStates {
    double receiver{0.0};            ///< Change of the receiver clock (m).
    std::vector<double> wide;        ///< Change of each of the station's held values (m).
    std::vector<double> iono;        ///< Per line of sight: the slant ionosphere (m, on the partial's band).
    std::vector<Eigen::VectorXd> own;   ///< Per line of sight: the change of each of its held states (m).
    std::vector<double> chi2;        ///< Per line of sight: the squared length of its whitened residuals.
    std::vector<int>    freedom;     ///< Per line of sight: its rows less its ionosphere.
    std::vector<std::vector<double>> residual;   ///< Per line of sight and row (m).
};

/**
 * @brief What one station's rows say about the satellite clocks.
 * @param s The station's epoch.
 * @return Its normals over the clocks it sees; not @c used when it has no row.
 */
StationNormals reduceStation(const Station& s);

/**
 * @brief The satellite clocks from every station's normals.
 * @param stations  The stations' normals (one not @c used is passed over).
 * @param n_clocks  Number of clocks.
 * @return The clocks.
 */
Clocks solveClocks(const std::vector<StationNormals>& stations, int n_clocks);

/**
 * @brief A station's own values and residuals at the solved clocks.
 * @param s The station's epoch.
 * @param n What @ref reduceStation returned for it.
 * @param c The clocks.
 * @return Its values; empty when the station was not @c used.
 */
StationStates stationStates(const Station& s, const StationNormals& n, const Clocks& c);

}  // namespace FastSolve

}  // namespace GnssProcessor
