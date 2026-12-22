/**
 * @file test_three_carrier_user_engine.cpp
 * @brief The three-carrier slip test at the user (estimation.cycle_slip.three_carrier_m, card L5T2): the test and
 *        response stages of the real-time engine's slip seam on hand-built three-band observations over a real
 *        StateManager.
 *
 * Cases: a quiet receiver is tested without a flag (the condition of the code-outlier skip); an L5 slip is held one
 * epoch (its three phase rows in the update's exclusions, nothing reset) and the step resets L1, L2 and L5; an
 * L1/L2 slip invisible to MW, (4,5,0) as in the user's injected-slip bed, is held and resets the three carriers; a
 * one-epoch spike is held and released with nothing reset; a held satellite with no next epoch is unresolved and
 * resets the three; loss of lock on L1 resets L5 with the pair, loss of lock on L5 alone resets L5; a receiver of
 * five three-band satellites (under the network's cross-section minimum of 8) is tested from its first steps by
 * the small cross-section and stays quiet; an L5 slip there on a young arc is held by the cold form and only the
 * slipped satellite is held, though its step enters every other satellite's mean.
 */

#include <gtest/gtest.h>

#include "realtime/RealTimeEngine.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "support/TestTempDir.hpp"

namespace GnssProcessor {

// House friend-shim idiom: expose only the seams this suite needs.
struct ThreeCarrierUserTestAccess {
    static void initialize(RealTimeEngine& e) {
        e.state_manager_ = std::make_unique<StateManager>(5, e.log_manager_, e.config_);
    }
    static StateManager& states(RealTimeEngine& e) { return *e.state_manager_; }
    /// One epoch of the test and the response on @p obs; the test's results and the update's held-row exclusions.
    static void runEpoch(RealTimeEngine& e, const std::vector<PppObservation>& obs,
                         std::map<std::string, ThreeCarrierLinkEpoch>& out, std::set<std::string>& excluded) {
        const std::vector<RinexObservation> raw;
        RealTimeEngine::RtEpochContext ctx{ raw };
        ctx.epoch_prefix = "[test] ";
        ctx.modeled_obs = obs;
        out.clear();
        e.threeCarrierTest_(ctx, out);
        e.threeCarrierRespond_(ctx, out, {});
        excluded.clear();
        e.addThreeCarrierHoldExclusions_(ctx, excluded);
    }
    static void setPivot(RealTimeEngine& e, const std::string& sat) {
        e.state_manager_->setFrozenPivotSatellites({sat});
    }
    static const ThreeCarrierCounters& counters(const RealTimeEngine& e) { return e.three_carrier_.counters; }
};

namespace {

constexpr double kC  = 299792458.0;
constexpr double kF1 = 1575.42e6, kF2 = 1227.60e6, kF5 = 1176.45e6;
constexpr double kL1 = kC / kF1, kL2 = kC / kF2, kL5 = kC / kF5;
const char* kSig[3] = {"L1C", "L2W", "L5Q"};

class ThreeCarrierUserEngineTest : public ::testing::Test {
protected:
    LogManager log;
    GnssConfig config;
    std::unique_ptr<RealTimeEngine> engine;
    std::vector<std::string> sats{"G01", "G03", "G06", "G08", "G09", "G10", "G24", "G14"};
    std::map<std::string, std::array<double, 3>> slip_m;
    int k{0};
    std::set<std::string> excluded;     ///< the last epoch's update exclusions from the hold
    std::map<std::string, ThreeCarrierLinkEpoch> last;

    void SetUp() override {
        const auto path = gnss_test::tempDir() / "three_carrier_user.json";
        {
            std::ofstream out(path);
            out << R"({
                "processing": {"mode": "ppp-rtk", "active_systems": ["GPS"]},
                "estimation": {
                    "estimate_velocity": false, "estimate_phase_clock": false, "estimate_ifb": false,
                    "estimate_sat_biases": false, "ambiguity_resolution": {"mode": 0},
                    "between_satellite_sd": {"enabled": false},
                    "cycle_slip": {"three_carrier_m": 4}
                },
                "filter": {"initial_std": {"position": 10.0, "clock": 100.0, "troposphere": 0.1,
                                           "ionosphere": 1.0, "ambiguity": 100.0}}
            })";
        }
        const bool loaded = config.loadFromJson(path, log);
        std::error_code ec;
        std::filesystem::remove(path, ec);
        ASSERT_TRUE(loaded);
        ASSERT_EQ(config.getCycleSlipConfig().three_carrier_m, 4);
        engine = std::make_unique<RealTimeEngine>(config, log);
        ThreeCarrierUserTestAccess::initialize(*engine);
        for (const auto& s : sats) {
            slip_m[s] = {0.0, 0.0, 0.0};
            for (const char* sg : kSig) states().addAmbiguity(s + "_" + sg, 0.0, 0.02);
        }
    }

