/**
 * @file test_ppp_week_roll.cpp
 * @brief The PPP pipeline across a GPS week's roll (Saturday to Sunday): the input-rate decimation, the time step of
 *        the predict and the smoother's transition, at second 604,770 of one week and second 0 of the next.
 *
 * The epoch stages take their time rules from app/PppEpochClock.hpp; these cases hold the rules at the roll and
 * inside a week.  Before the rules took the week, the time-of-week difference at the roll was about -604,770 s: the
 * decimation skipped every later epoch and the run ended without a message.
 *
 * Suites @c PppWeekRoll (the rules) and @c PppWeekRollFilter (the filter's predict and the smoother's transition on
 * the step) are owned solely by this file.
 */

#include <gtest/gtest.h>

#include "app/PppEpochClock.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "filter/KalmanFilter.hpp"
#include "filter/StateManager.hpp"
#include "math/TimeUtils.hpp"
#include "model/PppModel.hpp"
#include "products/ProductParser.hpp"
#include "rinex/RinexParser.hpp"
#include "support/TestTempDir.hpp"

#include <Eigen/Dense>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

constexpr int kWeek = 2419;   // 2026-05-17 to 2026-05-23; its roll is day 143 (Saturday) to day 144 (Sunday) of 2026

/// 30 s epochs from second 604,710 of week kWeek to second 90 of the next week.
std::vector<GnssTime> epochsAcrossTheRoll() {
    return { {kWeek, 604710.0}, {kWeek, 604740.0}, {kWeek, 604770.0},
             {kWeek + 1, 0.0}, {kWeek + 1, 30.0}, {kWeek + 1, 60.0}, {kWeek + 1, 90.0} };
}

/// The epochs Application::skipDecimatedEpoch_ keeps at @p rate_s: the first epoch anchors the schedule, and an epoch
/// that is kept becomes the last processed one (Application::stepEpochClock_).
std::vector<GnssTime> keptAtRate(const std::vector<GnssTime>& epochs, double rate_s) {
    std::vector<GnssTime> kept;
    GnssTime last{0, 0.0};
    bool first = true;
    for (const GnssTime& t : epochs) {
        if (!first && pppDecimationSkips(t, last, rate_s)) continue;
        kept.push_back(t);
        last = t;
        first = false;
    }
    return kept;
}

/// A single-receiver uncombined GPS configuration with the user's phase-colour state on: one state whose transition
/// (exp(-dt / tau)) and process noise both depend on the step.
std::string rollConfig() {
    return R"({
        "processing": {"mode": "PPP", "uncombined_enabled": true, "active_systems": ["GPS"]},
        "estimation": {"estimate_velocity": false, "estimate_ifb": false, "phase_colour_state": true}
    })";
}

/// A filter on that configuration, as tests/test_user_phase_colour.cpp builds one.
class PppWeekRollFilter : public ::testing::Test {
protected:
    LogManager log;
    GnssConfig config;
    std::unique_ptr<ProductParser> products;
    std::unique_ptr<RinexParser> rinex;
    std::unique_ptr<StateManager> states;
    std::unique_ptr<PppModel> ppp;
    std::unique_ptr<KalmanFilter> kf;

    void load() {
        const fs::path p = gnss_test::tempDir() / "week_roll.json";
        { std::ofstream f(p); f << rollConfig(); }
        ASSERT_TRUE(config.loadFromJson(p, log));
        std::error_code ec;
        fs::remove(p, ec);
        products = std::make_unique<ProductParser>(config, log);
        rinex = std::make_unique<RinexParser>(config, log, *products);
        states = std::make_unique<StateManager>(5, log, config);
        ppp = std::make_unique<PppModel>(config, *products, log, *rinex);
        kf = std::make_unique<KalmanFilter>(*states, config, log, *ppp);
    }
    double tau() const { return config.getNetworkConfig().phase_colour_tau_s; }
    /// A phase-colour state for @p sat at 30 degrees, estimate @p x0 and variance @p var0.
    int born(const std::string& sat, double x0, double var0) {
        const int i = static_cast<int>(states->addPhaseColourState(sat, var0));
        states->setPhaseColourElevation(sat, 30.0);
        Eigen::VectorXd x = states->getStateVector();
        x(i) = x0;
        states->setStateVector(x);
        return i;
    }
    double x(int i) const { return states->getStateVector()(i); }
    double var(int i) const { return states->getCovariance()(i, i); }
};

/// The step Application::stepEpochClock_ takes from second 604,770 of week kWeek to second 0 of the next week.
double rollStep() { return pppEpochStepS({kWeek + 1, 0.0}, {kWeek, 604770.0}); }

} // namespace

TEST(PppWeekRoll, TheStepAcrossTheRollIsThirtySeconds) {
    EXPECT_EQ(pppEpochStepS({kWeek + 1, 0.0}, {kWeek, 604770.0}), 30.0);
    EXPECT_EQ(pppEpochStepS({kWeek + 1, 30.0}, {kWeek, 604770.0}), 60.0);
    EXPECT_EQ(pppEpochStepS({kWeek, 604770.0}, {kWeek + 1, 0.0}), -30.0);
}

