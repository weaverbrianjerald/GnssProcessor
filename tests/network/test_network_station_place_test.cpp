/**
 * @file test_network_station_place_test.cpp
 * @brief One epoch's own word on a station's place (network/qc/StationPlaceTest.hpp) and its part in the return
 *        (network/qc/StationReturnChecks.hpp, network.station_verdict_place_test).
 *
 * Covered:
 *   - the key: off by default, refused without the return, and the run refused with an undifferenced user;
 *   - the statistic: the chance is the F(2, dof) tail of an independent least-squares solution; at the held coordinate
 *     it falls under a level as often as the level says; the size of the stated variances does not matter;
 *   - what it must not see: receiver clocks, a wet delay, a slanted atmosphere and a height leave the chance as it was,
 *     and a slanted atmosphere alone, which a settled position takes for a move, is not one;
 *   - what it must see: a move of 10 cm, with its direction; what it cannot see: a move on too few satellites;
 *   - the rows: the slant ionosphere falls out between two bands, the reference satellite is a row, a float ambiguity, a
 *     one-band satellite and a constellation with its reference alone are none; the engine's position goes back to the
 *     held coordinate;
 *   - the return: a proof not proven is no longer settled, fails the bar "place", is read again after 60 epochs and not
 *     before, with too few satellites at the next epoch; proven, it stays settled; the words of the return's event, with
 *     a reading that decides nothing at the held coordinate; from 4 cm on a proof is adopted without the test.
 *
 * Suite names StationPlaceTestKey, StationPlaceTest, StationPlaceRows and StationPlaceProof are owned solely by this file.
 */

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "common/Constants.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/StationReturnConfig.hpp"
#include "logging/LogManager.hpp"
#include "network/driver/Run.hpp"
#include "network/qc/StationPlaceTest.hpp"
#include "network/qc/StationReturn.hpp"
#include "network/qc/StationReturnChecks.hpp"
#include "network/state/RunContext.hpp"
#include "realtime/ConsumerSatTrace.hpp"
#include "realtime/RealTimeEngine.hpp"

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <random>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

constexpr double kDeg = Constants::PI / 180.0;

bool loadRefWith(const std::function<void(nlohmann::json&)>& edit, GnssConfig& cfg, const std::string& tag) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_place_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

struct Sky { System sys; double az, el; };
/// Seven GPS and seven Galileo satellites over the sky.
const std::vector<Sky> kSky = {
    {System::GPS, 10, 75},     {System::GPS, 60, 22},      {System::GPS, 115, 48},     {System::GPS, 170, 31},
    {System::GPS, 215, 18},    {System::GPS, 265, 55},     {System::GPS, 320, 27},     {System::Galileo, 35, 40},
    {System::Galileo, 90, 65}, {System::Galileo, 140, 20}, {System::Galileo, 190, 50}, {System::Galileo, 240, 30},
    {System::Galileo, 290, 70}, {System::Galileo, 345, 24}};

double wet(double el) { return 1.001 / std::sqrt(0.002001 + std::pow(std::sin(el * kDeg), 2)); }
double slant(double el) { return 1.0 / (std::sin(el * kDeg) * std::tan(el * kDeg) + 0.0032); }
double sigmaOf(double el) { return 0.006 / std::sin(el * kDeg); }

/// What lies on the phases of an epoch (m).
struct Truth {
    double gps_clock = 0.0, gal_clock = 0.0, zwd = 0.0, slant_n = 0.0, slant_e = 0.0, east = 0.0, north = 0.0, up = 0.0;
};

