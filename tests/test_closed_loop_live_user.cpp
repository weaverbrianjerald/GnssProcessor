/**
 * @file test_closed_loop_live_user.cpp
 * @brief The live user of a network-mode file is the replay's user (network.closed_loop.live, app/ClosedLoopUser.hpp):
 *        one configuration for both, the key's loader rules, the settings line, the line of the user beside its
 *        file, the user's own elevation mask, the loss-of-lock carry over skipped epochs and the join of a receiver's blocks into epochs (realtime/ObsEpochAssembly.hpp).
 */

#include <gtest/gtest.h>

#include "app/ClosedLoopUser.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/ConfigLoadCapture.hpp"
#include "realtime/ObsEpochAssembly.hpp"
#include "support/ConfigDump.hpp"
#include "support/ReferenceConfigCache.hpp"
#include "support/TestTempDir.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

fs::path freshDir(const std::string& tag) {
    const fs::path dir = gnss_test::tempDir() / ("closed_loop_live_" + tag);
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

/// Load @p j as a configuration file; false when the loader refuses it.
bool loadJson(const nlohmann::json& j, const std::string& tag, GnssConfig& cfg) {
    const fs::path p = freshDir(tag) / "config.json";
    { std::ofstream f(p); f << j.dump(2); }
    LogManager log;
    return cfg.loadFromJson(p, log);
}

/// The "name=value" lines of a member dump, by name.
std::map<std::string, std::string> dumpByName(const std::string& dump) {
    std::map<std::string, std::string> out;
    std::istringstream in(dump);
    std::string line;
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        if (eq != std::string::npos) out[line.substr(0, eq)] = line.substr(eq + 1);
    }
    return out;
}

RinexObservation obsOf(const std::string& sat, const GnssTime& t,
                       const std::vector<std::pair<std::string, double>>& values,
                       const std::vector<std::pair<std::string, int>>& flags = {}) {
    RinexObservation o;
    o.satellite = sat;
    o.system = sat[0] == 'E' ? System::Galileo : System::GPS;
    o.time = t;
    for (const auto& [code, v] : values) o.measurements[code] = v;
    for (const auto& [code, f] : flags) o.lli_flags[code] = f;
    return o;
}

}  // namespace

// Proof 1 of the order: the user configuration the live path builds from the network-mode file is the replay's, key by
// key, except for the input (the key itself and the receiver stream of the realtime section).  On the field reference.
TEST(ClosedLoopLiveUser, TheUserConfigurationOfBothPathsIsOneButTheInput) {
    const fs::path src = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_field_refound.json";
    if (!fs::exists(src)) GTEST_SKIP() << "no " << src.string();
    nlohmann::json replay = gnss_test::referenceConfigWithRosterStationInfo("golden/golden_field_refound.json");
    replay["network"]["closed_loop"]["replay_products_path"] = "runs/_arm/products.txt";
    nlohmann::json live = replay;
    live["network"]["closed_loop"]["live"] = true;
    live["realtime"]["input_type"] = "file";
    live["realtime"]["input_format"] = "sbf";
    live["realtime"]["input_path"] = "roof/sbf/covl3160.26_";

    GnssConfig replay_file, live_file;
    ASSERT_TRUE(loadJson(replay, "proof1_replay", replay_file));
    ASSERT_TRUE(loadJson(live, "proof1_live", live_file));
    ASSERT_TRUE(replay_file.isNetworkMode());
    EXPECT_FALSE(replay_file.getNetworkConfig().closed_loop.live);
    EXPECT_TRUE(live_file.getNetworkConfig().closed_loop.live);

    const auto a = dumpByName(gnss_test::configMemberDump(closedLoopUserConfig(replay_file)));
    const auto b = dumpByName(gnss_test::configMemberDump(closedLoopUserConfig(live_file)));
    ASSERT_GT(a.size(), 1000u);
    ASSERT_EQ(a.size(), b.size());
    const std::set<std::string> input = { "getNetworkConfig.closed_loop.live", "getRealTimeConfig.input_type",
                                          "getRealTimeConfig.input_format", "getRealTimeConfig.input_path" };
    std::set<std::string> differ;
    for (const auto& [name, value] : a) {
        const auto it = b.find(name);
        ASSERT_NE(it, b.end()) << name;
        if (it->second != value) differ.insert(name);
    }
    for (const std::string& name : differ)
        EXPECT_EQ(input.count(name), 1u) << name << ": " << a.at(name) << " -> " << b.at(name);
    EXPECT_EQ(differ, input);   // the dump covers the key and the three inputs, and each differs
}

