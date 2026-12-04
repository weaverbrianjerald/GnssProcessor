/**
 * @file test_phase_bias_drift.cpp
 * @brief The in-run band-5 phase-bias drift estimate (network.sat_phase_bias_drift; network/carry/PhaseBiasDrift).
 *
 * The loader's default is off and refuses a window or level outside its range; the combination is free of geometry
 * and first-order ionosphere and reads an L5 error as itself; the window statistic accepts white noise at the stated
 * sigma and rejects a common change; the state enters on a rejection and leaves one window after the last; the rate
 * follows the measured change; the per-column rate is the in-run one only for a drifting satellite's band-5 column.
 */

#include <gtest/gtest.h>

#include "common/Constants.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/carry/PhaseBiasDrift.hpp"
#include "network/carry/PhaseBiasQClass.hpp"
#include "network/state/Entities.hpp"
#include "../support/TestTempDir.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

/// A two-station GPS network configuration with @p extra network members (each ending with ",\n").
std::string configText(const std::string& extra) {
    return std::string("{\n")
        + "  \"processing\": {\n"
          "    \"mode\": \"ppp-rtk-network\",\n"
          "    \"active_systems\": [ \"GPS\" ],\n"
          "    \"signal_priorities\": { \"GPS\": \"WCQ\" }\n"
          "  },\n"
          "  \"estimation\": { \"estimate_ifb\": true },\n"
          "  \"network\": {\n"
          "    \"clock_datum_station\": \"AAAA\",\n"
        + extra +
          "    \"stations\": [\n"
          "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
          "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
          "    ]\n"
          "  }\n"
          "}\n";
}

/// A loaded network configuration (the file removed after the load).
struct Loaded {
    LogManager log;
    GnssConfig cfg;
    bool       ok{false};
    Loaded(const std::string& tag, const std::string& extra) {
        const fs::path p = gnss_test::tempDir() / ("pbd_cfg_" + tag + ".json");
        {
            std::ofstream f(p);
            f << configText(extra);
        }
        ok = cfg.loadFromJson(p, log);
        std::error_code ec;
        fs::remove(p, ec);
    }
};

PbDriftParams params() {
    PbDriftParams P;
    P.enable = true;
    P.window_s = 1800.0;
    P.level = 1e-6;
    P.phase_std_m = 0.002;
    P.q_stiff = 1e-12;
    return P;
}

}  // namespace

// ---------------------------------------------------------------------------
// The loader
// ---------------------------------------------------------------------------

TEST(PhaseBiasDriftLoader, DefaultIsOff) {
    Loaded L("default", "");
    ASSERT_TRUE(L.ok);
    const NetworkPbDriftConfig& d = L.cfg.getNetworkConfig().sat_phase_bias_drift;
    EXPECT_FALSE(d.enable);
    EXPECT_DOUBLE_EQ(d.window_s, 1800.0);
    EXPECT_DOUBLE_EQ(d.level, 1e-6);
}

TEST(PhaseBiasDriftLoader, ParsesAndRefusesOutOfRange) {
    Loaded on("on", "    \"sat_phase_bias_drift\": { \"enable\": true, \"window_s\": 3600, \"level\": 1e-5 },\n");
    ASSERT_TRUE(on.ok);
    const NetworkPbDriftConfig& d = on.cfg.getNetworkConfig().sat_phase_bias_drift;
    EXPECT_TRUE(d.enable);
    EXPECT_DOUBLE_EQ(d.window_s, 3600.0);
    EXPECT_DOUBLE_EQ(d.level, 1e-5);
    EXPECT_FALSE(Loaded("w0", "    \"sat_phase_bias_drift\": { \"enable\": true, \"window_s\": 0 },\n").ok);
    EXPECT_FALSE(Loaded("lv", "    \"sat_phase_bias_drift\": { \"enable\": true, \"level\": 0.5 },\n").ok);
    EXPECT_FALSE(Loaded("lz", "    \"sat_phase_bias_drift\": { \"enable\": true, \"level\": 0 },\n").ok);
}

// ---------------------------------------------------------------------------
// The combination
// ---------------------------------------------------------------------------

