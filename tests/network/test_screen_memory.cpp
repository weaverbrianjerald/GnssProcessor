/**
 * @file test_screen_memory.cpp
 * @brief The coordinate screen's scale and the window after an earthquake, across a stop (network/state/ScreenMemory.hpp).
 *
 * Cases:
 *  - the screen reads the next sweep against the scale of the network that did not stop, and from a state without the line against 1;
 *  - a window still open goes on for the epochs it had left, in the new run's own count, with the event's time and its group by the stations' names;
 *    a window that has closed leaves no line;
 *  - a damaged line costs what it holds alone; a run without the screen writes no scale and takes none.
 */

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/qc/Congruence.hpp"
#include "network/qc/CongruenceSetup.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationMemory.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

bool load(GnssConfig& cfg, const std::string& tag, bool screen = true) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    if (!screen) {   // what reads the screen goes with it
        gnss_test::withoutStationKeys(j);
        j["network"]["congruence_screen"] = false;
    }
    const fs::path p = gnss_test::tempDir() / ("gnss_sm_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

struct Bed {
    NetworkTestRun fx;
    Bed(const GnssConfig& cfg, const std::vector<std::string>& names) : fx(cfg) {
        for (const std::string& n : names) fx.setup().stations.emplace_back().name = n;
        networkCongruenceArm(fx.run());
    }
    NetworkCongruence& screen() { return fx.ctx().carry.cg; }
    StationOpenState& open() { return fx.ctx().carry.station_open; }
    std::string write() { long long n = 0; return networkStationMemoryWrite(fx.run(), n); }
    void restore(const std::string& section) {
        fx.ctx().carry.resume.station_memory = section;
        networkStationMemoryRestore(fx.run());
    }
};

/// One swept epoch of 50 stations whose statistic is about 0.3: the screen's scale settles well under 1.
void sweep(NetworkCongruence& c, int k) {
    c.beginEpoch(1.0e9 + 30.0 * k, 30.0 * k);
    for (int s = 0; s < 50; ++s) {
        NetworkCongruence::Input in;
        in.station     = s;
        in.solve.ok    = true;
        in.solve.dof   = 3;
        in.solve.b     = 20;
        in.solve.T_raw = 0.1 + 0.01 * ((7 * s + 11 * k) % 41);
        c.addStation(in);
    }
}

std::string without(const std::string& section, const std::string& tag) {
    std::string        out;
    std::istringstream is(section);
    for (std::string line; std::getline(is, line);)
        if (line.rfind(tag, 0) != 0) out += line + '\n';
    return out;
}

/// The section with the last field of the line that begins with @p start taken away.
std::string cut(const std::string& section, const std::string& start) {
    const std::size_t at = section.find("\n" + start) + 1, end = section.find('\n', at);
    return section.substr(0, section.rfind(',', end)) + section.substr(end);
}

}  // namespace

TEST(ScreenMemory, TheScreensScaleGoesOn) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "scale"));
    Bed writer(cfg, {"AAAA", "BBBB"});
    for (int k = 0; k < 8; ++k) sweep(writer.screen(), k);
    const std::string section = writer.write();
    ASSERT_NE(section.find("\nKS,"), std::string::npos);

    Bed leg(cfg, {"AAAA", "BBBB"}), old(cfg, {"AAAA", "BBBB"});
    leg.restore(section);
    old.restore(without(section, "KS,"));
    for (int k = 8; k < 12; ++k) {
        sweep(writer.screen(), k);
        sweep(leg.screen(), k);
        EXPECT_TRUE(leg.screen().sigma0Warm());
        EXPECT_NEAR(leg.screen().sigma0(), writer.screen().sigma0(), 1e-12) << "sweep " << k;
        EXPECT_NEAR(leg.screen().sigma0Neff(), writer.screen().sigma0Neff(), 1e-9);
    }
    ASSERT_LT(writer.screen().sigma0(), 0.9);   // the case is told apart from a scale of 1
    sweep(old.screen(), 8);
    EXPECT_FALSE(old.screen().sigma0Warm());
    EXPECT_EQ(old.screen().sigma0(), 1.0);
}

TEST(ScreenMemory, TheWindowAfterAnEarthquakeStaysOpen) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "window"));
    Bed writer(cfg, {"AAAA", "BBBB", "CCCC"});
    ASSERT_TRUE(writer.fx.ctx().knobs.station_open);
    writer.fx.ctx().counters.n_loop_epochs = 363;
    writer.open().b_first_ep = 363;   // stopped in the event's epoch, two of three epochs left
    writer.open().b_last_ep  = 365;
    writer.open().a_event_s  = 1.4e9 + 0.5;
    writer.open().a_group    = {0, 2};
    const std::string section = writer.write();

    Bed leg(cfg, {"CCCC", "BBBB", "AAAA", "DDDD"});   // another order of the stations
    leg.open().a_group = {1};
    leg.restore(section);
    EXPECT_TRUE(leg.open().screenOnDemand(1));   // the new run counts its epochs from 1
    EXPECT_TRUE(leg.open().screenOnDemand(2));
    EXPECT_FALSE(leg.open().screenOnDemand(3));
    EXPECT_EQ(leg.open().a_event_s, 1.4e9 + 0.5);
    EXPECT_EQ(leg.open().a_group, (std::set<int>{0, 2}));

    writer.fx.ctx().counters.n_loop_epochs = 365;   // its last epoch is over
    EXPECT_EQ(writer.write().find("\nKO,"), std::string::npos);
}

TEST(ScreenMemory, ADamagedLineCostsWhatItHoldsAlone) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "damaged"));
    Bed writer(cfg, {"AAAA", "BBBB"});
    for (int k = 0; k < 8; ++k) sweep(writer.screen(), k);
    writer.fx.ctx().counters.n_loop_epochs = 9;
    writer.open().b_first_ep = 9;
    writer.open().b_last_ep  = 11;
    writer.open().a_group    = {0, 1};
    const std::string section = writer.write();

    Bed scale(cfg, {"AAAA", "BBBB"}), window(cfg, {"AAAA", "BBBB"});
    scale.restore(cut(section, "KO,"));
    EXPECT_FALSE(scale.open().screenOnDemand(1));
    EXPECT_GT(scale.screen().scale().n_eff, 0.0);
    window.restore(cut(section, "KS,"));
    EXPECT_TRUE(window.open().screenOnDemand(1));
    EXPECT_EQ(window.screen().scale().n_eff, 0.0);
}

TEST(ScreenMemory, NothingWithoutTheScreen) {
    GnssConfig on, off;
    ASSERT_TRUE(load(on, "on"));
    ASSERT_TRUE(load(off, "off", false));
    Bed writer(on, {"AAAA"}), quiet(off, {"AAAA"});
    for (int k = 0; k < 8; ++k) sweep(writer.screen(), k);
    EXPECT_EQ(quiet.write().find("\nK"), std::string::npos);
    quiet.restore(writer.write());
    EXPECT_FALSE(quiet.screen().enabled());
}
