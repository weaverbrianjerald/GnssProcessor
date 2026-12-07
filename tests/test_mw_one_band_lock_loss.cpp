/**
 * @file test_mw_one_band_lock_loss.cpp
 * @brief Contract tests for @c estimation.cycle_slip.lli_one_band_reset: suite MwOneBandLockLoss.
 *
 * The Melbourne-Wubbena detector needs two bands with code and phase.  Without the key it leaves a satellite with one
 * band before it reads the receiver's loss-of-lock bits; with it a bit on a phase the filter observes at that epoch
 * asks for the reset of that satellite's phase ambiguities.  Covered here, through detectLargeMwResets:
 *  - a bit on the only observed phase: no reset without the key, one with it;
 *  - a bit on a phase of the file the filter does not observe at that epoch resets nothing, with
 *    @c lli_taken_signals_only off and on (a phase taken before and missing now among them);
 *  - the mask (@c lli_slip_mask) decides which bits count, and a code's indicator never does;
 *  - an epoch with a wide-lane pair reads the same with the key and without;
 *  - two observed phases and no pair (one code missing): a bit on either resets both;
 *  - the combined parameterization: the ionosphere-free phase without its code;
 *  - a detector whose owner never called applyUserLockLossScope (the network's station detectors) is unchanged;
 *  - the return edge: the pair's arc goes on, and its first sample after the bit is marked;
 *  - the events are drained once, with the filter's sigma, and counted for the run end.
 */
#include <gtest/gtest.h>

#include "common/PppObservation.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "slip/MwSlipDetector.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <vector>
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

using namespace GnssProcessor;

namespace {

namespace fs = std::filesystem;

using Keys = std::set<std::string>;
using Bits = std::map<std::string, int>;

constexpr const char* kOneBandOff = R"({ })";
constexpr const char* kOneBandOn = R"({ "estimation": { "cycle_slip": { "lli_one_band_reset": true } } })";
constexpr const char* kOneBandAndTaken =
    R"({ "estimation": { "cycle_slip": { "lli_one_band_reset": true, "lli_taken_signals_only": true } } })";

/// A detector with its own configuration (the detector keeps a reference to it).
struct OneBandDet {
    LogManager log;
    GnssConfig config;
    std::optional<MwSlipDetector> det;

    /// @param json The configuration.
    /// @param tag  Name of its scratch file.
    /// @param user Whether the owner applies the key, as the user's do and the network's do not.
    OneBandDet(const char* json, const char* tag, bool user = true) {
        const fs::path p = gnss_test::tempDir() / (std::string("gnss_mw_one_band_") + tag + ".json");
        {
            std::ofstream f(p);
            f << json;
        }
        EXPECT_TRUE(config.loadFromJson(p, log));
        std::error_code ec;
        fs::remove(p, ec);
        det.emplace(config, log);
        if (user) det->applyUserLockLossScope();
    }

    /// One epoch of one satellite; the ambiguity keys the detector asks to reset.
    Keys resets(const PppObservation& obs) {
        Keys keys;
        for (const auto& r : det->detectLargeMwResets({ obs })) keys.insert(r.amb_key);
        return keys;
    }
};

/// Constant code and phase of Galileo E1, E5a and E6 in the file, at epoch @p k (30 s apart).
/// @param observed The observables the filter takes at this epoch.
/// @param lli      The loss-of-lock indicators.
PppObservation e07(int k, const Keys& observed, const Bits& lli = {}) {
    PppObservation obs{};
    obs.satellite = "E07";
    obs.system = System::Galileo;
    obs.time.week = 2420;
    obs.time.tow = 270000.0 + 30.0 * k;
    obs.elevation = 60.0;
    double cycles = 1.2e8;
    for (const char* band : { "1", "5", "6" }) {
        obs.raw_observed[std::string("C") + band + "X"] = 2.4e7;
        obs.raw_observed[std::string("L") + band + "X"] = cycles;
        cycles -= 1.0e7;
    }
    for (const std::string& key : observed) {
        const auto it = obs.raw_observed.find(key);
        obs.observed[key] = it != obs.raw_observed.end() ? it->second : 2.4e7;
    }
    for (const auto& [signal, v] : lli) obs.lli_flags[signal] = v;
    return obs;
}

const Keys kE1 = { "C1X", "L1X" };                        ///< One band: E5a is missing.
const Keys kE1AndE5a = { "C1X", "L1X", "C5X", "L5X" };    ///< Two bands: a wide-lane pair.

/// The filter's sigma where it carries no ambiguity.
double noSigma(const std::string&) { return std::numeric_limits<double>::quiet_NaN(); }

}  // namespace