TEST(PhaseBiasDriftCombination, FreeOfGeometryAndIonosphereAndL5Equivalent) {
    const double f1 = Constants::GPS_L1_FREQ, f2 = Constants::GPS_L2_FREQ, f5 = Constants::GPS_L5_FREQ;
    // A common range (geometry, clocks, troposphere) cancels.
    EXPECT_NEAR(pbDriftCombination(2.0e7, 2.0e7, 2.0e7), 0.0, 1e-6);
    // A first-order ionosphere (phase advance I f1^2 / f^2) cancels.
    const double I = 5.0;
    EXPECT_NEAR(pbDriftCombination(-I, -I * f1 * f1 / (f2 * f2), -I * f1 * f1 / (f5 * f5)), 0.0, 1e-9);
    // An error on the L5 phase alone reads as itself.
    EXPECT_NEAR(pbDriftCombination(0.0, 0.0, 0.0123), 0.0123, 1e-12);
    // The noise factor: sqrt(a1^2 + a2^2 + a5^2) / a5 = 2.015 / 1.2606.
    EXPECT_NEAR(pbDriftNoiseFactor(), 1.5985, 2e-3);
}

// ---------------------------------------------------------------------------
// The screen and the window statistic
// ---------------------------------------------------------------------------

TEST(PhaseBiasDriftScreen, CutsAStepBeyondTheQuantile) {
    // The two-sided normal quantile at 1e-3 is 3.29.
    const std::vector<bool> ok = pbDriftScreen({0.0, 3.0, -3.2, 3.4, -10.0}, 1.0);
    EXPECT_TRUE(ok[0]);
    EXPECT_TRUE(ok[1]);
    EXPECT_TRUE(ok[2]);
    EXPECT_FALSE(ok[3]);
    EXPECT_FALSE(ok[4]);
    EXPECT_FALSE(pbDriftScreen({0.0}, 0.0)[0]);   // no scale: nothing is accepted
}

TEST(PhaseBiasDriftWindow, TooFewArcsFormNothing) {
    EXPECT_FALSE(pbDriftWindowStat({0.01, 0.02}, 0.005).formed);
    EXPECT_TRUE(pbDriftWindowStat({0.01, 0.02, 0.03}, 0.005).formed);
}

TEST(PhaseBiasDriftWindow, WhiteNoiseAtTheStatedSigmaDoesNotReject) {
    // 2,000 satellite-windows of 8 arcs each, white noise at the stated sigma: no rejection at 1e-6.
    std::mt19937 rng(7);
    const double sigma = 0.0045;
    std::normal_distribution<double> g(0.0, sigma);
    int rejected = 0;
    for (int k = 0; k < 2000; ++k) {
        std::vector<double> c(8);
        for (double& x : c) x = g(rng);
        if (pbDriftWindowStat(c, sigma).p < 1e-6) ++rejected;
    }
    EXPECT_EQ(rejected, 0);
}

TEST(PhaseBiasDriftWindow, ACommonChangeRejectsAndTheScatterGuards) {
    // A common change of 15 mm on 8 arcs with 4.5 mm stated noise: z = 15 / (4.5 / sqrt 8) = 9.4.
    const std::vector<double> c{0.015, 0.016, 0.014, 0.0155, 0.0145, 0.015, 0.0152, 0.0148};
    const PbDriftWindowStat s = pbDriftWindowStat(c, 0.0045);
    ASSERT_TRUE(s.formed);
    EXPECT_FALSE(s.measured);   // the scatter is below the stated sigma
    EXPECT_LT(s.p, 1e-6);
    // The same mean with a scatter far above the stated sigma: Student's t on the scatter, not rejected.
    const std::vector<double> w{0.10, -0.08, 0.06, -0.02, 0.09, -0.05, 0.03, -0.01};
    const PbDriftWindowStat sw = pbDriftWindowStat(w, 0.0045);
    ASSERT_TRUE(sw.formed);
    EXPECT_TRUE(sw.measured);
    EXPECT_GT(sw.p, 1e-6);
}

