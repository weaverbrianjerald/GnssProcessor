// Unit tests of the ring fix's two time keys (network.ring_fix.event_window_s and network.ring_fix.persist_epochs,
// card RFT): the defaults equal the frozen values, the loader reads and bounds both keys, the decision reads the run's
// window and persistence count rather than the defaults, and the run-start table of time windows shows the values in
// force.

#include "network/ar/RingFix.hpp"
#include "network/driver/TimeWindows.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "../support/TestTempDir.hpp"   // per-process, per-test scratch directory

using namespace GnssProcessor;

namespace fs = std::filesystem;

namespace {

constexpr double kL1 = 0.19029367279836487;   // GPS L1 (m)
constexpr double kL2 = 0.24421021342456825;   // GPS L2 (m)

const RingFixLinkId kId{3, "G05", "L1C", "L2W"};

/// A clean float at (n1, n2) that passes every test of the gate.
RingFixDecideObs cleanObs(long long n1, long long n2) {
    RingFixDecideObs o;
    o.id = kId;
    o.lambda1 = kL1;
    o.lambda2 = kL2;
    o.have_float = true;
    o.f1 = static_cast<double>(n1);
    o.f2 = static_cast<double>(n2);
    o.q11 = 1e-5;
    o.q12 = 0.9e-5;
    o.q22 = 1e-5;
    o.ring = 2;
    o.candidate = true;
    o.root = "S30000SIM";
    o.carry_ok = true;
    o.relevel1_s = 1000.0;
    o.relevel2_s = 1000.0;
    return o;
}

/// A run state whose link has been a chord with a float for @p chord_age_s.
NetworkRingFix stateWithChordAge(double now_s, double chord_age_s) {
    NetworkRingFix rf;
    RingFixLink& L = rf.links[kId];
    L.chord_since_s = now_s - chord_age_s;
    L.last_chord_s = now_s - 30.0;
    return rf;
}

/// Loads a minimal ppp-rtk-network configuration with @p ring_fix as the body of network.ring_fix.
bool loadWithRingFix(GnssConfig& cfg, const std::string& ring_fix) {
    LogManager log;
    const fs::path p = gnss_test::tempDir() / "ring_fix_time_keys.json";
    {
        std::ofstream f(p);
        f << "{\n"
             "  \"processing\": {\n"
             "    \"mode\": \"ppp-rtk-network\",\n"
             "    \"active_systems\": [ \"GPS\" ],\n"
             "    \"signal_priorities\": { \"GPS\": \"WC\" }\n"
             "  },\n"
             "  \"network\": {\n"
             "    \"clock_datum_station\": \"AAAA\",\n"
             "    \"ring_fix\": { "
          << ring_fix
          << " },\n"
             "    \"stations\": [\n"
             "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
             "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
             "    ]\n"
             "  }\n"
             "}\n";
    }
    bool ok = false;
    try {
        ok = cfg.loadFromJson(p, log);
    } catch (const std::exception&) {
        ok = false;
    }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// The run-start table's line of one window.
std::string tableLine(const GnssConfig& cfg, NetworkTimeWindow w) {
    const std::vector<std::string> lines = networkTimeWindowsTable(cfg);
    return lines.at(2 + static_cast<std::size_t>(w));
}

}  // namespace

// ---- Defaults ----

TEST(RingFixTimeKeys, TheDefaultsAreTheFrozenValues) {
    EXPECT_EQ(kRingFixWindowDefaultS, 600.0);
    EXPECT_EQ(kRingFixPersistDefaultEpochs, 10);
    const NetworkRingFix rf;
    EXPECT_EQ(rf.window_s, kRingFixWindowDefaultS);
    EXPECT_EQ(rf.persist_epochs, kRingFixPersistDefaultEpochs);
    const NetworkConfig nc;
    EXPECT_EQ(nc.ring_fix.event_window_s, kRingFixWindowDefaultS);
    EXPECT_EQ(nc.ring_fix.persist_epochs, kRingFixPersistDefaultEpochs);
}

// ---- The loader ----

TEST(RingFixTimeKeys, TheLoaderReadsBothKeys) {
    GnssConfig cfg;
    ASSERT_TRUE(loadWithRingFix(cfg, "\"event_window_s\": 150, \"persist_epochs\": 3"));
    EXPECT_EQ(cfg.getNetworkConfig().ring_fix.event_window_s, 150.0);
    EXPECT_EQ(cfg.getNetworkConfig().ring_fix.persist_epochs, 3);
}

TEST(RingFixTimeKeys, TheLoaderRefusesValuesOutOfRange) {
    GnssConfig a, b, c;
    EXPECT_FALSE(loadWithRingFix(a, "\"event_window_s\": -1"));
    EXPECT_FALSE(loadWithRingFix(b, "\"persist_epochs\": 0"));
    EXPECT_FALSE(loadWithRingFix(c, "\"persist_epochs\": 1001"));
}

// ---- The decision reads the run's values ----

TEST(RingFixTimeKeys, AShorterPersistenceDecidesAtItsOwnCount) {
    double now = 100000.0;
    NetworkRingFix rf = stateWithChordAge(now, 2.0 * kRingFixWindowDefaultS);
    rf.persist_epochs = 3;
    for (int k = 1; k < 3; ++k, now += 30.0) {
        const auto ev = ringFixDecideStep(rf, {cleanObs(10, 7)}, now);
        ASSERT_EQ(ev.size(), 1u);
        EXPECT_EQ(ev[0].kind, RingFixEvent::Kind::Refuse);
        EXPECT_EQ(ev[0].refuse, RingFixRefuse::Persist);
    }
    const auto ev = ringFixDecideStep(rf, {cleanObs(10, 7)}, now);
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].kind, RingFixEvent::Kind::Hold);
    EXPECT_TRUE(rf.links.at(kId).held);
}