TEST(ClosedLoopLiveUser, AUserModeFileNeverReadsTheKey) {
    const fs::path p = freshDir("user_mode") / "user.json";
    {
        std::ofstream f(p);
        f << "{\n  \"processing\": { \"mode\": \"ppp\", \"active_systems\": [ \"GPS\" ] },\n"
             "  \"network\": { \"closed_loop\": { \"live\": true } }\n}\n";
    }
    LogManager log;
    GnssConfig cfg;
    ASSERT_TRUE(cfg.loadFromJson(p, log));
    EXPECT_FALSE(cfg.isNetworkMode());
    EXPECT_FALSE(cfg.getNetworkConfig().closed_loop.live);   // the live path of a user-mode file is unchanged
}

TEST(ClosedLoopLiveUser, TheLoaderRefusesLiveWithoutTheProductFile) {
    using TestSupport::contains;
    using TestSupport::loadNetworkConfigCapturing;
    const auto off = loadNetworkConfigCapturing("live_off", "");
    ASSERT_TRUE(off.ok) << off.text;
    EXPECT_FALSE(off.config.getNetworkConfig().closed_loop.live);
    const auto refused = loadNetworkConfigCapturing("live_noprod", "    \"closed_loop\": { \"live\": true },\n");
    EXPECT_FALSE(refused.ok);
    EXPECT_TRUE(contains(refused.text, "network.closed_loop.live reads the product file")) << refused.text;
    const auto on = loadNetworkConfigCapturing(
        "live_on", "    \"closed_loop\": { \"live\": true, \"replay_products_path\": \"products.txt\" },\n");
    ASSERT_TRUE(on.ok) << on.text;
    EXPECT_TRUE(on.config.getNetworkConfig().closed_loop.live);
}

TEST(ClosedLoopLiveUser, TheSettingsLineNamesTheTenSettings) {
    const auto loaded = TestSupport::loadNetworkConfigCapturing(
        "settings", "    \"closed_loop\": { \"epoch_wait_s\": 30 },\n");
    ASSERT_TRUE(loaded.ok) << loaded.text;
    const std::string line = closedLoopUserSettingsLine(closedLoopUserConfig(loaded.config));
    for (const char* item : { "(1) ionosphere off", "(2) wet-delay seed off", "(3) keep tests: datum", "(4) ratio",
                              "(5) station check off", "(6) cadence: every_epoch (an epoch off the network's grid",
                              "(7) wait 30 s", "(8) outage after 120 s", "(9) elevation mask", "(10) fixing mask" })
        EXPECT_NE(line.find(item), std::string::npos) << item << " in: " << line;
}

TEST(ClosedLoopLiveUser, TheUserIsPrintedBesideItsFile) {
    // The field reference file asks for the priority rule, full weight of a code without a bias and no age limit; its
    // user runs without all three, and at an elevation mask of its own.
    const fs::path src = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_field_refound.json";
    if (!fs::exists(src)) GTEST_SKIP() << "no " << src.string();
    GnssConfig file;
    ASSERT_TRUE(loadJson(gnss_test::referenceConfigWithRosterStationInfo("golden/golden_field_refound.json"), "beside", file));
    const std::string line = closedLoopUserReplacedLine(file, closedLoopUserConfig(file));
    EXPECT_EQ(line, "(a) tracking signal of a band by count (the file: priority); "
                    "(b) variance factor of a code without a bias 100 (the file: 1); "
                    "(c) age limit on the network's biases 20 s (the file: none); "
                    "(d) elevation mask 10 deg (the file: 15 deg)");
}

