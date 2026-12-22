/**
 * @file DeclaredLevelStep.hpp
 * @brief Run state of the user's answer to a declared code-level step (processing.ssr_level_step_inflate;
 *        RealTimeEngine::reactToDeclaredLevelSteps_, RealTimeEngineSsrBreaks.cpp).
 */
#pragma once

#include "products/SsrCorrectionStore.hpp"
#include <map>
#include <string>

namespace GnssProcessor {

/// Run state of the answer to a declared code-level step.
struct DeclaredLevelStepState {
    /// The declared code-level step totals last read per satellite
    /// (RealTimeEngine::reactToDeclaredLevelSteps_), and its counters.
    std::map<std::string, SsrCorrectionStore::DeclaredLevelSteps> seen;
    long long events{ 0 };        ///< (sat, epoch) declared code steps above the dead band
    long long inflated{ 0 };      ///< …answered by an inflation
    long long refused{ 0 };       ///< …refused: no ionosphere state, a frozen row, or no ambiguity
    double    sigma_sum_m{ 0.0 };   ///< sum of the answered sigmas (m)
    double    sigma_max_m{ 0.0 };   ///< largest answered sigma (m)
};

} // namespace GnssProcessor
