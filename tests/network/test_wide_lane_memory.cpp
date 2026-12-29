/**
 * @file test_wide_lane_memory.cpp
 * @brief The wide-lane slip test's memory in the saved state (network/state/WideLaneMemory.hpp).
 *
 * Cases:
 *  - a detector written and read back goes on as the one that was not stopped: the same bars to the last bit, the same flags, a slip in its first
 *    epoch included; one that knows nothing cannot find that slip;
 *  - every field comes back, a value that is none too; the second write is the first;
 *  - a damaged line is refused and leaves what was read before it;
 *  - the settings that shape the memory are named.
 */

#include "common/PppObservation.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "network/state/MemoryLines.hpp"
#include "network/state/WideLaneMemory.hpp"
#include "slip/MwSlipDetector.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kDtS = 30.0;

/// A value between -1 and 1 that depends on the epoch and the satellite alone.
double noise(int k, int sat, int what) {
    std::uint64_t x = 0x9E3779B97F4A7C15ULL * static_cast<std::uint64_t>(1 + k * 97 + sat * 13 + what * 7);
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return static_cast<double>((x ^ (x >> 31)) % 2000001ULL) / 1.0e6 - 1.0;
}

/// Eight GPS satellites at epoch @p k with codes that scatter by some decimetres; satellite @p slipped has moved by @p cycles on band 1.
std::vector<PppObservation> epochOf(int k, int slipped = -1, double cycles = 0.0) {
    std::vector<PppObservation> out;
    for (int s = 0; s < 8; ++s) {
        PppObservation o{};
        o.satellite = "G0" + std::to_string(s + 1);
        o.system    = System::GPS;
        o.time.week = 2420;
        o.time.tow  = 270000.0 + kDtS * k;
        o.elevation = 25.0 + 7.0 * s;
        const double rho = 2.2e7 + 1.0e5 * s;
        o.raw_observed["C1C"] = rho + 0.35 * noise(k, s, 0);
        o.raw_observed["C2W"] = rho + 0.35 * noise(k, s, 1);
        o.raw_observed["L1C"] = rho / 0.19029367279836487 + 1000.0 + s + (s == slipped ? cycles : 0.0);
        o.raw_observed["L2W"] = rho / 0.24421021342456825 + 2000.0 + 3 * s;
        o.observed = o.raw_observed;
        out.push_back(std::move(o));
    }
    return out;
}

struct Det {
    LogManager     log;
    GnssConfig     config;
    MwSlipDetector det{config, log};
};

using Flags = std::vector<std::tuple<int, std::string, int>>;

/// Runs epochs [from, to) and returns the flags; @p bars takes every arc's bar of every epoch.
Flags run(MwSlipDetector& d, int from, int to, std::map<std::pair<int, std::string>, double>& bars, int slip_at = -1) {
    Flags out;
    for (int k = from; k < to; ++k) {
        for (const MwSlipResult& r : d.detectLargeMwResets(epochOf(k, slip_at >= 0 && k >= slip_at ? 3 : -1, 9.0))) out.emplace_back(k, r.amb_key, r.slip_wl_cycles);
        for (const auto& [key, s] : d.getEpochPairStatus()) bars[{k, key}] = s.thresh_m;
    }
    return out;
}

std::string written(const MwSlipDetector::Memory& m) {
    std::ostringstream os;
    wideLaneMemoryWrite(os, "AAAA", m);
    return os.str();
}

/// Reads the text's lines; returns how many were refused.
int read(const std::string& text, MwSlipDetector::Memory& m) {
    int                refused = 0;
    std::istringstream is(text);
    for (std::string line; std::getline(is, line);) refused += wideLaneMemoryRead(memory_lines::splitFields(line), m) ? 0 : 1;
    return refused;
}

