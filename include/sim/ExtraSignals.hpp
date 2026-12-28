#pragma once

/**
 * @file ExtraSignals.hpp
 * @brief Signals a fixture can carry beside its main bands (recipe key @c signals.extra).
 *
 * An extra signal never moves what a fixture held without it: its noise, multipath and slips come from streams of its
 * own and its integers from a band index of its own, so a fixture with the key is the fixture without it plus columns.
 */

#include <array>
#include <string>
#include <string_view>

#include "common/Constants.hpp"

namespace GnssProcessor {
namespace sim {

/** @brief One signal of the key's list. */
struct ExtraSignal {
    const char* key;         ///< Its name in the recipe, system and code, e.g. "C:C5P".
    char        system;      ///< RINEX system letter.
    const char* code;        ///< RINEX code observable.
    const char* phase;       ///< RINEX phase observable.
    double      wavelength;  ///< Carrier wavelength (m).
    int         band_idx;    ///< Band index of its integer draw; the main bands use 0 to 2.
};

/** @brief The signals @c signals.extra can name. */
inline constexpr std::array<ExtraSignal, 4> kExtraSignals{ {
    { "C:C5P", 'C', "C5P", "L5P", Constants::BDS_B2A_WAVELENGTH, 8 },   // BeiDou B2a, pilot
    { "E:C6C", 'E', "C6C", "L6C", Constants::GAL_E6_WAVELENGTH, 9 },    // Galileo E6, pilot
    { "C:C1P", 'C', "C1P", "L1P", Constants::BDS_B1C_WAVELENGTH, 10 },  // BeiDou B1C, pilot
    { "G:C2L", 'G', "C2L", "L2L", Constants::GPS_L2_WAVELENGTH, 11 },   // GPS L2C, a second channel on L2
} };

/**
 * @brief The signal of a recipe name.
 * @param key Name such as "C:C5P".
 * @return The signal, or null for a name that is not in @ref kExtraSignals.
 */
inline const ExtraSignal* findExtraSignal(std::string_view key) {
    for (const ExtraSignal& s : kExtraSignals)
        if (key == s.key) return &s;
    return nullptr;
}

/**
 * @brief Whether a satellite sends an extra signal, by its block in the antenna file.
 *
 * The block and not the satellite's number decides: BeiDou gave numbers of its second generation to satellites of the
 * third, so the generation of a number depends on the day.
 *
 * @param signal       The signal.
 * @param antenna_type The satellite's antenna type at the epoch (@c Antenna::satelliteAntennaType), e.g.
 *                     "C19_BEIDOU-3M-CAST_C201".
 * @return True for L2C on GPS blocks IIR-M, IIF and III, for B1C and B2a on the MEO and IGSO satellites of BeiDou-3
 *         (its geostationary and its test satellites send neither), and for E6 on every Galileo satellite.
 */
inline bool satelliteSends(const ExtraSignal& signal, std::string_view antenna_type) {
    auto has = [antenna_type](std::string_view part) { return antenna_type.find(part) != std::string_view::npos; };
    switch (signal.system) {
        case 'G': return has("IIR-M") || has("IIF") || has("BLOCKIII") || has("BLOCK III");
        case 'C': return has("BEIDOU-3M") || has("BEIDOU-3I");
        default:  return true;
    }
}

} // namespace sim
} // namespace GnssProcessor