std::vector<StationPlaceRow> epochOf(const std::vector<Sky>& sky, const Truth& t, const std::vector<double>& noise,
                                     double stated = 1.0) {
    std::vector<StationPlaceRow> rows;
    for (std::size_t i = 0; i < sky.size(); ++i) {
        const Sky& s = sky[i];
        const double e = s.el * kDeg, z = s.az * kDeg;
        StationPlaceRow r;
        r.system = s.sys;
        r.azim_deg = s.az;
        r.elev_deg = s.el;
        r.mf_wet = wet(s.el);
        r.var_m2 = std::pow(stated * sigmaOf(s.el), 2);
        r.misfit_m = (s.sys == System::GPS ? t.gps_clock : t.gal_clock) + r.mf_wet * t.zwd
                     + slant(s.el) * (std::cos(z) * t.slant_n + std::sin(z) * t.slant_e)
                     - (std::cos(e) * std::sin(z) * t.east + std::cos(e) * std::cos(z) * t.north + std::sin(e) * t.up)
                     + (i < noise.size() ? noise[i] : 0.0);
        rows.push_back(r);
    }
    return rows;
}

std::vector<double> noiseOf(const std::vector<Sky>& sky, std::mt19937& rng) {
    std::normal_distribution<double> n(0.0, 1.0);
    std::vector<double> out;
    for (const Sky& s : sky) out.push_back(sigmaOf(s.el) * n(rng));
    return out;
}

/// A satellite's row on one signal, held to its reference unless said otherwise.
ConsumerSatRow signalRow(const std::string& sat, const std::string& sig, double freq_hz, double value_m, double az,
                         double el, bool reference = false, bool usable = true) {
    ConsumerSatRow r;
    r.sat = sat;
    r.sig = sig;
    r.elev_deg = el;
    r.omc.usable = usable;
    r.omc.reference = reference;
    r.omc.system = sat[0] == 'G' ? System::GPS : System::Galileo;
    r.omc.freq_hz = freq_hz;
    r.omc.value_m = value_m;
    r.omc.var_m2 = 9e-6;
    r.omc.colour_var_m2 = 1.6e-5;
    r.omc.azim_deg = az;
    r.omc.mf_wet = wet(el);
    return r;
}

constexpr double kL1 = 1575.42e6, kL2 = 1227.60e6;

/// The engine's rows of kSky with the station @p t from where the engine stands.
std::vector<ConsumerSatRow> engineRows(const Truth& t, const std::vector<double>& noise, std::size_t n_sats) {
    const std::vector<Sky> sky(kSky.begin(), kSky.begin() + static_cast<std::ptrdiff_t>(n_sats));
    const std::vector<StationPlaceRow> p = epochOf(sky, t, noise);
    std::vector<ConsumerSatRow> rows;
    for (std::size_t i = 0; i < sky.size(); ++i) {
        const bool ref = i == 0 || sky[i].sys != sky[i - 1].sys;
        const std::string sat = (sky[i].sys == System::GPS ? "G" : "E") + std::to_string(10 + i);
        for (const auto& [sig, f] : {std::pair{"L1C", kL1}, std::pair{"L2W", kL2}})
            rows.push_back(signalRow(sat, sig, f, p[i].misfit_m, sky[i].az, sky[i].el, ref));
    }
    return rows;
}

}  // namespace

TEST(StationPlaceTestKey, OffByDefaultRefusedWithoutTheReturnAndWithAnUndifferencedUser) {
    GnssConfig off;
    ASSERT_TRUE(loadRefWith([](nlohmann::json&) {}, off, "off"));
    EXPECT_FALSE(off.getNetworkConfig().station_return->place_test);
    EXPECT_FALSE(NetworkTestRun(off).ctx().knobs.station_place_test);
    const auto arm = [](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_return"] = true;
        j["network"]["station_verdict_place_test"] = true;
    };
    GnssConfig on;
    ASSERT_TRUE(loadRefWith(arm, on, "on"));
    EXPECT_TRUE(on.getNetworkConfig().station_return->armed());
    EXPECT_TRUE(NetworkTestRun(on).ctx().knobs.station_place_test);
    GnssConfig bad;
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) { j["network"]["station_verdict_place_test"] = true; }, bad, "alone"));
    // An undifferenced user has no reference satellite: the file loads, the run is refused.
    const auto refused = [](const GnssConfig& c) {
        for (const std::string& r : c.refusedCombinations())
            if (r.find("network.station_verdict_place_test") != std::string::npos) return true;
        return false;
    };
    EXPECT_FALSE(refused(on));
    GnssConfig undifferenced;
    ASSERT_TRUE(loadRefWith([&](nlohmann::json& j) {
        arm(j);
        j["network"]["closed_loop"]["consumer_undifferenced"] = true;
    }, undifferenced, "undifferenced"));
    EXPECT_TRUE(refused(undifferenced));
}

