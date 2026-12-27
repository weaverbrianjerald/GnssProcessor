/**
 * @file test_network_gf_slip_steps.cpp
 * @brief The slip steps of a pair of carriers (gfSlipSteps, network/slip/GfArcJump.hpp) and the hybrid form of the
 *        geometry-free jump test on a station with two constellations.
 *
 * Until 2026-12-22 one table, GPS L1/L2, served every line of sight, Galileo's E1/E5a included.  Cases: each pair of
 * carriers has its own three steps, against hand formulas; carriers that form no pair give no statistic; a pair's table
 * is built once; a Galileo slip is named at its own integers on its own table and at others on the GPS one; on a
 * station of two constellations a slip of either is freed, and no other line of sight.
 */

#include <gtest/gtest.h>

#include "common/Constants.hpp"
#include "config/GnssConfig.hpp"
#include "filter/StateKeySchema.hpp"
#include "logging/LogManager.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/slip/GfArcJump.hpp"
#include "network/slip/SlipQc.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "../support/StationParamsBuilder.hpp"   // bornAmbiguity
#include "../support/TestTempDir.hpp"

using namespace GnssProcessor;

namespace {

constexpr double kC   = Constants::SPEED_OF_LIGHT;
const double     kNaN = std::numeric_limits<double>::quiet_NaN();

/// One pair of carriers the network's raw rows hold.
struct Pair {
    const char* name;
    double      f1, f2;
};
const Pair kPairs[] = {
    {"GPS L1/L2", Constants::GPS_L1_FREQ, Constants::GPS_L2_FREQ},
    {"GPS L1/L5", Constants::GPS_L1_FREQ, Constants::GPS_L5_FREQ},
    {"GPS L2/L5", Constants::GPS_L2_FREQ, Constants::GPS_L5_FREQ},
    {"Galileo E1/E5a", Constants::GAL_E1_FREQ, Constants::GAL_E5A_FREQ},
    {"Galileo E1/E5b", Constants::GAL_E1_FREQ, Constants::GAL_E5B_FREQ},
    {"Galileo E1/E6", Constants::GAL_E1_FREQ, Constants::GAL_E6_FREQ},
};

/// The steps of the slip (n1, n2): geometry-free, wide lane, ionosphere-free (m).
std::array<double, 3> stepsOf(const GfSlipSteps& t, int n1, int n2) {
    for (const auto& r : t.rows)
        if (r[3] == n1 && r[4] == n2) return {r[0], r[1], r[2]};
    return {kNaN, kNaN, kNaN};
}

}  // namespace

TEST(GfSlipSteps, EachPairOfCarriersHasItsOwnThreeSteps) {
    for (const Pair& p : kPairs) {
        const GfSlipSteps& t = gfSlipSteps(p.f1, p.f2);
        const std::size_t  side = 2 * kGfArcJumpJointMaxCycles + 1;
        EXPECT_EQ(t.rows.size(), side * side - 1) << p.name;
        const auto both = stepsOf(t, 1, 1), first = stepsOf(t, 1, 0), second = stepsOf(t, 0, 1);
        // One cycle on both carriers: the wavelengths' difference, no wide-lane step, c / (f1 + f2) of ionosphere-free phase.
        EXPECT_NEAR(both[0], kC / p.f1 - kC / p.f2, 1e-12) << p.name;
        EXPECT_NEAR(both[1], 0.0, 1e-12) << p.name;
        EXPECT_NEAR(both[2], kC / (p.f1 + p.f2), 1e-12) << p.name;
        // One cycle on one carrier: its wavelength, one wide lane, f c / (f1^2 - f2^2).
        const double d = p.f1 * p.f1 - p.f2 * p.f2;
        EXPECT_NEAR(first[0], kC / p.f1, 1e-12) << p.name;
        EXPECT_NEAR(first[1], kC / (p.f1 - p.f2), 1e-12) << p.name;
        EXPECT_NEAR(first[2], p.f1 * kC / d, 1e-12) << p.name;
        EXPECT_NEAR(second[0], -kC / p.f2, 1e-12) << p.name;
        EXPECT_NEAR(second[1], -kC / (p.f1 - p.f2), 1e-12) << p.name;
        EXPECT_NEAR(second[2], -p.f2 * kC / d, 1e-12) << p.name;
    }
}

