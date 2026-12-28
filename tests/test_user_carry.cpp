/**
 * @file test_user_carry.cpp
 * @brief The user's cadence and 1 s carry (card U1S): the buffer's flag rule, the carry's solve and residual test,
 *        the geometry-free bound, the pair choice, the trace formats and the loader's refusals.
 */

#include <gtest/gtest.h>

#include "common/Constants.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/UserCarryConfig.hpp"
#include "corrections/GnssCorrections.hpp"
#include "logging/LogManager.hpp"
#include "products/LiveEphemerisStore.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "realtime/ObsEpochBuffer.hpp"
#include "realtime/PhaseCarry.hpp"
#include "rtcm/RtcmTypes.hpp"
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

// A network epoch decided 20 s late is taken by its own time: the flags of the seconds before it are OR-ed in, the
// later seconds stay buffered and their flags reach the next network epoch, not this one.
TEST(ObsEpochBuffer, ALateTakeLeavesTheLaterSecondsAndTheirFlagsForTheNextNetworkEpoch) {
    ObsEpochBuffer b;
    for (int t = 1; t <= 50; ++t)
        b.push({ sat("G01", t, { { "L1C", t == 20 ? 1 : (t == 40 ? 2 : 0) }, { "L2W", 0 } }) });
    auto e = b.takeNetworkEpoch(at(30), 0.25);
    ASSERT_TRUE(e.has_value());
    EXPECT_DOUBLE_EQ(e->front().time.tow, 30.0);
    EXPECT_EQ(lliOf(*e, "G01", "L1C"), 1);                         // the flag of t_n - 10 only
    EXPECT_EQ(b.size(), 20u);                                         // 31 to 50 still buffered
    for (int t = 51; t <= 60; ++t) b.push({ sat("G01", t, { { "L1C", 0 }, { "L2W", 0 } }) });
    e = b.takeNetworkEpoch(at(60), 0.25);
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(lliOf(*e, "G01", "L1C"), 2);                         // the flag of t_n + 10
}

// The live feeds and the replay enter the engine through submitObservationEpoch, which hands a second to the filter
// only at a network epoch (isNetworkEpochTow) and buffers every other one.  Five minutes at 1 s in an outage of the
// network (the update runs at the network epochs without the network's rows) start off the grid: the filter sees 10
// epochs, the first at the first network epoch, and the flag of a second before it reaches it.
TEST(UserCadence, FiveMinutesOfOutageAtOneSecondReachTheFilterTenTimes) {
    ObsEpochBuffer b;
    int filter = 0;
    double first = -1.0;
    for (int k = 0; k < 300; ++k) {
        const double tow = 17.0 + k;
        b.push({ sat("G01", tow, { { "L1C", k == 5 ? 1 : 0 }, { "L2W", 0 } }) });
        if (!isNetworkEpochTow(tow, 30.0, 0.25)) {
            b.trim(120.0 + 30.0);
            continue;
        }
        const auto e = b.takeNetworkEpoch(at(tow), 0.25);
        ASSERT_TRUE(e.has_value());
        if (++filter == 1) {
            first = tow;
            EXPECT_EQ(lliOf(*e, "G01", "L1C"), 1);
        }
    }
    EXPECT_EQ(filter, 10);
    EXPECT_DOUBLE_EQ(first, 30.0);
    EXPECT_EQ(b.counters().pushed, 300);
    EXPECT_EQ(b.counters().taken, 10);
    EXPECT_TRUE(isNetworkEpochTow(59.9999999, 30.0, 0.25));
    EXPECT_FALSE(isNetworkEpochTow(30.3, 30.0, 0.25));
}

// ---------------------------------------------------------------------------------------------------------------
// The carry's continuity: the late anchor and the bridge over a short gap
// ---------------------------------------------------------------------------------------------------------------

namespace {

/// G01 and G02 seen at every second of [t0, t1]; G01 with a loss-of-lock bit at t_flag.
void feedTwo(CarryContinuity& c, const UserCarryConfig& cfg, int t0, int t1, int t_flag) {
    for (int t = t0; t <= t1; ++t)
        carryContinuityStep(c, cfg, t, { CarrySecond{ "G01", 0.1, t == t_flag }, CarrySecond{ "G02", 0.2, false } });
}

}  // namespace

