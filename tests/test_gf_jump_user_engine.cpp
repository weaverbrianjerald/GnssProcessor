/**
 * @file test_gf_jump_user_engine.cpp
 * @brief The two-carrier geometry-free jump test at the user (estimation.cycle_slip.gf_jump_m, card GFU): the test
 *        and response stages of the real-time engine's slip seam on hand-built GPS L1/L2 observations over a real
 *        StateManager.
 *
 * Cases: a quiet receiver under a slowly changing ionosphere is tested, first in the receiver's cross-section and then
 * in each satellite's own variance, at about the design rate (at most 3 flags in 800 tests at alpha 1e-3); slips
 * (1,0), (0,1) and (1,1) (this one on a quiet arc) on a warm arc are flagged at their epoch and reset that satellite's L1 and L2 ambiguities and
 * nothing else, (1,1) though the Melbourne-Wubbena step does not move; a slip on a young arc (no own variance yet) is
 * flagged by the cross-section and only the slipped satellite is flagged, though its step enters every other
 * satellite's mean; the step after a slip is clean (the reference is the last clean step); a loss of lock restarts
 * the arc untested (the loss-of-lock mandate answers); a rising satellite with ten times the code noise is compared
 * in the unit of its own model sigma and fires at the level in the cross-section (many times when its model variance
 * claims the others' sigma); key 0 leaves the stages unarmed.
 */

#include <gtest/gtest.h>

#include "realtime/RealTimeEngine.hpp"

#include <array>
#include <cmath>
#include <cstdint>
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
struct GfJumpUserTestAccess {
    static void initialize(RealTimeEngine& e) {
        e.state_manager_ = std::make_unique<StateManager>(5, e.log_manager_, e.config_);
    }
    static StateManager& states(RealTimeEngine& e) { return *e.state_manager_; }
    /// One epoch of the test and the response on @p obs at @p tow (week 2400).
    static void runEpoch(RealTimeEngine& e, const std::vector<PppObservation>& obs, double tow,
                         std::map<std::string, GfJumpUserLinkEpoch>& out) {
        const std::vector<RinexObservation> raw;
        RealTimeEngine::RtEpochContext ctx{ raw };
        ctx.epoch_prefix = "[test] ";
        ctx.current_time = GnssTime{ 2400, tow };
        ctx.modeled_obs  = obs;
        out.clear();
        e.gfJumpTest_(ctx, out);
        e.gfJumpRespond_(ctx, out, {});
    }
    static const GfJumpUserCounters& counters(const RealTimeEngine& e) { return e.gf_jump_.counters; }
    static SlipResetCounts resets(const RealTimeEngine& e) { return e.gf_jump_.resets.counts(); }
};

namespace {

constexpr double kC  = 299792458.0;
constexpr double kF1 = 1575.42e6, kF2 = 1227.60e6;
constexpr double kL1 = kC / kF1, kL2 = kC / kF2;

/// A small portable generator: 64-bit LCG and Box-Muller (the same draws on every standard library).
struct Gauss {
    std::uint64_t s;
    explicit Gauss(std::uint64_t seed) : s(seed) {}
    double uniform() {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        return (static_cast<double>(s >> 11) + 0.5) / 9007199254740992.0;
    }
    double next() { return std::sqrt(-2.0 * std::log(uniform())) * std::cos(6.283185307179586 * uniform()); }
};

class GfJumpUserEngineTest : public ::testing::Test {
protected:
    LogManager log;
    GnssConfig config;
    std::unique_ptr<RealTimeEngine> engine;
    std::vector<std::string> sats{"G01", "G03", "G06", "G08", "G09", "G10", "G24", "G14"};
    std::map<std::string, std::array<double, 2>> slip_m;
    std::set<std::string> absent;          ///< satellites not observed at the next epoch
    std::map<std::string, GfJumpUserLinkEpoch> last;
    Gauss noise{20261203};
    double phase_sigma{0.002};             ///< phase noise (m) of every signal
    double phase_sigma_said{-1.0};         ///< the phase sigma the model variance states, when positive and not the truth
    double code_sigma{0.3};                ///< code noise (m) of every signal
    std::map<std::string, double> code_sigma_of;   ///< a satellite's own code noise (m), in place of code_sigma
    std::map<std::string, double> code_sigma_said; ///< the code sigma its model variance states, when not the truth
    int k{0};

