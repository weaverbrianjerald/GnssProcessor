/**
 * @file test_shared_history_refusal.cpp
 * @brief The loader refuses network.carry_coupling_shared_history together with network.station_position_prior: the
 *        shared history has no entry for the station position offsets.
 */
#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "../support/TestTempDir.hpp"

#include <nlohmann/json.hpp>

#include <exception>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

/// Loads the GPS field reference file with the shared history and the position prior as given.
bool loads(bool shared_history, bool positions) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_field_gps_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    nlohmann::json& n = j["network"];
    n["handover_stransform_dense"]     = true;
    n["carry_coupling_clock_clone"]    = true;
    n["carry_coupling_shared_history"] = shared_history;
    n["station_position_prior"]        = positions;
    n["station_position_sigma_h_m"]    = 0.001;
    n["station_position_sigma_u_m"]    = 0.002;
    n["station_position_frame"]        = "rate_nnt";
    const fs::path p = gnss_test::tempDir() / "gnss_shared_history_refusal.json";
    { std::ofstream o(p); o << j.dump(2); }
    LogManager log;
    GnssConfig cfg;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    if (ok) {
        EXPECT_EQ(cfg.networkCarryCouplingSharedHistory(), shared_history);
        EXPECT_EQ(cfg.getNetworkConfig().station_position_prior, positions);
    }
    return ok;
}

}  // namespace

TEST(SharedHistoryRefusal, TheSharedHistoryAndTheStationPositionsDoNotRunTogether) {
    EXPECT_TRUE(loads(false, false));
    EXPECT_TRUE(loads(true, false));
    EXPECT_TRUE(loads(false, true)) << "the clock clone alone treats every carried row, the positions among them";
    EXPECT_FALSE(loads(true, true));
}
