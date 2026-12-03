/**
 * @file test_user_phase_colour.cpp
 * @brief Unit tests for the user's time-correlated phase state (@c estimation.phase_colour_state, card GL5U2).
 *
 * The network's phase-colour family at the user, propagated as a Gauss-Markov process by the filter's own predict:
 * with no update the estimate decays by exp(-k dt / tau) and the variance returns to sigma(e)^2 from above and from
 * below; the stationary variance follows the elevation recorded each epoch; the elevation law with its floor; with the
 * key off the family keeps an identity transition and no process noise; the producer never arms it, its derived
 * consumer does.
 *
 * Suites @c UserPhaseColour and @c UserPhaseColourNetwork are owned solely by this file.
 */

#include <gtest/gtest.h>

#include "filter/KalmanFilter.hpp"
#include "filter/StateManager.hpp"
#include "model/PppModel.hpp"
#include "products/ProductParser.hpp"
#include "rinex/RinexParser.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include "support/TestTempDir.hpp"
#include "config/NetworkConfigTypes.hpp"

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

constexpr double kDt = 30.0;
constexpr double kPi = 3.14159265358979323846;

fs::path writeConfig(const std::string& tag, const std::string& body) {
    const fs::path p = gnss_test::tempDir() / ("upc_" + tag + ".json");
    std::ofstream f(p);
    f << body;
    return p;
}

/// A single-receiver uncombined GPS configuration with the user's state on or off.  The single-receiver loader does not
/// read the network section, so the law is the loaded configuration's (the defaults 5 mm, 300 s, 20 degrees); the tests
/// read it from there.
std::string userConfig(bool on) {
    return std::string(R"({
        "processing": {"mode": "PPP", "uncombined_enabled": true, "active_systems": ["GPS"]},
        "estimation": {"estimate_velocity": false, "estimate_ifb": false, "phase_colour_state": )")
        + (on ? "true" : "false") + R"(}
    })";
}

class UserPhaseColour : public ::testing::Test {
protected:
    LogManager log;
    GnssConfig config;
    std::unique_ptr<ProductParser> products;
    std::unique_ptr<RinexParser> rinex;
    std::unique_ptr<StateManager> states;
    std::unique_ptr<PppModel> ppp;
    std::unique_ptr<KalmanFilter> kf;

    void load(bool on) {
        const fs::path p = writeConfig(::testing::UnitTest::GetInstance()->current_test_info()->name(), userConfig(on));
        ASSERT_TRUE(config.loadFromJson(p, log));
        std::error_code ec;
        fs::remove(p, ec);
        products = std::make_unique<ProductParser>(config, log);
        rinex = std::make_unique<RinexParser>(config, log, *products);
        states = std::make_unique<StateManager>(5, log, config);
        ppp = std::make_unique<PppModel>(config, *products, log, *rinex);
        kf = std::make_unique<KalmanFilter>(*states, config, log, *ppp);
    }
    double zen() const { return config.getNetworkConfig().phase_colour_sigma_zen_m; }
    double tau() const { return config.getNetworkConfig().phase_colour_tau_s; }
    double floorDeg() const { return config.getNetworkConfig().phase_colour_elev_floor_deg; }
    double sigmaAt(double el_deg) const { return zen() / std::sin(std::max(el_deg, floorDeg()) * kPi / 180.0); }
    int born(const std::string& sat, double el_deg, double x0, double var0) {
        const int i = static_cast<int>(states->addPhaseColourState(sat, var0));
        states->setPhaseColourElevation(sat, el_deg);
        Eigen::VectorXd x = states->getStateVector();
        x(i) = x0;
        states->setStateVector(x);
        return i;
    }
    double x(int i) const { return states->getStateVector()(i); }
    double var(int i) const { return states->getCovariance()(i, i); }
};

} // namespace