    void SetUp() override { build(4); }

    void build(int m) {
        const auto path = gnss_test::tempDir() / "gf_jump_user.json";
        {
            std::ofstream out(path);
            out << R"({
                "processing": {"mode": "ppp-rtk", "active_systems": ["GPS"]},
                "estimation": {
                    "estimate_velocity": false, "estimate_phase_clock": false, "estimate_ifb": false,
                    "estimate_sat_biases": false, "ambiguity_resolution": {"mode": 0},
                    "between_satellite_sd": {"enabled": false},
                    "cycle_slip": {"gf_jump_m": )" << m << R"(}
                },
                "filter": {"initial_std": {"position": 10.0, "clock": 100.0, "troposphere": 0.1,
                                           "ionosphere": 1.0, "ambiguity": 100.0}}
            })";
        }
        const bool loaded = config.loadFromJson(path, log);
        std::error_code ec;
        std::filesystem::remove(path, ec);
        ASSERT_TRUE(loaded);
        ASSERT_EQ(config.getCycleSlipConfig().gf_jump_m, m);
        engine = std::make_unique<RealTimeEngine>(config, log);
        GfJumpUserTestAccess::initialize(*engine);
        for (const auto& s : sats) {
            slip_m[s] = {0.0, 0.0};
            states().addAmbiguity(s + "_L1C", 0.0, 0.02);
            states().addAmbiguity(s + "_L2W", 0.0, 0.02);
        }
    }

    StateManager& states() { return GfJumpUserTestAccess::states(*engine); }
    const GfJumpUserCounters& counters() { return GfJumpUserTestAccess::counters(*engine); }

    /// The ambiguity of (sat, signal) was reset (its variance is back at the configured 100 m standard deviation).
    bool wasReset(const std::string& sat, const char* sig) {
        const int i = states().getAmbiguityIndex(sat + "_" + sig);
        return i >= 0 && states().getCovariance()(i, i) > 1.0;
    }
    int resetCount() {
        int n = 0;
        for (const auto& s : sats) n += wasReset(s, "L1C") + wasReset(s, "L2W");
        return n;
    }

    /// One 30 s epoch: range and clock free (they cancel in GF and MW); a slant ionosphere of a few metres changing
    /// slowly; phase_sigma of phase noise and code_sigma of code noise (the variances the stochastic model would give); the target's slip (n1, n2) cycles from this epoch on;
    /// a loss-of-lock bit on the target's L1.
    void epoch(const std::string& target = "", int n1 = 0, int n2 = 0, bool lli = false) {
        std::vector<PppObservation> obs;
        int j = 0;
        for (const std::string& sat : sats) {
            if (absent.count(sat)) { ++j; continue; }
            if (sat == target) {
                slip_m[sat][0] += n1 * kL1;
                slip_m[sat][1] += n2 * kL2;
            }
            PppObservation o{};
            o.satellite = sat;
            o.elevation = 20.0 + 8.0 * j;
            const double rng  = 2.2e7 + 650.0 * (j + 1) * k;
            const double iono = 4.0 + 0.6 * std::sin(0.02 * k + 0.9 * j) + 0.002 * k;   // L1 metres
            const double i2   = iono * (kF1 / kF2) * (kF1 / kF2);
            const double ph1 = rng - iono + slip_m[sat][0] + phase_sigma * noise.next();
            const double ph2 = rng - i2   + slip_m[sat][1] + phase_sigma * noise.next();
            o.observed["L1C"] = o.raw_observed["L1C"] = ph1 / kL1;
            o.observed["L2W"] = o.raw_observed["L2W"] = ph2 / kL2;
            const double cs = code_sigma_of.count(sat) ? code_sigma_of.at(sat) : code_sigma;
            o.observed["C1C"] = o.raw_observed["C1C"] = rng + iono + cs * noise.next();
            o.observed["C2W"] = o.raw_observed["C2W"] = rng + i2 + cs * noise.next();
            const double ps = phase_sigma_said > 0.0 ? phase_sigma_said : phase_sigma;
            o.variances["L1C"] = o.variances["L2W"] = ps * ps;                     // the stochastic model's output
            const double said = code_sigma_said.count(sat) ? code_sigma_said.at(sat) : cs;
            o.variances["C1C"] = o.variances["C2W"] = said * said;
            o.lli_flags["L1C"] = (sat == target && lli) ? 1 : 0;
            o.lli_flags["L2W"] = 0;
            obs.push_back(o);
            ++j;
        }
        GfJumpUserTestAccess::runEpoch(*engine, obs, 345600.0 + 30.0 * k, last);
        ++k;
    }
    void warm(int n = 30) { for (int e = 0; e < n; ++e) epoch(); }
    int flagsNow() {
        int n = 0;
        for (const auto& [s, o] : last) n += o.flag;
        return n;
    }
};

}  // namespace

