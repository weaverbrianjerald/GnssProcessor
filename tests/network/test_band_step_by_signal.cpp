/**
 * @file test_band_step_by_signal.cpp
 * @brief The phase-minus-code step of a signal whose partner changed or is missing
 *        (network.amb_float_drop_jump_by_signal), and the drop that covers it.
 *
 * The raw row of a satellite holds the two signals of its pair, and a step was formed only when two epochs in a row
 * held the same two.  A receiver that loses its second band and falls back on another therefore hid a slip of the
 * first one: at LCS200USA (2026 day 317, 06:54:00, E33) the second signal went from L8X to L7X while L1C jumped by
 * 196 m against its code, and the arc was reopened to 0.56 m about its old level.
 *
 * The cases drive the compute and qualify passes over synthetic observations: L_i = (R - I_i)/lambda_i + N_i cycles
 * and C_i = R + I_i metres, so a step of dN cycles moves a band's phase minus code by exactly dN lambda_i.
 */
#include <gtest/gtest.h>

#include "common/Constants.hpp"
#include "common/PppObservation.hpp"
#include "common/PppUtils.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "network/ar/AmbFloat.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/slip/BandBreak.hpp"
#include "network/slip/RawObservables.hpp"

#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

constexpr double kC  = 299792458.0;
const double     kE1 = kC / 1575.42e6;     // about 0.1903 m
const double     kE5a = kC / 1176.45e6;    // about 0.2548 m
const double     kE5b = kC / 1207.14e6;    // about 0.2483 m
const double     kE5 = kC / 1191.795e6;    // about 0.2515 m

/// The wavelength of a Galileo phase signal by its band digit.
double lambdaOf(const std::string& sig) {
    switch (sig.at(1)) {
        case '1': return kE1;
        case '5': return kE5a;
        case '7': return kE5b;
        default:  return kE5;   // 8
    }
}

using Bands = std::vector<std::pair<std::string, double>>;   ///< A signal and its ambiguity (cycles).

/// A Galileo satellite reporting exactly @p bands, each phase with its code.
PppObservation satellite(const std::string& sat, const Bands& bands) {
    constexpr double kRange = 24'000'000.0, kIonoE1 = 4.0;
    PppObservation obs{};
    obs.satellite = sat;
    obs.system    = System::Galileo;
    obs.time      = GnssTime{2444, 0.0};
    obs.elevation = 18.0;
    for (const auto& [sig, amb] : bands) {
        const double lam = lambdaOf(sig), iono = kIonoE1 * (lam / kE1) * (lam / kE1);
        obs.raw_observed[sig] = (kRange - iono) / lam + amb;
        obs.raw_observed["C" + sig.substr(1)] = kRange + iono;
    }
    return obs;
}

/// One station's compute and qualify passes, epoch by epoch, with the reference files' gap tiers.
struct Station {
    LogManager                  log_manager;
    PppUtils                    utils{log_manager};
    SlipQcParams                params;
    std::vector<RawSlipHistory> hist;
    RawSlipEpoch                epoch;
    SlipQcCounters              counters;
    long long                   index{0};

    explicit Station(bool by_signal) {
        params.gap_instrument = params.gap_reentry = params.gap_reentry_per_signal = true;
        params.band_step_by_signal = by_signal;
    }

    /// Runs one epoch of E33 (nothing when @p e33 is empty) beside two undisturbed satellites; returns the breaks of
    /// adjacent epochs, as the scan records them.
    std::map<std::pair<int, std::string>, BandBreak> run(const Bands& e33) {
        std::vector<PppObservation> obs{satellite("E03", {{"L1C", 500.0}, {"L5Q", 380.0}}),
                                        satellite("E05", {{"L1C", 510.0}, {"L5Q", 390.0}})};
        if (!e33.empty()) obs.push_back(satellite("E33", e33));
        epoch.reset(1);
        networkComputeRawObservables({obs}, {true}, 1, utils, epoch, params.gap_reentry_per_signal);
        networkQualifyRawObservables({obs}, {true}, 1, index++, params, hist, epoch, counters);
        std::map<std::pair<int, std::string>, BandBreak> out;
        networkRawSlipBandJumps(epoch, out);
        return out;
    }
};

