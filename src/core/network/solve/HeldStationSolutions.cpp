/**
 * @file HeldStationSolutions.cpp
 * @brief The hold of every station's local solution right after the solve (see the header).
 */

#include "network/solve/HeldStationSolutions.hpp"

#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "network/solve/Estimator.hpp"

#include <Eigen/Core>

namespace GnssProcessor {

void networkHoldStationSolutions(NetworkRun& run, const NetworkEpoch& ep) {
    if (ep.solve.x_s.size() == 0 || ep.solve.x_s.size() != run.engines.est.numShared()) return;
    // ---- From the run and the epoch ----
    NetworkEstimator& est = run.engines.est;     // written: its held station solutions
    const Eigen::VectorXd& x_s = ep.solve.x_s;
    // ---- End of the bindings ----
    est.holdStationSolutions(x_s);
}

}  // namespace GnssProcessor