TEST_F(GfJumpUserEngineTest, AQuietReceiverIsTestedAtTheDesignRate) {
    warm(102);                                       // 100 tested epochs of 8 satellites
    EXPECT_EQ(counters().tests, 800);
    EXPECT_GT(counters().terms_cold[0], 0);          // the first steps in the cross-section ...
    EXPECT_GT(counters().terms_warm[0], 700);        // ... then the own variance
    EXPECT_GT(counters().terms_warm[1], 700);
    EXPECT_LE(counters().flags, 3);                  // alpha 1e-3: 0.8 expected
    EXPECT_EQ(counters().untested, 0);
}

TEST_F(GfJumpUserEngineTest, AnL1SlipIsFlaggedAndResetsBothCarriersOfThatSatelliteOnly) {
    warm();
    const int before = resetCount();
    epoch("G24", 1, 0);
    ASSERT_TRUE(last.count("G24"));
    EXPECT_TRUE(last["G24"].flag);
    EXPECT_EQ(last["G24"].n1, 1);
    EXPECT_EQ(last["G24"].n2, 0);
    EXPECT_TRUE(wasReset("G24", "L1C"));
    EXPECT_TRUE(wasReset("G24", "L2W"));
    EXPECT_EQ(resetCount() - before, 2);
    EXPECT_EQ(GfJumpUserTestAccess::resets(*engine).ambiguities, 2 * counters().flags);
    epoch();                                         // the next step matches the last clean step again
    EXPECT_FALSE(last["G24"].flag);
}

TEST_F(GfJumpUserEngineTest, AnL2SlipIsFlagged) {
    warm();
    epoch("G14", 0, 1);
    EXPECT_TRUE(last["G14"].flag);
    EXPECT_EQ(last["G14"].n1, 0);
    EXPECT_EQ(last["G14"].n2, 1);
    EXPECT_TRUE(wasReset("G14", "L1C"));
    EXPECT_TRUE(wasReset("G14", "L2W"));
    EXPECT_EQ(flagsNow(), 1);
}