TEST(ClosedLoopLiveUser, TheUsersOwnElevationMask) {
    using TestSupport::contains;
    using TestSupport::loadNetworkConfigCapturing;
    const auto unset = loadNetworkConfigCapturing("mask_unset", "");
    ASSERT_TRUE(unset.ok) << unset.text;
    EXPECT_LT(unset.config.getNetworkConfig().closed_loop.elevation_mask_deg, 0.0);
    EXPECT_DOUBLE_EQ(closedLoopUserConfig(unset.config).getElevationMaskDeg(), unset.config.getElevationMaskDeg());

    const auto set = loadNetworkConfigCapturing("mask_set", "    \"closed_loop\": { \"elevation_mask_deg\": 7.5 },\n");
    ASSERT_TRUE(set.ok) << set.text;
    EXPECT_DOUBLE_EQ(set.config.getElevationMaskDeg(), unset.config.getElevationMaskDeg());   // the network keeps its own
    const GnssConfig user = closedLoopUserConfig(set.config);
    EXPECT_DOUBLE_EQ(user.getElevationMaskDeg(), 7.5);
    // The still user that proves a station's return sees the station as the network does.
    EXPECT_DOUBLE_EQ(set.config.deriveStationUserConfig("station.rnx").getElevationMaskDeg(), set.config.getElevationMaskDeg());
    EXPECT_DOUBLE_EQ(user.getArElevationMask(), set.config.getArElevationMask());
    EXPECT_NE(closedLoopUserReplacedLine(set.config, user).find("(d) elevation mask 7.5 deg (the file: "),
              std::string::npos);

    for (const char* bad : { "-1", "90", "\"ten\"" }) {
        const auto refused = loadNetworkConfigCapturing(
            "mask_bad", std::string("    \"closed_loop\": { \"elevation_mask_deg\": ") + bad + " },\n");
        EXPECT_FALSE(refused.ok) << bad;
        EXPECT_TRUE(contains(refused.text, "network.closed_loop.elevation_mask_deg")) << refused.text;
    }
}

TEST(ClosedLoopLiveUser, TheUsersOwnBands) {
    using TestSupport::contains;
    using TestSupport::loadNetworkConfigCapturing;
    const std::string three = "    \"frequency_mode\": \"triple\",\n";
    const auto unset = loadNetworkConfigCapturing("bands_unset", "    \"closed_loop\": { },\n", three);
    ASSERT_TRUE(unset.ok) << unset.text;
    ASSERT_EQ(unset.config.getFrequencyMode(), FrequencyMode::Triple);
    EXPECT_TRUE(unset.config.getNetworkConfig().closed_loop.frequency_mode.empty());
    EXPECT_EQ(closedLoopUserConfig(unset.config).getFrequencyMode(), FrequencyMode::Triple);
    EXPECT_EQ(unset.config.deriveStationUserConfig("station.rnx").getFrequencyMode(), FrequencyMode::Triple);
    EXPECT_EQ(closedLoopUserReplacedLine(unset.config, closedLoopUserConfig(unset.config)).find("(e) bands"),
              std::string::npos);

    const auto dual = loadNetworkConfigCapturing("bands_dual",
                                                 "    \"closed_loop\": { \"frequency_mode\": \"dual\" },\n", three);
    ASSERT_TRUE(dual.ok) << dual.text;
    EXPECT_EQ(dual.config.getFrequencyMode(), FrequencyMode::Triple);   // the network keeps its three
    const GnssConfig user = closedLoopUserConfig(dual.config);
    EXPECT_EQ(user.getFrequencyMode(), FrequencyMode::Dual);
    EXPECT_EQ(user.getResolvedMwFrequencyMode(), FrequencyMode::Dual);   // the wide-lane slip test follows
    // Its signal list is cut to the two bands, in the same order; the network's is not.
    const auto bandsOf = [](const GnssConfig& c, const std::string& system) {
        std::string out;
        for (const std::string& s : c.getSignalPriorities().at(system))
            if (out.find(s[1]) == std::string::npos) out += s[1];
        return out;
    };
    EXPECT_NE(bandsOf(dual.config, "GPS").find('5'), std::string::npos);
    EXPECT_EQ(bandsOf(user, "GPS"), "12");
    EXPECT_EQ(bandsOf(user, "Galileo"), "15");
    EXPECT_EQ(user.getSignalPriorities().at("GPS").front(), dual.config.getSignalPriorities().at("GPS").front());
    // The still user that proves a station's return stands on two bands as well.
    EXPECT_EQ(dual.config.deriveStationUserConfig("station.rnx").getFrequencyMode(), FrequencyMode::Dual);
    EXPECT_NE(closedLoopUserReplacedLine(dual.config, user).find("; (e) bands dual (the file: triple)"),
              std::string::npos);

    for (const char* bad : { "\"triple\"", "\"two\"", "2" }) {
        const auto refused = loadNetworkConfigCapturing(
            "bands_bad", std::string("    \"closed_loop\": { \"frequency_mode\": ") + bad + " },\n", three);
        EXPECT_FALSE(refused.ok) << bad;
        EXPECT_TRUE(contains(refused.text, "network.closed_loop.frequency_mode")) << refused.text;
    }
}