const std::pair<int, std::string> kL1Key{0, "E33_L1C"};

/// The simulator's reference file with the step cover on, the key as @p by_signal and @p edit; a refusal is false.
bool load(bool by_signal, GnssConfig& cfg, const std::function<void(nlohmann::json&)>& edit = {}) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    j["network"]["ambiguity_vehicle"]             = "float_kf";
    j["network"]["amb_float_drop_jump_k"]         = 1.0;
    j["network"]["amb_float_drop_jump_by_signal"] = by_signal;
    for (const char* floor : {"amb_float_birth_var_m2", "amb_float_drop_var_m2", "amb_float_drop_declared_var_m2"})
        j["network"][floor] = 0.0;   // the drop goes to the arc's own birth variance or to the step
    if (edit) edit(j);
    const fs::path p = gnss_test::tempDir() / "gnss_band_step_by_signal.json";
    { std::ofstream o(p); o << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

}  // namespace

// ===========================================================================================
// What is recorded
// ===========================================================================================

// LCS200USA's epochs 06:53:30 to 06:54:30: E5a gone, the second band E5 and then E5b, then E5a again, and E1 stepping
// by 196 m and by 43 m at the two changes.
TEST(BandStepBySignal, TheFirstBandsStepIsKeptWhenOnlyTheSecondChanged) {
    constexpr double kN = 4000.0, kFirst = -1029.0, kThen = 228.0;   // cycles of E1: -195.8 and +43.4 m
    for (const bool on : {false, true}) {
        Station s(on);
        s.run({{"L1C", kN}, {"L8X", 900.0}});
        const auto at_first = s.run({{"L1C", kN + kFirst}, {"L7X", 700.0}});
        const auto at_then  = s.run({{"L1C", kN + kFirst + kThen}, {"L5Q", 600.0}});
        if (!on) {
            EXPECT_EQ(at_first.count(kL1Key), 0u);
            EXPECT_EQ(at_then.count(kL1Key), 0u);
            continue;
        }
        ASSERT_EQ(at_first.count(kL1Key), 1u);
        EXPECT_NEAR(at_first.at(kL1Key).step_m, -kFirst * kE1, 1e-6);
        EXPECT_EQ(at_first.at(kL1Key).kind, BandBreakKind::Adjacent);
        EXPECT_TRUE(at_first.at(kL1Key).by_signal);
        EXPECT_FALSE(at_first.at(kL1Key).declared_shift);
        EXPECT_EQ(at_first.count({0, "E33_L7X"}), 0u);   // not there the epoch before: no step
        ASSERT_EQ(at_then.count(kL1Key), 1u);
        EXPECT_NEAR(at_then.at(kL1Key).step_m, kThen * kE1, 1e-6);
        EXPECT_EQ(at_then.count({0, "E33_L5Q"}), 0u);
    }
}

TEST(BandStepBySignal, ASignalAloneAndASignalThatChangesItsPlaceHaveTheirStep) {
    Station s(true);
    s.run({{"L1C", 4000.0}, {"L5Q", 600.0}});
    // The second band is lost and the first one slips: one of the two rows holds a single band.
    EXPECT_NEAR(s.run({{"L1C", 4050.0}}).at(kL1Key).step_m, 50.0 * kE1, 1e-6);
    // Both rows hold a single band.
    EXPECT_NEAR(s.run({{"L1C", 4020.0}}).at(kL1Key).step_m, 30.0 * kE1, 1e-6);
    s.run({{"L1C", 4020.0}, {"L5Q", 600.0}});
    // The first band is lost: E5a, the second signal of the row before, is now its first.
    const auto out = s.run({{"L5Q", 640.0}, {"L7X", 700.0}});
    EXPECT_NEAR(out.at({0, "E33_L5Q"}).step_m, 40.0 * kE5a, 1e-6);
    EXPECT_EQ(out.count(kL1Key), 0u);
}