TEST(GfSlipSteps, TheTableOfAPairIsBuiltOnceAndStaysWhereItIs) {
    const GfSlipSteps& a = gfSlipSteps(Constants::GAL_E1_FREQ, Constants::GAL_E5A_FREQ);
    for (const Pair& p : kPairs) gfSlipSteps(p.f1, p.f2);
    EXPECT_EQ(&a, &gfSlipSteps(Constants::GAL_E1_FREQ, Constants::GAL_E5A_FREQ));
    EXPECT_NE(&a, &gfSlipSteps(Constants::GPS_L1_FREQ, Constants::GPS_L2_FREQ));
}

TEST(GfSlipSteps, CarriersThatFormNoPairGiveNoStatistic) {
    const double y[3] = {0.1, 0.2, 0.1}, s[3] = {0.01, 0.15, 0.006}, nu[3] = {4.0, 4.0, 4.0};
    for (const auto& [f1, f2] : {std::pair<double, double>{0.0, 0.0}, {Constants::GPS_L1_FREQ, 0.0},
                                 {Constants::GPS_L1_FREQ, Constants::GPS_L1_FREQ}, {kNaN, Constants::GPS_L2_FREQ}}) {
        const GfSlipSteps& t = gfSlipSteps(f1, f2);
        EXPECT_TRUE(t.rows.empty());
        EXPECT_TRUE(std::isnan(gfArcJumpJointStat(t, y, s)));
        EXPECT_TRUE(std::isnan(gfArcJumpHybridPValue(t, y, s, nu)));
        EXPECT_TRUE(std::isnan(gfArcJumpExactPValue(t, y, s, nu)));
    }
}

TEST(GfSlipSteps, AGalileoSlipIsNamedAtItsOwnIntegersOnItsOwnTable) {
    const GfSlipSteps& gal = gfSlipSteps(Constants::GAL_E1_FREQ, Constants::GAL_E5A_FREQ);
    const GfSlipSteps& gps = gfSlipSteps(Constants::GPS_L1_FREQ, Constants::GPS_L2_FREQ);
    const double s[3] = {0.010, 0.15, 0.006};
    for (const auto& [n1, n2] : {std::pair<int, int>{1, 1}, {1, 0}, {0, 1}, {2, 2}, {4, 5}, {4, 3}, {7, 9}}) {
        const auto   d    = stepsOf(gal, n1, n2);
        const double y[3] = {d[0], d[1], d[2]};
        int a = 0, b = 0;
        const double own = gfArcJumpJointStat(gal, y, s, &a, &b);
        EXPECT_EQ(a, n1);
        EXPECT_EQ(b, n2);
        EXPECT_GT(own, gfArcJumpJointStat(gps, y, s)) << n1 << ", " << n2;
    }
    // (4, 5) on E1/E5a reads as (5, 6) on the GPS table.
    const auto   d    = stepsOf(gal, 4, 5);
    const double y[3] = {d[0], d[1], d[2]};
    int a = 0, b = 0;
    gfArcJumpJointStat(gps, y, s, &a, &b);
    EXPECT_EQ(a, 5);
    EXPECT_EQ(b, 6);
}

namespace {

constexpr const char* kGpsTarget = "G14";
constexpr const char* kGalTarget = "E11";

/// One station with eight GPS and eight Galileo dual-band arcs; one of each carries live ambiguities.
struct TwoSystemStation {
    LogManager                 log_manager;
    GnssConfig                 config;
    std::vector<NetStation>    stations;
    std::vector<bool>          present{true};
    std::set<std::pair<int, std::string>> carry_slipped_ambs;
    SlipQcChannel              qc;
    RelevelEpochState          relevel;
    std::map<std::tuple<int, std::string, std::string>, RelevelPend> pends;
    SyncedEpoch                se;
    NetworkRunTraces           traces{gnss_test::tempDir() / "gnss_gf_slip_steps_test_unused"};
    std::shared_ptr<spdlog::logger> log{
        std::make_shared<spdlog::logger>("test_gf_slip_steps", std::make_shared<spdlog::sinks::null_sink_mt>())};
    std::vector<std::string>   sats{"G02", "G05", "G07", "G09", "G13", "G21", "G27", kGpsTarget,
                                    "E02", "E03", "E07", "E08", "E13", "E21", "E27", kGalTarget};
    std::map<std::string, double> gf, mw;
    int                        k{0};

