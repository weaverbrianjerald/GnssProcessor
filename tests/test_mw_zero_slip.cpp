/**
 * @file test_mw_zero_slip.cpp
 * @brief Unit tests for @c estimation.cycle_slip.mw_zero_slip_is_outlier: suite MwZeroSlip.
 *
 * A slip is an integer event on its lane.  A Melbourne-Wubbena flag whose own slip estimate rounds to zero cycles of the
 * lane (the deviation below half the lane's wavelength, nearer "no slip" than "one lane cycle") is a code outlier: no
 * verdict leaves the detector (so no phase reset), the arc is not restarted and the sample is kept out of it; the
 * event is recorded as "outlier, no slip".  Covered here, on synthetic unlocked arcs (no bias correction, the path of
 * the three-band user's L2/L5 lane): a jump of 0.1 lane cycle on the 5.861 m L2/L5 lane is a slip with the key off and
 * an outlier with no slip with it on; a jump of one lane cycle is a slip either way; on the L1/L2 lane at an ordinary
 * MW noise (0.15 m) the threshold sits above half the lane (above a whole cycle for a single sample), so the key gives
 * the same verdict as without it and the rule cannot
 * act; every flag is recorded as an event (slip or outlier) whatever the key; a detector whose owner never asked for
 * the event list (as the network's station detectors) keeps none after many flags, only the per-lane counts.
 */
#include <gtest/gtest.h>

#include "common/PppObservation.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "slip/MwDetectorWork.hpp"
#include "slip/MwSlipDetector.hpp"

#include <filesystem>
#include <fstream>
#include <optional>
#include <random>
#include <string>
#include <system_error>
#include <vector>
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

namespace GnssProcessor {

/// Befriended in MwSlipDetector.hpp: an unlocked arc through processMwSample.
struct MwZeroSlipTestAccess {
    /// Feeds @p n samples of an unlocked arc (MW level 1.234 m, Gaussian noise of @p sd), 30 s apart, then one sample
    /// @p jump_m off the level; returns whether that last sample flagged a slip (a verdict left the detector).
    static bool runArc(MwSlipDetector& det, const std::string& sig1, const std::string& sig2, double lambda,
                       double sd, double jump_m, int n = 60, const std::string& sat = "G06") {
        MwSlipDetector::MwLane lane;
        lane.satellite = sat;
        lane.sig1 = sig1;
        lane.sig2 = sig2;
        lane.stats_key = sat + "_" + sig1 + "_" + sig2;
        const MwSlipDetector::MwSdFrame frame{};
        std::mt19937 rng(20261203);
        std::normal_distribution<double> g(0.0, sd);
        PppObservation obs;
        obs.satellite = sat;
        obs.time.week = 2420;
        MwSlipDetector::MwSample s;
        s.lambda_wl = lambda;
        s.bia_corrected = false;
        for (int k = 0; k < n; ++k) {
            obs.time.tow = 270000.0 + 30.0 * k;
            s.mw_m = 1.234 + g(rng);
            EXPECT_FALSE(det.processMwSample(obs, lane, s, frame).has_value()) << "a quiet sample flagged at " << k;
        }
        obs.time.tow = 270000.0 + 30.0 * n;
        s.mw_m = 1.234 + jump_m;
        return det.processMwSample(obs, lane, s, frame).has_value();
    }
};

}  // namespace GnssProcessor

using namespace GnssProcessor;

namespace {

namespace fs = std::filesystem;

/// A detector with its own configuration (the detector keeps a reference to it).
struct Det {
    LogManager log;
    GnssConfig config;
    std::optional<MwSlipDetector> det;
    Det(bool zero_rule, const char* tag) {
        const fs::path p = gnss_test::tempDir() / (std::string("gnss_mw_zero_") + tag + ".json");
        {
            std::ofstream f(p);
            f << (zero_rule ? R"({ "estimation": { "cycle_slip": { "mw_zero_slip_is_outlier": true } } })" : R"({ })");
        }
        EXPECT_TRUE(config.loadFromJson(p, log));
        std::error_code ec;
        fs::remove(p, ec);
        det.emplace(config, log);
        det->recordLaneEvents();   // as the user engine does
    }
};

bool runArc(Det& d, const std::string& sig1, const std::string& sig2, double lambda, double sd, double jump_m) {
    return MwZeroSlipTestAccess::runArc(*d.det, sig1, sig2, lambda, sd, jump_m);
}

constexpr double kL2L5 = 5.861;    // the L2/L5 lane (m)
constexpr double kL1L2 = 0.862;    // the L1/L2 lane (m)

}  // namespace

TEST(MwZeroSlip, LoaderDefaultsOffAndParsesOn) {
    Det off(false, "ld_off");
    Det on(true, "ld_on");
    EXPECT_FALSE(off.config.getCycleSlipConfig().mw_zero_slip_is_outlier);
    EXPECT_TRUE(on.config.getCycleSlipConfig().mw_zero_slip_is_outlier);
}