TEST(StationPlaceTest, TheChanceIsTheFTailOfAnIndependentSolution) {
    std::mt19937 rng(7);
    Truth t;
    t.north = 0.03;
    const std::vector<StationPlaceRow> rows = epochOf(kSky, t, noiseOf(kSky, rng));
    // The normal equations, written out: six free quantities, then the place.
    const int n = static_cast<int>(rows.size());
    Eigen::MatrixXd A(n, 8);
    Eigen::VectorXd y(n), w(n);
    for (int i = 0; i < n; ++i) {
        const StationPlaceRow& r = rows[static_cast<std::size_t>(i)];
        const double e = r.elev_deg * kDeg, z = r.azim_deg * kDeg;
        A.row(i) << (r.system == System::GPS), (r.system == System::Galileo), r.mf_wet, slant(r.elev_deg) * std::cos(z),
            slant(r.elev_deg) * std::sin(z), std::sin(e), std::cos(e) * std::sin(z), std::cos(e) * std::cos(z);
        y(i) = r.misfit_m;
        w(i) = 1.0 / r.var_m2;
    }
    const auto sse = [&](int cols) {
        const Eigen::MatrixXd B = A.leftCols(cols);
        const Eigen::VectorXd x = (B.transpose() * w.asDiagonal() * B).fullPivLu().solve(B.transpose() * w.asDiagonal() * y);
        const Eigen::VectorXd v = y - B * x;
        return v.dot(w.asDiagonal() * v);
    };
    const int dof = n - 8;
    const double f = (sse(6) - sse(8)) / 2.0 / (sse(8) / dof);
    // The tail of F(2, dof), integrated over its density (1 + 2x / dof)^(-(dof + 2) / 2).
    double tail = 0.0;
    const double h = 1e-3;
    for (double x = f + 0.5 * h; x < f + 400.0; x += h) tail += h * std::pow(1.0 + 2.0 * x / dof, -0.5 * (dof + 2));
    const StationPlaceReading r = stationPlaceTest(rows);
    ASSERT_TRUE(r.read);
    EXPECT_EQ(r.n, 14);
    EXPECT_EQ(r.dof, dof);
    EXPECT_NEAR(r.chance, tail, 1e-4);
    EXPECT_NEAR(r.scale, std::sqrt(sse(8) / dof), 1e-9);
}

TEST(StationPlaceTest, AtTheHeldCoordinateItFallsUnderALevelAsOftenAsTheLevelSays) {
    std::mt19937 rng(1228);
    const int n = 20000;
    int under5 = 0, under1 = 0, moved = 0;
    for (int k = 0; k < n; ++k) {
        const StationPlaceReading r = stationPlaceTest(epochOf(kSky, Truth{}, noiseOf(kSky, rng)));
        ASSERT_TRUE(r.read);
        under5 += r.chance < 0.05;
        under1 += r.chance < 0.01;
        moved += r.moved();
    }
    EXPECT_NEAR(under5, 1000, 4 * std::sqrt(950.0));
    EXPECT_NEAR(under1, 200, 4 * std::sqrt(198.0));
    EXPECT_NEAR(moved, 20, 4 * std::sqrt(20.0));
}