// The update of t_n = 30 handed over at t_n + 20: a loss of lock at t_n + 10 already took G01 out of the old anchor,
// so the new anchor at t_n leaves it out (differencing it from t_n would carry the slip).
TEST(CarryLateUpdate, ALossOfLockAfterTheNetworkEpochLeavesTheSatelliteOut) {
    UserCarryConfig cfg;
    CarryContinuity c;
    feedTwo(c, cfg, 0, 50, 40);
    EXPECT_FALSE(carryStartsAlive(c, "G01", 30.0, 0.25));
    EXPECT_TRUE(carryStartsAlive(c, "G02", 30.0, 0.25));
}

// The same slip 1 s before t_n, or at t_n, is behind the anchor (the filter took its flag at t_n): G01 starts alive.
TEST(CarryLateUpdate, ASlipAtOrBeforeTheNetworkEpochIsBehindTheLateAnchor) {
    UserCarryConfig cfg;
    for (const int t_flag : { 29, 30 }) {
        CarryContinuity c;
        feedTwo(c, cfg, 0, 50, t_flag);
        EXPECT_TRUE(carryStartsAlive(c, "G01", 30.0, 0.25)) << t_flag;
    }
}

// A satellite missing for one second stays in the carry; back without a flag and within the bound at its elevation
// times the bridge factor it continues (gap_bridged); past gap_bridge_max_s it is a gap; a flag or a step over the
// bridged bound takes it out.
TEST(CarryContinuity, AShortGapIsBridgedWhenItsFlagIsClearAndItsStepPasses) {
    UserCarryConfig cfg;                                              // bridge 6 s, factor 1.3
    CarryContinuity c;
    c.elevation_deg["G01"] = 50.0;                                    // bound 7 mm, bridged 9.1 mm
    for (int t = 0; t <= 10; ++t) carryContinuityStep(c, cfg, t, { CarrySecond{ "G01", 0.1, false } });
    auto s = carryContinuityStep(c, cfg, 11, {});                    // the receiver kept the second, not G01
    EXPECT_TRUE(s.continuing.count("G01"));
    s = carryContinuityStep(c, cfg, 12, { CarrySecond{ "G01", 0.108, false } });
    EXPECT_TRUE(s.continuing.count("G01"));
    EXPECT_EQ(c.gap_bridged, 1);
    for (int t = 13; t <= 18; ++t) s = carryContinuityStep(c, cfg, t, {});
    EXPECT_TRUE(s.continuing.count("G01"));                         // 6 s since its last sighting at 12: kept
    s = carryContinuityStep(c, cfg, 19, {});
    EXPECT_FALSE(s.continuing.count("G01"));                        // 7 s: out
    s = carryContinuityStep(c, cfg, 20, { CarrySecond{ "G01", 0.108, false } });
    EXPECT_EQ(s.breaks.at("G01"), CarryBreak::Gap);                  // back after 8 s: a gap
    carryContinuityStep(c, cfg, 21, {});
    s = carryContinuityStep(c, cfg, 22, { CarrySecond{ "G01", 0.108, true } });
    EXPECT_EQ(s.breaks.at("G01"), CarryBreak::LossOfLock);
    carryContinuityStep(c, cfg, 23, {});
    s = carryContinuityStep(c, cfg, 24, { CarrySecond{ "G01", 0.118, false } });
    EXPECT_EQ(s.breaks.at("G01"), CarryBreak::GeometryFree);         // 10 mm over 9.1
    EXPECT_EQ(c.gap_bridged, 1);
    EXPECT_FALSE(carryStartsAlive(c, "G01", 21.0, 0.25));
}

