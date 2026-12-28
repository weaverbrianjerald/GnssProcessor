/**
 * @file test_network_station_misfit.cpp
 * @brief The misfit test of a station's phases: whether they are larger than their own stated noise allows
 *        (networkRaimStationMisfit, stationMisfitLevel and stationMisfitStands, network/qc/Raim.hpp).
 */
#include <gtest/gtest.h>

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include "config/GnssConfig.hpp"
#include "config/StationOpenConfig.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/qc/Raim.hpp"
#include "network/slip/StationMove.hpp"
#include "network/state/RunContext.hpp"

#include <nlohmann/json.hpp>
#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <Eigen/Dense>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <sstream>
#include <string>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

constexpr int kStations = 53;   // the network of 2026 day 154

/// The level of an epoch of 30 s at the default of 0.0288 false openings a day.
const double kEpochLevel = stationMoveLevel(0.0288, 30.0, 1);

/// The simulator's reference file without the station settings, but for the accepted rate at @p false_per_day and @p edit.
bool load(GnssConfig& cfg, double false_per_day, const std::function<void(nlohmann::json&)>& edit = {}) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);
    j["network"]["station_open_move_false_per_day"] = false_per_day;
    if (edit) edit(j["network"]);
    const fs::path p = gnss_test::tempDir() / "gnss_station_misfit.json";
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

StationPhaseMisfit misfit(double m, double redundancy) { return StationPhaseMisfit{m, redundancy, 30}; }

/// What the loader logs on that file with the station verdict and the misfit test, and the wind-up's walk, as given.
std::string loaderLog(const std::string& tag, bool test, bool walk) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);
    j["network"]["station_verdict"]     = true;
    j["network"]["station_misfit_test"] = test;
    j["network"]["stop_windup_walk"]    = walk;
    const fs::path dir = gnss_test::tempDir() / ("gnss_station_misfit_" + tag);
    fs::create_directories(dir);
    { std::ofstream out(dir / "config.json"); out << j.dump(2); }
    spdlog::drop("gnss_processor");
    spdlog::drop("gnss_config");
    LogManager log;
    log.initialize(dir, LogLevel::Info);
    std::ostringstream text;
    log.getLogger("gnss_config")->sinks().push_back(std::make_shared<spdlog::sinks::ostream_sink_mt>(text));
    GnssConfig cfg;
    EXPECT_TRUE(cfg.loadFromJson(dir / "config.json", log));
    log.getLogger("gnss_config")->flush();
    spdlog::drop("gnss_processor");
    spdlog::drop("gnss_config");
    std::error_code ec;
    fs::remove_all(dir, ec);
    return text.str();
}

}  // namespace

// One station's level: with it three of 53 stations are over their tests together as often as the epoch's level says.
TEST(StationMisfit, TheLevelOfOneStationMakesTheGroupAsRareAsStated) {
    const double p = stationMisfitLevel(kEpochLevel, kStations, 3);
    double two_or_fewer = 0.0, c = 1.0;
    for (int k = 0; k < 3; ++k) {
        two_or_fewer += c * std::pow(p, k) * std::pow(1.0 - p, kStations - k);
        c *= static_cast<double>(kStations - k) / (k + 1);
    }
    EXPECT_NEAR((1.0 - two_or_fewer) / kEpochLevel, 1.0, 1e-6);
    EXPECT_NEAR(p, 7.6e-4, 0.1e-4);
    EXPECT_NEAR(stationMisfitLevel(kEpochLevel, kStations, 1), kEpochLevel / kStations, 1e-11) << "a group of one";
    EXPECT_EQ(stationMisfitLevel(0.0, kStations, 3), 0.0);
    EXPECT_EQ(stationMisfitLevel(kEpochLevel, 2, 3), 1.0) << "no group is possible";
}

// The bar is chi-square's: 11.3 at one degree of freedom, and no lower with less than one.
TEST(StationMisfit, TheBarFollowsTheRedundancy) {
    const double level = stationMisfitLevel(kEpochLevel, kStations, 3);
    double none = 0.0, one = 0.0, three = 0.0, all = 0.0;
    EXPECT_FALSE(stationMisfitStands(misfit(1.73, 0.0), level, &none));
    EXPECT_FALSE(stationMisfitStands(misfit(1.73, 1.0), level, &one));
    EXPECT_FALSE(stationMisfitStands(misfit(1.73, 2.3), level, &three));
    EXPECT_TRUE(stationMisfitStands(misfit(64.9, 28.0), level, &all));
    EXPECT_NEAR(one, 11.35, 0.1);
    EXPECT_EQ(none, one);
    EXPECT_GT(three, one);
    EXPECT_GT(all, three);
    EXPECT_TRUE(stationMisfitStands(misfit(three + 0.01, 2.3), level));
    EXPECT_FALSE(stationMisfitStands(misfit(three - 0.01, 2.3), level));
    EXPECT_FALSE(stationMisfitStands(StationPhaseMisfit{}, level)) << "a station without a row";
    EXPECT_FALSE(stationMisfitStands(misfit(1.0e9, 1.0), 0.0)) << "an epoch without a level";
}

