/**
 * @file test_network_zwd_birth_prior.cpp
 * @brief The wet delay's birth row (network.zwd_birth_prior_sigma_m) and the climatology alarm
 *        (network.zwd_climatology_alarm_m), network/carry/ZwdBirthPrior.hpp.
 *
 * Cases:
 *  1. Askne and Nordius: the formula's value against an independent evaluation.
 *  2. The shipped GPT3 grid (skipped when absent): the climatology at two Oregon stations of day 316,
 *     against an independent Python version of gpt3_5_fast.m (gates/live_apriori_2026-12-17/gpt3_zwd_clim.py).
 *  3. The sigma at one station, the alarm's median and largest departure, the day of the year.
 *  4. The loader: the defaults, the keys read, a negative sigma refused.
 *  5. The station step: one row where no carried value folded; none beside a diagonal or an
 *     in-block fold; the fallback mean without a climatology; nothing with the key off.
 *  6. The observer: the median, the largest departure, the time beyond the bound and the first epoch.
 */

#include <gtest/gtest.h>

#include "../support/CarriedFamilyStates.hpp"   // stashCarriedFamilies
#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"

#include "atmosphere/GlobalIonosphereMap.hpp"
#include "atmosphere/Gpt3.hpp"
#include "common/ParamRef.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/assembly/StationBuild.hpp"
#include "network/carry/ZwdBirthPrior.hpp"
#include "network/carry/ZwdCarry.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationParams.hpp"

#include <Eigen/Dense>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

constexpr double kXlin = 0.020;    // the wet delay's linearization point (m)
constexpr double kClim = 0.075;    // a station's climatology (m)
constexpr double kTow0 = 345600.0; // 2026 day 316 00:00 (GPS week 2444)
constexpr int    kWeek = 2444;

/// A minimal network configuration of three stations; @p extra is spliced into the network block.
std::string networkConfig(const std::string& extra) {
    return std::string("{\n")
        + "  \"processing\": {\n"
          "    \"mode\": \"ppp-rtk-network\",\n"
          "    \"active_systems\": [ \"GPS\" ],\n"
          "    \"signal_priorities\": { \"GPS\": \"WC\" }\n"
          "  },\n"
          "  \"network\": {\n"
          "    \"clock_datum_station\": \"AAAA\",\n"
        + extra +
          "    \"stations\": [\n"
          "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
          "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] },\n"
          "      { \"name\": \"CCCC\", \"position_ecef\": [ 4027893.70, 307045.80, 4919475.10 ] }\n"
          "    ]\n"
          "  }\n"
          "}\n";
}

bool loadInto(const std::string& tag, const std::string& body, GnssConfig& cfg) {
    LogManager log;
    const fs::path p = gnss_test::tempDir() / ("zwd_birth_cfg_" + tag + ".json");
    {
        std::ofstream f(p);
        f << body;
    }
    const bool ok = cfg.loadFromJson(p, log);
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// One run of three stations over a loaded configuration; station AAAA has a wet-delay column
/// (slot 0, local column 0).
struct BirthRun {
    GnssConfig                           cfg;
    fs::path                             dir;
    std::unique_ptr<NetworkTestRun>      fx;
    std::unique_ptr<GlobalIonosphereMap> gim;
    double                               now_s{0.0};

    BirthRun(const std::string& tag, const std::string& network_extra) {
        EXPECT_TRUE(loadInto(tag, networkConfig(network_extra), cfg));
        dir = gnss_test::tempDir() / ("zwd_birth_" + tag);
        fs::create_directories(dir);
        fx = std::make_unique<NetworkTestRun>(cfg, nullptr, dir);
        std::vector<std::string> names;
        for (const char* name : {"AAAA", "BBBB", "CCCC"}) {
            fx->setup().stations.emplace_back();
            fx->setup().stations.back().name = name;
            names.emplace_back(name);
        }
        fx->ctx().entities.names.assign(names);
        StationParams set;
        LocalSlot z;
        z.ref   = zwdRef();
        z.x_lin = kXlin;
        EXPECT_TRUE(addParam(set, z));
        fx->setup().stations[0].params = set;
        epoch(kTow0);
    }
    ~BirthRun() {
        fx->traces().events_trace.close();
        fx.reset();
        std::error_code ec;
        fs::remove_all(dir, ec);
    }

    void epoch(double tow) {
        NetworkEpoch& e = fx->newEpoch(GnssTime{kWeek, tow});
        now_s = TimeUtils::continuousGpsSeconds(e.se.time);
        e.clock = EpochClock{30.0, now_s, true};
    }

    /// Station AAAA's birth step on a slot whose carried-value flags are as given.
    StationAssembly build(bool injected, bool in_block) {
        StationAssembly slot;
        slot.h2local[0] = 0;   // the wet delay's slot -> local column 0
        slot.A_s = Eigen::MatrixXd::Zero(0, fx->est().numShared());
        slot.A_r = Eigen::MatrixXd::Zero(0, 1);
        slot.w.resize(0);
        slot.y.resize(0);
        slot.pl_zwd_injected = injected;
        slot.pl_zwd_in_block = in_block;
        NetworkEpoch& e = fx->ep();
        StationBuild b{fx->ctx(), fx->config(), fx->est(), fx->setup(), e.se, e.clock,
                       e.pass_a, e.events, gim, 0, fx->setup().stations[0], slot};
        networkZwdBirthRows(b);
        return slot;
    }

    /// Station @p i's wet delay stashed at this epoch with @p value.
    void stash(int i, double value) {
        gnss_test::CarriedFamilyState s;
        s.station  = i;
        s.stamp_s  = now_s;
        s.in_block = false;
        s.zwd      = gnss_test::CarriedZwd{value, 1e-4};
        gnss_test::stashCarriedFamilies(fx->ctx().entities, s);
    }
};

}  // namespace

