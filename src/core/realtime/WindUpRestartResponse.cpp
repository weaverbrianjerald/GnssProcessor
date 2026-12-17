/**
 * @file WindUpRestartResponse.cpp
 * @brief The ambiguities the user re-floats after a wind-up accumulator restart: see realtime/WindUpRestartResponse.hpp.
 */

#include "realtime/WindUpRestartResponse.hpp"

#include "filter/StateKeySchema.hpp"

#include <map>

namespace GnssProcessor {

std::vector<WindUpRestartTarget> windUpRestartTargets(const std::vector<WindUpRestartEntry>& restarted,
                                                      const std::set<std::string>& references,
                                                      const std::vector<std::string>& ambiguity_keys) {
    // The state's keys by satellite, in the state's order.
    std::map<std::string, std::vector<std::string>> keys_of;
    for (const std::string& key : ambiguity_keys)
        if (const auto parts = StateKeys::parseAmbiguityKey(key)) keys_of[parts->satellite].push_back(key);

    std::vector<WindUpRestartTarget> out;
    out.reserve(restarted.size());
    std::set<std::string> claimed;        // keys named by a target
    std::set<char> systems_refloated;     // systems a restarted reference claimed
    const auto systemOf = [](const std::string& sat) { return sat.empty() ? '?' : sat[0]; };

    // The references first: each claims its whole system.
    for (const WindUpRestartEntry& e : restarted) {
        if (!references.count(e.sat)) continue;
        WindUpRestartTarget t{ e.sat, e.gap_s, true, false, {} };
        const char sys = systemOf(e.sat);
        if (!systems_refloated.insert(sys).second) t.within_system = true;   // a second reference of one system
        for (const auto& [sat, keys] : keys_of) {
            if (systemOf(sat) != sys) continue;
            for (const std::string& key : keys)
                if (claimed.insert(key).second) t.keys.push_back(key);
        }
        out.push_back(std::move(t));
    }
    // Then each other restart: its own satellite, unless its system is re-floated already.
    for (const WindUpRestartEntry& e : restarted) {
        if (references.count(e.sat)) continue;
        WindUpRestartTarget t{ e.sat, e.gap_s, false, false, {} };
        if (systems_refloated.count(systemOf(e.sat))) {
            t.within_system = true;
        } else if (const auto it = keys_of.find(e.sat); it != keys_of.end()) {
            for (const std::string& key : it->second)
                if (claimed.insert(key).second) t.keys.push_back(key);
        }
        out.push_back(std::move(t));
    }
    return out;
}

} // namespace GnssProcessor