    StateManager& states() { return ThreeCarrierUserTestAccess::states(*engine); }
    const ThreeCarrierCounters& counters() { return ThreeCarrierUserTestAccess::counters(*engine); }

    /// The ambiguity of (sat, band) was reset (its variance is back at the configured 100 m standard deviation).
    bool wasReset(const std::string& sat, int b) {
        const int i = states().getAmbiguityIndex(sat + "_" + kSig[b]);
        return i >= 0 && states().getCovariance()(i, i) > 1.0;
    }

    /// One epoch: range, clock and ionosphere free; 1 mm of phase noise; the target's slip (n1, n2, n5) cycles and
    /// a band-5 phase offset added from this epoch on; loss-of-lock bits on the target.
    void epoch(const std::string& target = "", int n1 = 0, int n2 = 0, int n5 = 0, double l5_m = 0.0,
               bool drop_target = false, int lli_band = -1) {
        std::vector<PppObservation> obs;
        int j = 0;
        for (const std::string& sat : sats) {
            if (drop_target && sat == target) { ++j; continue; }
            if (sat == target) {
                slip_m[sat][0] += n1 * kL1;
                slip_m[sat][1] += n2 * kL2;
                slip_m[sat][2] += n5 * kL5 + l5_m;
            }
            PppObservation o{};
            o.satellite = sat;
            o.elevation = 45.0;
            const double rng  = 2.2e7 + 650.0 * (j + 1) * k;
            const double iono = 4.0 + 0.8 * std::sin(0.05 * k + 0.9 * j);
            const double f[3] = {kF1, kF2, kF5};
            const double lam[3] = {kL1, kL2, kL5};
            for (int b = 0; b < 3; ++b) {
                const double ph = rng - iono * (kF1 / f[b]) * (kF1 / f[b]) + slip_m[sat][b]
                                + 0.001 * std::sin(1.3 * k + 0.7 * j + 2.1 * b);
                o.observed[kSig[b]] = ph / lam[b];
                o.raw_observed[kSig[b]] = ph / lam[b];
                o.lli_flags[kSig[b]] = (sat == target && b == lli_band) ? 1 : 0;
            }
            obs.push_back(o);
            ++j;
        }
        ThreeCarrierUserTestAccess::runEpoch(*engine, obs, last, excluded);
        ++k;
    }
    void warm() { for (int e = 0; e < 30; ++e) epoch(); }
};

}  // namespace

TEST_F(ThreeCarrierUserEngineTest, AQuietReceiverIsTestedWithoutAFlag) {
    warm();
    EXPECT_GT(counters().tests_warm, 0);
    EXPECT_EQ(counters().flags, 0);
    ASSERT_TRUE(last.count("G14"));
    EXPECT_TRUE(last["G14"].tested);      // a tested, quiet phase: an MW mandate here is a code outlier
    EXPECT_FALSE(last["G14"].d_flag);
}

TEST_F(ThreeCarrierUserEngineTest, AnL5SlipIsHeldThenResetsTheThreeCarriers) {
    warm();
    epoch("G14", 0, 0, 1);
    EXPECT_EQ(counters().holds, 1);
    EXPECT_EQ(excluded.size(), 3u);
    EXPECT_TRUE(excluded.count("G14_L5Q"));
    EXPECT_FALSE(wasReset("G14", 2));
    epoch();
    EXPECT_EQ(counters().steps_held, 1);
    EXPECT_TRUE(excluded.empty());
    for (int b = 0; b < 3; ++b) EXPECT_TRUE(wasReset("G14", b)) << b;
}

