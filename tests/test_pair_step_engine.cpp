/**
 * @file test_pair_step_engine.cpp
 * @brief The pair-step test in the real-time engine's slip seam (estimation.cycle_slip.pair_step_cyc): a step resets the
 *        satellite's L1C and L2W and nothing else, what the reset met is counted, and at 0 the seam does nothing.
 */

#include <gtest/gtest.h>

#include "realtime/RealTimeEngine.hpp"
#include "slip/MwSlipDetector.hpp"
#include "support/TestTempDir.hpp"

#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

// House friend-shim idiom: expose only the seams this suite needs.
struct PairStepTestAccess {
    static void initialize(RealTimeEngine& e) {
        e.state_manager_    = std::make_unique<StateManager>(5, e.log_manager_, e.config_);
        e.mw_slip_detector_ = std::make_unique<MwSlipDetector>(e.config_, e.log_manager_);
    }
    static StateManager& states(RealTimeEngine& e) { return *e.state_manager_; }
    /// One epoch of the slip seam on @p obs at @p time, @p dt seconds after the last.
    static void runEpoch(RealTimeEngine& e, const std::vector<PppObservation>& obs, const GnssTime& time, double dt,
                         bool gap) {
        const std::vector<RinexObservation> raw;
        RealTimeEngine::RtEpochContext ctx{ raw };
        ctx.epoch_prefix = "[test] ";
        ctx.current_time = time;
        ctx.dt           = dt;
        ctx.gap_detected = gap;
        ctx.modeled_obs  = obs;
        e.detectAndRepairSlips(ctx);
    }
    /// The last accepted fix holds a pair with @p sat as its reference.
    static void setReference(RealTimeEngine& e, const std::string& sat) {
        e.last_ar_ran_ = true;
        e.last_ar_result_.held_pairs.emplace_back();
        e.last_ar_result_.held_pairs.back().sat_ref = sat;
    }
    static const PairStepCounters& counters(const RealTimeEngine& e) { return e.pair_steps_.counters()[0]; }
    static SlipResetCounts resets(const RealTimeEngine& e) { return e.pair_step_resets_.counts(); }
};

namespace {

class PairStepEngineTest : public ::testing::Test {
protected:
    LogManager log;
    GnssConfig config;
    std::unique_ptr<RealTimeEngine> engine;
    const std::vector<std::string> sats{ "G03", "G04", "G31" };
    std::map<std::string, double> difference;          ///< L2W less L2X (cycles), by satellite.
    std::map<std::string, std::string> lock_lost;      ///< A signal with a loss-of-lock bit at the next epoch, by satellite.
    double tow{ 345600.0 };

    void SetUp() override { build("0.35"); }

    void build(const std::string& bound) {
        const auto path = gnss_test::tempDir() / "pair_step_engine.json";
        {
            std::ofstream out(path);
            out << R"({
                "processing": {"mode": "ppp-rtk", "active_systems": ["GPS"]},
                "estimation": {
                    "estimate_velocity": false, "estimate_phase_clock": false, "estimate_ifb": false,
                    "estimate_sat_biases": false, "ambiguity_resolution": {"mode": 0},
                    "between_satellite_sd": {"enabled": false},
                    "cycle_slip": {"pair_step_cyc": )" << bound << R"(}
                },
                "filter": {"initial_std": {"position": 10.0, "clock": 100.0, "troposphere": 0.1,
                                           "ionosphere": 1.0, "ambiguity": 100.0}}
            })";
        }
        const bool loaded = config.loadFromJson(path, log);
        std::error_code ec;
        std::filesystem::remove(path, ec);
        ASSERT_TRUE(loaded);
        engine = std::make_unique<RealTimeEngine>(config, log);
        PairStepTestAccess::initialize(*engine);
        for (const std::string& sat : sats)
            for (const char* signal : { "_L1C", "_L2W", "_L5Q" }) states().addAmbiguity(sat + signal, 0.0, 0.02);
    }

    StateManager& states() { return PairStepTestAccess::states(*engine); }
    const PairStepCounters& counters() { return PairStepTestAccess::counters(*engine); }
    SlipResetCounts resets() { return PairStepTestAccess::resets(*engine); }

    /// The next epoch of the slip seam.
    void epoch(double dt = 30.0, bool gap = false) {
        tow += dt;
        std::vector<PppObservation> obs;
        for (const std::string& sat : sats) {
            PppObservation o{};
            o.satellite = sat;
            o.time      = GnssTime{ 2400, tow };
            o.elevation = 40.0;
            for (const char* signal : { "L1C", "L2W", "L5Q" }) {
                o.observed[signal] = o.raw_observed[signal] = 1.1e8 + 650.0 * tow;
                o.lli_flags[signal] = 0;
            }
            for (const char* signal : { "C1C", "C2W" }) o.observed[signal] = o.raw_observed[signal] = 2.2e7;
            o.raw_observed["L2X"] = o.raw_observed["L2W"] - difference[sat];
            if (lock_lost.count(sat)) o.lli_flags[lock_lost[sat]] = 1;
            obs.push_back(o);
        }
        lock_lost.clear();
        PairStepTestAccess::runEpoch(*engine, obs, GnssTime{ 2400, tow }, dt, gap);
    }

    /// The ambiguities reset so far (their variance is back at the configured 100 m standard deviation).
    std::set<std::string> resetKeys() {
        std::set<std::string> out;
        for (const std::string& sat : sats)
            for (const char* signal : { "_L1C", "_L2W", "_L5Q" }) {
                const int i = states().getAmbiguityIndex(sat + signal);
                if (i >= 0 && states().getCovariance()(i, i) > 1.0) out.insert(sat + signal);
            }
        return out;
    }
};