// ---------------------------------------------------------------------------
// The rate and the state
// ---------------------------------------------------------------------------

TEST(PhaseBiasDriftRate, FollowsTheMeasuredChange) {
    PbDriftWindowStat s;
    s.formed = true;
    s.change_m = -0.020;
    s.se_m = 0.002;
    EXPECT_NEAR(pbDriftRate(s, 1800.0, 1e-12), 0.022 * 0.022 / 1800.0, 1e-18);
    s.change_m = 0.0;
    s.se_m = 0.0;
    EXPECT_DOUBLE_EQ(pbDriftRate(s, 1800.0, 1e-12), 1e-12);   // never below the stiff rate
}

TEST(PhaseBiasDriftState, EntersOnARejectionAndLeavesAWindowAfterTheLast) {
    const PbDriftParams P = params();
    PbDriftSat st;
    PbDriftWindowStat quiet;
    quiet.formed = true;
    quiet.n = 8;
    quiet.change_m = 0.001;
    quiet.se_m = 0.0016;
    quiet.p = 0.5;
    PbDriftWindowStat drift = quiet;
    drift.change_m = 0.020;
    drift.p = 1e-9;
    EXPECT_EQ(pbDriftStep(st, quiet, P, 0.0), 0);
    EXPECT_FALSE(st.drifting);
    EXPECT_EQ(pbDriftStep(st, drift, P, 30.0), 1);
    EXPECT_TRUE(st.drifting);
    EXPECT_DOUBLE_EQ(st.entered_s, 30.0);
    EXPECT_NEAR(st.q_m2ps, (0.020 + 0.0016) * (0.020 + 0.0016) / 1800.0, 1e-18);
    // Quiet epochs inside a window of the last rejection: still drifting, the rate re-read.
    EXPECT_EQ(pbDriftStep(st, quiet, P, 60.0), 0);
    EXPECT_TRUE(st.drifting);
    EXPECT_EQ(pbDriftStep(st, quiet, P, 1800.0), 0);
    EXPECT_TRUE(st.drifting);
    // A window after the last rejection: it leaves.
    EXPECT_EQ(pbDriftStep(st, quiet, P, 1830.0), -1);
    EXPECT_FALSE(st.drifting);
    EXPECT_EQ(st.entries, 1);
    // A statistic that does not form never enters.
    PbDriftSat st2;
    EXPECT_EQ(pbDriftStep(st2, PbDriftWindowStat{}, P, 0.0), 0);
    EXPECT_FALSE(st2.drifting);
}

TEST(PhaseBiasDriftRate, OnlyADriftingSatellitesBand5ColumnTakesTheInRunRate) {
    const double q0 = 1e-12;
    net::SatTable sats;
    PbDriftSat d;
    d.drifting = true;
    d.q_m2ps = 3e-7;
    net::put(sats, *net::satIdKey("G08"), &net::SatelliteState::pb_drift) = d;
    PbDriftSat q;   // tested, not drifting
    net::put(sats, *net::satIdKey("G01"), &net::SatelliteState::pb_drift) = q;
    EXPECT_DOUBLE_EQ(networkPhaseBiasQ({}, sats, "G08", "L5Q", q0), 3e-7);
    EXPECT_DOUBLE_EQ(networkPhaseBiasQ({}, sats, "G08", "L1C", q0), q0);
    EXPECT_DOUBLE_EQ(networkPhaseBiasQ({}, sats, "G08", "L2W", q0), q0);
    EXPECT_DOUBLE_EQ(networkPhaseBiasQ({}, sats, "G01", "L5Q", q0), q0);
    EXPECT_DOUBLE_EQ(networkPhaseBiasQ({}, sats, "G12", "L5Q", q0), q0);
    // Before a class: a drifting satellite takes its own rate.
    const std::vector<NetworkPbQClass> classes{{'G', "BLOCKIIF", '5', 6.0e-7}};
    net::put(sats, *net::satIdKey("G08"), &net::SatelliteState::block) = "BLOCKIIF";
    EXPECT_DOUBLE_EQ(networkPhaseBiasQ(classes, sats, "G08", "L5Q", q0), 3e-7);
}
