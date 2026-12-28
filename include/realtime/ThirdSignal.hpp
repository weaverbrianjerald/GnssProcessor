#pragma once

/**
 * @file ThirdSignal.hpp
 * @brief A satellite's signals outside its constellation's primary pair of bands (a third carrier such as GPS L5),
 *        and their removal from a modelled observation when they cannot be corrected.
 *
 * Plain functions on a @ref PppObservation, so the rule that a third carrier degrades a satellite to its primary two
 * bands (instead of dropping the satellite) is testable without an engine.  Used by
 * @c RealTimeEngine::dropUnrecorded under @c processing.ssr_drop_unrecorded_third_signal (default off).
 */

#include "common/PppObservation.hpp"

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

/**
 * @brief Whether a signal lies outside the primary bands of its constellation.
 *
 * The band is the signal's second character (the RINEX band digit: "L5Q" is band 5).  A constellation without an
 * entry, or an entry that is not two digits, has no third signal: every signal counts as primary.
 *
 * @param signal         RINEX-3 observable code ("C5Q", "L5X", ...).
 * @param system_name    Constellation name as @c systemName spells it ("GPS").
 * @param primary_bands  Constellation name to its two primary band digits (the resolver's @c primary_bands).
 * @return True when the signal's band digit is neither primary digit of its constellation.
 */
bool isThirdSignal(const std::string& signal, const std::string& system_name,
                   const std::map<std::string, std::string>& primary_bands);

/**
 * @brief Remove every code and phase observable of one band from a modelled observation.
 *
 * Erases the band's entries from @c observed, @c modeled, @c variances, @c zenith_variances and @c lli_flags (the
 * containers the measurement model reads), and leaves @c raw_observed untouched (the slip detectors keep seeing the
 * carrier).  Iono-free pair labels are not touched.
 *
 * @param obs   The modelled observation.
 * @param band  The RINEX band digit ('5').
 * @return The number of observables removed from @c observed.
 */
int eraseBandObservables(PppObservation& obs, char band);

/**
 * @brief State the phase of every third signal less accurate (@c filter.measurement_noise.third_signal_phase_sigma_scale).
 *
 * Multiplies the variance of each third signal's phase row by the square of @p sigma_scale.  The slip detectors do not see
 * it: they measure their own spread or have fixed bounds.  The zenith variances, which nothing reads, stay as they are.
 *
 * @param observations   The epoch's modelled observations (their @c variances written).
 * @param primary_bands  Constellation name to its two primary band digits.
 * @param sigma_scale    The factor on the stated sigma.
 * @return The phase rows changed.
 */
int scaleThirdSignalPhases(std::vector<PppObservation>& observations,
                           const std::map<std::string, std::string>& primary_bands, double sigma_scale);

/**
 * @brief Remove one observable from a modelled observation (@c observed, @c modeled, @c variances,
 *        @c zenith_variances, @c lli_flags); @c raw_observed keeps it for the slip detectors.
 * @param obs   The modelled observation.
 * @param code  The observable ("L5Q").
 * @return True when it was in @c modeled.
 */
bool eraseObservable(PppObservation& obs, const std::string& code);

/**
 * @brief The satellites whose third-carrier phase bias the product marks unsettled.
 *
 * A satellite is listed when one of its modelled third-carrier phase signals has a phase-bias record whose integer flag
 * is false (the network's @c signal_integer = 0).  A signal without a record is not listed here (the out-of-date rule
 * and @c processing.ssr_drop_unrecorded_third_signal handle it).
 *
 * @param observations   The epoch's modelled observations.
 * @param primary_bands  Constellation name to its two primary band digits.
 * @param integer_flag   For (satellite, signal): the record's integer flag, or std::nullopt without a record.
 * @return The satellites.
 */
/**
 * @brief The satellites of one constellation that carry a third-carrier phase signal this epoch.
 *
 * @param observations   The epoch's modelled observations.
 * @param system_name    Constellation name as @c systemName spells it ("GPS").
 * @param primary_bands  Constellation name to its two primary band digits.
 * @return The satellites with at least one modelled phase signal outside the primary bands.
 */
std::set<std::string> thirdSignalCarriers(const std::vector<PppObservation>& observations,
                                          const std::string& system_name,
                                          const std::map<std::string, std::string>& primary_bands);

/**
 * @brief The phase signals, on every band, whose bias the product marks unsettled, as "sat|signal".
 *
 * A raw phase signal of a modelled observation is listed when its phase-bias record exists and its integer flag is
 * false (the network's @c signal_integer = 0).  A signal without a record is not listed.
 *
 * @param observations The epoch's modelled observations.
 * @param integer_flag For (satellite, signal): the record's integer flag, or std::nullopt without a record.
 * @return The keys "sat|signal".
 */
std::set<std::string> unsettledPhaseSignals(
    const std::vector<PppObservation>& observations,
    const std::function<std::optional<bool>(const std::string&, const std::string&)>& integer_flag);

std::set<std::string> unsettledThirdSignalSatellites(
    const std::vector<PppObservation>& observations, const std::map<std::string, std::string>& primary_bands,
    const std::function<std::optional<bool>(const std::string&, const std::string&)>& integer_flag);

} // namespace GnssProcessor