TEST_F(UserPhaseColour, PredictDecaysTheEstimateAndReturnsTheVarianceFromBothSides) {
    load(true);
    ASSERT_TRUE(config.userPhaseColourState());
    const double s2 = sigmaAt(30.0) * sigmaAt(30.0);
    const int lo = born("G01", 30.0, 0.010, 0.0);        // below the stationary variance
    const int hi = born("G02", 30.0, -0.020, 4.0 * s2);  // above it
    const double rho = std::exp(-kDt / tau());
    for (int k = 1; k <= 10; ++k) {
        kf->predict(kDt);
        const double r2k = std::pow(rho, 2 * k);
        EXPECT_NEAR(x(lo), 0.010 * std::pow(rho, k), 1e-15) << k;
        EXPECT_NEAR(x(hi), -0.020 * std::pow(rho, k), 1e-15) << k;
        EXPECT_NEAR(var(lo), s2 * (1.0 - r2k), 1e-15) << k;          // rises to sigma^2
        EXPECT_NEAR(var(hi), s2 + 3.0 * s2 * r2k, 1e-15) << k;       // falls to sigma^2
        EXPECT_LT(var(lo), s2);
        EXPECT_GT(var(hi), s2);
    }
}

TEST_F(UserPhaseColour, TheStationaryVarianceFollowsTheElevationOfTheEpoch) {
    load(true);
    const int i = born("G05", 25.0, 0.0, sigmaAt(25.0) * sigmaAt(25.0));
    states->setPhaseColourElevation("G05", 70.0);   // the pass climbs
    for (int k = 0; k < 200; ++k) kf->predict(kDt);
    EXPECT_NEAR(var(i), sigmaAt(70.0) * sigmaAt(70.0), 1e-12);
}

TEST_F(UserPhaseColour, TheElevationLawHasItsFloorAndAZenithFallback) {
    load(true);
    EXPECT_NEAR(states->phaseColourStationaryStd(90.0), zen(), 1e-15);
    EXPECT_NEAR(states->phaseColourStationaryStd(floorDeg()), zen() / std::sin(floorDeg() * kPi / 180.0), 1e-15);
    EXPECT_NEAR(states->phaseColourStationaryStd(floorDeg() - 10.0), states->phaseColourStationaryStd(floorDeg()), 1e-15);
    EXPECT_NEAR(states->phaseColourStationaryStd(std::nan("")), zen(), 1e-15);
}

TEST_F(UserPhaseColour, WithTheKeyOffTheFamilyHasNoDecayAndNoNoise) {
    load(false);
    ASSERT_FALSE(config.userPhaseColourState());
    const int i = born("G01", 30.0, 0.010, 1e-4);
    const Eigen::MatrixXd F = states->getTransitionMatrix(kDt);
    const Eigen::MatrixXd Q = states->getProcessNoiseMatrix(kDt);
    EXPECT_EQ(F(i, i), 1.0);
    EXPECT_EQ(Q(i, i), 0.0);
}

TEST(UserPhaseColourNetwork, TheProducerNeverArmsItItsConsumerDoes) {
    LogManager log;
    const fs::path p = writeConfig("net", R"({
        "processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS"], "signal_priorities": {"GPS": "WC"}},
        "estimation": {"phase_colour_state": true},
        "network": {"clock_datum_station": "AAAA", "stations": [
            {"name": "AAAA", "position_ecef": [-2493304.99, -4655214.79, 3565497.67]},
            {"name": "BBBB", "position_ecef": [-2281621.75, -1453585.08, 5756964.89]}]}
    })");
    GnssConfig cfg;
    ASSERT_TRUE(cfg.loadFromJson(p, log));
    std::error_code ec;
    fs::remove(p, ec);
    EXPECT_TRUE(cfg.getEstimationPhaseColourState());
    EXPECT_FALSE(cfg.userPhaseColourState());
    EXPECT_TRUE(cfg.deriveClosedLoopConsumerConfig().userPhaseColourState());
}