// ---------------------------------------------------------------------------
// 1. Askne and Nordius
// ---------------------------------------------------------------------------

TEST(ZwdBirthPrior, AskneNordiusValue) {
    // An independent evaluation of asknewet.m at e = 10 hPa, Tm = 270 K, lambda = 3.
    const double k2p = 64.79 - 77.604 * 18.0152 / 28.9644;
    const double rd = 8.3143 / 28.965e-3;
    const double expected = 1e-6 * (k2p + 377600.0 / 270.0) * rd / 4.0 / 9.80665 * 10.0;
    EXPECT_NEAR(Gpt3::askneNordiusZwd(10.0, 270.0, 3.0), expected, 1e-12);
    EXPECT_NEAR(Gpt3::askneNordiusZwd(10.0, 270.0, 3.0), 0.103547683796, 1e-9);
    // Linear in the water vapour, falling with lambda.
    EXPECT_NEAR(Gpt3::askneNordiusZwd(20.0, 270.0, 3.0), 2.0 * expected, 1e-12);
    EXPECT_LT(Gpt3::askneNordiusZwd(10.0, 270.0, 4.0), expected);
}

// ---------------------------------------------------------------------------
// 2. The shipped grid
// ---------------------------------------------------------------------------

TEST(ZwdBirthPrior, ShippedGridOregonDay316) {
    const std::string data_dir = GNSS_TEST_DATA_DIR;
    const fs::path grid = data_dir.empty() ? fs::path() : fs::path(data_dir) / "static" / "gpt3" / "gpt3_5.grd";
    std::error_code ec;
    if (grid.empty() || !fs::exists(grid, ec)) GTEST_SKIP() << "GPT3 grid fixture not present";
    LogManager log;
    Gpt3 model;
    ASSERT_TRUE(model.load(grid, log));
    // The independent Python version (gpt3_zwd_clim.py) at the same inputs.
    Gpt3::WetResult w{};
    ASSERT_TRUE(model.queryWet(44.83, -122.82, 110.9, 316.0, w));
    EXPECT_NEAR(w.e_hPa, 9.1592269833, 1e-6);
    EXPECT_NEAR(w.Tm_K, 270.0884897587, 1e-6);
    EXPECT_NEAR(w.lambda, 2.7697286842, 1e-8);
    EXPECT_NEAR(w.zwd_m, 0.1006024268, 1e-8);
    ASSERT_TRUE(model.queryWet(44.83, -119.78, 566.8, 316.0, w));
    EXPECT_NEAR(w.zwd_m, 0.0806983447, 1e-8);
    // The pressure query is unchanged by the bracket shared with queryWet.
    Gpt3::Result r{};
    ASSERT_TRUE(model.query(44.83, -122.82, 110.9, 316.0, r));
    EXPECT_GT(r.pressure_mbar, 950.0);
    EXPECT_LT(r.pressure_mbar, 1050.0);
    // Unloaded and non-finite inputs refuse.
    Gpt3 empty;
    EXPECT_FALSE(empty.queryWet(44.83, -122.82, 110.9, 316.0, w));
    EXPECT_FALSE(model.queryWet(std::nan(""), -122.82, 110.9, 316.0, w));
}

// ---------------------------------------------------------------------------
// 3. Pure helpers
// ---------------------------------------------------------------------------

