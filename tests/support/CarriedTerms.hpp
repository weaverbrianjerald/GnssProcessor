#pragma once
/**
 * @file CarriedTerms.hpp
 * @brief The one test helper that builds a carried regression term
 *        (@ref GnssProcessor::CoupledShared "CoupledShared") with its typed identity
 *        (@ref GnssProcessor::CarriedId "CarriedId").
 *
 * The tests that fill a term by hand name its satellite and signal by their texts, and take the
 * identity from here, so every term is one the producer could write (a canonical rendering, or
 * an empty text for an absent part) and a test cannot name a term the producer never makes.
 */

#include "network/carry/CouplingExact.hpp"   // CarriedId, carriedIdOf
#include "network/driver/RunTypes.hpp"       // CoupledShared
#include "network/solve/Estimator.hpp"       // SharedParamKind

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace gnss_test {

/**
 * @brief The typed identity of a term's texts, through the producer's own conversion
 *        (@ref GnssProcessor::carriedIdOf "carriedIdOf").
 * @param sat    Satellite id in its canonical rendering, e.g. "G01"; "" for no satellite.
 * @param signal Observation code, e.g. "L1C"; "" for no signal.
 * @return The identity.
 * @throws std::invalid_argument when a text is not a canonical rendering (a typo in a test).
 */
inline GnssProcessor::CarriedId testCarriedId(std::string_view sat, std::string_view signal = {}) {
    const std::optional<GnssProcessor::CarriedId> id = GnssProcessor::carriedIdOf(sat, signal);
    if (!id)
        throw std::invalid_argument("testCarriedId: not a carried identity: " + std::string(sat) + " "
                                    + std::string(signal));
    return *id;
}

/**
 * @brief Set a term's satellite and signal.
 * @param[in,out] cs  The term.
 * @param sat    Satellite text ("" for none).
 * @param signal Signal text ("" for none).
 * @throws std::invalid_argument when a text is not a canonical rendering.
 */
inline void setCarriedText(GnssProcessor::CoupledShared& cs, std::string_view sat,
                           std::string_view signal = {}) {
    cs.id     = testCarriedId(sat, signal);
    cs.sat    = std::string(sat);
    cs.signal = std::string(signal);
}

/**
 * @brief A term, field by field in the order of @ref GnssProcessor::CoupledShared "CoupledShared"; the
 *        trailing fields default as the type's members do.
 * @param kind     Shared parameter kind.
 * @param sat      Satellite text ("" for none).
 * @param signal   Signal text ("" for none).
 * @param n        SH degree (VtecSh).
 * @param m        SH order (VtecSh).
 * @param trig     SH cos/sin (VtecSh).
 * @param sh_layer SH shell index (VtecSh).
 * @param coeff    Regression coefficient.
 * @param s_prev   Last epoch's solved value.
 * @param p_prev   Last epoch's datum-frame variance.
 * @return The term.
 * @throws std::invalid_argument when a text is not a canonical rendering.
 */
inline GnssProcessor::CoupledShared coupledShared(GnssProcessor::SharedParamKind kind, std::string_view sat,
                                                  std::string_view signal, int n = 0, int m = 0,
                                                  char trig = 'C', int sh_layer = 0, double coeff = 0.0,
                                                  double s_prev = 0.0, double p_prev = 0.0) {
    GnssProcessor::CoupledShared cs;
    cs.kind = kind;
    setCarriedText(cs, sat, signal);
    cs.n        = n;
    cs.m        = m;
    cs.trig     = trig;
    cs.sh_layer = sh_layer;
    cs.coeff    = coeff;
    cs.s_prev   = s_prev;
    cs.p_prev   = p_prev;
    return cs;
}

}  // namespace gnss_test
