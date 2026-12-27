/**
 * @file test_station_open_route_c_scale.cpp
 * @brief Route C of the earthquake response reads its group against the sweep's own scale
 *        (network.station_open_route_c_scale; stationOpenSweepScale, network/qc/StationOpen.hpp).
 *
 * At the first sweep after a stop of the whole network the stations' stated errors are short, and every station's statistic
 * is too large.  After an hour's stop on 2026 day 155 three stations that had not moved stood at 14.9, 12.1 and 10.4
 * against the bar of 10, and 2 to 4 cm off.
 */
#include <gtest/gtest.h>

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include "config/GnssConfig.hpp"
#include "filter/InnovationIdentification.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/qc/Congruence.hpp"
#include "network/qc/StationOpen.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"

#include <nlohmann/json.hpp>

#include <Eigen/Dense>

#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

constexpr double kBar = 10.0;

/// The statistics of the screen's sweep at 03:00:00 of 2026 day 155, the return from an hour's stop.
const std::vector<double> kReturn{
    14.9, 12.1, 10.4, 9.28, 6.94, 6.59, 6.42, 6.14, 6.12, 5.58, 5.28, 4.62, 4.43, 3.55, 2.97, 2.95, 2.92, 2.89, 2.71, 2.33,
    2.09, 2.07, 1.98, 1.86, 1.84, 1.75, 1.64, 1.64, 1.47, 1.41, 1.4, 1.14, 1.14, 1.01, 0.957, 0.914, 0.854, 0.854, 0.83,
    0.802, 0.745, 0.633, 0.614, 0.558, 0.557, 0.386, 0.362, 0.33, 0.318, 0.228, 0.193, 0.0931, 0.0137};
/// The horizontal offsets of the stations at the bar there (m).
const std::vector<double> kReturnOff{0.030, 0.038, 0.025};

/// The simulated earthquake of 2.5 cm, a minute after it: 20 of 60 stations moved, six stand at the bar.
const std::vector<double> kQuake{
    107, 39.7, 19, 14.1, 12.3, 10.3, 5.2, 4.63, 4.17, 4.02, 3.93, 3.14, 2.79, 2.63, 2.29, 2.12, 2, 1.99, 1.98, 1.93, 1.83,
    1.76, 1.73, 1.71, 1.68, 1.6, 1.48, 1.46, 1.44, 1.42, 1.33, 1.3, 1.3, 1.25, 1.15, 1.14, 1.13, 1.08, 1.01, 0.973, 0.922,
    0.856, 0.837, 0.808, 0.805, 0.741, 0.618, 0.611, 0.476, 0.445, 0.422, 0.322, 0.306, 0.298, 0.251, 0.218, 0.207, 0.201,
    0.2, 0.17};
const std::vector<double> kQuakeOff{0.067, 0.036, 0.026, 0.022, 0.025, 0.016};

/// The Oregon network at the epoch of a simulated earthquake that moved 30 of its 45 stations by 5 cm to 1 m, route D off.
const std::vector<double> kOregon{
    1356, 1123, 1103, 1024, 726.4, 674.3, 596.4, 509.5, 487.6, 420.3, 414.7, 406.4, 405.8, 403.4, 400.3, 399.7, 396.4,
    385.7, 385.3, 384.7, 369.5, 353.7, 342.3, 306.9, 296.2, 285.4, 283.8, 237.4, 217.1, 187.3, 187.1, 159.6, 145.3, 117.4,
    117.1, 95.49, 85.88, 82.43, 71.13, 67.23, 49.82, 32.35, 20.97, 13.11, 12.39};

/// @p n statistics spread as chi-square with three degrees of freedom over 3 spreads them, times @p scale.
std::vector<double> asStated(int n, double scale) {
    std::vector<double> t;
    for (int i = 0; i < n; ++i) t.push_back(scale * chiSquareUpperQuantile((i + 0.5) / n, 3) / 3.0);
    return t;
}

bool load(GnssConfig& cfg, bool response, std::optional<bool> scale, bool move = true) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    nlohmann::json& n = j["network"];
    n["station_position_prior"]     = true;
    n["station_position_sigma_h_m"] = 0.001;
    n["station_position_sigma_u_m"] = 0.002;
    n["station_open_response"]      = response;
    n["station_open_move"] = response && move;
    if (scale) n["station_open_route_c_scale"] = *scale;
    const fs::path p = gnss_test::tempDir() / "gnss_station_open_route_c_scale.json";
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// A network of as many stations as @p t, two hours past their first epoch, at a regular sweep with these statistics; the
/// first ones stand @p off to the east.
struct Net {
    GnssConfig                      cfg;
    std::unique_ptr<NetworkTestRun> fx;

    Net(bool scale, const std::vector<double>& t, const std::vector<double>& off) {
        EXPECT_TRUE(load(cfg, true, scale));
        fx = std::make_unique<NetworkTestRun>(cfg);
        for (std::size_t i = 0; i < t.size(); ++i) {
            fx->setup().stations.emplace_back();
            fx->setup().stations.back().name = "STA" + std::to_string(i);
            fx->setup().stations.back().ecef = Eigen::Vector3d(4027893.70, 307045.80, 4919475.10);
        }
        NetworkEpoch& e  = fx->newEpoch(GnssTime{2421, 356400.0});
        const double now = TimeUtils::continuousGpsSeconds(e.se.time);
        e.clock          = EpochClock{30.0, now, true};
        fx->ctx().counters.n_loop_epochs = 240;
        for (std::size_t i = 0; i < t.size(); ++i) {
            net::StationPositionCarry& pc =
                net::put(fx->ctx().entities.stations, StationId{static_cast<int>(i)}, &net::StationState::pos);
            for (std::optional<LocalCarry>& a : pc.enu) a = LocalCarry{0.001, 1e-6, now - 30.0};
            pc.first_s = now - 7200.0;
            CongruenceHit h;
            h.station     = static_cast<int>(i);
            h.t           = t[i];
            h.reported    = t[i] >= 4.0;
            h.solve.delta = Eigen::Vector3d(i < off.size() ? off[i] : 0.0, 0.0, 0.0);
            e.events.census.cg_hits.push_back(h);
        }
        networkStationOpenAfterSolve(fx->run(), e);
    }
    /// The stations whose positions the sweep opened.
    std::vector<int> open() {
        std::vector<int> out;
        for (std::size_t i = 0; i < fx->setup().stations.size(); ++i) {
            const net::StationPositionCarry* pc =
                net::get(fx->ctx().entities.stations, StationId{static_cast<int>(i)}, &net::StationState::pos);
            if (pc != nullptr && pc->opening) out.push_back(static_cast<int>(i));
        }
        return out;
    }
    const StationOpenCounters& count() { return fx->ctx().carry.station_open.counters; }
};

}  // namespace

