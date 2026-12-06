#pragma once
/**
 * @file CarryKeyIds.hpp
 * @brief The one test helper that names a key of the exact update's key maps
 *        (@ref GnssProcessor::CouplingExactEpoch "CouplingExactEpoch" @c p_of_key and @c q_outside)
 *        by a real carried identity.
 *
 * The tests that fill or edit those maps by hand take their keys from here, so every key is
 * the identity the producer would write (a satellite clock, or a code or phase bias of one
 * signal) and a test cannot name a key the producer never makes.
 */

#include "network/carry/CouplingExact.hpp"
#include "network/solve/Estimator.hpp"   // SharedParamKind

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace gnss_test {

/**
 * @brief The key of a carried identity, through the producer's own conversion
 *        (@ref GnssProcessor::carryKeyOf "carryKeyOf").
 * @param kind   Clock, CodeBias or PhaseBias.
 * @param sat    Satellite id in its canonical rendering, e.g. "G01".
 * @param signal Observation code of a code or phase bias, e.g. "L1C"; empty for a clock.
 * @return The key.
 * @throws std::invalid_argument when the strings are not a carried identity (a typo in a test).
 */
inline GnssProcessor::CarryKey testCarryKey(GnssProcessor::SharedParamKind kind, std::string_view sat,
                                            std::string_view signal = {}) {
    const std::optional<GnssProcessor::CarryKey> k = GnssProcessor::carryKeyOf(kind, sat, signal);
    if (!k)
        throw std::invalid_argument("testCarryKey: not a carried identity: " + std::string(sat) + " "
                                    + std::string(signal));
    return *k;
}

}  // namespace gnss_test
