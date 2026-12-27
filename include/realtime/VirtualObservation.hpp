#pragma once
/**
 * @file VirtualObservation.hpp
 * @brief What the user engine predicts for a receiver at its place that has no clock error, no bias and no noise
 *        (@c RealTimeEngine::predictObservations, card VRS).
 */

#include <map>
#include <string>

namespace GnssProcessor {

/// One satellite of an epoch, predicted at the engine's a priori position.
struct PredictedSatellite {
    std::string sat;                 ///< Satellite identifier.
    double elevation_deg{ 0.0 };     ///< Elevation at the place (degrees).
    bool integer{ false };           ///< Every phase predicted carries a bias that the stream marks as an integer.
    bool has_ionosphere{ false };    ///< The network's slant ionosphere is in the values.  Without it no value is given.
    double leverage{ 0.0 };          ///< Leverage of the ionosphere surface at the place.
    double ionosphere_m{ 0.0 };      ///< The slant ionosphere used (m on GPS L1; its level is the constellation's own).
    std::map<std::string, double> value_m;        ///< Signal -> predicted observable (m), code and phase.
    /// Phase signal -> the part of the value that comes from the network's stream and its ionosphere (m): the phase
    /// bias, the clock and the ionosphere, with the signs they have in the value.  Its steps are the network's.
    std::map<std::string, double> correction_m;
};

}  // namespace GnssProcessor
