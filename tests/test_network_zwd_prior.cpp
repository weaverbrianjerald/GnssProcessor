/**
 * @file test_network_zwd_prior.cpp
 * @brief Unit tests of the user's wet-delay seed from a network run's station wet delays
 *        (realtime/NetworkZwdPrior.hpp, network.closed_loop.zwd_prior "seed") and of its five loader keys.
 *
 * The cases:
 *   - the reader: the two traces of a network run are read, the user's own station is left out by name, an epoch is
 *     matched to 0.1 s, the window before an epoch comes newest first, a missing file or column is refused;
 *   - the interpolation equals the secondary form of the leave-one-out reading (the frozen reader loo_zwd.py of card
 *     UWD2): the expected numbers were computed by a Python copy of that form on the same ten stations (height slope,
 *     the three nearest, each station's own leave-one-out residual); the slope needs eight stations;
 *   - the seed: one row at the first epoch a value exists, none while the state keeps its seed, a re-seed after a
 *     re-birth (state sd back at half its birth value), an epoch without a network row counted;
 *   - the neighbour test: a neighbour failing now is dropped and the seed uses the other two; one failing in the ten
 *     epochs before is not returned; fewer than two neighbours means no seed at that epoch;
 *   - outside: a user beyond the bound from every station gets no seed for the run, counted once;
 *   - the troposphere posture: read from gnss_config.log, equal postures pass, a difference names both;
 *   - the loader: defaults off (0.009 m, 75 km, 0.020 m), "seed" with its logs folder loads, an unknown mode, "seed"
 *     without logs and a bound not positive are refused;
 *   - the distance and height sigma rule (zwdSeedSigma): D, the height lever, the bin and the sigma equal the form of
 *     row S1h of card UWD2 (make_S1h.py) computed by a Python copy on the same ten stations; the bin is the number of
 *     edges at or below D; the seed applies the rule's sigma and the run lines name the rule, the seeds per bin (the
 *     last bin as extrapolation) and the minimum, median and maximum sigma; under rule "fixed" nothing changes;
 *   - the rule's loader: "fixed" by default and reads none of the three rule keys; "distance_height" loads with all
 *     three and is refused when one is missing, the lists do not fit (lengths, ascending, positive) or the slope
 *     spread is not positive.
 *
 * Suite names @c NetworkZwdPrior, @c NetworkZwdPriorConfig, @c NetworkZwdSigmaRule and @c NetworkZwdSigmaRuleConfig
 * are owned solely by this file.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/UserZwdPriorConfig.hpp"
#include "logging/LogManager.hpp"
#include "realtime/NetworkZwdPrior.hpp"
#include "support/TestTempDir.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

constexpr double kT0 = 2420.0 * 604800.0 + 97200.0;   // week 2420, 03:00 on day 1 of the week
constexpr std::size_t kNone = std::numeric_limits<std::size_t>::max();

/// Ten stations around 44.5 N, 122.5 W (east, north 0 to 60 km apart; heights 50 m to 1.5 km).
const std::vector<std::pair<std::string, Eigen::Vector3d>>& tenStations() {
    static const std::vector<std::pair<std::string, Eigen::Vector3d>> s = {
        { "S01", Eigen::Vector3d(-2448355.8764, -3843148.9068, 4447958.2807) },
        { "S02", Eigen::Vector3d(-2421219.0522, -3856503.0089, 4451801.4771) },
        { "S03", Eigen::Vector3d(-2461896.5164, -3817888.0223, 4462262.6859) },
        { "S04", Eigen::Vector3d(-2453366.3506, -3869780.2719, 4423640.9511) },
        { "S05", Eigen::Vector3d(-2489689.2868, -3833147.9910, 4433645.7293) },
        { "S06", Eigen::Vector3d(-2395610.7643, -3843832.1926, 4476947.0907) },
        { "S07", Eigen::Vector3d(-2437924.8933, -3808255.5549, 4483602.8783) },
        { "S08", Eigen::Vector3d(-2403447.1883, -3884916.2869, 4438233.0593) },
        { "S09", Eigen::Vector3d(-2485422.6653, -3789957.9684, 4472874.5295) },
        { "S10", Eigen::Vector3d(-2422282.2016, -3839407.9652, 4466166.2978) },
    };
    return s;
}

const Eigen::Vector3d kUser(-2435312.5051, -3845044.5154, 4453867.6895);   // 9 km east of S01, 400 m
const Eigen::Vector3d kFar(-2332867.7216, -3661868.8159, 4657040.0573);    // 300 km north of the network

/// One epoch's values: a wet delay falling with height, a small east gradient and a +-2 mm station term.
std::vector<std::tuple<std::string, double, double>> cleanEpoch() {
    return { { "S01", 0.117691, 0.0020 }, { "S02", 0.102675, 0.0021 }, { "S03", 0.107842, 0.0022 },
             { "S04", 0.084112, 0.0023 }, { "S05", 0.115088, 0.0024 }, { "S06", 0.090315, 0.0025 },
             { "S07", 0.106322, 0.0026 }, { "S08", 0.078931, 0.0027 }, { "S09", 0.108078, 0.0028 },
             { "S10", 0.093925, 0.0029 } };
}

/// The clean epoch with @p delta added to station @p name.
std::vector<std::tuple<std::string, double, double>> epochWith(const std::string& name, double delta) {
    auto v = cleanEpoch();
    for (auto& [n, z, s] : v)
        if (n == name) z = std::round((z + delta) * 1e6) / 1e6;
    return v;
}

/// Twelve epochs 30 s apart ending at kT0, every one clean except those listed in @p changed (offset 0 is kT0).
NetworkZwdFile twelveEpochs(const std::map<int, std::vector<std::tuple<std::string, double, double>>>& changed = {}) {
    std::map<double, std::vector<std::tuple<std::string, double, double>>> rows;
    for (int k = -11; k <= 0; ++k) {
        const auto it = changed.find(k);
        rows[kT0 + 30.0 * k] = it == changed.end() ? cleanEpoch() : it->second;
    }
    return NetworkZwdFile::fromRows(tenStations(), rows);
}

std::size_t indexOf(const NetworkZwdFile& file, const std::vector<NetworkZwdValue>& values, const std::string& name) {
    for (std::size_t i = 0; i < values.size(); ++i)
        if (file.stations()[values[i].station].name == name) return i;
    return kNone;
}

ZwdPriorSettings defaults() { return ZwdPriorSettings{}; }

/// Write a network run's two traces (three stations, two epochs) and its config log into a fresh folder.
fs::path writeRun(const std::string& tag, const std::string& tropo_grad = "off") {
    const fs::path dir = gnss_test::tempDir() / ("zwd_prior_" + tag);
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::ofstream(dir / "network_stations.csv")
        << "station,role,ecef_x,ecef_y,ecef_z,phase_tracking\n"
        << "S01,datum,-2448355.8764,-3843148.9068,4447958.2807,E:L1C L5Q\n"
        << "S02,network,-2421219.0522,-3856503.0089,4451801.4771,\n"
        << "USER00XXX,network,-2435312.5051,-3845044.5154,4453867.6895,\n";
    std::ofstream(dir / "network_zwd.csv")
        << "week,tow,station,zwd_m,std_m,elev_ok\n"
        << "2420,97200.000,S01,0.117691,0.0020,1\n"
        << "2420,97200.000,S02,0.102675,0.0021,1\n"
        << "2420,97200.000,USER00XXX,0.110000,0.0020,1\n"
        << "2420,97230.000,S01,0.117000,0.0020,1\n"
        << "2420,97230.000,S02,,0.0021,1\n";   // an empty field is skipped
    std::ofstream(dir / "gnss_config.log")
        << "[----] [gnss_config] [info] Troposphere a priori: source=gpt3, mapping=nmf, gpt3_grid_path=<default>\n"
        << "[----] [gnss_config] [info] Toggles: tropo_grad=" << tropo_grad << ", relin_geom=off, smoother=off\n";
    return dir;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// The reader
// ---------------------------------------------------------------------------------------------------------------

TEST(NetworkZwdPrior, ReadsTheTraceLeavesOutTheUserAndMatchesEpochsToATenthOfASecond) {
    const fs::path dir = writeRun("read");
    std::string error;
    const NetworkZwdFile file = NetworkZwdFile::read(dir.string(), "USER00XXX", error);
    ASSERT_TRUE(error.empty()) << error;
    ASSERT_EQ(file.stations().size(), 2u);
    EXPECT_EQ(file.stations()[0].name, "S01");
    EXPECT_EQ(file.stations()[1].name, "S02");
    EXPECT_EQ(file.epochCount(), 2u);
    EXPECT_EQ(file.rowCount(), 3u);   // the user's row and the empty field are not read
    const auto* first = file.epoch(kT0 + 0.04);
    ASSERT_NE(first, nullptr);
    EXPECT_EQ(first->size(), 2u);
    EXPECT_EQ(file.epoch(kT0 + 0.2), nullptr);
    const auto* second = file.epoch(kT0 + 30.0);
    ASSERT_NE(second, nullptr);
    ASSERT_EQ(second->size(), 1u);
    EXPECT_DOUBLE_EQ((*second)[0].zwd_m, 0.117);
    const auto window = file.epochsBefore(kT0 + 60.0, 10);
    ASSERT_EQ(window.size(), 2u);
    EXPECT_EQ(window[0], second);   // newest first
    EXPECT_EQ(window[1], first);
    EXPECT_TRUE(file.epochsBefore(kT0, 10).empty());

    const NetworkZwdFile all = NetworkZwdFile::read(dir.string(), "", error);
    ASSERT_TRUE(error.empty()) << error;
    EXPECT_EQ(all.stations().size(), 3u);
    EXPECT_EQ(all.rowCount(), 4u);
}

TEST(NetworkZwdPrior, RefusesAMissingTraceOrColumn) {
    const fs::path dir = writeRun("refuse");
    std::string error;
    NetworkZwdFile::read((dir / "nowhere").string(), "", error);
    EXPECT_NE(error.find("network_stations.csv"), std::string::npos) << error;
    std::ofstream(dir / "network_zwd.csv") << "week,tow,station,zwd_m\n2420,97200.0,S01,0.1\n";
    NetworkZwdFile::read(dir.string(), "", error);
    EXPECT_NE(error.find("std_m"), std::string::npos) << error;
}

// ---------------------------------------------------------------------------------------------------------------
// The interpolation (expected numbers: a Python copy of the frozen reader's secondary form)
// ---------------------------------------------------------------------------------------------------------------

TEST(NetworkZwdPrior, TheInterpolationEqualsTheReadersSecondaryForm) {
    const NetworkZwdFile file = twelveEpochs();
    const auto* values = file.epoch(kT0);
    ASSERT_NE(values, nullptr);
    double d = 0.0;
    ASSERT_TRUE(zwdHeightSlope(file, *values, kNone, d));
    EXPECT_NEAR(d, -0.338544686294, 1e-8);
    const NetworkZwdStation user = file.project(kUser);
    EXPECT_NEAR(user.e_km, 8.990344437, 1e-6);
    EXPECT_NEAR(user.n_km, -2.591718721, 1e-6);
    EXPECT_NEAR(user.h_km, 0.4, 1e-6);
    const auto near = zwdNearestThree(file, *values, user, kNone);
    ASSERT_EQ(near.size(), 3u);
    EXPECT_EQ(file.stations()[(*values)[near[0]].station].name, "S01");
    EXPECT_EQ(file.stations()[(*values)[near[1]].station].name, "S02");
    EXPECT_EQ(file.stations()[(*values)[near[2]].station].name, "S10");
    EXPECT_NEAR(zwdInterpolate(file, *values, near, user, d), 0.105662993364, 1e-9);

    const std::map<std::string, double> own = { { "S01", 0.003995781458 }, { "S02", -0.000672292195 },
                                                { "S10", -0.002278296084 } };
    for (const auto& [name, expected] : own) {
        double r = 0.0;
        ASSERT_TRUE(zwdOwnResidual(file, *values, indexOf(file, *values, name), r)) << name;
        EXPECT_NEAR(r, expected, 1e-9) << name;
    }
}

TEST(NetworkZwdPrior, TheSlopeNeedsEightStations) {
    auto rows = cleanEpoch();
    rows.resize(7);
    const NetworkZwdFile file = NetworkZwdFile::fromRows(tenStations(), { { kT0, rows } });
    double d = 0.0;
    EXPECT_FALSE(zwdHeightSlope(file, *file.epoch(kT0), kNone, d));
    rows = cleanEpoch();
    rows.resize(8);
    const NetworkZwdFile eight = NetworkZwdFile::fromRows(tenStations(), { { kT0, rows } });
    EXPECT_TRUE(zwdHeightSlope(eight, *eight.epoch(kT0), kNone, d));
    EXPECT_FALSE(zwdHeightSlope(eight, *eight.epoch(kT0), 0, d));   // seven without the station tested
}

// ---------------------------------------------------------------------------------------------------------------
// The seed and its events
// ---------------------------------------------------------------------------------------------------------------

TEST(NetworkZwdPrior, SeedsOncePerBirthAndAgainAfterARebirth) {
    NetworkZwdPrior prior;
    prior.setup(twelveEpochs(), kUser, defaults());
    const double birth = 0.5;

    const ZwdSeedDecision none = prior.decide(kT0 + 15.0, birth, birth);   // no network row at this epoch
    EXPECT_FALSE(none.apply);
    EXPECT_EQ(prior.counters().no_epoch, 1);

    const ZwdSeedDecision first = prior.decide(kT0, birth, birth);
    ASSERT_TRUE(first.apply);
    EXPECT_FALSE(first.reseed);
    EXPECT_NEAR(first.value_m, 0.105662993364, 1e-9);
    EXPECT_DOUBLE_EQ(first.sigma_m, 0.009);
    EXPECT_EQ(first.neighbours[0], "S01");
    EXPECT_EQ(first.neighbours[1], "S02");
    EXPECT_EQ(first.neighbours[2], "S10");
    EXPECT_DOUBLE_EQ(first.neighbour_sigma_m[0], 0.0020);   // the neighbours' network sigmas (card RGW)
    EXPECT_DOUBLE_EQ(first.neighbour_sigma_m[1], 0.0021);
    EXPECT_DOUBLE_EQ(first.neighbour_sigma_m[2], 0.0029);
    EXPECT_EQ(prior.counters().first_use, 1);

    EXPECT_FALSE(prior.decide(kT0, 0.009, birth).apply);    // seeded: nothing
    EXPECT_FALSE(prior.decide(kT0, 0.249, birth).apply);    // still below half the birth sd
    EXPECT_EQ(prior.counters().rebirths, 0);

    const ZwdSeedDecision again = prior.decide(kT0, 0.25, birth);   // re-birth: half the birth sd
    ASSERT_TRUE(again.apply);
    EXPECT_TRUE(again.reseed);
    EXPECT_EQ(prior.counters().rebirths, 1);
    EXPECT_EQ(prior.counters().reseed, 1);
    EXPECT_EQ(prior.counters().first_use, 1);
    EXPECT_NE(prior.runEndLine().find("first_use 1, reseed 1, rebirths 1, outside 0, no_epoch 1"),
              std::string::npos)
        << prior.runEndLine();
    EXPECT_NE(prior.runStartLine().find("nearest to the user S01"), std::string::npos) << prior.runStartLine();
}

TEST(NetworkZwdPrior, ANeighbourFailingNowIsDroppedAndTheOtherTwoSeed) {
    NetworkZwdPrior prior;
    prior.setup(twelveEpochs({ { 0, epochWith("S02", 0.0225) } }), kUser, defaults());
    const ZwdSeedDecision d = prior.decide(kT0, 0.5, 0.5);
    ASSERT_TRUE(d.apply);
    EXPECT_NEAR(d.value_m, 0.104623078979, 1e-9);   // S01 and S10 at that epoch's slope
    EXPECT_EQ(d.neighbours[0], "S01");
    EXPECT_EQ(d.neighbours[1], "");
    EXPECT_EQ(d.neighbours[2], "S10");
    EXPECT_EQ(prior.counters().neighbour_drop, 1);
    EXPECT_EQ(prior.counters().neighbour_not_returned, 0);
    EXPECT_EQ(prior.counters().dropped_by_station.at("S02"), 1);
}

TEST(NetworkZwdPrior, ANeighbourFailingInTheWindowHasNotReturned) {
    NetworkZwdPrior prior;
    prior.setup(twelveEpochs({ { -10, epochWith("S02", 0.0225) } }), kUser, defaults());
    const ZwdSeedDecision d = prior.decide(kT0, 0.5, 0.5);
    ASSERT_TRUE(d.apply);
    EXPECT_NEAR(d.value_m, 0.105448263646, 1e-9);   // S01 and S10 at the clean epoch
    EXPECT_EQ(d.neighbours[1], "");
    EXPECT_EQ(prior.counters().neighbour_drop, 0);
    EXPECT_EQ(prior.counters().neighbour_not_returned, 1);

    NetworkZwdPrior older;   // eleven epochs back: outside the ten-epoch window
    older.setup(twelveEpochs({ { -11, epochWith("S02", 0.0225) } }), kUser, defaults());
    EXPECT_NEAR(older.decide(kT0, 0.5, 0.5).value_m, 0.105662993364, 1e-9);
    EXPECT_EQ(older.counters().neighbour_not_returned, 0);
}

TEST(NetworkZwdPrior, FewerThanTwoNeighboursMeansNoSeedAtThatEpoch) {
    NetworkZwdPrior prior;
    // +5 cm at S02: S02 and S01 (its nearest) fail their own test, S10 alone is left.
    prior.setup(twelveEpochs({ { 0, epochWith("S02", 0.05) } }), kUser, defaults());
    const ZwdSeedDecision d = prior.decide(kT0, 0.5, 0.5);
    EXPECT_FALSE(d.apply);
    EXPECT_EQ(d.neighbours[0], "");
    EXPECT_EQ(prior.counters().too_few_neighbours, 1);
    EXPECT_EQ(prior.counters().neighbour_drop, 2);
    EXPECT_EQ(prior.counters().first_use, 0);
    EXPECT_TRUE(prior.decide(kT0 - 30.0, 0.5, 0.5).apply);   // the clean epoch before still seeds
}

TEST(NetworkZwdPrior, AUserBeyondTheBoundGetsNoSeedForTheRun) {
    NetworkZwdPrior prior;
    prior.setup(twelveEpochs(), kFar, defaults());
    EXPECT_TRUE(prior.counters().outside);
    EXPECT_FALSE(prior.decide(kT0, 0.5, 0.5).apply);
    EXPECT_FALSE(prior.decide(kT0 - 30.0, 0.5, 0.5).apply);
    EXPECT_EQ(prior.counters().first_use, 0);
    EXPECT_EQ(prior.counters().no_epoch, 0);
    EXPECT_NE(prior.runStartLine().find("OUTSIDE"), std::string::npos) << prior.runStartLine();
    EXPECT_NE(prior.runEndLine().find("outside 1"), std::string::npos) << prior.runEndLine();

    ZwdPriorSettings wide = defaults();
    wide.max_km = 400.0;
    NetworkZwdPrior reach;
    reach.setup(twelveEpochs(), kFar, wide);
    EXPECT_FALSE(reach.counters().outside);
}

// ---------------------------------------------------------------------------------------------------------------
// The troposphere posture
// ---------------------------------------------------------------------------------------------------------------

TEST(NetworkZwdPrior, ThePostureIsReadAndADifferenceNamesBoth) {
    std::string error;
    const ZwdTroposphere net = readZwdTroposphere(writeRun("posture").string(), error);
    ASSERT_TRUE(error.empty()) << error;
    EXPECT_EQ(net.apriori, "gpt3");
    EXPECT_EQ(net.mapping, "nmf");
    EXPECT_EQ(net.gradients, "off");
    EXPECT_TRUE(zwdPostureRefusal(net, { "gpt3", "nmf", "off" }, "L").empty());
    const std::string why = zwdPostureRefusal(net, { "gpt3", "vmf3", "on" }, "L");
    EXPECT_NE(why.find("mapping nmf"), std::string::npos) << why;
    EXPECT_NE(why.find("mapping vmf3"), std::string::npos) << why;
    EXPECT_NE(why.find("gradients on"), std::string::npos) << why;
    EXPECT_NE(why.find("L/gnss_config.log"), std::string::npos) << why;

    const fs::path dir = writeRun("posture_missing");
    std::ofstream(dir / "gnss_config.log") << "Troposphere a priori: source=gpt3, mapping=nmf\n";
    readZwdTroposphere(dir.string(), error);
    EXPECT_NE(error.find("tropo_grad"), std::string::npos) << error;
}

// ---------------------------------------------------------------------------------------------------------------
// The loader
// ---------------------------------------------------------------------------------------------------------------

namespace {

/// Load a network configuration whose closed loop carries @p keys (a JSON fragment, may be empty); false on a refusal.
bool loadsZwdPrior(const std::string& keys, UserZwdPriorConfig& got) {
    LogManager log;
    GnssConfig config;
    const fs::path p = gnss_test::tempDir() / "zwd_prior_loader.json";
    {
        std::ofstream f(p);
        f << R"({"processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS"],
                                 "signal_priorities": {"GPS": "WC"}},
                 "network": {"clock_datum_station": "AAAA",
                             "stations": [{"name": "AAAA", "position_ecef": [-2493304.99, -4655214.79, 3565497.67]},
                                          {"name": "BBBB", "position_ecef": [-2281621.75, -1453585.08, 5756964.89]}],
                             "closed_loop": {)"
          << keys << "}}}";
    }
    bool ok = false;
    try {
        ok = config.loadFromJson(p, log);
    } catch (const std::exception&) {
        ok = false;
    }
    std::error_code ec;
    fs::remove(p, ec);
    if (ok && config.getNetworkConfig().closed_loop.zwd_prior) got = *config.getNetworkConfig().closed_loop.zwd_prior;
    return ok;
}

}  // namespace

TEST(NetworkZwdPriorConfig, DefaultsAreOffAndSeedLoadsWithItsLogs) {
    UserZwdPriorConfig got;
    got.mode = "unset";
    ASSERT_TRUE(loadsZwdPrior("", got));
    EXPECT_EQ(got.mode, "off");
    EXPECT_FALSE(got.seed());
    EXPECT_TRUE(got.logs.empty());
    EXPECT_DOUBLE_EQ(got.sigma_m, 0.009);
    EXPECT_DOUBLE_EQ(got.max_km, 75.0);
    EXPECT_DOUBLE_EQ(got.neighbour_m, 0.020);

    ASSERT_TRUE(loadsZwdPrior(R"("zwd_prior": "seed", "zwd_prior_logs": "D:/net/logs", "zwd_prior_sigma_m": 0.012,
                                 "zwd_prior_max_km": 60, "zwd_prior_neighbour_m": 0.015)",
                              got));
    EXPECT_TRUE(got.seed());
    EXPECT_EQ(got.logs, "D:/net/logs");
    EXPECT_DOUBLE_EQ(got.sigma_m, 0.012);
    EXPECT_DOUBLE_EQ(got.max_km, 60.0);
    EXPECT_DOUBLE_EQ(got.neighbour_m, 0.015);
}

TEST(NetworkZwdPriorConfig, RefusesAnUnknownModeSeedWithoutLogsAndABoundNotPositive) {
    UserZwdPriorConfig got;
    EXPECT_FALSE(loadsZwdPrior(R"("zwd_prior": "state")", got));
    EXPECT_FALSE(loadsZwdPrior(R"("zwd_prior": "seed")", got));
    EXPECT_FALSE(loadsZwdPrior(R"("zwd_prior": "seed", "zwd_prior_logs": "L", "zwd_prior_sigma_m": 0)", got));
    EXPECT_FALSE(loadsZwdPrior(R"("zwd_prior": "seed", "zwd_prior_logs": "L", "zwd_prior_max_km": -1)", got));
    EXPECT_FALSE(loadsZwdPrior(R"("zwd_prior": "seed", "zwd_prior_logs": "L", "zwd_prior_neighbour_m": 0)", got));
    EXPECT_TRUE(loadsZwdPrior(R"("zwd_prior": "off", "zwd_prior_sigma_m": 0)", got));   // checked only when armed
}

// ---------------------------------------------------------------------------------------------------------------
// The distance and height sigma rule (expected numbers: a Python copy of row S1h's form, make_S1h.py)
// ---------------------------------------------------------------------------------------------------------------

namespace {

/// The rule with Oregon's s(D) and slope spread (the S1h arms' numbers) and the given edges.
ZwdSigmaRule oregonRule(std::vector<double> edges = { 50.0, 75.0 }) {
    ZwdSigmaRule r;
    r.distance_height = true;
    r.bins_km = std::move(edges);
    r.bins_m = { 0.007, 0.009, 0.0125 };
    r.slope_sd_per_km = 0.157;
    return r;
}

ZwdPriorSettings ruleSettings(std::vector<double> edges = { 50.0, 75.0 }) {
    ZwdPriorSettings s;
    s.rule = oregonRule(std::move(edges));
    return s;
}

}  // namespace

TEST(NetworkZwdSigmaRule, TheTermsEqualTheS1hForm) {
    const NetworkZwdFile file = twelveEpochs();
    const auto* values = file.epoch(kT0);
    ASSERT_NE(values, nullptr);
    double d = 0.0;
    ASSERT_TRUE(zwdHeightSlope(file, *values, kNone, d));
    const NetworkZwdStation user = file.project(kUser);
    const auto near = zwdNearestThree(file, *values, user, kNone);

    const ZwdSeedSigma t = zwdSeedSigma(file, *values, near, user, d, oregonRule());
    EXPECT_NEAR(t.d_km, 16.681267609342, 1e-8);
    EXPECT_NEAR(t.lever_m_km, 0.003082711187, 1e-10);
    EXPECT_EQ(t.bin, 0u);
    EXPECT_DOUBLE_EQ(t.s_d_m, 0.007);
    EXPECT_NEAR(t.s_h_m, 0.000483985656, 1e-11);
    EXPECT_NEAR(t.sigma_m, 0.007016711631, 1e-11);

    const ZwdSeedSigma mid = zwdSeedSigma(file, *values, near, user, d, oregonRule({ 10.0, 20.0 }));
    EXPECT_EQ(mid.bin, 1u);
    EXPECT_DOUBLE_EQ(mid.s_d_m, 0.009);

    const ZwdSeedSigma beyond = zwdSeedSigma(file, *values, near, user, d, oregonRule({ 5.0, 10.0 }));
    EXPECT_EQ(beyond.bin, 2u);
    EXPECT_NEAR(beyond.sigma_m, 0.012509366176, 1e-11);

    // Two neighbours (S02 dropped by the test): the weights renormalize over the two.
    std::vector<std::size_t> two = { near[0], near[2] };
    const ZwdSeedSigma t2 = zwdSeedSigma(file, *values, two, user, d, oregonRule());
    EXPECT_NEAR(t2.d_km, 16.053937428427, 1e-8);
    EXPECT_NEAR(t2.lever_m_km, 0.008457103288, 1e-10);
    EXPECT_NEAR(t2.sigma_m, 0.007124813013, 1e-11);
}

TEST(NetworkZwdSigmaRule, TheBinIsTheNumberOfEdgesAtOrBelowD) {
    const NetworkZwdFile file = twelveEpochs();
    const auto* values = file.epoch(kT0);
    double d = 0.0;
    ASSERT_TRUE(zwdHeightSlope(file, *values, kNone, d));
    const NetworkZwdStation user = file.project(kUser);
    const auto near = zwdNearestThree(file, *values, user, kNone);
    const double dk = zwdSeedSigma(file, *values, near, user, d, oregonRule()).d_km;
    EXPECT_EQ(zwdSeedSigma(file, *values, near, user, d, oregonRule({ dk, dk + 10.0 })).bin, 1u);   // D on an edge
    EXPECT_EQ(zwdSeedSigma(file, *values, near, user, d, oregonRule({ dk + 1e-9, dk + 10.0 })).bin, 0u);
}

TEST(NetworkZwdSigmaRule, TheSeedAppliesTheRulesSigmaAndTheRunLinesNameIt) {
    NetworkZwdPrior prior;
    prior.setup(twelveEpochs(), kUser, ruleSettings());
    const double birth = 0.5;
    const ZwdSeedDecision first = prior.decide(kT0, birth, birth);
    ASSERT_TRUE(first.apply);
    EXPECT_TRUE(first.rule_applied);
    EXPECT_NEAR(first.value_m, 0.105662993364, 1e-9);   // the value is the rule's business no more than before
    EXPECT_NEAR(first.sigma_m, 0.007016711631, 1e-11);
    EXPECT_DOUBLE_EQ(first.sigma_m, first.terms.sigma_m);
    ASSERT_TRUE(prior.decide(kT0, 0.25, birth).apply);   // a re-seed, the same epoch and sigma
    ASSERT_EQ(prior.counters().seeds_by_bin.size(), 3u);
    EXPECT_EQ(prior.counters().seeds_by_bin[0], 2);
    EXPECT_EQ(prior.counters().sigmas_applied_m.size(), 2u);

    const std::string start = prior.runStartLine();
    EXPECT_NE(start.find("sigma rule distance_height (bins [50.0, 75.0] km, s(D) [0.0070, 0.0090, 0.0125] m, "
                         "slope sd 0.1570 per km)"),
              std::string::npos)
        << start;
    const std::string end = prior.runEndLine();
    EXPECT_NE(end.find("first_use 1, reseed 1, rebirths 1"), std::string::npos) << end;
    EXPECT_NE(end.find("seeds by bin of D: <50.0 km 2, 50.0-75.0 km 0, >=75.0 km (beyond the last edge: "
                       "extrapolation) 0; sigma applied min 0.00702 median 0.00702 max 0.00702 m"),
              std::string::npos)
        << end;
}

TEST(NetworkZwdSigmaRule, AUserBeyondTheLastEdgeIsCountedAsExtrapolation) {
    NetworkZwdPrior prior;
    prior.setup(twelveEpochs({ { 0, epochWith("S02", 0.0225) } }), kUser, ruleSettings({ 5.0, 10.0 }));
    const ZwdSeedDecision d = prior.decide(kT0, 0.5, 0.5);   // S02 dropped: S01 and S10
    // The height slope is fitted on all ten stations of the epoch, S02's changed value in (as for the value);
    // D, the bin and the lever are taken over the kept S01 and S10 only.
    ASSERT_TRUE(d.apply);
    EXPECT_EQ(d.terms.bin, 2u);
    EXPECT_NEAR(d.sigma_m, 0.012555015107, 1e-11);
    EXPECT_NE(prior.runEndLine().find(">=10.0 km (beyond the last edge: extrapolation) 1; sigma applied min 0.01256 "
                                      "median 0.01256 max 0.01256 m"),
              std::string::npos)
        << prior.runEndLine();
}

TEST(NetworkZwdSigmaRule, UnderRuleFixedNothingChanges) {
    NetworkZwdPrior prior;
    prior.setup(twelveEpochs(), kUser, defaults());
    const ZwdSeedDecision d = prior.decide(kT0, 0.5, 0.5);
    ASSERT_TRUE(d.apply);
    EXPECT_FALSE(d.rule_applied);
    EXPECT_DOUBLE_EQ(d.sigma_m, 0.009);
    EXPECT_TRUE(prior.counters().seeds_by_bin.empty());
    EXPECT_TRUE(prior.counters().sigmas_applied_m.empty());
    EXPECT_EQ(prior.runEndLine().find("sigma rule"), std::string::npos) << prior.runEndLine();
    EXPECT_EQ(prior.runStartLine().find("sigma rule"), std::string::npos) << prior.runStartLine();
    EXPECT_NE(prior.runStartLine().find("sigma 0.0090 m"), std::string::npos) << prior.runStartLine();
}

TEST(NetworkZwdSigmaRuleConfig, FixedByDefaultAndReadsNoneOfTheRuleKeys) {
    UserZwdPriorConfig got;
    ASSERT_TRUE(loadsZwdPrior(R"("zwd_prior": "seed", "zwd_prior_logs": "L")", got));
    EXPECT_EQ(got.sigma_rule, "fixed");
    EXPECT_FALSE(got.distanceHeightRule());
    EXPECT_TRUE(got.sigma_bins_km.empty());
    EXPECT_TRUE(got.sigma_bins_m.empty());
    EXPECT_FALSE(got.slope_sd_per_km.has_value());
    // "fixed" reads none of them, even ill-formed ones.
    ASSERT_TRUE(loadsZwdPrior(R"("zwd_prior": "seed", "zwd_prior_logs": "L", "zwd_prior_sigma_bins_km": [75, 50],
                                 "zwd_prior_sigma_bins_m": 0)",
                              got));
    EXPECT_TRUE(got.sigma_bins_km.empty());
}

TEST(NetworkZwdSigmaRuleConfig, DistanceHeightLoadsWithAllThreeKeys) {
    UserZwdPriorConfig got;
    ASSERT_TRUE(loadsZwdPrior(R"("zwd_prior": "seed", "zwd_prior_logs": "L", "zwd_prior_sigma_rule": "distance_height",
                                 "zwd_prior_sigma_bins_km": [50, 75], "zwd_prior_sigma_bins_m": [0.007, 0.009, 0.0125],
                                 "zwd_prior_slope_sd_per_km": 0.157)",
                              got));
    EXPECT_TRUE(got.distanceHeightRule());
    EXPECT_EQ(got.sigma_bins_km, (std::vector<double>{ 50.0, 75.0 }));
    EXPECT_EQ(got.sigma_bins_m, (std::vector<double>{ 0.007, 0.009, 0.0125 }));
    ASSERT_TRUE(got.slope_sd_per_km.has_value());
    EXPECT_DOUBLE_EQ(*got.slope_sd_per_km, 0.157);
}

TEST(NetworkZwdSigmaRuleConfig, DistanceHeightIsRefusedWhenAKeyIsMissingOrTheListsDoNotFit) {
    UserZwdPriorConfig got;
    const std::string head = R"("zwd_prior": "seed", "zwd_prior_logs": "L", "zwd_prior_sigma_rule": "distance_height", )";
    const std::string km = R"("zwd_prior_sigma_bins_km": [50, 75], )";
    const std::string m = R"("zwd_prior_sigma_bins_m": [0.007, 0.009, 0.0125], )";
    const std::string sd = R"("zwd_prior_slope_sd_per_km": 0.157)";
    ASSERT_TRUE(loadsZwdPrior(head + km + m + sd, got));
    EXPECT_FALSE(loadsZwdPrior(head + m + sd, got));                 // no edges
    EXPECT_FALSE(loadsZwdPrior(head + km + sd, got));                // no sigmas
    EXPECT_FALSE(loadsZwdPrior(head + km + R"("zwd_prior_sigma_bins_m": [0.007, 0.009, 0.0125])", got));   // no spread
    EXPECT_FALSE(loadsZwdPrior(head + R"("zwd_prior_sigma_bins_km": [50], )" + m + sd, got));          // lengths
    EXPECT_FALSE(loadsZwdPrior(head + R"("zwd_prior_sigma_bins_km": [50, 75, 100], )" + m + sd, got));  // lengths
    EXPECT_FALSE(loadsZwdPrior(head + R"("zwd_prior_sigma_bins_km": [75, 50], )" + m + sd, got));      // ascending
    EXPECT_FALSE(loadsZwdPrior(head + R"("zwd_prior_sigma_bins_km": [50, 50], )" + m + sd, got));      // strictly
    EXPECT_FALSE(loadsZwdPrior(head + R"("zwd_prior_sigma_bins_km": [0, 75], )" + m + sd, got));       // positive
    EXPECT_FALSE(loadsZwdPrior(head + R"("zwd_prior_sigma_bins_km": [], )" + m + sd, got));            // empty
    EXPECT_FALSE(loadsZwdPrior(head + km + R"("zwd_prior_sigma_bins_m": [0.007, 0, 0.0125], )" + sd, got));
    EXPECT_FALSE(loadsZwdPrior(head + km + R"("zwd_prior_sigma_bins_m": [0.007, "a", 0.0125], )" + sd, got));
    EXPECT_FALSE(loadsZwdPrior(head + km + m + R"("zwd_prior_slope_sd_per_km": 0)", got));
    EXPECT_FALSE(loadsZwdPrior(head + km + m + R"("zwd_prior_slope_sd_per_km": "0.157")", got));
    EXPECT_FALSE(loadsZwdPrior(R"("zwd_prior": "seed", "zwd_prior_logs": "L", "zwd_prior_sigma_rule": "distance")",
                               got));   // an unknown rule
}
