/**
 * @file test_config_combinations.cpp
 * @brief Settings that do not go together: the combinations that stop a run, those that only warn, and the baseline
 *        preset's coordinate (GnssConfigCombinations.cpp, GnssConfigLoad.cpp).
 *
 * Every refused combination has a pair of files that differ in one setting: with it the text names the setting, without
 * it nothing is refused.  The reference files and the files a user starts from are read as they are shipped.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "products/NetworkProductIO.hpp"
#include "support/ReferenceConfigCache.hpp"   // the reference files, the station registry cut to the roster
#include "support/TestTempDir.hpp"            // per-process, per-test scratch directory

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

/// The configuration of @p path; null when the loader does not take the file.
std::unique_ptr<GnssConfig> loadFile(const fs::path& path) {
    auto cfg = std::make_unique<GnssConfig>();
    LogManager log;
    log.initialize(gnss_test::tempDir() / "combinations_logs", LogLevel::Error);
    return cfg->loadFromJson(path, log) ? std::move(cfg) : nullptr;
}

std::unique_ptr<GnssConfig> loadText(const std::string& tag, const std::string& body) {
    const fs::path p = gnss_test::tempDir() / ("combinations_" + tag + ".json");
    { std::ofstream f(p); f << body; }
    return loadFile(p);
}

/// The refused combinations of a file given as text; one text "NOT LOADED" when the loader does not take it.
std::vector<std::string> refusedOf(const std::string& tag, const std::string& body) {
    const auto c = loadText(tag, body);
    return c ? c->refusedCombinations() : std::vector<std::string>{ "NOT LOADED" };
}

/// The refused combinations of a reference file of the field network with an edit.
std::vector<std::string> refusedOfReference(const std::string& tag, const std::function<void(nlohmann::json&)>& edit,
                                            const std::string& file = "golden/golden_field_refound.json") {
    nlohmann::json j = gnss_test::referenceConfigWithRosterStationInfo(file);
    edit(j);
    return refusedOf(tag, j.dump());
}

/// One text, and it names @p key.
void expectOnly(const std::vector<std::string>& refused, const std::string& key) {
    ASSERT_EQ(refused.size(), 1u) << (refused.empty() ? "nothing refused" : refused.front());
    EXPECT_NE(refused.front().find(key), std::string::npos) << refused.front();
}

/// A single receiver's file: @p processing and @p estimation are the insides of the two sections.
std::string receiver(const std::string& processing, const std::string& estimation, const std::string& more = "") {
    return R"({"processing": {"mode": "PPP-RTK")" + (processing.empty() ? "" : ", " + processing)
         + R"(}, "estimation": {)" + estimation + "}" + (more.empty() ? "" : ", " + more) + "}";
}

const std::string kReference = R"("between_satellite_sd": {"enabled": true})";
const std::string kWhole     = R"("accumulate_phase_windup": true)";

} // namespace

TEST(ConfigCombinationsTest, FractionalWindUpIsRefusedWithAReferenceSatelliteOnly) {
    expectOnly(refusedOf("wu_absent", receiver("", kReference)), "estimation.accumulate_phase_windup");
    EXPECT_TRUE(refusedOf("wu_whole", receiver("", kReference + ", " + kWhole)).empty());
    EXPECT_TRUE(refusedOf("wu_no_reference", receiver("", "")).empty());
    EXPECT_TRUE(refusedOf("wu_not_modelled", receiver("", kReference,
                                                      R"("model_corrections": {"enable_phase_windup": false})")).empty());
}

TEST(ConfigCombinationsTest, FractionalWindUpIsRefusedForABaselineWithPhase) {
    const auto baseline = [](const std::string& estimation, const std::string& extra) {
        return R"({"baseline_fixture": "IGS_Pasadena", "processing": {"mode": "Baseline-Single"}, "estimation": {)"
             + estimation + R"(}, "baseline": {)" + extra
             + R"("reference": {"name": "", "rinex_path": ""}, "rover": {"name": "", "rinex_path": ""}}})";
    };
    expectOnly(refusedOf("bl_fraction", baseline("", "")), "estimation.accumulate_phase_windup");
    EXPECT_TRUE(refusedOf("bl_whole", baseline(kWhole, "")).empty());
    EXPECT_TRUE(refusedOf("bl_code_only", baseline("", R"("code_only": true, )")).empty());
}

TEST(ConfigCombinationsTest, PartialFixingIsRefusedBesideThePairTest) {
    const auto ar = [](int mode, bool partial, bool test) {
        return receiver("", R"("ambiguity_resolution": {"mode": )" + std::to_string(mode) + R"(, "enable_partial_ar": )"
                                + (partial ? "true" : "false") + R"(, "nl_pair_sigma_test": )"
                                + (test ? "true" : "false") + "}");
    };
    expectOnly(refusedOf("par_both", ar(1, true, true)), "enable_partial_ar");
    EXPECT_TRUE(refusedOf("par_alone", ar(1, true, false)).empty());
    EXPECT_TRUE(refusedOf("test_alone", ar(1, false, true)).empty());
    EXPECT_TRUE(refusedOf("par_float", ar(0, true, true)).empty()) << "a run that fixes nothing asks neither";
}

TEST(ConfigCombinationsTest, TheInertialSensorIsRefused) {
    expectOnly(refusedOf("imu", receiver("", "", R"("imu": {"enabled": true})")), "imu.enabled");
    expectOnly(refusedOf("imu_aiding", receiver("", R"("aiding": {"imu": true})")), "imu.enabled");
    EXPECT_TRUE(refusedOf("imu_off", receiver("", "", R"("imu": {"enabled": false})")).empty());
}

TEST(ConfigCombinationsTest, AnElevationMaskOfZeroIsRefused) {
    expectOnly(refusedOf("mask_0", receiver(R"("elevation_mask_deg": 0)", "")), "processing.elevation_mask_deg");
    expectOnly(refusedOf("mask_below", receiver(R"("elevation_mask_deg": -5)", "")), "processing.elevation_mask_deg");
    EXPECT_TRUE(refusedOf("mask_1", receiver(R"("elevation_mask_deg": 1)", "")).empty());
}

TEST(ConfigCombinationsTest, TheExportOfTheSumsIsRefusedBesideThePhaseColor) {
    const std::string color = R"("phase_colour_state": true)";
    expectOnly(refusedOf("sums_color", receiver(R"("enable_neq_export": true)", color)), "processing.enable_neq_export");
    EXPECT_TRUE(refusedOf("sums", receiver(R"("enable_neq_export": true)", "")).empty());
    EXPECT_TRUE(refusedOf("color", receiver("", color)).empty());
}

TEST(ConfigCombinationsTest, ALiveRunIsRefusedWhatItsStreamCannotCorrect) {
    const auto live = [](const std::string& processing, const std::string& estimation, bool stream) {
        return R"({"app_mode": "realtime", "processing": {)" + processing + R"(}, "estimation": {)" + estimation
             + R"(}, "realtime": {"input_type": "file", "input_path": "x.rtcm", "corrections": {"enabled": )"
             + (stream ? "true" : "false") + R"(, "input_type": "file", "input_path": "y.rtcm"}}})";
    };
    const std::string fix = R"("ambiguity_resolution": {"mode": 1})";
    expectOnly(refusedOf("if_fix", live(R"("mode": "PPP", "uncombined_enabled": false)", fix, true)),
               "processing.uncombined_enabled");
    EXPECT_TRUE(refusedOf("unc_fix", live(R"("mode": "PPP", "uncombined_enabled": true)", fix, true)).empty());
    EXPECT_TRUE(refusedOf("if_float", live(R"("mode": "PPP", "uncombined_enabled": false)", "", true)).empty());

    const std::string held = R"("mode": "PPP-RTK", "ssr_clock_stale_hold_factor": 2.0)";
    expectOnly(refusedOf("late_clock", live(held, "", true)), "processing.ssr_clock_stale_hold_factor");
    EXPECT_TRUE(refusedOf("late_clock_no_stream", live(held, "", false)).empty());

    // The same live file with more inside its real-time section.
    const auto with = [&](const std::string& processing, const std::string& estimation, const std::string& more) {
        std::string s = live(processing, estimation, true);
        const std::string at = R"("realtime": {)";
        return s.insert(s.find(at) + at.size(), more + ", ");
    };
    const std::string product = R"("network_products_path": "p.txt")";
    EXPECT_TRUE(refusedOf("late_network_clock", with(held, "", product)).empty())
        << "a network's clocks belong to the orbit the receiver holds";
    const std::string without_clock = held + R"(, "network_consumer": {"enable": true, "clock": false})";
    expectOnly(refusedOf("late_stream_clock", with(without_clock, "", product)),
               "processing.ssr_clock_stale_hold_factor");   // the product's clocks are left out, the stream's are used
    const std::string rtk = R"("mode": "PPP-RTK")";
    expectOnly(refusedOf("precise_orbits", with(rtk, "", R"("use_precise_orbits": true)")),
               "realtime.use_precise_orbits");

    // On a network's product the profile decides about the reference satellite, not the receiver's own setting.
    const auto profile = [&](bool undifferenced, const std::string& estimation) {
        return with(rtk + R"(, "network_consumer": {"enable": true, "undifferenced": )"
                        + (undifferenced ? "true" : "false") + "}",
                    estimation, product);
    };
    expectOnly(refusedOf("profile_reference", profile(false, "")), "processing.network_consumer.undifferenced");
    EXPECT_TRUE(refusedOf("profile_none", profile(true, kReference)).empty());
}

TEST(ConfigCombinationsTest, EveryRefusedCombinationIsNamedAtOnce) {
    const auto all = refusedOf("three", receiver(R"("elevation_mask_deg": 0)", kReference, R"("imu": {"enabled": true})"));
    EXPECT_EQ(all.size(), 3u);
}

TEST(ConfigCombinationsTest, TheReferenceNetworkMayRunAndItsOwnPairsAreRefused) {
    EXPECT_TRUE(refusedOfReference("net_as_is", [](nlohmann::json&) {}).empty());
    expectOnly(refusedOfReference("net_user_fraction", [](nlohmann::json& j) {
                   j["estimation"]["accumulate_phase_windup"] = false;
                   j["network"]["closed_loop"]["consumer_undifferenced"] = false;
                   // The test of the integers after a stop needs the whole cycles too, and would be refused first.
                   j["network"]["ring_fix"]["network_stop_test_level"] = 0.0;
                   j["network"]["ring_fix"]["network_stop_test_stations"] = false;
                   // So do the two readings of a stop that stand on that test.
                   j["network"]["station_open_move_field"] = false;
                   j["network"]["station_open_field_place"] = false;
               }), "network.closed_loop.consumer_undifferenced");
    // The smooth field of a stop stands on the stations' test after it: with that test off the loader does not take the file, and takes it
    // where the field is off too.  The place key needs the field and is off on both sides.
    const auto without_stop_test = [](bool field) {
        return [field](nlohmann::json& j) {
            j["network"]["ring_fix"]["network_stop_test_stations"] = false;
            j["network"]["station_open_move_field"] = field;
            j["network"]["station_open_field_place"] = false;
        };
    };
    expectOnly(refusedOfReference("net_field_no_stop_test", without_stop_test(true)), "NOT LOADED");
    EXPECT_TRUE(refusedOfReference("net_no_stop_test", without_stop_test(false)).empty());
    // The same receiver without the network beside it: on kept products, and not at all.  The frozen file has no test
    // of a returning station, which runs a receiver of its own.
    const std::string frozen = "golden/golden_field_rf0hv18.json";
    const auto alone = [](const std::string& products) {
        return [products](nlohmann::json& j) {
            j["estimation"]["accumulate_phase_windup"] = false;
            auto& user = j["network"]["closed_loop"];
            user["enable"] = false; user["consumer_undifferenced"] = false; user["replay_products_path"] = products;
        };
    };
    expectOnly(refusedOfReference("net_replay", alone("p.txt"), frozen), "network.closed_loop.consumer_undifferenced");
    EXPECT_TRUE(refusedOfReference("net_no_user", alone(""), frozen).empty());
    // The phase biases held back, beside the flags that say which of them are settled.
    expectOnly(refusedOfReference("net_hold_and_flags", [](nlohmann::json& j) {
                   j["network"]["emit_pb_hold"] = true;
               }), "network.ring_fix.settled_flags");
    EXPECT_TRUE(refusedOfReference("net_hold_alone", [](nlohmann::json& j) {   // the frozen file is this case as it is
                    EXPECT_TRUE(j["network"]["emit_pb_hold"].get<bool>());
                    EXPECT_FALSE(j["network"].contains("ring_fix"));
                }, frozen).empty());
}

TEST(ConfigCombinationsTest, APhaseColorWithoutAStateIsSwitchedOff) {
    const std::string color = R"("phase_colour_state": true)";
    const auto combined = loadText("color_if", R"({"processing": {"mode": "PPP", "uncombined_enabled": false},
                                                   "estimation": {"phase_colour_state": true}})");
    ASSERT_NE(combined, nullptr);
    EXPECT_FALSE(combined->getEstimationPhaseColourState());
    EXPECT_FALSE(combined->userPhaseColourState()) << "the engine asks this one";
    const auto lanes = loadText("color_lanes", receiver("", color + R"(, "state_ambiguity_basis": "nl_wl")"));
    ASSERT_NE(lanes, nullptr);
    EXPECT_FALSE(lanes->getEstimationPhaseColourState());
    const auto bands = loadText("color_bands", receiver("", color));
    ASSERT_NE(bands, nullptr);
    EXPECT_TRUE(bands->getEstimationPhaseColourState());
    EXPECT_TRUE(bands->userPhaseColourState());
}

TEST(ConfigCombinationsTest, ThePresetsCoordinateIsItsOwnStations) {
    const auto file = [](const std::string& name, const std::string& position) {
        return R"({"baseline_fixture": "IGS_Pasadena", "processing": {"mode": "Baseline-Single"},
                   "baseline": {"reference": {"name": ")" + name + R"(", "rinex_path": "")" + position
             + R"(}, "rover": {"name": "", "rinex_path": ""}}})";
    };
    const auto blank = loadText("preset_blank", file("", ""));
    ASSERT_NE(blank, nullptr);
    for (const char* name : { "cit100usa", "CIT1" }) {   // the station's own name, whole or its four characters
        const auto own = loadText("preset_own", file(name, ""));
        ASSERT_NE(own, nullptr) << name;
        EXPECT_EQ(own->getBaselineConfig().reference.position_ecef, blank->getBaselineConfig().reference.position_ecef);
    }

    // Another station without a coordinate is refused, as it is without a preset; with one it keeps its own.
    EXPECT_EQ(loadText("preset_other", file("WTZZ00DEU", "")), nullptr);
    const auto other = loadText("preset_other_given", file("WTZZ00DEU", R"(, "position_ecef": [4075580.0, 931853.0, 4801568.0])"));
    ASSERT_NE(other, nullptr);
    EXPECT_DOUBLE_EQ(other->getBaselineConfig().reference.position_ecef[0], 4075580.0);
}

TEST(ConfigCombinationsTest, TheRulesOnMissingRecordsNeedTheNetworksProducts) {
    const auto user = [](bool reads) {
        // The GPS file: with two systems another rule already refuses a comparison user.
        nlohmann::json j = gnss_test::referenceConfigWithRosterStationInfo("golden/golden_field_gps_refound.json");
        j["network"]["closed_loop"]["consume_network_products"] = reads;
        j["network"]["closed_loop"]["drop_unrecorded"]            = true;
        j["network"]["closed_loop"]["drop_unrecorded_phase_bias"] = true;
        const auto c = loadText(reads ? "user_reads" : "user_compares", j.dump());
        return c ? std::make_unique<GnssConfig>(c->deriveClosedLoopConsumerConfig()) : nullptr;
    };
    const auto reads = user(true);
    ASSERT_NE(reads, nullptr);
    EXPECT_TRUE(reads->ssrDropUnrecorded());
    EXPECT_TRUE(reads->ssrDropUnrecordedPhaseBias());
    const auto compares = user(false);
    ASSERT_NE(compares, nullptr);
    EXPECT_FALSE(compares->ssrDropUnrecorded());
    EXPECT_FALSE(compares->ssrDropUnrecordedPhaseBias());
}

TEST(ConfigCombinationsTest, APrioriNamesTellPreciseFilesFromBroadcast) {
    EXPECT_TRUE(isPreciseAprioriId("COD0MGXFIN_20261430000_01D_05M_ORB.SP3+COD0MGXFIN_20261430000_01D_30S_CLK.CLK"));
    EXPECT_FALSE(isPreciseAprioriId("brdc:BRDC00IGS_R_20261430000_01D_MN.rnx"));
    EXPECT_FALSE(isPreciseAprioriId("sp3+brdc:A.SP3|B.rnx|ttom"));
    EXPECT_FALSE(isPreciseAprioriId(""));
}

TEST(ConfigCombinationsTest, TheShippedFilesMayStart) {
    // The files directly under config/, as a user finds them (a leading underscore marks a development file), the base
    // files of the test suite, and the files of the real-time gate.
    std::set<std::string> stopped, unread;
    int n = 0;
    const auto ask = [&](const fs::path& path) {
        ++n;
        const auto c = loadFile(path);
        if (!c) unread.insert(path.filename().string());
        else if (!c->refusedCombinations().empty()) stopped.insert(path.filename().string());
    };
    const fs::path config = fs::path(GNSS_PROJECT_ROOT) / "config";
    for (const auto& e : fs::directory_iterator(config)) {
        const std::string name = e.path().filename().string();
        if (e.path().extension() == ".json" && (name.front() != '_' || name.rfind("_rtseam_", 0) == 0)) ask(e.path());
    }
    for (const auto& e : fs::directory_iterator(config / "test_suite"))
        if (e.path().extension() == ".jsonc") ask(e.path());
    EXPECT_GE(n, 27);
    // A form to fill in: it names no station, and the loader refuses that.
    EXPECT_EQ(unread, std::set<std::string>{ "baseline_multi.json" });
    EXPECT_EQ(stopped, std::set<std::string>{});
}