using Keys = std::set<std::string>;

TEST_F(PairStepEngineTest, AStepResetsL1CAndL2WOfThatSatelliteOnly) {
    epoch();
    epoch();
    EXPECT_EQ(resetKeys(), Keys{});
    difference["G04"] += 0.5;
    epoch();
    EXPECT_EQ(resetKeys(), (Keys{ "G04_L1C", "G04_L2W" }));
    EXPECT_EQ(counters().tests, 6);
    EXPECT_EQ(counters().openings, 3);
    EXPECT_EQ(counters().flags.at("G04"), 1);
    EXPECT_EQ(resets().ambiguities, 2);
    EXPECT_EQ(resets().held + resets().reference + resets().pivot + resets().with_other, 0);
}

TEST_F(PairStepEngineTest, SeveralSatellitesOfOneEpochAreAllReset) {
    epoch();
    for (const std::string& sat : sats) difference[sat] -= 1.0;
    epoch();
    EXPECT_EQ(resetKeys(), (Keys{ "G03_L1C", "G03_L2W", "G04_L1C", "G04_L2W", "G31_L1C", "G31_L2W" }));
}

TEST_F(PairStepEngineTest, AStepOverAGapIsNotSeen) {
    epoch();
    difference["G04"] += 1.0;
    epoch(300.0, true);
    EXPECT_EQ(resetKeys(), Keys{});
    EXPECT_EQ(counters().openings, 6);
}

TEST_F(PairStepEngineTest, TheReferenceAndThePivotAreCounted) {
    epoch();
    PairStepTestAccess::setReference(*engine, "G04");
    states().setFrozenPivotSatellites({ "G31" });
    for (const std::string& sat : sats) difference[sat] += 1.0;
    epoch();
    EXPECT_EQ(resets().reference, 1);
    EXPECT_EQ(resets().pivot, 1);
    EXPECT_EQ(resets().ambiguities, 6);
}

TEST_F(PairStepEngineTest, ASatelliteAnotherTestResetsIsCounted) {
    epoch();
    difference["G03"] += 1.0;
    difference["G04"] += 1.0;
    lock_lost["G04"] = "L5Q";                           // a loss of lock there resets every phase of the satellite
    epoch();
    EXPECT_EQ(resetKeys(), (Keys{ "G03_L1C", "G03_L2W", "G04_L1C", "G04_L2W", "G04_L5Q" }));
    EXPECT_EQ(resets().with_other, 1);
}

TEST_F(PairStepEngineTest, ALossOfLockOnThePairIsLeftToTheLockLossReset) {
    epoch();
    difference["G04"] += 1.0;
    lock_lost["G04"] = "L2W";
    epoch();
    EXPECT_EQ(resetKeys(), (Keys{ "G04_L1C", "G04_L2W", "G04_L5Q" }));
    EXPECT_EQ(counters().lock_bits, 1);
    EXPECT_EQ(resets().ambiguities, 0);
}

TEST_F(PairStepEngineTest, AtZeroTheSeamDoesNothing) {
    build("0");
    epoch();
    difference["G04"] += 1.0;
    epoch();
    EXPECT_EQ(resetKeys(), Keys{});
    EXPECT_EQ(counters().tests + counters().openings, 0);
}

} // namespace
} // namespace GnssProcessor
