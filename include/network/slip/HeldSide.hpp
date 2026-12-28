#pragma once
/**
 * @file HeldSide.hpp
 * @brief Which of two sides of a network moved during a stop: the side that stays held, or the stations named against it.
 *
 * After a stop the held integers show that some stations moved against the others.  They cannot say which side it was: the
 * satellites' clocks take up what is common.  The IF-phase slip test's values over the stop can, because they compare every
 * station with the satellites' own clocks and orbits.  One station by itself has 3 to 5 degrees of freedom and is read from
 * about 10 cm on; all stations of a side together are read to some millimetres.
 *
 * ## The fit
 *
 * Over every arc of the held side, the change of the slant wet delay taken out of the value (IfPhaseSlipDetector::setWetDelay):
 *
 *     value(i, j) = -e(i, j) . d + offset(i, constellation of j) + part(j) + noise,
 *
 * with d a displacement common to the side in Earth-fixed axes and e the unit vector from the station to the satellite.  The
 * offset takes the station's reference satellite out.  The satellite's part (its clock and orbit over the stop) is noise with
 * a spread of its own, common to all stations, and that spread is read from the parts themselves.  Left free it would give away
 * what a regional network knows of d; left out it would make an error common to all stations look like a move.  Arcs that
 * slipped are weighed down by their distance from the rest.  The covariance of d adds the scatter between the stations, each with
 * the residuals it has when it is left out, and the spread of the satellites; its degrees of freedom are the fewer of the
 * stations' and the satellites'.
 *
 * ## The question
 *
 * A station named with the displacement b against the held side leaves two answers: the held side is at rest, or it moved by -b.
 * @ref GnssProcessor::heldSideLogRatio "heldSideLogRatio" says how much likelier the first is than the second (Student's t in
 * three dimensions).  Compared with each other, not each by itself: a side at rest is off by its few millimetres, and that alone
 * must not reject an answer that is far better than the other.
 */

#include <Eigen/Dense>

#include <string>
#include <vector>

namespace GnssProcessor {

/// One arc's value over the stop.
struct HeldSideValue {
    int             station{-1};                      ///< The station (index into the run's roster).
    std::string     sat;                              ///< The satellite ("G05").
    double          value_m{0.0};                     ///< The slip test's value over the stop (m), the wet delay's change out.
    Eigen::Vector3d los{Eigen::Vector3d::Zero()};     ///< Unit vector from the station to the satellite, Earth-fixed.
    double          elev_map{1.0};                    ///< The noise's elevation map (@c ifElevMap).
};

/// The held side's common displacement.
struct HeldSideFit {
    bool            solved{false};                    ///< False with too few arcs, stations or satellites: nothing can be asked.
    Eigen::Vector3d move_m{Eigen::Vector3d::Zero()};  ///< The displacement, Earth-fixed (m).
    Eigen::Matrix3d cov{Eigen::Matrix3d::Zero()};     ///< Its covariance (m^2).
    int             dof{0};                           ///< Degrees of freedom.
    double          sat_spread_m{0.0};                ///< The spread of the satellites' parts (m, one sigma).
    int             stations{0};                      ///< Stations in the fit.
    int             arcs{0};                          ///< Arcs in the fit.
};

/**
 * @brief The common displacement of the stations of @p values.
 *
 * A station takes part with every constellation of which it has two satellites or more.
 * @param values The arcs of the held side.
 * @return The fit; not solved below two degrees of freedom.
 */
HeldSideFit heldSideFit(const std::vector<HeldSideValue>& values);

/**
 * @brief log10 of how much likelier "the held side is at rest" is than "it moved by @p moved_by_m".
 * @param fit        A solved fit.
 * @param moved_by_m The move of the other answer, Earth-fixed (m).
 * @return Above 0: at rest is the likelier answer.  0 for a fit that is not solved.
 */
double heldSideLogRatio(const HeldSideFit& fit, const Eigen::Vector3d& moved_by_m);

}  // namespace GnssProcessor