TEST_F(GfJumpUserEngineTest, AnEqualSlipIsFlaggedThoughTheWideLaneDoesNotMove) {
    // On a quiet arc (0.5 mm of phase noise: the GF term's sigma about 1.7 mm) the (1,1) step of 54 mm stands far above
    // the bar.  At 2 mm (sigma about 7 mm) it stands at t of about 8, below the bar of m = 4 with the union bound over
    // the pairs (near 13): card GFU, 2026-12-03, where that detectable size is read.
    phase_sigma = 0.0005;
    warm();
    epoch("G08", 1, 1);                              // GF moves by lambda1 - lambda2 = -0.054 m, MW by 0
    EXPECT_TRUE(last["G08"].flag);
    EXPECT_EQ(last["G08"].n1, last["G08"].n2);
    EXPECT_NEAR(last["G08"].r_m, kL1 - kL2, 0.02);
    EXPECT_TRUE(wasReset("G08", "L2W"));
    EXPECT_EQ(flagsNow(), 1);
}

TEST_F(GfJumpUserEngineTest, ASlipOnAYoungArcIsFlaggedByTheCrossSectionAlone) {
    absent = {"G24"};
    warm();
    absent.clear();
    epoch();                                         // G24 rises: its arc opens
    epoch();                                         // its reference step
    epoch();                                         // its first test, in the cross-section
    EXPECT_EQ(last["G24"].form[0], 'c');
    EXPECT_FALSE(last["G24"].flag);
    epoch("G24", 1, 0);
    EXPECT_EQ(last["G24"].form[0], 'c');
    EXPECT_TRUE(last["G24"].flag);
    EXPECT_EQ(flagsNow(), 1);                        // its step is in every other satellite's mean: none refused
    EXPECT_TRUE(wasReset("G24", "L1C"));
}

TEST_F(GfJumpUserEngineTest, ARisingNoisySatelliteIsComparedInItsOwnModelUnit) {
    // One satellite's code is ten times noisier than the others' (3 m against 0.3 m).  It rises 20 times and stays
    // young (no own variance: every test in the cross-section).  When its model variance says so, its MW step is
    // judged in that unit and its flags stay at the level (60 tests at 1e-3: at most 2).  When its model variance
    // claims the others' 0.3 m (every satellite in one unit, the form before the model unit), the higher satellites'
    // quieter code sets its scale and the same rises flag many times.
    const auto rises = [this](long long& cold_tests) {
        warm();
        int flags = 0;
        cold_tests = 0;
        for (int rise = 0; rise < 20; ++rise) {
            absent = {"G24"};
            epoch();                                 // a gap restarts G24's arc
            absent.clear();
            for (int e = 0; e < 5; ++e) {            // the arc opens, takes its reference step, is tested 3 times
                epoch();
                flags += last["G24"].flag;
                cold_tests += last["G24"].tested && last["G24"].form[1] == 'c';
            }
        }
        return flags;
    };
    code_sigma_of["G24"] = 3.0;
    long long cold_true = 0, cold_said = 0;
    const int flags_true = rises(cold_true);
    build(4);
    code_sigma_said["G24"] = 0.3;
    const int flags_said = rises(cold_said);
    EXPECT_GE(cold_true, 40);
    EXPECT_GE(cold_said, 20);
    EXPECT_LE(flags_true, 2);
    EXPECT_GE(flags_said, 10);
}

TEST_F(GfJumpUserEngineTest, AnMwOwnScaleBelowTheModelIsRaisedToOneModelUnit) {
    // Code far quieter than the model states: the MW own scale is raised to the model's sigma of one MW value
    // ('F').  The GF term has no floor: its own scale stands however far below the stated phase sigma it lies (the
    // user's phase sigma is a weight chosen to be safe, not the receiver's noise).
    phase_sigma      = 0.0002;
    phase_sigma_said = 0.002;
    code_sigma       = 0.03;
    for (const auto& sat : sats) code_sigma_said[sat] = 0.3;
    warm(30);
    ASSERT_TRUE(last.count("G24"));
    const GfJumpUserLinkEpoch& o = last["G24"];
    ASSERT_TRUE(o.tested);
    EXPECT_EQ(o.form[0], 'w');
    EXPECT_LT(o.s[0], std::sqrt(6.0 * 2.0) * 0.002);
    EXPECT_EQ(o.form[1], 'F');
    const double a1 = kF1 / (kF1 - kF2), a2 = kF2 / (kF1 - kF2), b1 = kF1 / (kF1 + kF2), b2 = kF2 / (kF1 + kF2);
    const double mw_unit = std::sqrt((a1 * a1 + a2 * a2) * 0.002 * 0.002 + (b1 * b1 + b2 * b2) * 0.3 * 0.3);
    EXPECT_NEAR(o.s[1], mw_unit, 1e-9);
    EXPECT_EQ(counters().terms_floored[0], 0);
    EXPECT_GT(counters().terms_floored[1], 0);
    EXPECT_LE(counters().flags, 1);
}