TEST(StationPlaceTest, ClocksAirAndHeightAreNotAMove) {
    std::mt19937 rng(3);
    const std::vector<double> noise = noiseOf(kSky, rng);
    const double plain = stationPlaceTest(epochOf(kSky, Truth{}, noise)).chance;
    Truth t;
    t.gps_clock = 12.0;
    t.gal_clock = -7.0;
    t.zwd = 0.04;
    t.slant_n = 0.003;
    t.slant_e = -0.002;
    t.up = 0.06;
    EXPECT_NEAR(stationPlaceTest(epochOf(kSky, t, noise)).chance, plain, 1e-6);
    // The stated size of the errors does not matter, their proportions do.
    EXPECT_NEAR(stationPlaceTest(epochOf(kSky, t, noise, 5.0)).chance, plain, 1e-6);
}

TEST(StationPlaceTest, ASlantedAirThatShiftsASettledPositionIsNotAMove) {
    // What a solution cannot put into its gradients goes into its place: a centimetre here, without gradients at all.
    Truth t;
    t.slant_n = 0.0025;
    const std::vector<StationPlaceRow> rows = epochOf(kSky, t, {});
    Eigen::MatrixXd A(static_cast<Eigen::Index>(rows.size()), 6);
    Eigen::VectorXd y(static_cast<Eigen::Index>(rows.size()));
    for (Eigen::Index i = 0; i < A.rows(); ++i) {
        const StationPlaceRow& r = rows[static_cast<std::size_t>(i)];
        const double e = r.elev_deg * kDeg, z = r.azim_deg * kDeg, w = 1.0 / std::sqrt(r.var_m2);
        A.row(i) << w * (r.system == System::GPS), w * (r.system == System::Galileo), w * r.mf_wet, -w * std::sin(e),
            -w * std::cos(e) * std::sin(z), -w * std::cos(e) * std::cos(z);
        y(i) = w * r.misfit_m;
    }
    const Eigen::VectorXd x = A.colPivHouseholderQr().solve(y);
    EXPECT_GT(x.tail<2>().norm(), 0.008) << "a position without gradients goes with the air";
    std::mt19937 rng(11);
    int moved = 0;
    for (int k = 0; k < 2000; ++k) moved += stationPlaceTest(epochOf(kSky, t, noiseOf(kSky, rng))).moved();
    EXPECT_LE(moved, 9);
}

TEST(StationPlaceTest, AMoveIsSeenAndTooFewSatellitesSayNothing) {
    std::mt19937 rng(5);
    Truth t;
    t.east = 0.06;
    t.north = -0.08;
    int moved = 0;
    Eigen::Vector2d mean = Eigen::Vector2d::Zero();
    for (int k = 0; k < 500; ++k) {
        const StationPlaceReading r = stationPlaceTest(epochOf(kSky, t, noiseOf(kSky, rng)));
        moved += r.moved();
        mean += r.move_en / 500.0;
    }
    EXPECT_GT(moved, 300);
    EXPECT_NEAR(mean.x(), 0.06, 0.004);
    EXPECT_NEAR(mean.y(), -0.08, 0.004);
    // Eight satellites of two constellations leave no degree of freedom.
    std::vector<Sky> few(kSky.begin(), kSky.begin() + 4);
    few.insert(few.end(), kSky.begin() + 7, kSky.begin() + 11);
    const StationPlaceReading r = stationPlaceTest(epochOf(few, t, noiseOf(few, rng)));
    EXPECT_FALSE(r.read);
    EXPECT_FALSE(r.moved());
    EXPECT_EQ(r.dof, 0);
    EXPECT_EQ(r.chance, 1.0);
    EXPECT_FALSE(stationPlaceTest({}).read);
}