// The misfit and the redundancy of a station on a solve: three phases of one unknown, a fourth with an unknown of its own
// and a code, which is not a phase.
TEST(StationMisfit, TheMisfitOfAStationsPhasesOnASolve) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, 0.0288));
    NetworkTestRun    fx(cfg);
    NetworkEstimator& est = fx.renewEstimator();
    est.beginEpoch();
    NetworkEpoch& e = fx.newEpoch(GnssTime{2421, 270000.0});
    e.clock = EpochClock{30.0, TimeUtils::continuousGpsSeconds(e.se.time), true};
    e.assembly.asm_res.resize(3);
    e.assembly.est_index_of.assign(3, -1);
    StationAssembly& R = e.assembly.asm_res[1];
    R.A_s = Eigen::MatrixXd::Zero(5, est.numShared());
    R.A_r = Eigen::MatrixXd::Zero(5, 2);
    R.A_r << 1, 0,  1, 0,  1, 0,  0, 1,  1, 0;
    R.y.resize(5);
    R.y << 0.003, -0.003, 0.0, 0.7, 2.0;
    R.w.resize(5);
    R.w << 1e5, 1e5, 1e5, 1e5, 1e-3;   // the code's weight moves the unknown by nothing that counts
    for (const char* sat : {"G01", "G02", "G03", "G04"})
        R.row_tags.push_back(makeRowTag(ContributionKind::DataPhase, sat, "L1C"));
    R.row_tags.push_back(makeRowTag(ContributionKind::DataCode, "G01", "C1C"));
    e.assembly.est_index_of[1] = static_cast<int>(est.addStation(R.A_s, R.A_r, R.w, R.y));
    const NetworkEstimator::Datum datum{};
    const Eigen::VectorXd         x_s = est.solve(datum);
    const StationPhaseMisfit      m = networkRaimStationMisfit(fx.run(), e, e.assembly.est_index_of, x_s, datum, 1);
    EXPECT_EQ(m.rows, 4);
    EXPECT_NEAR(m.misfit, 1e5 * 2 * 0.003 * 0.003, 1e-4);
    EXPECT_NEAR(m.redundancy, 2.0, 1e-6) << "three phases less their unknown; the fourth fits by itself";
    EXPECT_EQ(networkRaimStationMisfit(fx.run(), e, e.assembly.est_index_of, x_s, datum, 2).rows, 0)
        << "not in the solve";
}

// The accepted rate sets the test's level in every run, whether the earthquake response is on or not.
TEST(StationMisfit, TheAcceptedRateReachesTheRunWithTheResponseOff) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, 0.1));
    NetworkTestRun fx(cfg);
    EXPECT_FALSE(fx.ctx().knobs.station_open);
    EXPECT_EQ(fx.ctx().knobs.open_move_false_per_day, 0.1);
}

// The test takes the phases at their stated noise.  Whole cycles of wind-up lost in a stop of the network are no noise: a file
// that arms the test without the walk through the stop is told so.
TEST(StationMisfit, TheTestWithoutTheWindUpWalkIsWarned) {
    const std::string warning = "network.station_misfit_test without network.stop_windup_walk";
    EXPECT_NE(loaderLog("no_walk", true, false).find(warning), std::string::npos);
    EXPECT_EQ(loaderLog("walk", true, true).find("without network.stop_windup_walk"), std::string::npos);
    EXPECT_EQ(loaderLog("no_test", false, false).find("station_misfit_test"), std::string::npos) << "off: not a word of it";
}

// The key is off by default, and refused where neither the response nor the verdict is there to ask the question.
TEST(StationMisfit, TheKeyIsOffByDefaultAndNeedsSomebodyWhoAsks) {
    GnssConfig plain, alone, verdict;
    ASSERT_TRUE(load(plain, 0.0288));
    EXPECT_FALSE(plain.getNetworkConfig().station_open->misfit_test);
    EXPECT_FALSE(load(alone, 0.0288, [](nlohmann::json& n) { n["station_misfit_test"] = true; }));
    ASSERT_TRUE(load(verdict, 0.0288, [](nlohmann::json& n) {
        n["station_misfit_test"] = true;
        n["station_verdict"]     = true;
    }));
    NetworkTestRun fx(verdict);
    EXPECT_TRUE(fx.ctx().knobs.station_misfit_test);
    EXPECT_FALSE(fx.ctx().knobs.station_open);
}