TEST_F(GfJumpUserEngineTest, AnMwOwnScaleAboveOneModelUnitIsKept) {
    // Code noisier than the model states: the MW own scale stands ('w'), above the model's sigma.
    code_sigma = 0.6;
    for (const auto& sat : sats) code_sigma_said[sat] = 0.2;
    warm(30);
    const GfJumpUserLinkEpoch& o = last["G24"];
    ASSERT_TRUE(o.tested);
    EXPECT_EQ(o.form[1], 'w');
    const double a1 = kF1 / (kF1 - kF2), a2 = kF2 / (kF1 - kF2), b1 = kF1 / (kF1 + kF2), b2 = kF2 / (kF1 + kF2);
    EXPECT_GT(o.s[1], std::sqrt((a1 * a1 + a2 * a2) * 0.002 * 0.002 + (b1 * b1 + b2 * b2) * 0.2 * 0.2));
}

TEST_F(GfJumpUserEngineTest, AnL1SlipOnAQuietArcIsFlaggedUnderTheMwFloor) {
    // With the MW term floored, a one-cycle L1 slip on a quiet arc is still flagged by the GF term.
    phase_sigma      = 0.0005;
    code_sigma       = 0.03;
    for (const auto& sat : sats) code_sigma_said[sat] = 0.3;
    warm(30);
    epoch("G10", 1, 0);
    ASSERT_TRUE(last.count("G10"));
    EXPECT_TRUE(last["G10"].flag);
    EXPECT_EQ(last["G10"].form[1], 'F');
}

TEST_F(GfJumpUserEngineTest, ALossOfLockRestartsTheArcUntested) {
    warm();
    epoch("G09", 1, 0, /*lli=*/true);
    EXPECT_TRUE(last["G09"].lli);
    EXPECT_FALSE(last["G09"].tested);
    EXPECT_FALSE(last["G09"].flag);
    EXPECT_FALSE(wasReset("G09", "L1C"));            // the loss-of-lock mandate answers, not this test
    EXPECT_EQ(counters().lli_restarts, 1);
}

TEST(GfJumpUserConfig, KeyZeroIsOffAndOutOfRangeIsRefused) {
    LogManager log;
    for (const int m : {0, 4, -1, 1001}) {
        const auto path = gnss_test::tempDir() / "gf_jump_user_cfg.json";
        {
            std::ofstream out(path);
            out << R"({"processing": {"mode": "ppp-rtk", "active_systems": ["GPS"]},
                       "estimation": {"cycle_slip": {"gf_jump_m": )" << m << "}}}";
        }
        GnssConfig config;
        bool loaded = false;
        try { loaded = config.loadFromJson(path, log); } catch (const std::exception&) { loaded = false; }
        std::error_code ec;
        std::filesystem::remove(path, ec);
        if (m < 0 || m > 1000) { EXPECT_FALSE(loaded) << m; continue; }
        ASSERT_TRUE(loaded) << m;
        EXPECT_EQ(config.getCycleSlipConfig().gf_jump_m, m);
    }
    EXPECT_EQ(GnssConfig{}.getCycleSlipConfig().gf_jump_m, 0);   // the default: off
}

}  // namespace GnssProcessor