TEST(StationPlaceRows, TwoBandsWithoutTheIonosphereAtTheHeldCoordinate) {
    const double iono = 3.7;   // slant delay on L1 (m): an advance of the phase
    const double g = std::pow(kL1 / kL2, 2);
    std::vector<ConsumerSatRow> rows = {
        signalRow("G05", "L1C", kL1, 0.0, 0.0, 60.0, /*reference=*/true),
        signalRow("G05", "L2W", kL2, 0.0, 0.0, 60.0, true),
        signalRow("G07", "L1C", kL1, 0.010 - iono, 90.0, 30.0),
        signalRow("G07", "L2W", kL2, 0.010 - g * iono, 90.0, 30.0),
        signalRow("G09", "L1C", kL1, 0.0, 40.0, 50.0),                                 // one band held
        signalRow("G09", "L2W", kL2, 0.0, 40.0, 50.0, false, /*usable=*/false),
        signalRow("E11", "L1C", kL1, 0.0, 10.0, 70.0, true),                           // a reference alone
        signalRow("E11", "L5Q", 1176.45e6, 0.0, 10.0, 70.0, true)};
    // The engine stands 2 cm east of the held coordinate.
    const std::vector<StationPlaceRow> p = stationPlaceRows(rows, Eigen::Vector3d(0.02, 0.0, 0.0));
    ASSERT_EQ(p.size(), 2u);
    EXPECT_NEAR(p[0].misfit_m, 0.0, 1e-9) << "the reference stands north: an east offset does not reach it";
    EXPECT_NEAR(p[1].misfit_m, 0.010 - 0.02 * std::cos(30.0 * kDeg), 1e-9);
    EXPECT_EQ(p[1].azim_deg, 90.0);
    const double a = g / (g - 1.0), b = 1.0 / (g - 1.0);
    EXPECT_NEAR(p[1].var_m2, (a * a + b * b) * 9e-6 + 1.6e-5, 1e-12);
}

TEST(StationPlaceProof, NotProvenTheProofGoesOnAndIsReadAgainAfterSixtyEpochs) {
    GnssConfig cfg;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_return"] = true;
        j["network"]["station_verdict_place_test"] = true;
    }, cfg, "proof"));
    NetworkTestRun fx(cfg);
    GnssTime time;
    time.week = 2420;
    time.tow = 100000.0;
    StationReturnCheckCounters& c = fx.ctx().counters;
    std::vector<std::string> report;
    const StationReturnCheckSinks sinks{c, report, fx.run().traces, time, false};
    std::mt19937 rng(2);
    const std::vector<double> noise = noiseOf(kSky, rng);

    StationUser u;
    const auto settledAt = [&](double north, long long epoch) {
        u.proof.settled = true;
        u.proof.fail = 0;
        u.proof.epochs = epoch;
        u.proof.at.offset_enu = Eigen::Vector3d(0.0, north, 0.0);
        u.proof.at.sigma_enu = Eigen::Vector3d(0.002, 0.002, 0.008);
    };
    // The engine settled 2.2 cm north, and the phases fit the held coordinate: the station is 2.2 cm south of the engine.
    Truth back;
    back.north = -0.022;
    settledAt(0.022, 130);
    EXPECT_FALSE(stationPlaceProven(sinks, "AAAA", u, engineRows(back, noise, 6))) << "too few satellites";
    EXPECT_EQ(c.rc_place_unread, 1);
    EXPECT_EQ(u.place_tests, 0);
    settledAt(0.022, 131);
    EXPECT_FALSE(stationPlaceProven(sinks, "AAAA", u, engineRows(back, noise, 14))) << "read at the next epoch";
    EXPECT_EQ(u.place_tests, 1);
    EXPECT_FALSE(u.proof.settled);
    EXPECT_EQ(stationUserBarsText(u.proof.fail), "place");
    ASSERT_EQ(report.size(), 1u);
    EXPECT_NE(report[0].find("not proven, the proof goes on"), std::string::npos) << report[0];
    // The station has moved by 39 mm, which quiet phases see: not before the next reading is due.
    const Truth at_engine;
    std::vector<double> quiet = noise;
    for (double& q : quiet) q *= 0.1;
    settledAt(0.039, 190);
    EXPECT_FALSE(stationPlaceProven(sinks, "AAAA", u, engineRows(at_engine, quiet, 14)));
    EXPECT_EQ(u.place_tests, 1);
    settledAt(0.039, 191);
    EXPECT_TRUE(stationPlaceProven(sinks, "AAAA", u, engineRows(at_engine, quiet, 14)));
    EXPECT_TRUE(u.proof.settled);
    EXPECT_EQ(u.proof.fail, 0u);
    EXPECT_EQ(u.place_tests, 2);
    EXPECT_LT(u.place_chance, kStationPlaceLevel);
    EXPECT_EQ(c.rc_place_read, 2);
    EXPECT_EQ(c.rc_place_moved, 1);
    EXPECT_EQ(c.rc_place_waited, 3);
    EXPECT_NE(stationPlaceWords(c, u, engineRows(at_engine, noise, 14), true).find(";place_tests=2"), std::string::npos);
    EXPECT_EQ(c.rc_place_held_read, 0);
    // A proof settled under the floors: read and written, whatever it says.
    u.proof.at.offset_enu = Eigen::Vector3d::Zero();
    EXPECT_NE(stationPlaceWords(c, u, engineRows(at_engine, noise, 14), false).find(";place_n=14;place_dof=6"), std::string::npos);
    EXPECT_NE(stationPlaceWords(c, u, engineRows(at_engine, noise, 6), false).find(";place_chance=unread"), std::string::npos);
    EXPECT_EQ(c.rc_place_held_read, 1);
    EXPECT_EQ(c.rc_place_held_low, 0);
}