TEST(StationOpenRouteCScale, OffByDefaultAndRefusedWithoutTheResponseOrRouteD) {
    GnssConfig absent, alone, without_d;
    ASSERT_TRUE(load(absent, true, std::nullopt));
    NetworkTestRun fx(absent);
    EXPECT_FALSE(fx.ctx().knobs.open_c_scale);
    EXPECT_FALSE(load(alone, false, true)) << "it reads the response's route C";
    EXPECT_FALSE(load(without_d, true, true, false)) << "where most stations move, only route D opens them";
}

// With the errors as stated the scale is 1; with errors stated half as large as they are it is 4 (a ratio of variances).
TEST(StationOpenRouteCScale, TheScaleIsOneWhereTheErrorsAreAsStated) {
    EXPECT_NEAR(stationOpenSweepScale(asStated(53, 1.0), kBar), 1.0, 0.03);
    EXPECT_NEAR(stationOpenSweepScale(asStated(53, 4.0), kBar), 4.0, 0.12);
    EXPECT_EQ(stationOpenSweepScale(asStated(53, 0.2), kBar), 1.0) << "never under 1";
    EXPECT_EQ(stationOpenSweepScale({}, kBar), 1.0);
}

// Two sweeps of real runs, with the scale of the program the form was frozen with (its two quantiles are rounded to 1e-4).
TEST(StationOpenRouteCScale, TheScaleOfTwoSweeps) {
    EXPECT_NEAR(stationOpenSweepScale(kReturn, kBar), 2.0794, 1e-3);
    EXPECT_NEAR(stationOpenSweepScale(kQuake, kBar), 1.6483, 1e-3);
}

// Stations that moved do not raise it, two in three of them neither; five in six do.  This holds where the stations at rest
// read as at rest.  In a small network the common part of the moves goes into the satellites' clocks and they do not.
TEST(StationOpenRouteCScale, AMajorityThatMovesDoesNotHideItself) {
    std::vector<double> t = asStated(15, 1.0);
    t.insert(t.end(), 30, 200.0);
    EXPECT_NEAR(stationOpenSweepScale(t, kBar), 1.0, 0.1);
    std::vector<double> most = asStated(9, 1.0);
    most.insert(most.end(), 45, 200.0);
    EXPECT_GT(stationOpenSweepScale(most, kBar), 100.0) << "past four in five the lowest fifth holds moved stations";
}

// The known limit, and the reason the key is refused without route D: every station of the network reads as moved, the
// scale goes with them, and route C finds no group in an earthquake of a metre.
TEST(StationOpenRouteCScale, InASmallNetworkMostOfWhichMovesThereIsNoGroup) {
    EXPECT_NEAR(stationOpenSweepScale(kOregon, kBar), 434.0, 0.5);
    const std::vector<double> off(45, 0.10);
    Net without(false, kOregon, off);
    EXPECT_FALSE(without.open().empty());
    Net with(true, kOregon, off);
    EXPECT_TRUE(with.open().empty());
    EXPECT_EQ(with.count().c_scaled_out, 1);
}

// The case the key is for: three stations at the bar after a stop, their statistics no larger than the sweep's own.
TEST(StationOpenRouteCScale, TheReturnFromAStopOpensNobody) {
    Net without(false, kReturn, kReturnOff);
    EXPECT_EQ(without.open(), (std::vector<int>{0, 1, 2}));
    EXPECT_EQ(without.count().c_scaled, 0);
    Net with(true, kReturn, kReturnOff);
    EXPECT_TRUE(with.open().empty());
    EXPECT_EQ(with.count().c_scaled, 1);
    EXPECT_EQ(with.count().c_scaled_out, 1);
    EXPECT_EQ(with.count().opened_c + with.count().opened_c_since + with.count().opened_c_kept, 0);
}

// An earthquake opens the same stations as without the key: the scale says whether there is a group, not who is in it.
TEST(StationOpenRouteCScale, AnEarthquakeOpensTheSameStations) {
    Net without(false, kQuake, kQuakeOff);
    Net with(true, kQuake, kQuakeOff);
    EXPECT_EQ(without.open(), (std::vector<int>{0, 1, 2, 3, 4, 5}));
    EXPECT_EQ(with.open(), without.open());
    EXPECT_EQ(with.count().c_scaled, 1);
    EXPECT_EQ(with.count().c_scaled_out, 0);
}

// A sweep without a group at the bar is not scaled.
TEST(StationOpenRouteCScale, WithoutAGroupNothingIsScaled) {
    std::vector<double> t = kReturn;
    t[2] = 9.9;
    Net with(true, t, kReturnOff);
    EXPECT_TRUE(with.open().empty());
    EXPECT_EQ(with.count().c_scaled, 0);
}