TEST(ZwdBirthPrior, SigmaScalesWithRootOfStations) {
    EXPECT_NEAR(zwdBirthStationSigmaM(0.05, 45), 0.05 * std::sqrt(45.0), 1e-15);
    EXPECT_NEAR(zwdBirthStationSigmaM(0.05, 1), 0.05, 1e-15);
    EXPECT_NEAR(zwdBirthStationSigmaM(0.05, 0), 0.05, 1e-15);
}

TEST(ZwdBirthPrior, AlarmReadingMedianAndLargest) {
    EXPECT_EQ(zwdAlarmReading({}).n, 0u);
    const ZwdAlarmReading odd = zwdAlarmReading({{"A", 0.10}, {"B", -0.30}, {"C", 0.02}});
    EXPECT_EQ(odd.n, 3u);
    EXPECT_NEAR(odd.median_m, 0.02, 1e-15);
    EXPECT_NEAR(odd.max_m, -0.30, 1e-15);
    EXPECT_EQ(odd.max_station, "B");
    const ZwdAlarmReading even = zwdAlarmReading({{"A", 0.60}, {"B", 0.50}, {"C", 0.70}, {"D", 0.40}});
    EXPECT_NEAR(even.median_m, 0.55, 1e-15);
    EXPECT_NEAR(even.max_m, 0.70, 1e-15);
    EXPECT_EQ(even.max_station, "C");
}

TEST(ZwdBirthPrior, DayOfYear) {
    // 2026 day 316 at 12:00 (GPS week 2444, second of week 388800); GPS less UTC is seconds.
    EXPECT_NEAR(zwdDayOfYear(2444.0 * 604800.0 + 388800.0), 316.5, 1e-3);
}

// ---------------------------------------------------------------------------
// 4. The loader
// ---------------------------------------------------------------------------

TEST(ZwdBirthPriorLoader, DefaultsAndKeys) {
    GnssConfig d;
    ASSERT_TRUE(loadInto("default", networkConfig(""), d));
    EXPECT_EQ(d.getNetworkConfig().zwd_birth_prior_sigma_m, 0.0);
    EXPECT_EQ(d.getNetworkConfig().zwd_birth_prior_mean_m, 0.10);
    EXPECT_EQ(d.getNetworkConfig().zwd_climatology_alarm_m, 0.0);
    GnssConfig s;
    ASSERT_TRUE(loadInto("set", networkConfig("    \"zwd_birth_prior_sigma_m\": 0.05,\n"
                                              "    \"zwd_birth_prior_mean_m\": 0.12,\n"
                                              "    \"zwd_climatology_alarm_m\": 0.15,\n"), s));
    EXPECT_EQ(s.getNetworkConfig().zwd_birth_prior_sigma_m, 0.05);
    EXPECT_EQ(s.getNetworkConfig().zwd_birth_prior_mean_m, 0.12);
    EXPECT_EQ(s.getNetworkConfig().zwd_climatology_alarm_m, 0.15);
    GnssConfig bad;
    EXPECT_FALSE(loadInto("bad", networkConfig("    \"zwd_birth_prior_sigma_m\": -0.05,\n"), bad));
}

// ---------------------------------------------------------------------------
// 5. The station step
// ---------------------------------------------------------------------------

TEST(ZwdBirthRows, OneRowWhereNoCarriedValueFolded) {
    BirthRun run("row", "    \"zwd_birth_prior_sigma_m\": 0.05,\n");
    run.fx->setup().stations[0].zwd_climatology_m = kClim;
    const StationAssembly R = run.build(/*injected=*/false, /*in_block=*/false);
    ASSERT_EQ(R.A_r.rows(), 1);
    EXPECT_EQ(R.A_r(0, 0), 1.0);
    EXPECT_NEAR(R.w(0), 1.0 / (0.05 * 0.05 * 3.0), 1e-9);   // sigma = 0.05 x root(3 stations)
    EXPECT_NEAR(R.y(0), kClim - kXlin, 1e-15);
    ASSERT_EQ(R.row_tags.size(), 1u);
    EXPECT_EQ(R.row_tags[0].kind, ContributionKind::ZwdBirth);
    EXPECT_EQ(R.zwd_birth_rows, 1);
    EXPECT_EQ(R.zwd_birth_fallback_rows, 0);
}