// One whole lost second (no epoch at all) keeps every satellite under the bridge; with the bridge off every
// satellite leaves at once, as before the bridge.
TEST(CarryContinuity, OneLostWholeSecondKeepsEverySatelliteUnderTheBridge) {
    for (const double bridge : { 6.0, 0.0 }) {
        UserCarryConfig cfg;
        cfg.gap_bridge_max_s = bridge;
        CarryContinuity c;
        feedTwo(c, cfg, 0, 10, -1);
        const auto s = carryContinuityStep(c, cfg, 12, { CarrySecond{ "G01", 0.1, false },
                                                         CarrySecond{ "G02", 0.2, false } });
        if (bridge > 0.0) {
            EXPECT_EQ(s.continuing.size(), 2u);
            EXPECT_TRUE(s.breaks.empty());
            EXPECT_EQ(c.gap_bridged, 2);
        } else {
            EXPECT_TRUE(s.continuing.empty());
            EXPECT_EQ(s.breaks.at("G01"), CarryBreak::Gap);
            EXPECT_EQ(s.breaks.at("G02"), CarryBreak::Gap);
            EXPECT_EQ(c.gap_bridged, 0);
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The carry's solve
// ---------------------------------------------------------------------------------------------------------------

namespace {

std::vector<CarryRow> synthetic(const Eigen::Vector3d& dx, double clk_g, double clk_e, double noise_m,
                                unsigned seed) {
    std::mt19937 rng(seed);
    // A standard deviation of 0 is refused by the distribution (an assertion in a Debug build): no draw then.
    std::normal_distribution<double> n(0.0, noise_m > 0.0 ? noise_m : 1.0);
    const auto noise = [&]() { return noise_m > 0.0 ? n(rng) : 0.0; };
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
        r.y_m = -r.los.dot(dx) + (r.system_letter == 'G' ? clk_g : clk_e) + noise();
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

namespace {

/// GPS L1/L2: the change of the geometry-free and of the ionosphere-free phase (m) for a slip of (n1, n2) cycles.
std::pair<double, double> gpsSlipPair(int n1, int n2) {
    constexpr double c = 299792458.0, f1 = 1575.42e6, f2 = 1227.60e6;
    const double l1 = c / f1, l2 = c / f2, a1 = f1 * f1 / (f1 * f1 - f2 * f2), a2 = -f2 * f2 / (f1 * f1 - f2 * f2);
    return { n1 * l1 - n2 * l2, a1 * n1 * l1 + a2 * n2 * l2 };
}

}  // namespace

// The geometry-free bound catches the (1,1) slip pair at every elevation but not every pair: GPS (4,3) and (5,4)
// pass the bound under 15 degrees and (9,7) passes every bound, while each moves the ionosphere-free phase by 0.8 to
// 1.7 m.  The residual test has to catch those.
TEST(PhaseCarry, SomeSlipPairsPassTheGeometryFreeBound) {
    const UserCarryConfig cfg;
    EXPECT_GT(std::abs(gpsSlipPair(1, 1).first), carryGfBound(cfg, 10.0));
    EXPECT_LT(std::abs(gpsSlipPair(4, 3).first), carryGfBound(cfg, 10.0));
    EXPECT_LT(std::abs(gpsSlipPair(5, 4).first), carryGfBound(cfg, 10.0));
    EXPECT_LT(std::abs(gpsSlipPair(9, 7).first), carryGfBound(cfg, 89.0));
    EXPECT_NEAR(gpsSlipPair(4, 3).first, 0.0286, 0.0005);
    EXPECT_NEAR(gpsSlipPair(5, 4).first, -0.0254, 0.0005);
    EXPECT_NEAR(gpsSlipPair(9, 7).first, 0.0032, 0.0005);
    EXPECT_GT(std::abs(gpsSlipPair(9, 7).second), 1.7);
}

// A (9,7) slip at 7 GPS satellites (redundancy 3): whichever satellite slipped, the residual test takes it out and the
// displacement stays at the millimetre.
TEST(PhaseCarry, TheResidualTestTakesOutANineSevenSlipAtSevenSatellites) {
    const Eigen::Vector3d dx(0.02, -0.01, 0.03);
    const double jump = gpsSlipPair(9, 7).second;
    for (int k = 0; k < 7; ++k) {
        auto rows = synthetic(dx, 0.5, 0.0, 0.003, 11);
        rows.resize(7);                                               // G1 to G7
        rows[k].y_m += jump;
        const CarrySolution s = solveCarry(rows, 4.0);
        ASSERT_TRUE(s.ok) << k;
        ASSERT_FALSE(s.dropped.empty()) << k;
        EXPECT_EQ(s.dropped.front(), rows[k].satellite) << k;
        EXPECT_LT((s.dx - dx).norm(), 0.02) << k;
    }
}

// The row variance of the measured model: the white term by elevation bin at both ends, the growth over sin(el)^2,
// and the a priori clock's bridge, zero at a knot and largest in the middle of the knot interval.
TEST(PhaseCarry, TheRowVarianceFollowsTheMeasuredModel) {
    UserCarryConfig c;
    c.gf_elev_deg = { 0, 30 };
    c.white_gps_m = { 0.002, 0.001 };
    c.white_gal_m = { 0.004, 0.003 };
    c.growth_v0_m2 = 1e-6;
    c.growth_m2_per_s = 1e-7;
    c.clock_interp_mid_gps_m = 0.006;
    c.clock_interp_mid_gal_m = 0.002;
    c.clock_interp_interval_s = 30.0;
    const double s30 = 0.25;                                          // sin(30 deg)^2
    EXPECT_NEAR(carryRowVariance(c, 'G', 30.0, 30.0, 0.0, 30.0), 2e-6 + (1e-6 + 3e-6) / s30, 1e-15);
    EXPECT_NEAR(carryRowVariance(c, 'E', 20.0, 0.0, 0.0, 0.0),
                2 * 16e-6 + 1e-6 / std::pow(std::sin(20.0 * 3.14159265358979323846 / 180.0), 2), 1e-15);
    const double mid = carryRowVariance(c, 'G', 90.0, 15.0, 0.0, 15.0);
    EXPECT_NEAR(mid - carryRowVariance(c, 'G', 90.0, 15.0, 0.0, 30.0), 0.006 * 0.006, 1e-15);   // the bridge's peak
    EXPECT_NEAR(carryRowVariance(c, 'G', 90.0, 15.0, 0.0, 7.5) - carryRowVariance(c, 'G', 90.0, 15.0, 0.0, 30.0),
                0.006 * 0.006 * 0.75 * 0.75, 1e-15);                // a quarter in: (4 u (T - u) / T^2)^2 = 0.75^2
    c.clock_interp_interval_s = 0.0;
    EXPECT_NEAR(carryRowVariance(c, 'G', 90.0, 15.0, 0.0, 15.0), 2e-6 + 1e-6 + 15e-7, 1e-15);
}

// The whole-solve test: sigma0 over its bound, or more than a third of the rows removed, refuses the second.
TEST(PhaseCarry, TheWholeSolveTestRefusesBySigma0OrByTheRowsRemoved) {
    UserCarryConfig c;
    c.sigma0_max = 3.0;
    CarrySolution sol;
    sol.ok = true;
    sol.n_rows = 9;
    sol.sigma0 = 2.9;
    EXPECT_EQ(carryRefuses(c, sol), CarryRefusal::None);
    sol.sigma0 = 3.1;
    EXPECT_EQ(carryRefuses(c, sol), CarryRefusal::Sigma0);
    sol.sigma0 = 1.0;
    sol.dropped = { "G01", "G02", "G03" };                       // a third: stands
    EXPECT_EQ(carryRefuses(c, sol), CarryRefusal::None);
    sol.dropped.push_back("G04");
    EXPECT_EQ(carryRefuses(c, sol), CarryRefusal::Rows);
    c.sigma0_max = 0.0;                                               // the sigma0 bound off
    sol.dropped.clear();
    sol.sigma0 = 50.0;
    EXPECT_EQ(carryRefuses(c, sol), CarryRefusal::None);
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
    EXPECT_DOUBLE_EQ(got.outage_after_s, 120.0);
    EXPECT_FALSE(got.trace_spans);
    EXPECT_FALSE(got.clock_each_second);
    EXPECT_DOUBLE_EQ(got.gap_bridge_max_s, 6.0);
    EXPECT_DOUBLE_EQ(got.gf_bridge_factor, 1.3);

    ASSERT_TRUE(loadsCarry(R"("cadence": "network_epochs", "outage_after_s": 150,
                              "carry": {"residual_k": 5, "trace_spans": true, "clock_each_second": true, "gap_bridge_max_s": 0,
                                        "gf_bridge_factor": 1.5,
                                        "gf_elev_deg": [0, 20], "gf_max_m": [0.04, 0.02],
                                        "white_gps_m": [0.002, 0.001], "white_gal_m": [0.004, 0.002],
                                        "growth_m2_per_s": 1e-7, "sigma0_max": 0})",
                           got));
    EXPECT_DOUBLE_EQ(got.gap_bridge_max_s, 0.0);
    EXPECT_DOUBLE_EQ(got.gf_bridge_factor, 1.5);
    EXPECT_TRUE(got.atNetworkEpochs());
    EXPECT_DOUBLE_EQ(got.outage_after_s, 150.0);
    EXPECT_DOUBLE_EQ(got.residual_k, 5.0);
    EXPECT_TRUE(got.trace_spans);
    EXPECT_TRUE(got.clock_each_second);
    ASSERT_EQ(got.gf_max_m.size(), 2u);
    EXPECT_DOUBLE_EQ(got.gf_max_m[1], 0.02);
    ASSERT_EQ(got.white_gal_m.size(), 2u);                          // one per bin: set with the bins
    EXPECT_DOUBLE_EQ(got.white_gal_m[1], 0.002);
    EXPECT_DOUBLE_EQ(got.growth_m2_per_s, 1e-7);
    EXPECT_DOUBLE_EQ(got.sigma0_max, 0.0);
}

TEST(UserCarryConfig, RefusesSettingsOutOfRange) {
    UserCarryConfig got;
    EXPECT_FALSE(loadsCarry(R"("cadence": "every_second")", got));
    EXPECT_FALSE(loadsCarry(R"("cadence": "network_epochs", "outage_after_s": 59)", got));
    EXPECT_FALSE(loadsCarry(R"("carry": {"gf_elev_deg": [0, 20], "gf_max_m": [0.04]})", got));
    EXPECT_FALSE(loadsCarry(R"("carry": {"gf_elev_deg": [20, 0], "gf_max_m": [0.04, 0.03]})", got));
    EXPECT_FALSE(loadsCarry(R"("carry": {"min_sats_mark": 3})", got));
    EXPECT_FALSE(loadsCarry(R"("carry": {"max_iterations": 0})", got));
    EXPECT_FALSE(loadsCarry(R"("carry": {"gap_bridge_max_s": -1})", got));
    EXPECT_FALSE(loadsCarry(R"("carry": {"gf_bridge_factor": 0.9})", got));
    EXPECT_FALSE(loadsCarry(R"("carry": {"white_gps_m": [0.001]})", got));
    EXPECT_FALSE(loadsCarry(R"("carry": {"growth_m2_per_s": -1e-9})", got));
    EXPECT_FALSE(loadsCarry(R"("carry": {"sigma0_max": -1})", got));
    EXPECT_TRUE(loadsCarry(R"("cadence": "network_epochs", "outage_after_s": 60)", got));
}

// ---------------------------------------------------------------------------------------------------------------
// The carry's SSR window: both ends of a carried second use one record however old
// ---------------------------------------------------------------------------------------------------------------

// Outside a carry scope a clock record older than the configured window (60 s without a config) is not applied;
// inside one it is, at either sign of the age (the anchor end reads a record newer than itself); the scope's end, and
// a nested scope's end, restore the earlier window.  Fails if getSatelliteClockCorrection stops reading the floor, or
// if the scope leaks its floor past its end (the filter would then apply stale clocks).
TEST(CarrySsrWindow, AScopeAppliesOneRecordAtBothEndsAndEndsCleanly) {
    LiveEphemerisStore::getInstance().clear();   // no broadcast clock: an unapplied record reads 0
    LogManager log;
    GnssCorrections corr(log);
    SsrCorrectionStore store;
    const GnssTime t0{ 2400, 345600.0 };
    SsrClockCorrection c;
    c.sat = "G01";
    c.c0 = 12.5;
    c.received_time = t0;
    c.epoch_time = t0;
    c.iod_ssr = 1;
    SsrHeader h;
    h.epoch_time = t0;
    h.iod_ssr = 1;
    h.system = System::GPS;
    store.pushClock(c, h);
    corr.setSsrStore(&store);
    const double applied = 12.5 / Constants::SPEED_OF_LIGHT;
    const GnssTime later{ 2400, 345690.0 }, earlier{ 2400, 345510.0 };

    EXPECT_DOUBLE_EQ(corr.ssrAgeWindowFloor(), 0.0);
    EXPECT_NEAR(corr.getSatelliteClockCorrection("G01", t0), applied, 1e-12);
    EXPECT_NEAR(corr.getSatelliteClockCorrection("G01", later), 0.0, 1e-15);
    EXPECT_NEAR(corr.getSatelliteClockCorrection("G01", earlier), 0.0, 1e-15);
    {
        const GnssCorrections::ScopedSsrAgeWindowFloor one_record(corr, 150.0);
        EXPECT_DOUBLE_EQ(corr.ssrAgeWindowFloor(), 150.0);
        EXPECT_NEAR(corr.getSatelliteClockCorrection("G01", later), applied, 1e-12);
        EXPECT_NEAR(corr.getSatelliteClockCorrection("G01", earlier), applied, 1e-12);
        {
            const GnssCorrections::ScopedSsrAgeWindowFloor inner(corr, 30.0);
            EXPECT_NEAR(corr.getSatelliteClockCorrection("G01", later), 0.0, 1e-15);
        }
        EXPECT_DOUBLE_EQ(corr.ssrAgeWindowFloor(), 150.0);
    }
    EXPECT_DOUBLE_EQ(corr.ssrAgeWindowFloor(), 0.0);
    EXPECT_NEAR(corr.getSatelliteClockCorrection("G01", later), 0.0, 1e-15);
}