TEST(PppWeekRoll, InsideAWeekTheStepIsTheTimeOfWeekDifferenceToTheBit) {
    // Epochs on fractions of a second keep their exact difference (no rounding through continuous seconds).
    const GnssTime a{kWeek, 345600.9999999};
    const GnssTime b{kWeek, 345630.9999999};
    EXPECT_EQ(pppEpochStepS(b, a), b.tow - a.tow);
    const GnssTime c{kWeek, 172800.0};
    const GnssTime d{kWeek, 172830.0};
    EXPECT_EQ(pppEpochStepS(d, c), 30.0);
    EXPECT_EQ(pppEpochStepS(c, d), -30.0);
}

TEST(PppWeekRoll, TheDecimationKeepsItsCadenceAcrossTheRoll) {
    // 30 s epochs at a 60 s processing rate: every second epoch, on both sides of the roll.
    const std::vector<GnssTime> kept = keptAtRate(epochsAcrossTheRoll(), 60.0);
    ASSERT_EQ(kept.size(), 4u);
    EXPECT_EQ(kept[0].week, kWeek);     EXPECT_EQ(kept[0].tow, 604710.0);
    EXPECT_EQ(kept[1].week, kWeek);     EXPECT_EQ(kept[1].tow, 604770.0);
    EXPECT_EQ(kept[2].week, kWeek + 1); EXPECT_EQ(kept[2].tow, 30.0);
    EXPECT_EQ(kept[3].week, kWeek + 1); EXPECT_EQ(kept[3].tow, 90.0);
}

TEST(PppWeekRoll, AtTheDataRateTheDecimationKeepsEveryEpoch) {
    const std::vector<GnssTime> epochs = epochsAcrossTheRoll();
    EXPECT_EQ(keptAtRate(epochs, 30.0).size(), epochs.size());
}

TEST(PppWeekRoll, TheFirstEpochAfterTheRollIsNotSkippedForAWeek) {
    // At the rate's spacing the first epoch of the new week is kept, where the time-of-week difference (-604,740 s)
    // would have skipped it and every later epoch.
    EXPECT_FALSE(pppDecimationSkips({kWeek + 1, 30.0}, {kWeek, 604770.0}, 60.0));
    EXPECT_TRUE(pppDecimationSkips({kWeek + 1, 0.0}, {kWeek, 604770.0}, 60.0));
    EXPECT_FALSE(pppDecimationSkips({kWeek + 1, 0.0}, {kWeek, 604740.0}, 60.0));
}

TEST_F(PppWeekRollFilter, ThePredictAcrossTheRollRunsWithThirtySeconds) {
    load();
    ASSERT_TRUE(config.userPhaseColourState());
    const double s2 = std::pow(states->phaseColourStationaryStd(30.0), 2);
    const int i = born("G01", 0.010, 0.0);
    ASSERT_EQ(rollStep(), 30.0);
    kf->predict(rollStep());
    const double rho = std::exp(-30.0 / tau());
    EXPECT_NEAR(x(i), 0.010 * rho, 1e-15);                 // the 30 s transition
    EXPECT_NEAR(var(i), s2 * (1.0 - rho * rho), 1e-15);    // and its process noise
}

TEST_F(PppWeekRollFilter, TheTimeOfWeekDifferenceWouldHaveSkippedThePredict) {
    // The step the pipeline took before (-604,770 s) is non-positive: the predict propagates nothing, so the first
    // epoch after the roll had no transition and no process noise.
    load();
    const int i = born("G01", 0.010, 1e-6);
    const Eigen::VectorXd x0 = states->getStateVector();
    const Eigen::MatrixXd P0 = states->getCovariance();
    kf->predict(0.0 - 604770.0);
    EXPECT_TRUE(states->getStateVector() == x0);
    EXPECT_TRUE(states->getCovariance() == P0);
    EXPECT_EQ(x(i), 0.010);
}

TEST_F(PppWeekRollFilter, TheSmoothersTransitionAcrossTheRollIsTheThirtySecondOne) {
    // Application::capturePriorSnapshot stores getTransitionMatrix(dt) with the step of stepEpochClock_.
    load();
    const int i = born("G01", 0.010, 1e-6);
    const Eigen::MatrixXd F = states->getTransitionMatrix(rollStep());
    EXPECT_TRUE(F == states->getTransitionMatrix(30.0));
    EXPECT_NEAR(F(i, i), std::exp(-30.0 / tau()), 1e-15);
    // Over the time-of-week difference the factor is exp(+604,770 / tau): the backward pass would have grown the
    // state across the roll instead of decaying it.
    const Eigen::MatrixXd F_tow = states->getTransitionMatrix(0.0 - 604770.0);
    EXPECT_GT(F_tow(i, i), 1.0);
}