void expectSameBars(const std::map<std::pair<int, std::string>, double>& a, const std::map<std::pair<int, std::string>, double>& b) {
    ASSERT_EQ(a.size(), b.size());
    for (const auto& [key, bar] : a) {
        const auto it = b.find(key);
        ASSERT_NE(it, b.end());
        if (std::isnan(bar)) EXPECT_TRUE(std::isnan(it->second)) << key.first << key.second;
        else EXPECT_EQ(bar, it->second) << key.first << key.second;
    }
}

}  // namespace

TEST(WideLaneMemory, TheTestGoesOnAsIfItHadNotStopped) {
    Det whole, second, anew;
    std::map<std::pair<int, std::string>, double> before, w, a, c;
    EXPECT_TRUE(run(whole.det, 0, 60, before).empty());
    MwSlipDetector::Memory m;
    const std::string text = written(whole.det.memory());
    EXPECT_EQ(read(text, m), 0);
    second.det.restoreMemory(std::move(m));
    EXPECT_EQ(written(second.det.memory()), text);
    // A slip of nine cycles on band 1 in the first epoch after the stop, on the fourth satellite.
    const Flags fw = run(whole.det, 60, 120, w, 60), fs = run(second.det, 60, 120, a, 60);
    ASSERT_FALSE(fw.empty());
    EXPECT_EQ(std::get<0>(fw.front()), 60);
    EXPECT_EQ(fs, fw);
    expectSameBars(a, w);
    // A detector without memory cannot find it: its arc begins behind the slip.
    const Flags cold = run(anew.det, 60, 120, c, 60);
    EXPECT_TRUE(cold.empty() || std::get<0>(cold.front()) > 60);
}

TEST(WideLaneMemory, EveryFieldComesBack) {
    MwSlipDetector::Memory m;
    m.pivots["G_L1C_L2W"] = "G07";
    m.deprioritized = {"G03", "G11"};
    m.sigma_pair["G_L1C_L2W"] = 1.0 / 3.0;
    m.sigma_constellation["G"] = 0.1 / 7.0;
    m.taken_phases["G05"] = {"L1C", "L2W"};
    m.lli_bands["G06"] = {"1", "2"};
    m.lli_mw["G06_L1C_L2W"] = {12.345678901234567, 1.4e9 + 0.5};
    mw::MwArcStats& a = m.arcs["G05_L1C_L2W"];
    a.mean = -3.3 / 7.0; a.M2 = 0.7; a.count = 41; a.mean_lag = 0.123; a.M2_lag = 0.6; a.count_lag = 40; a.prev_mw = 1.0 / 3.0; a.last_epoch_s = 1.4e9;
    a.diff_window = {0.1, -0.2 / 3.0, 0.3}; a.bia_corrected = true; a.rounded_wl = -7; a.wl_locked = true; a.lambda_wl = 0.8619; a.code1 = "C1C"; a.code2 = "C2W";
    a.last_dev = 0.05; a.last_sigma = 0.4; a.td2_window = {0.5}; a.td_confirm_pending = true; a.td_confirm_jump_m = 1.1; a.td_confirm_pre_mw = 2.2;
    a.td_confirm_dev_m = 3.3; a.td_confirm_thresh_m = 4.4; a.td_confirm_mode = 3; a.step_epoch_s = 1.4e9 - 30.0;
    a.mw_window[0] = 0.25; a.mw_window[1] = 1.0 / 9.0; a.mw_window_head = 2; a.mw_window_size = 2;
    m.arcs["G08_L1C_L2W"];   // as an arc begins: its scale and its last difference are none
    m.demoted["G05_L1C_L2W"] = {1.5, 0.86, 1.4e9, true};
    m.biases["G05_L1C_L2W"]  = {0.11, 0.002, 3, 1.4e9};
    const std::string text = written(m);
    MwSlipDetector::Memory r;
    EXPECT_EQ(read(text, r), 0);
    EXPECT_EQ(written(r), text);
    const mw::MwArcStats& b = r.arcs.at("G05_L1C_L2W");
    EXPECT_EQ(std::tie(b.mean, b.M2, b.count, b.mean_lag, b.M2_lag, b.count_lag, b.prev_mw, b.last_epoch_s, b.diff_window, b.bia_corrected, b.rounded_wl, b.wl_locked),
              std::tie(a.mean, a.M2, a.count, a.mean_lag, a.M2_lag, a.count_lag, a.prev_mw, a.last_epoch_s, a.diff_window, a.bia_corrected, a.rounded_wl, a.wl_locked));
    EXPECT_EQ(std::tie(b.lambda_wl, b.code1, b.code2, b.last_dev, b.last_sigma, b.mw_window, b.mw_window_head, b.mw_window_size, b.td2_window),
              std::tie(a.lambda_wl, a.code1, a.code2, a.last_dev, a.last_sigma, a.mw_window, a.mw_window_head, a.mw_window_size, a.td2_window));
    EXPECT_EQ(std::tie(b.td_confirm_pending, b.td_confirm_jump_m, b.td_confirm_pre_mw, b.td_confirm_dev_m, b.td_confirm_thresh_m, b.td_confirm_mode, b.step_epoch_s),
              std::tie(a.td_confirm_pending, a.td_confirm_jump_m, a.td_confirm_pre_mw, a.td_confirm_dev_m, a.td_confirm_thresh_m, a.td_confirm_mode, a.step_epoch_s));
    EXPECT_TRUE(std::isnan(b.prev_diff));
    EXPECT_TRUE(std::isnan(r.arcs.at("G08_L1C_L2W").last_sigma));
    EXPECT_TRUE(std::isnan(r.sigma_global));
    EXPECT_EQ(r.pivots, m.pivots);
    EXPECT_EQ(r.deprioritized, m.deprioritized);
    EXPECT_EQ(r.sigma_pair, m.sigma_pair);
    EXPECT_EQ(r.sigma_constellation, m.sigma_constellation);
    EXPECT_EQ(r.taken_phases, m.taken_phases);
    EXPECT_EQ(r.lli_bands, m.lli_bands);
    EXPECT_EQ(r.lli_mw.at("G06_L1C_L2W").mw_m, 12.345678901234567);
    EXPECT_EQ(r.demoted.at("G05_L1C_L2W").pre_level_m, 1.5);
    EXPECT_TRUE(r.demoted.at("G05_L1C_L2W").bia_corrected);
    EXPECT_EQ(r.biases.at("G05_L1C_L2W").commit_count, 3u);
}

