/**
 * @file test_gf_jump_witness_engine.cpp
 * @brief The user's geometry-free jump test asking the satellite's other phases, in the real-time engine's slip seam
 *        (estimation.cycle_slip.gf_jump_witness): a flag at which nothing broke, nor in the step it is compared with, resets
 *        nothing; every other flag and every other test resets as before; a break that shows one epoch later is reset then;
 *        and off it changes nothing.
 *
 * The receiver has eight GPS satellites with L1C, L2W, L2X and L5Q at 30 s, under a slow ionosphere.  The phases have no
 * noise, so the test flags nothing by chance.  A flag without a slip is a step of the slant ionosphere of G24 by half a
 * metre, which the test takes for six cycles on both carriers.
 */

#include <gtest/gtest.h>

#include "common/Constants.hpp"
#include "math/TimeUtils.hpp"
#include "realtime/RealTimeEngine.hpp"
#include "slip/MwSlipDetector.hpp"
#include "support/TestTempDir.hpp"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

// House friend-shim idiom: expose only the seams this suite needs.
struct GfJumpWitnessTestAccess {
    static void initialize(RealTimeEngine& e) {
        e.state_manager_    = std::make_unique<StateManager>(5, e.log_manager_, e.config_);
        e.mw_slip_detector_ = std::make_unique<MwSlipDetector>(e.config_, e.log_manager_);
    }
    static StateManager& states(RealTimeEngine& e) { return *e.state_manager_; }
    static RealTimeEngine::RtEpochContext context(const std::vector<RinexObservation>& raw,
                                                  const std::vector<PppObservation>& obs, const GnssTime& time) {
        RealTimeEngine::RtEpochContext ctx{ raw };
        ctx.epoch_prefix = "[test] ";
        ctx.current_time = time;
        ctx.dt           = 30.0;
        ctx.modeled_obs  = obs;
        return ctx;
    }
    /// One epoch of the slip seam.
    static void runEpoch(RealTimeEngine& e, const std::vector<PppObservation>& obs, const GnssTime& time) {
        const std::vector<RinexObservation> raw;
        auto ctx = context(raw, obs, time);
        e.detectAndRepairSlips(ctx);
    }
    /// One epoch of the geometry-free test and its response alone; the satellites the response says it reset.
    static std::set<std::string> respond(RealTimeEngine& e, const std::vector<PppObservation>& obs,
                                         const GnssTime& time) {
        const std::vector<RinexObservation> raw;
        auto ctx = context(raw, obs, time);
        std::map<std::string, GfJumpUserLinkEpoch> gf;
        e.gfJumpTest_(ctx, gf);
        if (GfJumpWitness::armed(e.config_.getCycleSlipConfig()))
            e.gf_jump_.witness.advance(obs, TimeUtils::continuousGpsSeconds(time), 30.0, false, 3);
        return e.gfJumpRespond_(ctx, gf, {});
    }
    static long long flags(const RealTimeEngine& e) { return e.gf_jump_.counters.flags; }
    static const GfJumpWitness& witness(const RealTimeEngine& e) { return e.gf_jump_.witness; }
    static SlipResetCounts resets(const RealTimeEngine& e) { return e.gf_jump_.resets.counts(); }
};

namespace {

using Keys = std::set<std::string>;

/// A small portable generator: 64-bit LCG and Box-Muller (the same draws on every standard library).
struct Gauss {
    std::uint64_t s;
    double uniform() {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        return (static_cast<double>(s >> 11) + 0.5) / 9007199254740992.0;
    }
    double next() { return std::sqrt(-2.0 * std::log(uniform())) * std::cos(6.283185307179586 * uniform()); }
};

double frequency(const std::string& signal) {
    return signal[1] == '1' ? Constants::GPS_L1_FREQ : signal[1] == '2' ? Constants::GPS_L2_FREQ : Constants::GPS_L5_FREQ;
}

class GfJumpWitnessEngineTest : public ::testing::Test {
protected:
    LogManager log;
    GnssConfig config;
    std::unique_ptr<RealTimeEngine> engine;
    const std::vector<std::string> sats{ "G01", "G03", "G06", "G08", "G09", "G10", "G24", "G14" };
    Gauss  noise{ 20261207 };                                        ///< Of the codes.
    int    k{ 0 };                                                   ///< Epochs so far.
    double ionosphere{ 0.0 };                                        ///< The steps of G24's ionosphere so far (m on L1).
    std::map<std::string, double> slips;                             ///< The slips of G24 so far (cycles), by signal.
    std::set<std::string> missing;                                   ///< The phases G24 does not have.
    std::string lock_lost;                                           ///< G24's loss-of-lock bit at the next epoch.