TEST(ZwdBirthRows, NoRowBesideACarriedFold) {
    BirthRun run("fold", "    \"zwd_birth_prior_sigma_m\": 0.05,\n");
    run.fx->setup().stations[0].zwd_climatology_m = kClim;
    const StationAssembly diag = run.build(/*injected=*/true, /*in_block=*/false);
    EXPECT_EQ(diag.A_r.rows(), 0);
    EXPECT_EQ(diag.zwd_birth_rows, 0);
    const StationAssembly blk = run.build(/*injected=*/false, /*in_block=*/true);
    EXPECT_EQ(blk.A_r.rows(), 0);
    EXPECT_EQ(blk.zwd_birth_rows, 0);
}

TEST(ZwdBirthRows, FallbackMeanWithoutClimatology) {
    BirthRun run("fallback", "    \"zwd_birth_prior_sigma_m\": 0.05,\n    \"zwd_birth_prior_mean_m\": 0.12,\n");
    const StationAssembly R = run.build(false, false);   // zwd_climatology_m left NaN
    ASSERT_EQ(R.A_r.rows(), 1);
    EXPECT_NEAR(R.y(0), 0.12 - kXlin, 1e-15);
    EXPECT_EQ(R.zwd_birth_fallback_rows, 1);
}

TEST(ZwdBirthRows, NothingWithTheKeyOff) {
    BirthRun run("off", "");
    run.fx->setup().stations[0].zwd_climatology_m = kClim;
    const StationAssembly R = run.build(false, false);
    EXPECT_EQ(R.A_r.rows(), 0);
    EXPECT_TRUE(R.row_tags.empty());
    EXPECT_EQ(R.zwd_birth_rows, 0);
}

// ---------------------------------------------------------------------------
// 6. The alarm
// ---------------------------------------------------------------------------

TEST(ZwdClimatologyAlarm, MedianLargestAndTimeBeyond) {
    BirthRun run("alarm", "    \"carry_zwd\": true,\n    \"zwd_climatology_alarm_m\": 0.15,\n");
    for (NetStation& st : run.fx->setup().stations) st.zwd_climatology_m = kClim;
    const ZwdCarryCounters& C = run.fx->ctx().counters;

    // Epoch 1: departures 0.01, 0.02, 0.03 (inside the bound).
    run.stash(0, kClim + 0.01);
    run.stash(1, kClim + 0.02);
    run.stash(2, kClim + 0.03);
    networkZwdClimatologyAlarm(run.fx->run(), run.fx->ep());
    EXPECT_EQ(C.n_zwd_alarm_epochs, 1);
    EXPECT_EQ(C.n_zwd_alarm_beyond, 0);
    EXPECT_NEAR(C.zwd_alarm_median_now_m, 0.02, 1e-12);
    EXPECT_NEAR(C.zwd_alarm_max_now_m, 0.03, 1e-12);
    EXPECT_FALSE(std::isfinite(C.zwd_alarm_first_beyond_s));

    // Epochs 2 and 3: the common wet delay 0.6 m off (beyond), station BBBB 0.7 m.
    const double t1 = run.now_s;
    for (double tow : {kTow0 + 30.0, kTow0 + 60.0}) {
        run.epoch(tow);
        run.stash(0, kClim + 0.60);
        run.stash(1, kClim + 0.70);
        run.stash(2, kClim + 0.55);
        networkZwdClimatologyAlarm(run.fx->run(), run.fx->ep());
    }
    EXPECT_EQ(C.n_zwd_alarm_epochs, 3);
    EXPECT_EQ(C.n_zwd_alarm_beyond, 2);
    EXPECT_NEAR(C.zwd_alarm_beyond_s, 60.0, 1e-9);
    EXPECT_NEAR(C.zwd_alarm_first_beyond_s, t1 + 30.0, 1e-9);
    EXPECT_NEAR(C.zwd_alarm_max_median_m, 0.60, 1e-12);
    EXPECT_NEAR(C.zwd_alarm_max_abs_m, 0.70, 1e-12);
    EXPECT_EQ(C.zwd_alarm_max_station, "BBBB");

    // Epoch 4: no value stashed at this epoch: nothing read.
    run.epoch(kTow0 + 90.0);
    networkZwdClimatologyAlarm(run.fx->run(), run.fx->ep());
    EXPECT_EQ(C.n_zwd_alarm_epochs, 3);
    EXPECT_FALSE(std::isfinite(C.zwd_alarm_median_now_m));
}

TEST(ZwdClimatologyAlarm, OffReadsNothing) {
    BirthRun run("alarm_off", "    \"carry_zwd\": true,\n");
    for (NetStation& st : run.fx->setup().stations) st.zwd_climatology_m = kClim;
    run.stash(0, kClim + 0.60);
    networkZwdClimatologyAlarm(run.fx->run(), run.fx->ep());
    EXPECT_EQ(run.fx->ctx().counters.n_zwd_alarm_epochs, 0);
}