TEST_F(ThreeCarrierUserEngineTest, AnL1L2SlipMwCannotSeeIsHeldThenResetsTheThreeCarriers) {
    warm();
    epoch("G24", 4, 5, 0);     // one wide-lane cycle: under the MW detector; D moves by -1.67 m
    EXPECT_EQ(counters().holds, 1);
    epoch();
    for (int b = 0; b < 3; ++b) EXPECT_TRUE(wasReset("G24", b)) << b;
}

TEST_F(ThreeCarrierUserEngineTest, AOneEpochSpikeIsHeldAndReleasedWithNothingReset) {
    warm();
    epoch("G14", 0, 0, 0, 0.25);
    EXPECT_EQ(counters().holds, 1);
    epoch("G14", 0, 0, 0, -0.25);
    EXPECT_EQ(counters().spikes, 1);
    for (int b = 0; b < 3; ++b) EXPECT_FALSE(wasReset("G14", b)) << b;
}

TEST_F(ThreeCarrierUserEngineTest, AHeldSatelliteWithNoNextEpochIsUnresolvedAndResetsTheThree) {
    warm();
    epoch("G14", 0, 0, 1);
    epoch("G14", 0, 0, 0, 0.0, /*drop_target=*/true);
    EXPECT_EQ(counters().unresolved, 1);
    for (int b = 0; b < 3; ++b) EXPECT_TRUE(wasReset("G14", b)) << b;
}

TEST_F(ThreeCarrierUserEngineTest, AHeldPivotKeepsItsRowsAndIsCounted) {
    // A BSSD pivot's rows stand in every single difference, so a held pivot's rows are kept in the update and
    // counted; the step still resets the three carriers at the next epoch.
    warm();
    ThreeCarrierUserTestAccess::setPivot(*engine, "G14");
    epoch("G14", 0, 0, 1);
    EXPECT_EQ(counters().holds, 1);
    EXPECT_TRUE(excluded.empty());
    EXPECT_EQ(counters().responses_pivot, 3);
    epoch();
    for (int b = 0; b < 3; ++b) EXPECT_TRUE(wasReset("G14", b)) << b;
}

TEST_F(ThreeCarrierUserEngineTest, LossOfLockOnL1ResetsL5AndOnL5AloneResetsL5) {
    warm();
    epoch("G14", 0, 0, 0, 0.0, false, /*lli_band=*/0);
    EXPECT_TRUE(wasReset("G14", 2));          // the pair is the LLI mandate's (not run here); L5 goes with it
    warm();
    epoch("G09", 0, 0, 0, 0.0, false, /*lli_band=*/2);
    EXPECT_TRUE(wasReset("G09", 2));
    EXPECT_FALSE(wasReset("G09", 0));
    EXPECT_EQ(counters().lli5_refloats, 1);
}

TEST_F(ThreeCarrierUserEngineTest, AFiveSatelliteReceiverIsTestedColdThenWarmWithoutAFlag) {
    sats.resize(5);                           // G01 G03 G06 G08 G09: the network's cross-section needs 8
    warm();
    EXPECT_GT(counters().tests_cold, 0);
    EXPECT_GT(counters().tests_warm, 0);
    EXPECT_EQ(counters().untested, 0);
    EXPECT_EQ(counters().flags, 0);
}

TEST_F(ThreeCarrierUserEngineTest, AnL5SlipOnAYoungArcOfAFiveSatelliteReceiverIsHeldByTheColdForm) {
    sats.resize(5);
    for (int e = 0; e < 3; ++e) epoch();      // two steps: the arc's own variance is not yet formed (m 4)
    epoch("G09", 0, 0, 1);
    ASSERT_TRUE(last.count("G09"));
    EXPECT_TRUE(last["G09"].tested);
    EXPECT_FALSE(last["G09"].warm);
    EXPECT_TRUE(last["G09"].d_flag);
    EXPECT_EQ(counters().flags, 1);           // the slip shifts every other satellite's mean; none of them is held
    EXPECT_EQ(counters().holds, 1);
    epoch();
    EXPECT_EQ(counters().steps_held, 1);
    for (int b = 0; b < 3; ++b) EXPECT_TRUE(wasReset("G09", b)) << b;
}

}  // namespace GnssProcessor