TEST(MwZeroSlip, AJumpOfATenthOfTheExtraWideLaneIsASlipOffAndAnOutlierWithNoSlipOn) {
    Det off(false, "tenth_off");
    Det on(true, "tenth_on");
    EXPECT_TRUE(runArc(off, "L2W", "L5X", kL2L5, 0.02, 0.10 * kL2L5));
    EXPECT_FALSE(runArc(on, "L2W", "L5X", kL2L5, 0.02, 0.10 * kL2L5));
    const auto ev_off = off.det->drainLaneEvents();
    const auto ev_on = on.det->drainLaneEvents();
    ASSERT_EQ(ev_off.size(), 1u);
    EXPECT_TRUE(ev_off[0].slip);
    ASSERT_EQ(ev_on.size(), 1u);
    EXPECT_FALSE(ev_on[0].slip);
    EXPECT_TRUE(ev_on[0].estimate_known);
    EXPECT_EQ(ev_on[0].estimate, 0);
    EXPECT_EQ(ev_on[0].sig1 + "/" + ev_on[0].sig2, "L2W/L5X");
    EXPECT_GT(std::abs(ev_on[0].dev_m), ev_on[0].thresh_m);   // flagged by the k-sigma test, below half the lane
    EXPECT_NE(on.det->laneEventRunEndLine().find("L2W/L5X: slips 0, outliers with no slip 1"), std::string::npos)
        << on.det->laneEventRunEndLine();
}

TEST(MwZeroSlip, AJumpOfOneExtraWideLaneCycleIsASlipEitherWay) {
    Det off(false, "one_off");
    Det on(true, "one_on");
    EXPECT_TRUE(runArc(off, "L2W", "L5X", kL2L5, 0.02, kL2L5));
    EXPECT_TRUE(runArc(on, "L2W", "L5X", kL2L5, 0.02, kL2L5));
    const auto ev = on.det->drainLaneEvents();
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_TRUE(ev[0].slip);
}

TEST(MwZeroSlip, OnTheL1L2LaneAtAnOrdinaryNoiseTheRuleCannotAct) {
    // At an MW noise of 0.15 m the unlocked arc's threshold sits above half the 0.862 m lane (above a whole cycle, in
    // fact: a single one-cycle jump is not flagged by this gate), so no flagged deviation can round to zero cycles and
    // the key changes nothing: the same verdict with and without it, for jumps of about half, one and two cycles.
    for (const double jump : { 0.45, 0.9, 2.0 * kL1L2 }) {
        Det off(false, "wl_off");
        Det on(true, "wl_on");
        const bool v_off = runArc(off, "L1C", "L2W", kL1L2, 0.15, jump);
        const bool v_on = runArc(on, "L1C", "L2W", kL1L2, 0.15, jump);
        EXPECT_EQ(v_off, v_on) << "jump " << jump;
        for (const auto& e : on.det->drainLaneEvents()) {
            EXPECT_TRUE(e.slip) << "jump " << jump;
            EXPECT_GT(e.thresh_m, 0.5 * kL1L2) << "jump " << jump;
        }
    }
    Det two(true, "wl_two");
    EXPECT_TRUE(runArc(two, "L1C", "L2W", kL1L2, 0.15, 2.0 * kL1L2));   // two cycles: a slip
}

TEST(MwZeroSlip, ADetectorNobodyDrainsKeepsNoEventsOnlyTheCounts) {
    LogManager log;
    GnssConfig config;
    const fs::path p = gnss_test::tempDir() / "gnss_mw_zero_undrained.json";
    {
        std::ofstream f(p);
        f << R"({ "estimation": { "cycle_slip": { "mw_zero_slip_is_outlier": true } } })";
    }
    ASSERT_TRUE(config.loadFromJson(p, log));
    std::error_code ec;
    fs::remove(p, ec);
    MwSlipDetector det(config, log);   // no recordLaneEvents(): nobody drains it
    EXPECT_FALSE(det.recordsLaneEvents());
    int flagged = 0;
    for (int k = 0; k < 20; ++k) {   // one arc per satellite: odd k a one-cycle jump (slip), even k 0.1 cycle (outlier)
        const std::string sat = (k + 1 < 10 ? "G0" : "G") + std::to_string(k + 1);
        flagged += MwZeroSlipTestAccess::runArc(det, "L2W", "L5X", kL2L5, 0.02, (k % 2 ? 1.0 : 0.1) * kL2L5, 60, sat) ? 1 : 0;
    }
    EXPECT_EQ(flagged, 10);   // the one-cycle jumps
    EXPECT_TRUE(det.drainLaneEvents().empty());
    EXPECT_NE(det.laneEventRunEndLine().find("L2W/L5X: slips 10, outliers with no slip 10"), std::string::npos)
        << det.laneEventRunEndLine();
}