// What of a network file with GPS L5 still reaches a receiver on "dual"?  Every getter of the receiver of the field
// reference file with L5 in the network, beside that of the same file on two bands.  A setting that comes to differ here
// reaches such a receiver: it is cut off in deriveClosedLoopConsumerConfig, or named below with the reason why it does nothing.
TEST(ClosedLoopLiveUser, OnTwoBandsTheReceiverIsThatOfATwoBandFile) {
    const fs::path src = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_field_refound.json";
    if (!fs::exists(src)) GTEST_SKIP() << "no " << src.string();
    const std::map<std::string, nlohmann::json> l5 = {
        { "estimation.receiver_code_bias_stand_in", true },
        { "network.estimate_rx_extra_band_code_delay", true },
        { "network.extra_band_phase_sigma_scale", 3.0 },
        { "network.sat_gf_extra_band_free", true },
        { "network.sat_phase_bias_drift.enable", true },
        { "network.phase_datum_eq34_family_pairs", nlohmann::json::array({ "G:L1C/L2W" }) },
        { "network.phase_families", nlohmann::json::array({ "E:L1X>L1C", "E:L5X>L5Q", "G:L5X>L5Q" }) },
        { "network.ring_fix.cascade", nlohmann::json::array({ "G:L1C/L2W>L5Q" }) },
        { "network.ring_fix.cascade_gate", "odds" },
        { "network.ring_fix.cascade_consistency_alpha", 0.001 },
        { "network.ring_fix.cascade_postfit_monitor", true },
        { "network.ring_fix.cascade_settle_test", true },
        { "network.ring_fix.cascade_tree", true },
        { "network.ring_fix.cascade_rehost_keep", true },
        { "network.ring_fix.cascade_cut_certify", true },
    };
    const auto pointer = [](std::string key) {
        for (char& c : key) if (c == '.') c = '/';
        return nlohmann::json::json_pointer("/" + key);
    };
    // The file on two bands, whether or not the reference file has L5 by now.
    nlohmann::json two = gnss_test::referenceConfigWithRosterStationInfo("golden/golden_field_refound.json");
    nlohmann::json gps = nlohmann::json::array();
    for (const auto& s : two["processing"]["signal_priorities"]["GPS"])
        if (s.get<std::string>()[1] != '5') gps.push_back(s);
    two["processing"]["signal_priorities"]["GPS"] = gps;
    two["processing"]["frequency_mode"] = "dual";
    two["network"]["closed_loop"].erase("frequency_mode");
    for (const auto& [key, value] : l5) {
        const auto p = pointer(key);
        if (two.contains(p.parent_pointer())) two[p.parent_pointer()].erase(p.back());
    }
    two["network"]["phase_families"] = nlohmann::json::array({ "E:L1X>L1C", "E:L5X>L5Q" });

    nlohmann::json three = two;
    three["processing"]["frequency_mode"] = "triple";
    for (const char* s : { "C5Q", "C5X", "L5Q", "L5X" }) three["processing"]["signal_priorities"]["GPS"].push_back(s);
    three["network"]["closed_loop"]["frequency_mode"] = "dual";
    for (const auto& [key, value] : l5) three[pointer(key)] = value;

    GnssConfig two_file, three_file;
    ASSERT_TRUE(loadJson(two, "bands_two", two_file));
    ASSERT_TRUE(loadJson(three, "bands_three", three_file));
    ASSERT_EQ(three_file.getFrequencyMode(), FrequencyMode::Triple);

    // The stand-in asks for the pair of a product clock and returns no column for a band of the pair; the network's own
    // settings are read by the network alone.
    const std::set<std::string> allowed = {
        "getReceiverCodeBiasStandIn", "getNetworkConfig.closed_loop.frequency_mode",
        "getNetworkConfig.estimate_rx_extra_band_code_delay", "getNetworkConfig.sat_gf_extra_band_free",
        "getNetworkConfig.sat_phase_bias_drift.enable", "getNetworkConfig.phase_families",
        "networkPhaseDatumEq34FamilyPairs",   // network.phase_datum_eq34_family_pairs
        "getNetworkConfig.ring_fix.cascade", "getNetworkConfig.ring_fix.cascade_gate",
        "getNetworkConfig.ring_fix.cascade_consistency_alpha", "getNetworkConfig.ring_fix.cascade_postfit_monitor",
        "getNetworkConfig.ring_fix.cascade_settle_test", "getNetworkConfig.ring_fix.cascade_tree",
        "getNetworkConfig.ring_fix.cascade_rehost_keep", "getNetworkConfig.ring_fix.cascade_cut_certify",
    };
    const auto a = dumpByName(gnss_test::configMemberDump(closedLoopUserConfig(two_file)));
    const auto b = dumpByName(gnss_test::configMemberDump(closedLoopUserConfig(three_file)));
    ASSERT_EQ(a.size(), b.size());
    std::set<std::string> differ;
    for (const auto& [name, value] : a)
        if (b.at(name) != value) {
            differ.insert(name);
            EXPECT_EQ(allowed.count(name), 1u) << name << " reaches a receiver on two bands: " << value << " -> " << b.at(name);
        }
    EXPECT_EQ(differ, allowed);
}

