/**
 * @file test_user_carry.cpp
 * @brief The user's cadence and 1 s carry (card U1S): the buffer's flag rule, the carry's solve and residual test,
 *        the geometry-free bound, the pair choice, the trace formats and the loader's refusals.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/UserCarryConfig.hpp"
#include "logging/LogManager.hpp"
#include "realtime/ObsEpochBuffer.hpp"
#include "realtime/PhaseCarry.hpp"
#include "support/TestTempDir.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <random>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

GnssTime at(double tow) { return GnssTime{ 2400, tow }; }

/// One satellite's observation with the given phase codes (value 1e7 + tow) and flags.
RinexObservation sat(const std::string& id, double tow, const std::map<std::string, int>& codes) {
    RinexObservation o;
    o.satellite = id;
    o.system = id[0] == 'E' ? System::Galileo : System::GPS;
    o.time = at(tow);
    for (const auto& [code, lli] : codes) {
        o.measurements[code] = 1.0e7 + tow;
        o.lli_flags[code] = lli;
    }
    return o;
}

int lliOf(const std::vector<RinexObservation>& e, const std::string& id, const std::string& code) {
    for (const auto& o : e)
        if (o.satellite == id) {
            const auto it = o.lli_flags.find(code);
            return it != o.lli_flags.end() ? it->second : -1;
        }
    return -1;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// ObsEpochBuffer: the 30 s decimation's flag rule
// ---------------------------------------------------------------------------------------------------------------

TEST(ObsEpochBuffer, FlagsOfSkippedSecondsReachTheNextNetworkEpoch) {
    ObsEpochBuffer b;
    for (int t = 1; t <= 30; ++t) {
        const int lli = (t == 7) ? 1 : (t == 12 ? 2 : 0);
        b.push({ sat("G05", t, { { "L1C", lli }, { "L2W", 0 } }) });
    }
    const auto e = b.takeNetworkEpoch(at(30), 0.25);
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(lliOf(*e, "G05", "L1C"), 3);   // bits 1 and 2 OR-ed in
    EXPECT_EQ(lliOf(*e, "G05", "L2W"), 0);
    EXPECT_EQ(b.size(), 0u);
    EXPECT_EQ(b.counters().taken, 1);
    EXPECT_EQ(b.counters().folded, 29);
    EXPECT_EQ(b.counters().flags_raised, 1);
}

TEST(ObsEpochBuffer, AFlagWaitsForItsCodesNextHandedObservation) {
    ObsEpochBuffer b;
    b.push({ sat("G05", 10, { { "L1C", 1 }, { "L2W", 0 } }) });
    b.push({ sat("G05", 30, { { "L2W", 0 } }) });                  // L1C absent at the network epoch
    auto e = b.takeNetworkEpoch(at(30), 0.25);
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(lliOf(*e, "G05", "L2W"), 0);
    EXPECT_EQ(e->front().lli_flags.count("L1C"), 0u);               // not created on a code without a value
    b.push({ sat("G05", 60, { { "L1C", 0 }, { "L2W", 0 } }) });
    e = b.takeNetworkEpoch(at(60), 0.25);
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(lliOf(*e, "G05", "L1C"), 1);
}

TEST(ObsEpochBuffer, ASkippedNetworkEpochPassesItsFlagsOn) {
    ObsEpochBuffer b;
    b.push({ sat("E11", 30, { { "L1C", 1 }, { "L5Q", 0 } }) });
    b.skipNetworkEpoch(at(30), 0.25);
    EXPECT_EQ(b.counters().skipped, 1);
    b.push({ sat("E11", 60, { { "L1C", 0 }, { "L5Q", 0 } }) });
    const auto e = b.takeNetworkEpoch(at(60), 0.25);
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(lliOf(*e, "E11", "L1C"), 1);
}

TEST(ObsEpochBuffer, NoEpochAtTheNetworkTimeFoldsTheEarlierOnes) {
    ObsEpochBuffer b;
    b.push({ sat("G07", 28, { { "L1C", 1 } }) });
    b.push({ sat("G07", 29, { { "L1C", 0 } }) });
    EXPECT_FALSE(b.takeNetworkEpoch(at(30), 0.25).has_value());
    EXPECT_EQ(b.size(), 0u);
    b.push({ sat("G07", 31, { { "L1C", 0 } }) });
    b.trim(0.0);                                                     // keeps the newest epoch
    EXPECT_EQ(b.size(), 1u);
    b.push({ sat("G07", 60, { { "L1C", 0 } }) });
    const auto e = b.takeNetworkEpoch(at(60), 0.25);
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(lliOf(*e, "G07", "L1C"), 1);
}

// ---------------------------------------------------------------------------------------------------------------
// The carry's solve
// ---------------------------------------------------------------------------------------------------------------

namespace {

std::vector<CarryRow> synthetic(const Eigen::Vector3d& dx, double clk_g, double clk_e, double noise_m,
                                unsigned seed) {
    std::mt19937 rng(seed);
    std::normal_distribution<double> n(0.0, noise_m);
    std::vector<CarryRow> rows;
    const double az0[] = { 10, 55, 100, 150, 200, 250, 300, 340, 30, 130, 230, 320 };
    const double el0[] = { 70, 25, 40, 15, 55, 30, 20, 45, 35, 60, 12, 50 };
    for (int i = 0; i < 12; ++i) {
        constexpr double kDeg = 3.14159265358979323846 / 180.0;
        const double az = az0[i] * kDeg, el = el0[i] * kDeg;
        CarryRow r;
        r.satellite = (i < 7 ? "G" : "E") + std::to_string(i + 1);
        r.system_letter = r.satellite[0];
        r.los = Eigen::Vector3d(std::cos(el) * std::sin(az), std::cos(el) * std::cos(az), std::sin(el));
        r.var_m2 = 0.01 * 0.01;
        r.elevation_deg = el0[i];
        r.y_m = -r.los.dot(dx) + (r.system_letter == 'G' ? clk_g : clk_e) + n(rng);
        rows.push_back(r);
    }
    return rows;
}

}  // namespace

TEST(PhaseCarry, RecoversTheDisplacementAndOneClockPerSystem) {
    const Eigen::Vector3d dx(0.12, -0.34, 0.05);
    const auto rows = synthetic(dx, 3.0, -1.5, 0.0, 1);
    const CarrySolution s = solveCarry(rows, 4.0);
    ASSERT_TRUE(s.ok);
    EXPECT_NEAR((s.dx - dx).norm(), 0.0, 1e-9);
    EXPECT_EQ(s.n_used, 12);
    EXPECT_EQ(s.n_clocks, 2);
    EXPECT_TRUE(s.dropped.empty());
    EXPECT_GT(s.pdop, 0.0);
    EXPECT_GT(s.cov_dx.trace(), 0.0);
}

TEST(PhaseCarry, TheResidualTestTakesOutAJumpedSatellite) {
    const Eigen::Vector3d dx(0.0, 0.0, 0.0);
    auto rows = synthetic(dx, 0.0, 0.0, 0.002, 7);
    rows[3].y_m += 0.19;                                             // one L1 cycle on the combination's scale
    const CarrySolution s = solveCarry(rows, 4.0);
    ASSERT_TRUE(s.ok);
    ASSERT_EQ(s.dropped.size(), 1u);
    EXPECT_EQ(s.dropped.front(), rows[3].satellite);
    EXPECT_LT(s.dx.norm(), 0.01);
    EXPECT_LE(s.max_w, 4.0);
}

TEST(PhaseCarry, TooFewRowsAreNotSolved) {
    auto rows = synthetic(Eigen::Vector3d::Zero(), 0.0, 0.0, 0.0, 3);
    rows.resize(4);                                                  // 4 GPS rows: 3 + 1 columns, no redundancy
    EXPECT_TRUE(solveCarry(rows, 4.0).ok);
    rows.resize(3);
    EXPECT_FALSE(solveCarry(rows, 4.0).ok);
}

TEST(PhaseCarry, TheGeometryFreeBoundIsReadByElevation) {
    UserCarryConfig c;
    c.gf_elev_deg = { 0, 15, 30 };
    c.gf_max_m = { 0.03, 0.02, 0.01 };
    EXPECT_DOUBLE_EQ(carryGfBound(c, -1.0), 0.03);
    EXPECT_DOUBLE_EQ(carryGfBound(c, 14.9), 0.03);
    EXPECT_DOUBLE_EQ(carryGfBound(c, 15.0), 0.02);
    EXPECT_DOUBLE_EQ(carryGfBound(c, 89.0), 0.01);
}

TEST(PhaseCarry, ThePairIsTheFirstOfTheListPresent) {
    EXPECT_EQ(carryPairCodes(sat("G01", 0, { { "L1C", 0 }, { "L2W", 0 }, { "L5Q", 0 } })).second, "L2W");
    EXPECT_EQ(carryPairCodes(sat("G01", 0, { { "L1C", 0 }, { "L5Q", 0 } })).second, "L5Q");
    EXPECT_EQ(carryPairCodes(sat("E01", 0, { { "L1C", 0 }, { "L5Q", 0 }, { "L7Q", 0 } })).second, "L5Q");
    EXPECT_TRUE(carryPairCodes(sat("G01", 0, { { "L1C", 0 } })).first.empty());
    RinexObservation r = sat("G01", 0, { { "L1C", 0 }, { "L2W", 0 } });
    r.system = System::GLONASS;
    EXPECT_TRUE(carryPairCodes(r).first.empty());
}

TEST(PhaseCarry, EveryTraceRowHasItsHeadersColumnCount) {
    const auto count = [](const std::string& s) { return std::count(s.begin(), s.end(), ','); };
    CarryOutputRow none;
    CarryOutputRow carried;
    carried.source = "carry";
    carried.dominant = "carry";
    carried.marks = "low_sats|pdop";
    EXPECT_EQ(count(formatCarryRow(none)), count(kCarryTraceHeader));
    EXPECT_EQ(count(formatCarryRow(carried)), count(kCarryTraceHeader));
    EXPECT_EQ(count(formatCarrySpanRow(CarrySpanRow{})), count(kCarrySpanTraceHeader));
}

// ---------------------------------------------------------------------------------------------------------------
// The loader
// ---------------------------------------------------------------------------------------------------------------

namespace {

bool loadsCarry(const std::string& keys, UserCarryConfig& got) {
    LogManager log;
    GnssConfig config;
    const fs::path p = gnss_test::tempDir() / "user_carry_loader.json";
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
    if (ok && config.getNetworkConfig().closed_loop.carry) got = *config.getNetworkConfig().closed_loop.carry;
    return ok;
}

}  // namespace

TEST(UserCarryConfig, DefaultsAreEveryEpochAndNetworkEpochsLoads) {
    UserCarryConfig got;
    got.cadence = "unset";
    ASSERT_TRUE(loadsCarry("", got));
    EXPECT_EQ(got.cadence, "every_epoch");
    EXPECT_FALSE(got.atNetworkEpochs());
    EXPECT_DOUBLE_EQ(got.outage_after_s, 90.0);
    EXPECT_FALSE(got.trace_spans);

    ASSERT_TRUE(loadsCarry(R"("cadence": "network_epochs", "outage_after_s": 120,
                              "carry": {"residual_k": 5, "trace_spans": true,
                                        "gf_elev_deg": [0, 20], "gf_max_m": [0.04, 0.02]})",
                           got));
    EXPECT_TRUE(got.atNetworkEpochs());
    EXPECT_DOUBLE_EQ(got.outage_after_s, 120.0);
    EXPECT_DOUBLE_EQ(got.residual_k, 5.0);
    EXPECT_TRUE(got.trace_spans);
    ASSERT_EQ(got.gf_max_m.size(), 2u);
    EXPECT_DOUBLE_EQ(got.gf_max_m[1], 0.02);
}

TEST(UserCarryConfig, RefusesSettingsOutOfRange) {
    UserCarryConfig got;
    EXPECT_FALSE(loadsCarry(R"("cadence": "every_second")", got));
    EXPECT_FALSE(loadsCarry(R"("cadence": "network_epochs", "outage_after_s": 59)", got));
    EXPECT_FALSE(loadsCarry(R"("carry": {"gf_elev_deg": [0, 20], "gf_max_m": [0.04]})", got));
    EXPECT_FALSE(loadsCarry(R"("carry": {"gf_elev_deg": [20, 0], "gf_max_m": [0.04, 0.03]})", got));
    EXPECT_FALSE(loadsCarry(R"("carry": {"min_sats_mark": 3})", got));
    EXPECT_FALSE(loadsCarry(R"("carry": {"max_iterations": 0})", got));
    EXPECT_TRUE(loadsCarry(R"("cadence": "network_epochs", "outage_after_s": 60)", got));
}
