/**
 * @file test_mw_taken_lock_loss.cpp
 * @brief Contract tests for @c estimation.cycle_slip.lli_taken_signals_only: suite MwTakenLockLoss.
 *
 * A receiver reports loss of lock per signal, and the observation carries the indicators of every signal of the file,
 * whether the filter uses it or not.  Without the key a bit on any of them resets every phase ambiguity of the
 * satellite; with it only a bit on a signal the user takes does.  Covered here, through detectLargeMwResets:
 *  - a bit on a signal not taken (Galileo E6 under an E1 / E5a user): a reset without the key, none with it, on the
 *    uncombined and on the combined (ionosphere-free) path;
 *  - a bit on a signal taken: the same reset both ways, also when a signal not taken is flagged with it;
 *  - a signal taken before and left out this epoch still counts (its ambiguity is still in the filter);
 *  - the mask (@c lli_slip_mask) still decides which bits count;
 *  - a detector whose owner never called applyUserLockLossScope (the network's station detectors) is unchanged by the
 *    key;
 *  - the two LLI band memories leave out the signals not taken;
 *  - the satellite-epochs passed over are recorded with their signals and counted for the run end.
 */
#include <gtest/gtest.h>

#include "common/PppObservation.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "slip/MwDetectorWork.hpp"
#include "slip/MwSlipDetector.hpp"

#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <vector>
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

namespace GnssProcessor {

/// Befriended in MwSlipDetector.hpp: runs one observation through the detector's satellite step and returns the bands
/// the epoch's LLI memory holds for it.
struct MwTakenLockLossTestAccess {
    static std::set<std::string> bands(MwSlipDetector& det, LogManager& log, const PppObservation& obs) {
        MwSlipDetector::MwEpochWork w{ log.getLogger("mw_slip_detector") };
        det.collectLaneSamples_(w, obs);
        return det.cur_lli_bands_[obs.satellite];
    }
};

}  // namespace GnssProcessor

using namespace GnssProcessor;

namespace {

namespace fs = std::filesystem;

constexpr const char* kSat = "E07";

/// A detector with its own configuration (the detector keeps a reference to it).
struct Det {
    LogManager log;
    GnssConfig config;
    std::optional<MwSlipDetector> det;

    /// @param key  estimation.cycle_slip.lli_taken_signals_only.
    /// @param user Whether the owner applies the key, as the user's do and the network's do not.
    Det(bool key, bool user, const char* tag) {
        const fs::path p = gnss_test::tempDir() / (std::string("gnss_mw_taken_") + tag + ".json");
        {
            std::ofstream f(p);
            f << (key ? R"({ "estimation": { "cycle_slip": { "lli_taken_signals_only": true } } })" : R"({ })");
        }
        EXPECT_TRUE(config.loadFromJson(p, log));
        std::error_code ec;
        fs::remove(p, ec);
        det.emplace(config, log);
        if (user) det->applyUserLockLossScope();
    }

    /// One epoch of one satellite; the ambiguity keys the detector asks to reset.
    std::set<std::string> resets(const PppObservation& obs) {
        std::set<std::string> keys;
        for (const auto& r : det->detectLargeMwResets({ obs })) keys.insert(r.amb_key);
        return keys;
    }
};

/// Constant code and phase of every Galileo signal of the file, at epoch @p k (30 s apart).
PppObservation galileo(int k, const std::set<std::string>& bands_taken, const std::map<std::string, int>& lli) {
    PppObservation obs{};
    obs.satellite = kSat;
    obs.system = System::Galileo;
    obs.time.week = 2420;
    obs.time.tow = 270000.0 + 30.0 * k;
    obs.elevation = 60.0;
    double cycles = 1.2e8;
    for (const char* band : { "1", "5", "6", "7" }) {
        const std::string code = std::string("C") + band + "X";
        const std::string phase = std::string("L") + band + "X";
        obs.raw_observed[code] = 2.4e7;
        obs.raw_observed[phase] = cycles;
        if (bands_taken.count(band) > 0) {
            obs.observed[code] = 2.4e7;
            obs.observed[phase] = cycles;
        }
        cycles -= 1.0e7;
    }
    for (const auto& [signal, v] : lli) obs.lli_flags[signal] = v;
    return obs;
}

/// The same file under the combined parameterization: the filter observes the E1 / E5a ionosphere-free pair.
PppObservation galileoCombined(int k, const std::map<std::string, int>& lli) {
    PppObservation obs = galileo(k, {}, lli);
    obs.observed["C1X_C5X"] = 2.4e7;
    obs.observed["L1X_L5X"] = 2.4e7;
    return obs;
}

const std::set<std::string> kE1E5a = { "1", "5" };
const std::set<std::string> kE1E5aE5b = { "1", "5", "7" };
/// Every phase of the file: what one loss of lock resets on the uncombined path.
const std::set<std::string> kAllPhases = { "E07_L1X", "E07_L5X", "E07_L6X", "E07_L7X" };

}  // namespace