    explicit TwoSystemStation(int m) {
        stations.emplace_back();
        stations.front().name   = "TWOS00XXX";
        stations.front().params = startStationParams(config, Eigen::Vector3d::Zero());
        gnss_test::bornAmbiguity(stations.front().params, kGpsTarget, "L1C");
        gnss_test::bornAmbiguity(stations.front().params, kGpsTarget, "L2W");
        gnss_test::bornAmbiguity(stations.front().params, kGalTarget, "L1C");
        gnss_test::bornAmbiguity(stations.front().params, kGalTarget, "L5Q");
        qc.params.gf_jump.armed    = true;
        qc.params.gf_jump.floor_m  = 0.04;
        qc.params.gf_jump.k        = 6.0;
        qc.params.gf_jump.hybrid_m = m;
        qc.hist.resize(1);
        se.time = GnssTime{2420, 172800.0};
        for (std::size_t i = 0; i < sats.size(); ++i) {
            gf[sats[i]] = -3.0 + 0.1 * static_cast<double>(i);
            mw[sats[i]] = -20.0 + static_cast<double>(i);
        }
    }

    static bool galileo(const std::string& sat) { return sat.front() == 'E'; }
    static const GfSlipSteps& stepsFor(const std::string& sat) {
        return galileo(sat) ? gfSlipSteps(Constants::GAL_E1_FREQ, Constants::GAL_E5A_FREQ)
                            : gfSlipSteps(Constants::GPS_L1_FREQ, Constants::GPS_L2_FREQ);
    }

    /// One epoch: each arc's geometry-free phase moves by an ionospheric step of up to 2 mm plus 1 mm of noise, its wide
    /// lane by 5 cm of noise; @p slipped (empty: none) slips by (@p n1, @p n2).
    void epoch(const std::string& slipped = {}, int n1 = 0, int n2 = 0) {
        se.time.tow += 30.0;
        ++qc.epoch_idx;
        qc.epoch.reset(1);
        int j = 0;
        for (const std::string& sat : sats) {
            const bool gal = galileo(sat);
            const auto d   = sat == slipped ? stepsOf(stepsFor(sat), n1, n2) : std::array<double, 3>{0.0, 0.0, 0.0};
            gf[sat] += 0.002 * (0.6 + 0.05 * j) * std::sin(1.9 * k + 2.3 * j) + 0.001 * std::sin(2.1 * k + 0.7 * j) + d[0];
            mw[sat] += 0.05 * std::sin(0.9 * k + 1.7 * j) + d[1];
            RawSlipObs row;
            row.satellite   = sat;
            row.sig1        = "L1C";
            row.sig2        = gal ? "L5Q" : "L2W";
            row.dual        = true;
            row.gf_m        = gf[sat];
            row.mw_m        = mw[sat];
            row.f1_hz       = stepsFor(sat).f1_hz;
            row.f2_hz       = stepsFor(sat).f2_hz;
            row.lambda_wl_m = kC / (row.f1_hz - row.f2_hz);
            row.elev_deg    = 40.0;
            qc.epoch.rows[0].push_back(row);
            qc.epoch.if_td_sample[{0, sat, row.sig1 + "_" + row.sig2}] = {0.002 * std::sin(1.1 * k + j) + d[2], 0.004};
            ++j;
        }
        qc.epoch.computed = true;
        relevel.clear();
        networkSlipDrainGfArcJump(qc, stations, present, /*i_lo=*/0, /*n_sta_total=*/1, /*carry_invariant=*/false,
                                  /*carry_warm=*/true, carry_slipped_ambs, se, traces, log, &relevel, &pends,
                                  /*common_band=*/nullptr);
        ++k;
    }
    bool freed(const std::string& sat) const {
        return relevel.free_ambs.count({0, StateKeys::makeAmbiguityKey(sat, "L1C")}) != 0;
    }
};

}  // namespace

TEST(GfSlipSteps, OnAStationOfTwoSystemsASlipOfEitherIsFreed) {
    for (const std::string& sat : {std::string(kGpsTarget), std::string(kGalTarget)}) {
        TwoSystemStation st(4);
        for (int e = 0; e < 20; ++e) st.epoch();
        EXPECT_FALSE(st.freed(kGpsTarget));
        EXPECT_FALSE(st.freed(kGalTarget));
        st.epoch(sat, 1, 1);
        EXPECT_TRUE(st.freed(sat)) << sat;
        EXPECT_FALSE(st.freed(sat == kGpsTarget ? kGalTarget : kGpsTarget)) << sat;
    }
}