TEST(StationPlaceProof, FromFourCentimetresOnAProofIsAdoptedWithoutTheTest) {
    // SOLO00SLB on 2026 day 145 and DJIG00DJI on day 154 are asked; the bar is horizontal, a height does not count.
    EXPECT_TRUE(stationPlaceAsked(Eigen::Vector3d(0.0002, -0.0219, 0.0022)));
    EXPECT_TRUE(stationPlaceAsked(Eigen::Vector3d(0.0071, 0.0209, 0.0201)));
    EXPECT_TRUE(stationPlaceAsked(Eigen::Vector3d(0.0, 0.0399, 0.30)));
    EXPECT_FALSE(stationPlaceAsked(Eigen::Vector3d(0.0, 0.0400, 0.0)));
    EXPECT_FALSE(stationPlaceAsked(Eigen::Vector3d(0.030, 0.030, 0.0)));
    EXPECT_EQ(kStationPlaceAskedUnderM, 2.0 * StationUserRule::kFloorHM);
    GnssConfig cfg;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_return"] = true;
        j["network"]["station_verdict_place_test"] = true;
    }, cfg, "far"));
    NetworkTestRun fx(cfg);
    GnssTime time;
    time.week = 2420;
    StationReturnCheckCounters& c = fx.ctx().counters;
    std::vector<std::string> report;
    const StationReturnCheckSinks sinks{c, report, fx.run().traces, time, false};
    StationUser u;
    u.proof.settled = true;
    u.proof.epochs = 130;
    u.proof.at.offset_enu = Eigen::Vector3d(0.04, 0.0, 0.0);
    EXPECT_TRUE(stationPlaceProven(sinks, "AAAA", u, {})) << "no satellite needed";
    EXPECT_TRUE(u.proof.settled);
    EXPECT_EQ(c.rc_place_far, 1);
    EXPECT_EQ(c.rc_place_read + c.rc_place_unread + c.rc_place_waited, 0);
    EXPECT_NE(stationPlaceWords(c, u, {}, true).find(";place_chance=far"), std::string::npos);
    u.proof.at.offset_enu = Eigen::Vector3d(0.039, 0.0, 0.0);
    EXPECT_FALSE(stationPlaceProven(sinks, "AAAA", u, {})) << "asked, and nothing to read";
    EXPECT_EQ(c.rc_place_unread, 1);
}