TEST(WideLaneMemory, ADamagedLineLeavesWhatWasRead) {
    MwSlipDetector::Memory m;
    m.arcs["G05_L1C_L2W"].diff_window = {0.1, 0.2};
    m.pivots["G_L1C_L2W"] = "G07";
    const std::string text = written(m), own = text.substr(0, text.find('\n')), arc = text.substr(own.size() + 1, text.size() - own.size() - 2);
    ASSERT_EQ(arc.rfind("MA,AAAA,G05", 0), 0u);
    for (const std::string& bad : {arc.substr(0, arc.rfind(',')), arc + ",1", own + ",x", std::string("MA,AAAA"), std::string("ML,AAAA,-,99999999"), std::string("MB,AAAA,G05,1,2,-3,4"),
                                   std::string("MD,AAAA,G05,1,2"), std::string("MX,AAAA,G05")}) {
        MwSlipDetector::Memory r;
        ASSERT_EQ(read(text, r), 0);
        EXPECT_FALSE(wideLaneMemoryRead(memory_lines::splitFields(bad), r)) << bad;
        EXPECT_EQ(written(r), text) << bad;
    }
    EXPECT_TRUE(isWideLaneMemoryLine("ML"));
    EXPECT_FALSE(isWideLaneMemoryLine("MS"));   // the settings stand before the stations' lines
    EXPECT_FALSE(isWideLaneMemoryLine("IE"));
}

TEST(WideLaneMemory, TheSettingsAreNamed) {
    const GnssConfig config;
    const std::string s = wideLaneMemorySettings(config);
    EXPECT_EQ(memory_lines::splitFields(s).size(), 7u);
    EXPECT_EQ(s, wideLaneMemorySettings(GnssConfig{}));
}
