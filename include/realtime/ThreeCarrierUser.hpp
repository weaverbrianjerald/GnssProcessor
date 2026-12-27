#pragma once
/**
 * @file ThreeCarrierUser.hpp
 * @brief The user's three-carrier test (@c estimation.cycle_slip.three_carrier_m): its run state.
 *
 * The combination, the arc state, the result and the counters are the network's (network/slip/ThreeCarrier.hpp).  The
 * engine's stages are in src/core/realtime/RealTimeEngineThreeCarrier.cpp.
 */

#include "network/qc/CrossSectionTest.hpp"
#include "network/slip/ThreeCarrier.hpp"

#include <map>
#include <string>

namespace GnssProcessor {

/// Run state of the test at the user.
struct ThreeCarrierUserState {
    std::map<std::string, ThreeCarrierArc> arcs;   ///< Satellite -> arc state (the network's type).
    /// The small cross-section pool of the cold form: the last epochs' candidate steps less the flagged ones, satellite
    /// by satellite.
    CrossSectionSmallPool small_pool;
    ThreeCarrierCounters counters;                 ///< Run counters.
    long long epoch_idx{ 0 };                      ///< Processed-epoch index.
};

} // namespace GnssProcessor