// The rule of the 30 s files decimated from 1 s ones (os_decimate.py): the loss-of-lock flags of a skipped epoch are
// OR-ed into the same satellite's same observable at the next epoch that runs where it holds a value.
TEST(ClosedLoopLiveUser, LossOfLockFlagsOfSkippedEpochsReachTheNextEpochThatRuns) {
    const GnssTime t{ 2444, 345600.0 };
    ClosedLoopLliCarry carry;
    // Skipped: G01 L1C flag 1 kept; C1C flag 0 not kept; L2W flagged without a value not kept.
    EXPECT_EQ(closedLoopLliCarry(carry, { obsOf("G01", t, { { "C1C", 2.0e7 }, { "L1C", 1.0e8 } },
                                                { { "C1C", 0 }, { "L1C", 1 }, { "L2W", 2 } }) }),
              1u);
    // Skipped again: G01 L1C flag 2 (OR-ed to 3); E05 L5Q flag 1.
    EXPECT_EQ(closedLoopLliCarry(carry, { obsOf("G01", t, { { "L1C", 1.0e8 } }, { { "L1C", 2 } }),
                                          obsOf("E05", t, { { "L5Q", 1.1e8 } }, { { "L5Q", 1 } }) }),
              2u);
    ASSERT_EQ(carry.size(), 2u);
    EXPECT_EQ((carry[{ "G01", "L1C" }]), 3);
    // Runs: G01 takes its flags into an unflagged L1C; E05 has no L5Q here, so its flag waits.
    std::vector<RinexObservation> runs = { obsOf("G01", t, { { "C1C", 2.0e7 }, { "L1C", 1.0e8 } }),
                                           obsOf("E05", t, { { "C1C", 2.2e7 } }) };
    EXPECT_EQ(closedLoopLliApply(carry, runs), 1u);
    EXPECT_EQ(runs[0].lli_flags.at("L1C"), 3);
    EXPECT_EQ(runs[0].lli_flags.count("C1C"), 0u);
    EXPECT_EQ(runs[1].lli_flags.count("L5Q"), 0u);
    ASSERT_EQ(carry.size(), 1u);
    // The next epoch with E05 L5Q takes it, OR-ed with its own flag.
    std::vector<RinexObservation> later = { obsOf("E05", t, { { "L5Q", 1.1e8 } }, { { "L5Q", 2 } }) };
    EXPECT_EQ(closedLoopLliApply(carry, later), 1u);
    EXPECT_EQ(later[0].lli_flags.at("L5Q"), 3);
    EXPECT_TRUE(carry.empty());
    EXPECT_EQ(closedLoopLliApply(carry, later), 0u);   // nothing carried: unchanged
    EXPECT_EQ(later[0].lli_flags.at("L5Q"), 3);
}

// The note that consume_network_iono is inert reads, for the replay, as the replay's warning has always read.
TEST(ClosedLoopLiveUser, TheInertIonosphereNoteIsTheReplaysWarningWordForWord) {
    ClosedLoopConfig cl;
    EXPECT_TRUE(closedLoopUserInertIonoNote(cl, "a file replay").empty());
    cl.consume_network_iono = true;
    EXPECT_EQ(closedLoopUserInertIonoNote(cl, "a file replay"),
              "closed_loop.consume_network_iono is on, but the SH-VTEC slant iono is an IN-PROCESS supply with no "
              "product-wire record — a file replay cannot receive it.  The setting is INERT here (the consumer floats "
              "its own iono); this arm is therefore not comparable to an in-process iono-supplied harness run.");
    EXPECT_NE(closedLoopUserInertIonoNote(cl, "the live user").find("the live user cannot receive it"), std::string::npos);
}

