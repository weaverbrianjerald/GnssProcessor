/**
 * @file RealTimeEngineRunEnd.cpp
 * @brief The run-end report of a user of the network's products: one list for the replay, the live user and the
 *        network's built-in user.
 *
 * The first two end their run in closedLoopUserEnd() (app/ClosedLoopUser.cpp), the third in networkClosedLoopRunEnd
 * (network/runend/ClosedLoopRunEnd.cpp).  None calls RealTimeEngine::flush(), the end of a plain real-time run, which
 * reports with a list of its own in another order.  Each summary stands in the file of its subject; this file holds
 * only their order.
 */

#include "realtime/RealTimeEngine.hpp"

namespace GnssProcessor {

void RealTimeEngine::logUserRunEndReport(const char* tag) {
    // The network's declared signals: what this user took against the declaration, and the freshness flips.
    logRosterConsumerSummary(tag);
    // What was kept out of the solution, and why.
    logPbHoldPresenceSummary(tag);     // a held phase bias that appeared on, or left, a row in use
    logInnovationScreenSummary(tag);   // the innovation screen before the update
    logStampedRecordSummary(tag);      // satellites whose stamped broadcast record is not held
    logGrossRowTestSummary(tag);       // the gross-error test before the update
    logCodeBiasGapSummary(tag);        // a code signal whose stream bias is missing
    // The cadence, the covariance and the receiver's own biases.
    logCarrySummary(tag);              // the cadence and the 1 s carry
    logCovAuditSummary(tag);           // the covariance audit
    logCovarianceGuardSummary(tag);    // the guard of the covariance: only where it acted
    logRxSatCodeBiasSummary(tag);      // the receiver-satellite code bias
    // The slip tests.
    logThreeCarrierSummary(tag);
    logGfJumpSummary(tag);
    logPairStepSummary(tag);
    logWindUpRestartSummary(tag);
    // Satellites without a stream record.
    logUnrecordedGateSummary(tag);
    // The integers and the variances raised again.
    logArObserveSummary(tag);
    logArFixQualitySummary(tag);
    logReinflateSummary(tag);
    // What kept, or gave up, an ambiguity through a change of the network's datum or a mark on a satellite.
    logDatumHoldSummary(tag);
    logMarkKeepSummary(tag);
    logUnsettledFloatSummary(tag);
    // The reactions to a step of the network's products, each written only when its own key is on.
    logAmbLevelCheckSummary_(tag);
    logPbStepTranslateSummary_(tag);
    logPbDiscCarrySummary_(tag);
    logEphemerisJumpSummary_(tag);
}

}  // namespace GnssProcessor
