#pragma once
/**
 * @file ReferenceWithoutStationKeys.hpp
 * @brief Test support: a parsed reference configuration without the station settings, for the tests of those settings.
 *
 * The reference files arm station settings (the position prior, the station verdict and its rules, the absent update, the
 * union schedule, the rank test's floor), and later ones may arm more.  A test of such a key loads a reference file for
 * everything else and writes the state of the key itself: the key left out (the loader's default), on, or on without what
 * it needs.  So it takes the whole family out first; what it tests then does not depend on what the reference files arm.
 *
 * A test whose subject is the reference file itself (its fingerprint, its table of windows) reads the file as it stands
 * and does not use this.
 */

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace gnss_test {

/** @brief Erases from the network section of @p j every key of the station settings' families; the others stay. */
inline void withoutStationKeys(nlohmann::json& j) {
    nlohmann::json& network = j["network"];
    std::vector<std::string> found;
    for (const auto& item : network.items())
        for (const char* family : {"station_position_", "station_verdict", "station_open_", "station_misfit_test", "coupling_absent_",
                                   "epoch_schedule", "station_pd_rank_floor"})
            if (item.key().rfind(family, 0) == 0) found.push_back(item.key());
    for (const std::string& key : found) network.erase(key);
}

}  // namespace gnss_test