TEST(RingFixTimeKeys, TheWindowTestReadsTheWindowItIsGiven) {
    const double now = 100000.0;
    RingFixDecideObs o = cleanObs(10, 7);
    o.relevel1_s = now - 200.0;   // a re-level 200 s ago
    const NetworkRingFix rf = stateWithChordAge(now, 2.0 * kRingFixWindowDefaultS);
    const RingFixLink& L = rf.links.at(kId);
    EXPECT_FALSE(ringFixWindowOk(L, o, now - 3600.0, now, kRingFixWindowDefaultS));
    EXPECT_TRUE(ringFixWindowOk(L, o, now - 3600.0, now, 150.0));
}

TEST(RingFixTimeKeys, AShorterWindowAdmitsAChordTheDefaultRefuses) {
    const double now = 100000.0;
    NetworkRingFix dflt = stateWithChordAge(now, 200.0);   // a chord with a float for 200 s
    NetworkRingFix shrt = stateWithChordAge(now, 200.0);
    shrt.window_s = 150.0;
    const auto ev_d = ringFixDecideStep(dflt, {cleanObs(10, 7)}, now);
    const auto ev_s = ringFixDecideStep(shrt, {cleanObs(10, 7)}, now);
    ASSERT_EQ(ev_d.size(), 1u);
    ASSERT_EQ(ev_s.size(), 1u);
    EXPECT_EQ(ev_d[0].refuse, RingFixRefuse::Window);
    EXPECT_EQ(ev_s[0].refuse, RingFixRefuse::Persist);   // past the window, the count starts
}

// ---- The run-start table shows the values in force ----

TEST(RingFixTimeKeys, TheRunStartTableShowsTheValuesInForce) {
    GnssConfig dflt, set;
    ASSERT_TRUE(loadWithRingFix(dflt, "\"rule\": \"gated\""));
    ASSERT_TRUE(loadWithRingFix(set, "\"event_window_s\": 300, \"persist_epochs\": 5"));
    EXPECT_EQ(networkTimeWindowInForce(NetworkTimeWindow::RingFixWindow, set), 300.0);
    EXPECT_EQ(networkTimeWindowInForce(NetworkTimeWindow::RingFixPersist, set), 5.0);
    for (const NetworkTimeWindow w : {NetworkTimeWindow::RingFixWindow, NetworkTimeWindow::RingFixPersist}) {
        EXPECT_EQ(tableLine(dflt, w).find("(default"), std::string::npos) << tableLine(dflt, w);
        EXPECT_NE(tableLine(set, w).find("(default"), std::string::npos) << tableLine(set, w);
    }
    EXPECT_NE(tableLine(set, NetworkTimeWindow::RingFixWindow).find("network.ring_fix.event_window_s"),
              std::string::npos);
    EXPECT_NE(tableLine(set, NetworkTimeWindow::RingFixPersist).find("network.ring_fix.persist_epochs"),
              std::string::npos);
}