    void SetUp() override { build(true); }

    void build(bool witness) {
        const auto path = gnss_test::tempDir() / "gf_jump_witness_engine.json";
        {
            std::ofstream out(path);
            out << R"({
                "processing": {"mode": "ppp-rtk", "active_systems": ["GPS"]},
                "estimation": {
                    "estimate_velocity": false, "estimate_phase_clock": false, "estimate_ifb": false,
                    "estimate_sat_biases": false, "ambiguity_resolution": {"mode": 0},
                    "between_satellite_sd": {"enabled": false},
                    "cycle_slip": {"gf_jump_m": 4, "gf_jump_witness": )" << (witness ? "true" : "false") << R"(}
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
        GfJumpWitnessTestAccess::initialize(*engine);
        for (const std::string& sat : sats)
            for (const char* signal : { "_L1C", "_L2W" }) states().addAmbiguity(sat + signal, 0.0, 0.02);
        noise      = Gauss{ 20261207 };
        k          = 0;
        ionosphere = 0.0;
        slips.clear();
        missing.clear();
    }

    StateManager& states() { return GfJumpWitnessTestAccess::states(*engine); }
    long long flags() { return GfJumpWitnessTestAccess::flags(*engine); }
    const GfJumpWitnessCounters& counters() { return GfJumpWitnessTestAccess::witness(*engine).counters(); }
    GnssTime time() const { return GnssTime{ 2400, 345600.0 + 30.0 * k }; }

    /// The next epoch's observations.
    std::vector<PppObservation> observe() {
        ++k;
        std::vector<PppObservation> obs;
        for (std::size_t j = 0; j < sats.size(); ++j) {
            const bool target = sats[j] == "G24";
            PppObservation o{};
            o.satellite = sats[j];
            o.time      = time();
            o.elevation = 20.0 + 8.0 * static_cast<double>(j);
            const double range = 2.2e7 + 650.0 * static_cast<double>(j + 1) * k;
            const double iono  = 4.0 + 0.6 * std::sin(0.02 * k + 0.9 * static_cast<double>(j))
                               + (target ? ionosphere : 0.0);
            const auto iono_on = [&](const std::string& signal) {
                return iono * std::pow(Constants::GPS_L1_FREQ / frequency(signal), 2);
            };
            for (const std::string signal : { "L1C", "L2W", "L2X", "L5Q" }) {
                const double metres = range - iono_on(signal);
                if (target && missing.count(signal)) continue;
                o.raw_observed[signal] = metres * frequency(signal) / Constants::SPEED_OF_LIGHT
                                       + (target && slips.count(signal) ? slips.at(signal) : 0.0);
                o.lli_flags[signal] = 0;
            }
            for (const std::string signal : { "C1C", "C2W" }) {
                o.observed[signal] = o.raw_observed[signal] = range + iono_on(signal) + 0.1 * noise.next();
                o.variances[signal] = 0.1 * 0.1;
            }
            for (const char* signal : { "L1C", "L2W" }) {
                o.observed[signal]  = o.raw_observed[signal];
                o.variances[signal] = 0.0005 * 0.0005;
            }
            if (target && !lock_lost.empty()) o.lli_flags[lock_lost] = 1;
            obs.push_back(o);
        }
        lock_lost.clear();
        return obs;
    }
    void epoch() {
        const auto obs = observe();
        GfJumpWitnessTestAccess::runEpoch(*engine, obs, time());
    }
    /// Enough epochs for the test's own measure of each satellite.
    void warm() {
        for (int i = 0; i < 30; ++i) epoch();
        ASSERT_EQ(resetKeys(), Keys{});
        ASSERT_EQ(flags(), 0);
    }
    /// An epoch at which the test flags G24 though nothing broke.
    void flagWithoutASlip(double step = 0.5) {
        const long long before = flags();
        ionosphere += step;
        epoch();
        ASSERT_EQ(flags(), before + 1);
    }
    /// An epoch with slips of G24.
    void slip(const std::map<std::string, double>& cycles) {
        for (const auto& [signal, n] : cycles) slips[signal] += n;
        epoch();
    }
    /// The ambiguities reset so far (their variance is back at the configured 100 m standard deviation).
    Keys resetKeys() {
        Keys out;
        for (const std::string& sat : sats)
            for (const char* signal : { "_L1C", "_L2W" }) {
                const int i = states().getAmbiguityIndex(sat + signal);
                if (i >= 0 && states().getCovariance()(i, i) > 1.0) out.insert(sat + signal);
            }
        return out;
    }
    const Keys both{ "G24_L1C", "G24_L2W" };
};

// ---- The flag ---------------------------------------------------------------------------------------------------------

TEST_F(GfJumpWitnessEngineTest, AQuietFlagResetsNothing) {
    warm();
    states().setFrozenPivotSatellites({ "G24" });
    flagWithoutASlip();
    EXPECT_EQ(resetKeys(), Keys{});
    EXPECT_EQ(counters().withheld, 1);
    EXPECT_EQ(counters().withheld_pivot, 1);
    EXPECT_EQ(GfJumpWitnessTestAccess::resets(*engine).ambiguities, 0);
}

TEST_F(GfJumpWitnessEngineTest, TheSameFlagWithTheKeyOffResetsBothCarriers) {
    build(false);
    warm();
    flagWithoutASlip();
    EXPECT_EQ(resetKeys(), both);
    EXPECT_EQ(counters().withheld + counters().stepped, 0);
}

TEST_F(GfJumpWitnessEngineTest, AFlagWithAPhaseStepResets) {
    warm();
    slip({ { "L1C", 1.0 } });
    EXPECT_EQ(flags(), 1);
    EXPECT_EQ(resetKeys(), both);
    EXPECT_EQ(counters().stepped, 1);
}

TEST_F(GfJumpWitnessEngineTest, AFlagWithoutL5Resets) {
    missing = { "L5Q" };
    warm();
    flagWithoutASlip();
    EXPECT_EQ(resetKeys(), both);
    EXPECT_EQ(counters().unread.at("no L5"), 1);
}

// ---- The step the test compares the flagged one with --------------------------------------------------------------------

TEST_F(GfJumpWitnessEngineTest, TheFirstStepOfAnArcIsRead) {
    warm();
    lock_lost = "L1C";
    epoch();                                                         // the bit ends the test's arc of G24
    epoch();                                                         // where the new one starts
    slip({ { "L1C", 1.0 } });                                        // its first step, which the test takes untested
    EXPECT_EQ(flags(), 0);
    epoch();
    EXPECT_EQ(flags(), 1);                                           // the break's echo
    EXPECT_EQ(counters().withheld, 0);
    EXPECT_EQ(counters().compared_stepped, 1);
    EXPECT_EQ(GfJumpWitnessTestAccess::resets(*engine).ambiguities, 2);
}

TEST_F(GfJumpWitnessEngineTest, TheSecondFlagInARowIsAskedTwoEpochsBack) {
    warm();
    slip({ { "L5Q", 1.0 } });                                        // the test, on L1C and L2W, does not see it
    EXPECT_EQ(resetKeys(), Keys{});
    flagWithoutASlip(+0.5);                                          // against the step with the slip
    EXPECT_EQ(resetKeys(), both);
    EXPECT_EQ(counters().compared_stepped, 1);
    flagWithoutASlip(-0.5);                                          // still against that step
    EXPECT_EQ(counters().compared_stepped, 2);
    EXPECT_EQ(counters().withheld, 0);
}

TEST_F(GfJumpWitnessEngineTest, TheEchoOfABreakAfterTwoFlagsResets) {
    warm();
    flagWithoutASlip(+0.5);
    flagWithoutASlip(-0.5);
    slip({ { "L1C", 1.0 } });                                        // the test's new reference, untested
    EXPECT_EQ(counters().withheld, 2);
    epoch();
    EXPECT_EQ(flags(), 3);
    EXPECT_EQ(counters().withheld, 2);
    EXPECT_EQ(counters().compared_stepped, 1);
}

// ---- The other tests --------------------------------------------------------------------------------------------------

TEST_F(GfJumpWitnessEngineTest, AWideLaneOrLockBitResetStillStands) {
    warm();
    lock_lost = "L1L";                                               // a phase that is neither taken nor read
    flagWithoutASlip();
    EXPECT_EQ(counters().withheld, 1);
    EXPECT_EQ(resetKeys(), both);

    build(true);
    warm();
    slip({ { "L1C", 7.0 }, { "L2W", 1.0 }, { "L2X", 1.0 } });        // quiet to the other phases, six wide-lane cycles
    EXPECT_EQ(flags(), 1);
    EXPECT_EQ(counters().withheld, 1);
    EXPECT_EQ(resetKeys(), both);
}

TEST_F(GfJumpWitnessEngineTest, AWithheldResetThatAnotherTestMakesIsCountedApart) {
    warm();
    flagWithoutASlip(+0.5);
    EXPECT_EQ(resetKeys(), Keys{});
    EXPECT_EQ(counters().withheld, 1);
    EXPECT_EQ(counters().withheld_with_other, 0);
    lock_lost = "L1L";                                               // a phase that is neither taken nor read
    flagWithoutASlip(-0.5);
    EXPECT_EQ(resetKeys(), both);                                    // by the lock bit
    EXPECT_EQ(counters().withheld, 2);
    EXPECT_EQ(counters().withheld_with_other, 1);
    EXPECT_EQ(GfJumpWitnessTestAccess::resets(*engine).ambiguities, 0);
}

TEST_F(GfJumpWitnessEngineTest, AWithheldSatelliteIsNotCountedAsResetByAnotherTest) {
    for (const bool witness : { true, false }) {
        SCOPED_TRACE(witness);
        build(witness);
        for (int i = 0; i < 30; ++i) {
            const auto obs = observe();
            GfJumpWitnessTestAccess::respond(*engine, obs, time());
        }
        ionosphere += 0.5;
        const auto obs = observe();
        EXPECT_EQ(GfJumpWitnessTestAccess::respond(*engine, obs, time()), witness ? Keys{} : Keys{ "G24" });
        EXPECT_EQ(flags(), 1);
    }
}

// ---- One epoch later --------------------------------------------------------------------------------------------------

TEST_F(GfJumpWitnessEngineTest, ABreakOneEpochLaterResetsLate) {
    warm();
    flagWithoutASlip();
    slip({ { "L5Q", 1.0 } });                                        // the test, on L1C and L2W, does not see it
    EXPECT_EQ(flags(), 1);
    EXPECT_EQ(resetKeys(), both);
    EXPECT_EQ(counters().later_stepped, 1);
    EXPECT_EQ(GfJumpWitnessTestAccess::resets(*engine).ambiguities, 2);
}

TEST_F(GfJumpWitnessEngineTest, ABreakOneEpochLaterThatIsFlaggedResetsOnce) {
    warm();
    flagWithoutASlip();
    slip({ { "L1C", 1.0 } });
    EXPECT_EQ(flags(), 2);
    EXPECT_EQ(resetKeys(), both);
    EXPECT_EQ(counters().stepped, 1);
    EXPECT_EQ(counters().later_stepped, 1);
    EXPECT_EQ(GfJumpWitnessTestAccess::resets(*engine).ambiguities, 2);
}

TEST_F(GfJumpWitnessEngineTest, AQuietEpochLaterEndsIt) {
    warm();
    flagWithoutASlip();
    epoch();
    EXPECT_EQ(counters().later_quiet, 1);
    slip({ { "L5Q", 1.0 } });
    EXPECT_EQ(resetKeys(), Keys{});
    EXPECT_EQ(counters().later_stepped, 0);
}

TEST_F(GfJumpWitnessEngineTest, APhaseMissingOneEpochLaterEndsItUnread) {
    warm();
    flagWithoutASlip();
    missing = { "L5Q" };
    epoch();
    EXPECT_EQ(counters().later_unread.at("no L5"), 1);
    missing.clear();
    slip({ { "L5Q", 1.0 } });
    EXPECT_EQ(resetKeys(), Keys{});
}

TEST_F(GfJumpWitnessEngineTest, TheEpochAfterTwoFlagsIsRead) {
    warm();
    flagWithoutASlip(+0.5);
    flagWithoutASlip(-0.5);
    slip({ { "L1C", 1.0 } });                                        // the test's new reference, untested
    EXPECT_EQ(flags(), 2);
    EXPECT_EQ(resetKeys(), both);
    EXPECT_EQ(counters().later_quiet, 1);
    EXPECT_EQ(counters().later_stepped, 1);
    EXPECT_EQ(GfJumpWitnessTestAccess::resets(*engine).ambiguities, 2);
}

// ---- A storm, and the count -------------------------------------------------------------------------------------------

TEST_F(GfJumpWitnessEngineTest, AStormOfFlagsResetsNothing) {
    warm();
    for (int i = 0; i < 12; ++i) {
        ionosphere += i % 2 ? -0.5 : 0.5;
        epoch();
    }
    EXPECT_GE(flags(), 5);
    EXPECT_EQ(counters().withheld, flags());
    EXPECT_EQ(resetKeys(), Keys{});
}

TEST_F(GfJumpWitnessEngineTest, TheFlagsAreTheSameWithTheKeyOnAndOff) {
    std::vector<long long> on, off;
    for (const bool witness : { true, false }) {
        build(witness);
        for (int i = 0; i < 60; ++i) {
            if (i >= 30) ionosphere += (i % 3 - 1) * 0.5;
            if (i == 45) slips["L1C"] += 1.0;
            epoch();
            (witness ? on : off).push_back(flags());
        }
    }
    EXPECT_EQ(on, off);
    EXPECT_GE(on.back(), 5);
}

TEST_F(GfJumpWitnessEngineTest, TheRunEndLineAddsUp) {
    warm();
    for (int i = 0; i < 40; ++i) {
        ionosphere += (i % 3 - 1) * 0.5;
        missing = i % 10 == 9 ? std::set<std::string>{ "L5Q" } : std::set<std::string>{};
        if (i % 8 == 7) slips["L1C"] += 1.0;
        epoch();
    }
    for (int i = 0; i < 6; ++i) epoch();                             // quiet, so that nothing is left to look at
    const GfJumpWitnessCounters& c = counters();
    long long unread = 0, compared_unread = 0, later_unread = 0;
    for (const auto& [reason, n] : c.unread) unread += n;
    for (const auto& [reason, n] : c.compared_unread) compared_unread += n;
    for (const auto& [reason, n] : c.later_unread) later_unread += n;
    EXPECT_GT(c.stepped, 0);
    EXPECT_GT(unread, 0);
    EXPECT_GT(c.compared_stepped, 0);
    EXPECT_GT(c.withheld, 0);
    EXPECT_EQ(c.stepped + unread + c.compared_stepped + compared_unread + c.withheld, flags());
    EXPECT_EQ(c.later_quiet + c.later_stepped + later_unread, c.withheld);
    const std::string line = GfJumpWitnessTestAccess::witness(*engine).summary();
    EXPECT_EQ(line.find(std::to_string(flags()) + " flag(s): "), 0u) << line;
    EXPECT_NE(line.find(", 0 not reached"), std::string::npos) << line;
}

} // namespace
} // namespace GnssProcessor