TEST(BandStepBySignal, WhereThePairGivesTheStepNothingChanges) {
    Station off(false), on(true);
    off.run({{"L1C", 4000.0}, {"L5Q", 600.0}});
    on.run({{"L1C", 4000.0}, {"L5Q", 600.0}});
    const auto a = off.run({{"L1C", 4100.0}, {"L5Q", 612.0}});
    const auto b = on.run({{"L1C", 4100.0}, {"L5Q", 612.0}});
    ASSERT_EQ(a.size(), 6u);   // three satellites, two bands each
    ASSERT_EQ(b.size(), a.size());
    for (const auto& [key, brk] : a) {
        ASSERT_EQ(b.count(key), 1u) << key.second;
        EXPECT_EQ(b.at(key).step_m, brk.step_m) << key.second;   // to the bit
        EXPECT_FALSE(b.at(key).by_signal) << key.second;
    }
    EXPECT_TRUE(on.epoch.signal_steps.empty());
}

// A signal that missed an epoch has no step between adjacent epochs: its return is the gap tier's.
TEST(BandStepBySignal, AReturnAfterAGapStaysWithTheGapTier) {
    Station s(true);
    s.run({{"L1C", 4000.0}, {"L5Q", 600.0}});
    s.run({{"L1C", 4000.0}});
    const auto out = s.run({{"L1C", 4000.0}, {"L5Q", 650.0}});
    EXPECT_EQ(out.count({0, "E33_L5Q"}), 0u);
    ASSERT_EQ(s.epoch.sig_resumptions.size(), 1u);
    EXPECT_EQ(s.epoch.sig_resumptions.front().signal, "L5Q");
    EXPECT_NEAR(s.epoch.sig_resumptions.front().lmc_step_m, 50.0 * kE5a, 1e-6);
    // The whole satellite gone for an epoch: no step at its return either.
    s.run({});
    EXPECT_EQ(s.run({{"L1C", 4300.0}, {"L7X", 700.0}}).count(kL1Key), 0u);
}

// ===========================================================================================
// The key and the drop
// ===========================================================================================

TEST(BandStepBySignal, TheKeyIsOffByDefaultAndNeedsTheStepCover) {
    EXPECT_FALSE(GnssConfig{}.getNetworkConfig().amb_float_drop_jump_by_signal);
    GnssConfig off, on, refused;
    ASSERT_TRUE(load(false, off));
    ASSERT_TRUE(load(true, on));
    EXPECT_FALSE(NetworkTestRun(off).ctx().knobs.amb_drop_jump_by_signal);
    EXPECT_TRUE(NetworkTestRun(on).ctx().knobs.amb_drop_jump_by_signal);
    EXPECT_FALSE(load(true, refused, [](nlohmann::json& j) { j["network"]["amb_float_drop_jump_k"] = 0.0; }));
}

// The drop of a latched arc: 196 m of step free the band; without the key it goes back to its birth variance.
TEST(BandStepBySignal, TheDropCoversTheStepAndIsCounted) {
    constexpr double kStep = 195.7;
    for (const bool on : {false, true}) {
        GnssConfig cfg;
        ASSERT_TRUE(load(on, cfg));
        NetworkTestRun fx(cfg);
        LocalCarry lc{-7.02, 0.18, 0.0};
        lc.var_first = lc.var_birth = 0.318;
        lc.last_seen_s = 1000.0;
        net::putArc(fx.ctx().entities, net::ArcTuple{0, "E33", "L1C"}, &net::ArcState::amb) = lc;
        EpochEvents& ev = fx.ep().events;
        ev.slip.relevel.free_ambs.insert(kL1Key);
        ev.slip.relevel.free_cause[kL1Key] = RelevelEpochState::kCauseLli;
        if (on) ev.slip.relevel.band_break[kL1Key] = BandBreak{kStep, BandBreakKind::Adjacent, false, true};
        networkAmbFloatApplyDrops(fx.ctx(), fx.config(), fx.run().log, {}, {}, 2444, 456840.0, 1030.0, ev);
        const LocalCarry* after = net::get(fx.ctx().entities.arcs, *net::arcKey(0, "E33_L1C"), &net::ArcState::amb);
        ASSERT_NE(after, nullptr);
        EXPECT_NEAR(after->var, on ? kStep * kStep : 0.318, 1e-6);
        EXPECT_EQ(after->value_abs, -7.02);
        EXPECT_EQ(fx.ctx().counters.n_amb_drop_jump_by_signal, on ? 1 : 0);
        EXPECT_EQ(fx.ctx().counters.n_amb_drop_jump_cover, on ? 1 : 0);
    }
}