// A skipped epoch's loss-of-lock flags have one owner for each cadence: the shared user under "every_epoch", the
// engine's 1 s buffer under "network_epochs" (its own cases: ObsEpochBuffer, tests/test_user_carry.cpp), never both.
TEST(ClosedLoopLiveUser, ASkippedEpochsFlagsHaveOneOwnerForEachCadence) {
    const GnssTime t{ 2444, 345600.0 };
    const std::vector<RinexObservation> skipped = { obsOf("G01", t, { { "L1C", 1.0e8 } }, { { "L1C", 1 } }) };
    ClosedLoopLliCarry every_epoch, network_epochs;
    EXPECT_EQ(closedLoopSkippedFlags(every_epoch, skipped, /*cadence_at_network_epochs=*/false), 1u);
    EXPECT_EQ((every_epoch[{ "G01", "L1C" }]), 1);
    EXPECT_EQ(closedLoopSkippedFlags(network_epochs, skipped, /*cadence_at_network_epochs=*/true), 0u);
    EXPECT_TRUE(network_epochs.empty());
    std::vector<RinexObservation> next = { obsOf("G01", t, { { "L1C", 1.0e8 } }) };
    EXPECT_EQ(closedLoopLliApply(network_epochs, next), 0u);   // nothing to give: the buffer gives it
    EXPECT_EQ(next[0].lli_flags.count("L1C"), 0u);
}

// A receiver's blocks of one time are one epoch: the first value kept, the observables a later block adds joined, the
// flags of the ones both hold OR-ed; a block of a later time completes the epoch, an older one is dropped.
TEST(ClosedLoopLiveUser, TheBlocksOfOneTimeAreJoinedIntoOneEpoch) {
    const GnssTime t0{ 2444, 345600.0 };
    const GnssTime t1{ 2444, 345601.0 };
    ObsEpochAssembly a;
    EXPECT_TRUE(obsEpochAdd(a, {}).empty());   // a block without observations is no block
    EXPECT_TRUE(obsEpochAdd(a, { obsOf("G01", t0, { { "C1C", 1.0 }, { "L1C", 2.0 } }, { { "L1C", 0 } }),
                                 obsOf("E01", t0, { { "C1C", 3.0 } }) })
                    .empty());
    EXPECT_TRUE(obsEpochAdd(a, { obsOf("G01", t0, { { "L1C", 99.0 }, { "C2W", 4.0 } }, { { "L1C", 1 } }),
                                 obsOf("G02", t0, { { "C1C", 5.0 } }) })
                    .empty());
    const std::vector<ObsEpoch> completed = obsEpochAdd(a, { obsOf("G03", t1, { { "C1C", 6.0 } }) });
    ASSERT_EQ(completed.size(), 1u);
    const ObsEpoch* done = &completed[0];
    EXPECT_DOUBLE_EQ(done->time.tow, t0.tow);
    ASSERT_EQ(done->obs.size(), 3u);
    const RinexObservation& g01 = done->obs[0];
    EXPECT_EQ(g01.satellite, "G01");
    EXPECT_DOUBLE_EQ(g01.measurements.at("L1C"), 2.0);   // the first value kept
    EXPECT_DOUBLE_EQ(g01.measurements.at("C2W"), 4.0);   // the later block's observable joined
    EXPECT_EQ(g01.lli_flags.at("L1C"), 1);               // the flags OR-ed
    EXPECT_EQ(done->obs[1].satellite, "E01");
    EXPECT_EQ(done->obs[2].satellite, "G02");
    EXPECT_EQ(a.joined_blocks, 1);
    EXPECT_EQ(a.joined_values, 1);
    EXPECT_EQ(a.repeated_values, 1);
    EXPECT_TRUE(obsEpochAdd(a, { obsOf("G04", t0, { { "C1C", 7.0 } }) }).empty());   // older: dropped
    EXPECT_EQ(a.late_blocks, 1);
    const auto last = obsEpochFlush(a);
    ASSERT_TRUE(last.has_value());
    EXPECT_DOUBLE_EQ(last->time.tow, t1.tow);
    ASSERT_EQ(last->obs.size(), 1u);
    EXPECT_EQ(last->obs[0].satellite, "G03");
    EXPECT_FALSE(obsEpochFlush(a).has_value());
    EXPECT_EQ(a.epochs, 2);
    EXPECT_EQ(a.blocks, 3);   // the late block is not added
}