TEST(MwTakenLockLoss, LoaderDefaultsOffAndParsesOn) {
    Det off(false, true, "ld_off");
    Det on(true, true, "ld_on");
    EXPECT_FALSE(off.config.getCycleSlipConfig().lli_taken_signals_only);
    EXPECT_FALSE(off.det->lockLossScopeActive());
    EXPECT_TRUE(on.config.getCycleSlipConfig().lli_taken_signals_only);
    EXPECT_TRUE(on.det->lockLossScopeActive());
}

TEST(MwTakenLockLoss, ABitOnASignalNotTakenResetsWithoutTheKeyAndNotWithIt) {
    Det off(false, true, "untaken_off");
    Det on(true, true, "untaken_on");
    for (int k = 0; k < 3; ++k) {
        EXPECT_TRUE(off.resets(galileo(k, kE1E5a, {})).empty());
        EXPECT_TRUE(on.resets(galileo(k, kE1E5a, {})).empty());
    }
    const PppObservation obs = galileo(3, kE1E5a, { { "L6X", 1 } });
    EXPECT_EQ(off.resets(obs), kAllPhases);
    EXPECT_TRUE(on.resets(obs).empty());
}

TEST(MwTakenLockLoss, ABitOnASignalNotTakenIsPassedOverAtTheFirstEpochToo) {
    Det on(true, true, "first");
    EXPECT_TRUE(on.resets(galileo(0, kE1E5a, { { "L6X", 1 } })).empty());
}

TEST(MwTakenLockLoss, ABitOnASignalTakenResetsBothWays) {
    Det off(false, true, "taken_off");
    Det on(true, true, "taken_on");
    int k = 0;
    for (const char* phase : { "L1X", "L5X" }) {
        const PppObservation obs = galileo(k++, kE1E5a, { { phase, 1 } });
        EXPECT_EQ(off.resets(obs), kAllPhases) << phase;
        EXPECT_EQ(on.resets(obs), kAllPhases) << phase;
    }
    // A signal not taken flagged with one that is: the same reset.
    const PppObservation both = galileo(k, kE1E5a, { { "L5X", 1 }, { "L6X", 1 } });
    EXPECT_EQ(off.resets(both), kAllPhases);
    EXPECT_EQ(on.resets(both), kAllPhases);
}

TEST(MwTakenLockLoss, ASignalTakenBeforeAndLeftOutThisEpochStillCounts) {
    // E5b is taken at epoch 0 and left out at epoch 1 (its phase bias missing, for example): the filter still holds its
    // ambiguity, so the bit that reports its break must reset it.
    Det on(true, true, "sticky");
    EXPECT_TRUE(on.resets(galileo(0, kE1E5aE5b, {})).empty());
    EXPECT_EQ(on.resets(galileo(1, kE1E5a, { { "L7X", 1 } })), kAllPhases);
    // E6 was never taken.
    EXPECT_TRUE(on.resets(galileo(2, kE1E5a, { { "L6X", 1 } })).empty());
}

TEST(MwTakenLockLoss, TheMaskStillDecidesWhichBitsCount) {
    // Bit 2 alone is no loss of lock under the default mask 3, taken or not; it is not counted as passed over.
    Det on(true, true, "mask");
    EXPECT_TRUE(on.resets(galileo(0, kE1E5a, { { "L1X", 4 }, { "L6X", 4 } })).empty());
    EXPECT_TRUE(on.det->drainPassedOverLockLosses().empty());
    // A code's indicator never counts.
    EXPECT_TRUE(on.resets(galileo(1, kE1E5a, { { "C1X", 1 } })).empty());
    EXPECT_TRUE(on.det->drainPassedOverLockLosses().empty());
}

TEST(MwTakenLockLoss, ADetectorWhoseOwnerDidNotApplyTheKeyIsUnchangedByIt) {
    // The network's station detectors.
    Det net(true, false, "net");
    EXPECT_FALSE(net.det->lockLossScopeActive());
    EXPECT_EQ(net.resets(galileo(0, kE1E5a, { { "L6X", 1 } })), kAllPhases);
    EXPECT_TRUE(net.det->drainPassedOverLockLosses().empty());
}