TEST(MwOneBandLockLoss, LoaderDefaultsOffAndParsesOn) {
    OneBandDet off(kOneBandOff, "ld_off");
    OneBandDet on(kOneBandOn, "ld_on");
    EXPECT_FALSE(off.config.getCycleSlipConfig().lli_one_band_reset);
    EXPECT_FALSE(off.det->oneBandLockLossActive());
    EXPECT_TRUE(on.config.getCycleSlipConfig().lli_one_band_reset);
    EXPECT_TRUE(on.det->oneBandLockLossActive());
    EXPECT_FALSE(on.det->lockLossScopeActive());   // the other key is its own
}

TEST(MwOneBandLockLoss, ABitOnTheOnlyObservedPhaseResetsItWithTheKeyOnly) {
    OneBandDet off(kOneBandOff, "only_off");
    OneBandDet on(kOneBandOn, "only_on");
    EXPECT_TRUE(off.resets(e07(0, kE1, { { "L1X", 1 } })).empty());
    EXPECT_EQ(on.resets(e07(0, kE1, { { "L1X", 1 } })), Keys{ "E07_L1X" });
    EXPECT_TRUE(on.resets(e07(1, kE1)).empty());   // no bit, no reset
}

TEST(MwOneBandLockLoss, ABitOnAPhaseNotObservedNowResetsNothing) {
    for (const char* json : { kOneBandOn, kOneBandAndTaken }) {
        OneBandDet det(json, json == kOneBandOn ? "absent" : "absent_taken");
        EXPECT_TRUE(det.resets(e07(0, kE1AndE5a)).empty());
        EXPECT_TRUE(det.resets(e07(1, kE1, { { "L6X", 1 } })).empty());   // never taken
        EXPECT_TRUE(det.resets(e07(2, kE1, { { "L5X", 1 } })).empty());   // taken at epoch 0, missing now
        EXPECT_TRUE(det.det->drainOneBandLockLosses(noSigma).empty());
        // Beside a bit on the observed phase they change nothing.
        EXPECT_EQ(det.resets(e07(3, kE1, { { "L1X", 1 }, { "L5X", 1 } })), Keys{ "E07_L1X" });
    }
}

TEST(MwOneBandLockLoss, TheMaskDecidesWhichBitsCountAndACodeNeverDoes) {
    OneBandDet on(kOneBandOn, "mask");
    EXPECT_TRUE(on.resets(e07(0, kE1, { { "L1X", 4 } })).empty());   // bit 2: no loss of lock under the default mask 3
    EXPECT_TRUE(on.resets(e07(1, kE1, { { "C1X", 1 } })).empty());
    EXPECT_EQ(on.resets(e07(2, kE1, { { "L1X", 2 } })), Keys{ "E07_L1X" });
}

TEST(MwOneBandLockLoss, AnEpochWithAPairReadsTheSame) {
    OneBandDet off(kOneBandOff, "pair_off");
    OneBandDet on(kOneBandOn, "pair_on");
    EXPECT_TRUE(off.resets(e07(0, kE1AndE5a)).empty());
    EXPECT_TRUE(on.resets(e07(0, kE1AndE5a)).empty());
    const Keys all = { "E07_L1X", "E07_L5X", "E07_L6X" };   // every phase of the file, as before
    int k = 1;
    for (const char* phase : { "L1X", "L5X", "L6X" }) {
        const PppObservation obs = e07(k++, kE1AndE5a, { { phase, 1 } });
        EXPECT_EQ(off.resets(obs), all) << phase;
        EXPECT_EQ(on.resets(obs), all) << phase;
    }
    EXPECT_TRUE(on.det->drainOneBandLockLosses(noSigma).empty());
}

TEST(MwOneBandLockLoss, TwoPhasesWithoutAPairAreBothReset) {
    // The E5a code is missing: two phases, no wide lane.
    const Keys observed = { "C1X", "L1X", "L5X" };
    OneBandDet off(kOneBandOff, "nocode_off");
    OneBandDet on(kOneBandOn, "nocode_on");
    int k = 0;
    for (const char* phase : { "L1X", "L5X" }) {
        const PppObservation obs = e07(k++, observed, { { phase, 1 } });
        EXPECT_TRUE(off.resets(obs).empty()) << phase;
        EXPECT_EQ(on.resets(obs), (Keys{ "E07_L1X", "E07_L5X" })) << phase;
    }
}

TEST(MwOneBandLockLoss, TheCombinedPhaseWithoutItsCode) {
    // The filter observes the ionosphere-free phase alone: the label's ambiguity, on a bit of either member.
    OneBandDet off(kOneBandOff, "comb_off");
    OneBandDet on(kOneBandOn, "comb_on");
    int k = 0;
    for (const char* phase : { "L1X", "L5X" }) {
        const PppObservation obs = e07(k++, { "L1X_L5X" }, { { phase, 1 } });
        EXPECT_TRUE(off.resets(obs).empty()) << phase;
        EXPECT_EQ(on.resets(obs), Keys{ "E07_L1X_L5X" }) << phase;
    }
    EXPECT_TRUE(on.resets(e07(k, { "L1X_L5X" }, { { "L6X", 1 } })).empty());
}

