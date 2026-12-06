/**
 * @file test_user_colour_dose.cpp
 * @brief Unit tests for the user's phase-colour dose keys (@c network.closed_loop.user_colour_sigma_zen_m,
 *        @c user_colour_tau_s, @c user_colour_elev_floor_deg) and their getters on @c GnssConfig.
 *
 * Unset, every user reads the network's colour keys exactly as before (the getters return the network values on
 * the producer and on its derived consumer, the column text is unchanged).  Set, only the derived consumer
 * (@c deriveClosedLoopConsumerConfig, the configuration of the built-in user and of the replay user) reads the
 * user's value: its stationary sigma and its transition, while the producer's configuration and the network
 * section of both stay as loaded.  A set value out of range is refused at load.
 *
 * Suite @c UserColourDose is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "filter/StateManager.hpp"
#include "logging/LogManager.hpp"
#include "support/TestTempDir.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

constexpr double kPi = 3.14159265358979323846;

/// A loadable network posture with the network's colour state and the user's state armed, the network dose at
/// 5 mm / 300 s / 20 deg, and @p dose_keys (a JSON fragment of the closed-loop section, may be empty).
std::string posture(const std::string& dose_keys) {
    return R"({
        "processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS", "Galileo"],
                       "signal_priorities": {"GPS": "WC", "Galileo": "CB"}},
        "estimation": {"phase_colour_state": true},
        "network": {
            "clock_datum_station": "AAAA",
            "ambiguity_vehicle": "float_kf",
            "phase_leveling": true,
            "carry_conditional_coupling": true,
            "shared_carry_full_cov": true,
            "phase_colour_state": true,
            "phase_colour_sigma_zen_m": 0.005,
            "phase_colour_tau_s": 300.0,
            "phase_colour_elev_floor_deg": 20.0,
            "closed_loop": {"enable": false)" + (dose_keys.empty() ? std::string() : ", " + dose_keys) + R"(},
            "stations": [
                {"name": "AAAA", "position_ecef": [-2493304.99, -4655214.79, 3565497.67]},
                {"name": "BBBB", "position_ecef": [-2281621.75, -1453585.08, 5756964.89]}
            ]
        }
    })";
}

class UserColourDose : public ::testing::Test {
protected:
    LogManager log;

    /// Load @ref posture with @p dose_keys into @p cfg; false on a refusal (thrown or returned).
    bool load(const std::string& dose_keys, GnssConfig& cfg) {
        const fs::path p = gnss_test::tempDir()
            / ("ucd_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()) + ".json");
        {
            std::ofstream f(p);
            f << posture(dose_keys);
        }
        bool ok = false;
        try {
            ok = cfg.loadFromJson(p, log);
        } catch (const std::exception&) {
            ok = false;
        }
        std::error_code ec;
        fs::remove(p, ec);
        return ok;
    }

    /// The user state's transition coefficient over @p dt for one satellite under @p cfg.
    double rho(const GnssConfig& cfg, double dt) {
        StateManager states(5, log, cfg);
        const auto idx = static_cast<Eigen::Index>(states.addPhaseColourState("G01", 1e-6));
        states.setPhaseColourElevation("G01", 30.0);
        return states.getTransitionMatrix(dt)(idx, idx);
    }
};

}  // namespace

TEST_F(UserColourDose, UnsetEveryUserReadsTheNetworkKeys) {
    EXPECT_LT(ClosedLoopConfig{}.user_colour_sigma_zen_m, 0.0);
    EXPECT_LT(ClosedLoopConfig{}.user_colour_tau_s, 0.0);
    EXPECT_LT(ClosedLoopConfig{}.user_colour_elev_floor_deg, 0.0);
    GnssConfig producer;
    ASSERT_TRUE(load("", producer));
    const GnssConfig consumer = producer.deriveClosedLoopConsumerConfig();
    for (const GnssConfig* c : std::initializer_list<const GnssConfig*>{&producer, &consumer}) {
        EXPECT_DOUBLE_EQ(c->userColourSigmaZenM(), c->getNetworkConfig().phase_colour_sigma_zen_m);
        EXPECT_DOUBLE_EQ(c->userColourTauS(), c->getNetworkConfig().phase_colour_tau_s);
        EXPECT_DOUBLE_EQ(c->userColourElevFloorDeg(), c->getNetworkConfig().phase_colour_elev_floor_deg);
        EXPECT_TRUE(c->userColourDoseSource().empty());
    }
    // The column text of the user's state names the network dose with no suffix (today's text).
    EXPECT_EQ(consumer.phaseColourColumnText(),
              "the user's Gauss-Markov state (estimation.phase_colour_state): sigma 5.0 mm / sin(max(e, 20 deg)), "
              "tau 300 s");
    EXPECT_NEAR(rho(consumer, 30.0), std::exp(-30.0 / 300.0), 1e-15);
}

TEST_F(UserColourDose, SetOnlyTheDerivedConsumerReadsTheUserDose) {
    GnssConfig producer;
    ASSERT_TRUE(load(R"("user_colour_sigma_zen_m": 0.0041, "user_colour_tau_s": 171.0,
                        "user_colour_elev_floor_deg": 0.0)", producer));
    const ClosedLoopConfig& cl = producer.getNetworkConfig().closed_loop;
    EXPECT_DOUBLE_EQ(cl.user_colour_sigma_zen_m, 0.0041);
    EXPECT_DOUBLE_EQ(cl.user_colour_tau_s, 171.0);
    EXPECT_DOUBLE_EQ(cl.user_colour_elev_floor_deg, 0.0);

    // The producer keeps the network dose.
    EXPECT_DOUBLE_EQ(producer.userColourSigmaZenM(), 0.005);
    EXPECT_DOUBLE_EQ(producer.userColourTauS(), 300.0);
    EXPECT_DOUBLE_EQ(producer.userColourElevFloorDeg(), 20.0);

    const GnssConfig consumer = producer.deriveClosedLoopConsumerConfig();
    EXPECT_DOUBLE_EQ(consumer.userColourSigmaZenM(), 0.0041);
    EXPECT_DOUBLE_EQ(consumer.userColourTauS(), 171.0);
    EXPECT_DOUBLE_EQ(consumer.userColourElevFloorDeg(), 0.0);
    // The network section of the consumer is not rewritten: the network key's column keeps its own sigma.
    EXPECT_DOUBLE_EQ(consumer.getNetworkConfig().phase_colour_sigma_zen_m, 0.005);
    EXPECT_DOUBLE_EQ(consumer.getNetworkConfig().phase_colour_tau_s, 300.0);
    EXPECT_NE(consumer.userColourDoseSource().find("user_colour_tau_s"), std::string::npos);

    // The user's filter: stationary sigma at 10 deg (below the network floor, above the user's) and the transition.
    StateManager states(5, log, consumer);
    EXPECT_NEAR(states.phaseColourStationaryStd(10.0), 0.0041 / std::sin(10.0 * kPi / 180.0), 1e-12);
    EXPECT_NEAR(rho(consumer, 30.0), std::exp(-30.0 / 171.0), 1e-15);
    StateManager producer_states(5, log, producer);
    EXPECT_NEAR(producer_states.phaseColourStationaryStd(10.0), 0.005 / std::sin(20.0 * kPi / 180.0), 1e-12);
}

TEST_F(UserColourDose, OneKeySetTheOthersFollowTheNetwork) {
    GnssConfig producer;
    ASSERT_TRUE(load(R"("user_colour_tau_s": 600.0)", producer));
    const GnssConfig consumer = producer.deriveClosedLoopConsumerConfig();
    EXPECT_DOUBLE_EQ(consumer.userColourTauS(), 600.0);
    EXPECT_DOUBLE_EQ(consumer.userColourSigmaZenM(), 0.005);
    EXPECT_DOUBLE_EQ(consumer.userColourElevFloorDeg(), 20.0);
}

TEST_F(UserColourDose, RefusesAValueOutOfRange) {
    GnssConfig c1, c2, c3, c4, c5;
    EXPECT_FALSE(load(R"("user_colour_sigma_zen_m": 0.0)", c1));
    EXPECT_FALSE(load(R"("user_colour_tau_s": -5.0)", c2));
    EXPECT_FALSE(load(R"("user_colour_elev_floor_deg": 90.0)", c3));
    EXPECT_FALSE(load(R"("user_colour_elev_floor_deg": -1.0)", c4));
    EXPECT_FALSE(load(R"("user_colour_tau_s": "long")", c5));
}
