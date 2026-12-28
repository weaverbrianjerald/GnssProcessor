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

bool eraseObservable(PppObservation& obs, const std::string& code) {
    const bool had = obs.modeled.erase(code) > 0;
    obs.observed.erase(code);
    obs.variances.erase(code);
    obs.zenith_variances.erase(code);
    obs.lli_flags.erase(code);
    return had;
}

std::set<std::string> thirdSignalCarriers(const std::vector<PppObservation>& observations,
                                          const std::string& system_name,
                                          const std::map<std::string, std::string>& primary_bands) {
    std::set<std::string> out;
    for (const auto& obs : observations) {
        if (system_name != systemName(obs.system)) continue;
        for (const auto& kv : obs.modeled) {
            const std::string& code = kv.first;
            if (code.size() >= 2 && code[0] == 'L' && !isIonoFreePairLabel(code)
                && isThirdSignal(code, system_name, primary_bands)) {
                out.insert(obs.satellite);
                break;
            }
        }
    }
    return out;
}

int scaleThirdSignalPhases(std::vector<PppObservation>& observations,
                           const std::map<std::string, std::string>& primary_bands, double sigma_scale) {
    int rows = 0;
    for (auto& obs : observations)
        for (auto& [code, variance] : obs.variances) {
            if (code.size() < 2 || code[0] != 'L' || isIonoFreePairLabel(code)) continue;
            if (!isThirdSignal(code, systemName(obs.system), primary_bands)) continue;
            variance *= sigma_scale * sigma_scale;
            ++rows;
        }
    return rows;
}

std::set<std::string> unsettledPhaseSignals(
    const std::vector<PppObservation>& observations,
    const std::function<std::optional<bool>(const std::string&, const std::string&)>& integer_flag) {
    std::set<std::string> out;
    for (const auto& obs : observations)
        for (const auto& kv : obs.modeled) {
            const std::string& code = kv.first;
            if (code.size() < 2 || code[0] != 'L' || isIonoFreePairLabel(code)) continue;
            const auto flag = integer_flag(obs.satellite, code);
            if (flag.has_value() && !*flag) out.insert(obs.satellite + "|" + code);
        }
    return out;
}

std::set<std::string> unsettledThirdSignalSatellites(
    const std::vector<PppObservation>& observations, const std::map<std::string, std::string>& primary_bands,
    const std::function<std::optional<bool>(const std::string&, const std::string&)>& integer_flag) {
    std::set<std::string> out;
    for (const auto& obs : observations)
        for (const auto& kv : obs.modeled) {
            const std::string& code = kv.first;
            if (code.size() < 2 || code[0] != 'L' || isIonoFreePairLabel(code)) continue;
            if (!isThirdSignal(code, systemName(obs.system), primary_bands)) continue;
            const auto flag = integer_flag(obs.satellite, code);
            if (flag.has_value() && !*flag) out.insert(obs.satellite);
        }
    return out;
}

} // namespace GnssProcessor
