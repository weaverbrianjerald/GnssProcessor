/**
 * @file ThirdSignal.cpp
 * @brief A satellite's third-carrier signals and their removal.  See ThirdSignal.hpp.
 */

#include "realtime/ThirdSignal.hpp"

#include "common/GnssIdentity.hpp"   // isIonoFreePairLabel

namespace GnssProcessor {

bool isThirdSignal(const std::string& signal, const std::string& system_name,
                   const std::map<std::string, std::string>& primary_bands) {
    if (signal.size() < 2) return false;
    const auto it = primary_bands.find(system_name);
    if (it == primary_bands.end() || it->second.size() != 2) return false;
    const char band = signal[1];
    return band != it->second[0] && band != it->second[1];
}

int eraseBandObservables(PppObservation& obs, char band) {
    int removed = 0;
    const auto inBand = [&](const std::string& code) {
        return code.size() >= 2 && code[1] == band && (code[0] == 'C' || code[0] == 'L') && !isIonoFreePairLabel(code);
    };
    for (auto it = obs.observed.begin(); it != obs.observed.end();) {
        if (inBand(it->first)) { it = obs.observed.erase(it); ++removed; }
        else ++it;
    }
    const auto eraseFrom = [&](auto& m) {
        for (auto it = m.begin(); it != m.end();) {
            if (inBand(it->first)) it = m.erase(it);
            else ++it;
        }
    };
    eraseFrom(obs.modeled);
    eraseFrom(obs.variances);
    eraseFrom(obs.zenith_variances);
    eraseFrom(obs.lli_flags);
    return removed;
}

} // namespace GnssProcessor
