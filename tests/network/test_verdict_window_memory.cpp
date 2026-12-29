/**
 * @file test_verdict_window_memory.cpp
 * @brief The station verdict's windows in the saved state (network/state/VerdictWindowMemory.hpp), through the station section.
 *
 * Cases:
 *  - the network's windows, each station's fields of the three rules and its variance reference come back by the station's name, beside the
 *    verdict's own state; the second write is the first;
 *  - a station that this run does not have is left, one that the state does not have begins anew;
 *  - a state without these lines leaves the windows as they are, so they begin anew as before;
 *  - a damaged line costs its station's windows alone; a damaged network's line all of them;
 *  - without the station verdict nothing is written.
 */

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/qc/StationVerdict.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationMemory.hpp"
#include "network/state/VerdictWindowMemory.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <tuple>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

bool load(GnssConfig& cfg, const std::string& tag, bool verdict = true) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);
    j["network"]["station_verdict"] = verdict;
    if (verdict) {
        j["network"]["station_verdict_return"]   = true;
        j["network"]["station_verdict_fraction"] = true;
    }
    const fs::path p = gnss_test::tempDir() / ("gnss_vwm_" + tag + ".json");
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
    }
    net::StationVerdictRecord& rec(int i) { return net::put(fx.ctx().entities.stations, StationId{i}, &net::StationState::verdict); }
    std::string write() { long long n = 0; return networkStationMemoryWrite(fx.run(), n); }
    void restore(const std::string& section) {
        fx.ctx().carry.resume.station_memory = section;
        networkStationMemoryRestore(fx.run());
    }
};

auto kOf(const net::StationVerdictRecord& r) { return std::tie(r.k_rows, r.k_fraction, r.k_held, r.k_present, r.k_over, r.k_max_signal, r.k_max_tow); }
auto pOf(const net::StationVerdictRecord& r) { return std::tie(r.p_window_max, r.p_window_enu, r.p_over, r.p_max_signal, r.p_max_tow); }
auto vOf(const net::StationVerdictRecord& r) { return std::tie(r.v_over, r.v_last_window, r.v_max_signal, r.v_max_tow); }
auto nOf(const StationNetVar& s) {
    return std::tie(s.window, s.code_z2, s.phase_z2, s.code_n, s.phase_n, s.base_code, s.base_phase, s.max_code, s.max_phase, s.max_phase_window, s.windows_read, s.over);
}

void fill(Bed& b) {
    b.fx.ctx().carry.verdict_windows = {1.4e9 + 30.0, 17, 5, 6};
    StationVerdictCounters& c = b.fx.ctx().counters;
    c.sv_last_s = 1.4e9 + 10500.0;
    c.sv_nv_t0  = 1.4e9 + 60.0;
    c.sv_nv.resize(2);
    auto& n = c.sv_nv[1];
    n.window = 3; n.code_z2 = 1.0 / 3.0; n.phase_z2 = 2.5; n.code_n = 40; n.phase_n = 39;
    n.base_code = {0.9, 1.0 / 7.0}; n.base_phase = {1.1};
    n.max_code = 1.2; n.max_phase = 1.3; n.max_phase_window = 2; n.windows_read = 2; n.over = 1;
    net::StationVerdictRecord& r = b.rec(0);
    r.calibrated = true;
    r.k_rows = 120; r.k_fraction = 7; r.k_held = 100; r.k_present = 9; r.k_over = 1; r.k_max_signal = 0.1 / 3.0; r.k_max_tow = 270600.0;
    r.p_window_max = 2.7; r.p_window_enu = {0.001, -0.002 / 3.0, 0.03}; r.p_over = 1; r.p_max_signal = 5.5; r.p_max_tow = 271200.0;
    r.v_over = 1; r.v_last_window = 3; r.v_max_signal = 0.8; r.v_max_tow = 271800.0;
    b.rec(1).k_present = 6;
}

}  // namespace