TEST(MwTakenLockLoss, AStationOfTheNetworkHasTheRuleByItsOwnKeyAndKeepsNoList) {
    // The setup applies it under network.cycle_slip.lli_modelled_signals_only; the user's key is off here.
    Det net(false, false, "net_own");
    EXPECT_EQ(net.det->takenPhases(), nullptr);
    net.det->applyStationLockLossScope();
    EXPECT_TRUE(net.det->lockLossScopeActive());
    EXPECT_TRUE(net.resets(galileo(0, kE1E5a, { { "L6X", 1 } })).empty());
    EXPECT_EQ(net.resets(galileo(1, kE1E5a, { { "L5X", 1 }, { "L6X", 1 } })), kAllPhases);
    EXPECT_TRUE(net.resets(galileo(2, kE1E5a, { { "L6X", 1 }, { "L7X", 1 } })).empty());
    EXPECT_TRUE(net.det->drainPassedOverLockLosses().empty());
    ASSERT_NE(net.det->takenPhases(), nullptr);
    EXPECT_EQ(net.det->takenPhases()->at(kSat), (std::set<std::string>{ "L1X", "L5X" }));
    const auto c = net.det->lockLossScopeCounts();
    EXPECT_EQ(c.counted, 1);
    EXPECT_EQ(c.passed_over, 2);
    EXPECT_EQ(c.passed_over_by_signal, (std::map<std::string, long long>{ { "E:L6X", 2 }, { "E:L7X", 1 } }));
}

TEST(MwTakenLockLoss, TheCombinedPathReadsTheSame) {
    Det off(false, true, "comb_off");
    Det on(true, true, "comb_on");
    const std::set<std::string> pair = { "E07_L1X_L5X" };
    const PppObservation untaken = galileoCombined(0, { { "L6X", 1 } });
    EXPECT_EQ(off.resets(untaken), pair);
    EXPECT_TRUE(on.resets(untaken).empty());
    for (const char* phase : { "L1X", "L5X" }) {
        const PppObservation taken = galileoCombined(1, { { phase, 1 } });
        EXPECT_EQ(off.resets(taken), pair) << phase;
        EXPECT_EQ(on.resets(taken), pair) << phase;
    }
}

TEST(MwTakenLockLoss, TheBandMemoriesLeaveOutTheSignalsNotTaken) {
    const std::map<std::string, int> lli = { { "L5X", 1 }, { "L6X", 1 } };
    for (const bool combined : { false, true }) {
        Det off(false, true, combined ? "mem_c_off" : "mem_u_off");
        Det on(true, true, combined ? "mem_c_on" : "mem_u_on");
        const PppObservation obs = combined ? galileoCombined(0, lli) : galileo(0, kE1E5a, lli);
        EXPECT_EQ(MwTakenLockLossTestAccess::bands(*off.det, off.log, obs), (std::set<std::string>{ "L5X", "L6X" }));
        EXPECT_EQ(MwTakenLockLossTestAccess::bands(*on.det, on.log, obs), (std::set<std::string>{ "L5X" }));
    }
}

TEST(MwTakenLockLoss, TheSatelliteEpochsPassedOverAreRecordedAndCounted) {
    Det on(true, true, "count");
    EXPECT_NE(on.det->lockLossScopeRunEndLine().find("by signal: none"), std::string::npos)
        << on.det->lockLossScopeRunEndLine();
    on.resets(galileo(0, kE1E5a, { { "L6X", 1 } }));                  // passed over
    on.resets(galileo(1, kE1E5a, { { "L6X", 1 }, { "L7X", 2 } }));    // passed over, two signals
    on.resets(galileo(2, kE1E5a, { { "L1X", 1 }, { "L6X", 1 } }));    // a signal taken: reset
    on.resets(galileo(3, kE1E5a, {}));                                // nothing flagged

    const auto passed = on.det->drainPassedOverLockLosses();
    ASSERT_EQ(passed.size(), 2u);
    EXPECT_EQ(passed[0].satellite, kSat);
    EXPECT_EQ(passed[0].signals, "L6X");
    EXPECT_EQ(passed[1].satellite, kSat);
    EXPECT_EQ(passed[1].signals, "L6X+L7X");
    EXPECT_TRUE(on.det->drainPassedOverLockLosses().empty());         // drained once

    const std::string line = on.det->lockLossScopeRunEndLine();
    EXPECT_NE(line.find("1 satellite-epochs with a bit on a signal taken (reset), 2 with bits on signals not taken only "
                        "(passed over), by signal: E:L6X 2, E:L7X 1"), std::string::npos) << line;
}