TEST(MwOneBandLockLoss, ADetectorWhoseOwnerDidNotApplyTheKeyIsUnchangedByIt) {
    // The network's station detectors.
    OneBandDet net(kOneBandOn, "net", /*user=*/false);
    EXPECT_FALSE(net.det->oneBandLockLossActive());
    EXPECT_TRUE(net.resets(e07(0, kE1, { { "L1X", 1 } })).empty());
    EXPECT_TRUE(net.det->drainOneBandLockLosses(noSigma).empty());
}

TEST(MwOneBandLockLoss, WhenTheSecondBandReturnsTheArcGoesOnAndItsFirstSampleIsMarked) {
    OneBandDet off(kOneBandOff, "back_off");
    OneBandDet on(kOneBandOn, "back_on");
    for (OneBandDet* d : { &off, &on }) {
        for (int k = 0; k < 3; ++k) EXPECT_TRUE(d->resets(e07(k, kE1AndE5a)).empty());
        d->resets(e07(3, kE1, { { "L1X", 1 } }));
        EXPECT_TRUE(d->det->getEpochPairStatus().empty());      // no pair, no sample
        EXPECT_TRUE(d->resets(e07(4, kE1AndE5a)).empty());      // the wide lane did not move
        ASSERT_EQ(d->det->getEpochPairStatus().size(), 1u);
    }
    const auto& before = off.det->getEpochPairStatus().begin()->second;
    const auto& with = on.det->getEpochPairStatus().begin()->second;
    EXPECT_GT(with.arc_n_at_sample, 0);                         // kept, not restarted
    EXPECT_EQ(with.arc_n_at_sample, before.arc_n_at_sample);
    EXPECT_FALSE(before.lli_shadow);
    EXPECT_TRUE(with.lli_shadow);
    // One epoch later the mark is gone.
    EXPECT_TRUE(on.resets(e07(5, kE1AndE5a)).empty());
    ASSERT_EQ(on.det->getEpochPairStatus().size(), 1u);
    EXPECT_FALSE(on.det->getEpochPairStatus().begin()->second.lli_shadow);
}

TEST(MwOneBandLockLoss, TheEventsAreDrainedOnceWithTheFiltersSigmaAndCounted) {
    OneBandDet on(kOneBandOn, "count");
    EXPECT_NE(on.det->oneBandLockLossRunEndLine().find(": 0 satellite-epochs"), std::string::npos)
        << on.det->oneBandLockLossRunEndLine();
    on.resets(e07(0, kE1, { { "L1X", 1 } }));                              // the filter carries L1X
    on.resets(e07(1, { "C5X", "L5X" }, { { "L5X", 1 } }));                 // it carries nothing on L5X
    on.resets(e07(2, kE1));                                                // no bit

    const auto sigma_of = [](const std::string& amb_key) {
        return amb_key == "E07_L1X" ? 0.00005 : std::numeric_limits<double>::quiet_NaN();
    };
    const auto events = on.det->drainOneBandLockLosses(sigma_of);
    ASSERT_EQ(events.size(), 2u);
    EXPECT_EQ(events[0].satellite, "E07");
    EXPECT_EQ(events[0].signals, "L1X");
    EXPECT_EQ(events[0].amb_keys, std::vector<std::string>{ "E07_L1X" });
    EXPECT_DOUBLE_EQ(events[0].sigma_m, 0.00005);
    EXPECT_EQ(MwSlipDetector::oneBandLockLossText(events[0]),
              "Loss of lock at a one-band epoch: E07 L1X, ambiguity reset (sigma before 0.00005 m)");
    EXPECT_EQ(events[1].signals, "L5X");
    EXPECT_TRUE(std::isnan(events[1].sigma_m));
    EXPECT_EQ(MwSlipDetector::oneBandLockLossText(events[1]),
              "Loss of lock at a one-band epoch: E07 L5X, no ambiguity in the filter");
    EXPECT_TRUE(on.det->drainOneBandLockLosses(sigma_of).empty());         // drained once

    const std::string line = on.det->oneBandLockLossRunEndLine();
    EXPECT_NE(line.find("2 satellite-epochs with a bit on an observed phase and no wide-lane pair, 1 with an ambiguity the "
                        "filter carried (reset), by signal: E:L1X 1, E:L5X 1"), std::string::npos) << line;
}

TEST(MwOneBandLockLoss, TheSmallestSigmaOfTheResetAmbiguitiesIsReported) {
    OneBandDet on(kOneBandOn, "sigma");
    on.resets(e07(0, { "C1X", "L1X", "L5X" }, { { "L1X", 1 }, { "L5X", 1 } }));
    const auto events = on.det->drainOneBandLockLosses(
        [](const std::string& amb_key) { return amb_key == "E07_L1X" ? 0.2 : 0.1; });
    ASSERT_EQ(events.size(), 1u);
    EXPECT_EQ(events[0].signals, "L1X+L5X");
    EXPECT_DOUBLE_EQ(events[0].sigma_m, 0.1);
}