TEST(VerdictWindowMemory, TheWindowsGoOnByName) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "round"));
    Bed writer(cfg, {"AAAA", "BBBB"});
    fill(writer);
    const std::string section = writer.write();
    Bed leg(cfg, {"BBBB", "CCCC", "AAAA"});
    leg.restore(section);
    const net::StationVerdictRecord &a = leg.rec(2), &w = writer.rec(0);
    EXPECT_TRUE(a.calibrated);   // the verdict's own line
    EXPECT_EQ(kOf(a), kOf(w));
    EXPECT_EQ(pOf(a), pOf(w));
    EXPECT_EQ(vOf(a), vOf(w));
    EXPECT_EQ(leg.rec(0).k_present, 6);
    EXPECT_EQ(leg.rec(1).k_present, 0);
    const StationVerdictWindows& net = leg.fx.ctx().carry.verdict_windows;
    EXPECT_EQ(std::tie(net.t0_s, net.open, net.k_fit, net.k_first_read), std::make_tuple(1.4e9 + 30.0, 17LL, 5LL, 6LL));
    const StationVerdictCounters& c = leg.fx.ctx().counters;
    EXPECT_EQ(c.sv_last_s, 1.4e9 + 10500.0);   // so the first epoch is no start for the verdict
    EXPECT_EQ(c.sv_nv_t0, 1.4e9 + 60.0);
    ASSERT_EQ(c.sv_nv.size(), 3u);
    EXPECT_EQ(nOf(c.sv_nv[0]), nOf(writer.fx.ctx().counters.sv_nv[1]));
    EXPECT_EQ(c.sv_nv[1].window, -1);
    Bed same(cfg, {"AAAA", "BBBB"});
    same.restore(section);
    EXPECT_EQ(same.write(), section);
}

TEST(VerdictWindowMemory, AStateWithoutTheLinesBeginsTheWindowsAnew) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "older"));
    Bed writer(cfg, {"AAAA", "BBBB"});
    fill(writer);
    std::string older;
    std::istringstream is(writer.write());
    for (std::string line; std::getline(is, line);)
        if (line.rfind("VN,", 0) != 0 && line.rfind("VW,", 0) != 0 && line.rfind("VV,", 0) != 0) older += line + '\n';
    Bed leg(cfg, {"AAAA", "BBBB"});
    leg.restore(older);
    EXPECT_TRUE(leg.rec(0).calibrated);
    EXPECT_EQ(leg.rec(0).k_present, 0);
    EXPECT_EQ(leg.fx.ctx().carry.verdict_windows.open, -1);
    EXPECT_LT(leg.fx.ctx().counters.sv_last_s, 0.0);
}

TEST(VerdictWindowMemory, ADamagedLineCostsWhatItHolds) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "damage"));
    Bed writer(cfg, {"AAAA", "BBBB"});
    fill(writer);
    const std::string good = writer.write();
    const auto cut = [&](const std::string& start) {
        const std::size_t at = good.find("\n" + start) + 1, end = good.find('\n', at);
        return good.substr(0, good.rfind(',', end)) + good.substr(end);
    };
    Bed one(cfg, {"AAAA", "BBBB"});
    one.restore(cut("VW,AAAA"));
    EXPECT_EQ(one.rec(0).k_present, 0);
    EXPECT_TRUE(one.rec(0).calibrated);
    EXPECT_EQ(one.rec(1).k_present, 6);
    EXPECT_EQ(one.fx.ctx().counters.station_memory_refused_malformed, 1);
    Bed all(cfg, {"AAAA", "BBBB"});
    all.restore(cut("VN,"));
    EXPECT_EQ(all.rec(1).k_present, 0);
    EXPECT_LT(all.fx.ctx().counters.sv_last_s, 0.0);
}

TEST(VerdictWindowMemory, NothingWithoutTheVerdict) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "off", false));
    Bed writer(cfg, {"AAAA", "BBBB"});
    fill(writer);
    const std::string section = writer.write();
    for (const char* line : {"\nVN,", "\nVW,", "\nVV,"}) EXPECT_EQ(section.find(line), std::string::npos) << line;
}
