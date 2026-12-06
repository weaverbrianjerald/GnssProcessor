/**
 * @file test_user_colour_column_gate.cpp
 * @brief Unit tests for the one predicate of the phase-colour column (@c GnssConfig::phaseColourColumnArmed) and the
 *        key @c network.closed_loop.user_colour_own_key_only.
 *
 * The predicate is read by the three gates of the column (the family's birth gate in @c StateManager, the
 * required-state census of @c MeasurementModel and the observation equation's term).  Without the key it equals the
 * former inline test <tt>network.phase_colour_state || userPhaseColourState()</tt> on the producer and on its derived
 * consumer; with the key the derived consumer arms a column only under @c estimation.phase_colour_state, and the
 * producer's own configuration is unchanged.  The birth gate is read through @c StateManager::familiesAsArmed.
 *
 * Suite @c UserColourColumnGate is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "filter/StateManager.hpp"
#include "logging/LogManager.hpp"
#include "support/TestTempDir.hpp"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

/// A loadable network posture (the phase-colour key's interlocks: float vehicle, phase leveling, conditional coupling)
/// with the two colour keys and the new key as given.
std::string networkPosture(bool network_key, bool user_key, bool own_key_only) {
    const auto b = [](bool v) { return std::string(v ? "true" : "false"); };
    return R"({
        "processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS", "Galileo"],
                       "signal_priorities": {"GPS": "WC", "Galileo": "CB"}},
        "estimation": {"phase_colour_state": )" + b(user_key) + R"(},
        "network": {
            "clock_datum_station": "AAAA",
            "ambiguity_vehicle": "float_kf",
            "phase_leveling": true,
            "carry_conditional_coupling": true,
            "shared_carry_full_cov": true,
            "phase_colour_state": )" + b(network_key) + R"(,
            "phase_colour_sigma_zen_m": 0.0022,
            "closed_loop": {"enable": false, "user_colour_own_key_only": )" + b(own_key_only) + R"(},
            "stations": [
                {"name": "AAAA", "position_ecef": [-2493304.99, -4655214.79, 3565497.67]},
                {"name": "BBBB", "position_ecef": [-2281621.75, -1453585.08, 5756964.89]}
            ]
        }
    })";
}

class UserColourColumnGate : public ::testing::Test {
protected:
    LogManager log;

    GnssConfig load(bool network_key, bool user_key, bool own_key_only) {
        const fs::path p = gnss_test::tempDir()
            / ("ucg_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()) + "_"
               + (network_key ? "n" : "x") + (user_key ? "u" : "x") + (own_key_only ? "o" : "x") + ".json");
        {
            std::ofstream f(p);
            f << networkPosture(network_key, user_key, own_key_only);
        }
        GnssConfig cfg;
        EXPECT_TRUE(cfg.loadFromJson(p, log));
        std::error_code ec;
        fs::remove(p, ec);
        return cfg;
    }

    /// The phase-colour family's "born" verdict as StateManager prints it (the birth gate).
    bool familyBorn(const GnssConfig& cfg) {
        StateManager states(5, log, cfg);
        for (const std::string& line : states.familiesAsArmed())
            if (line.find("phase colour:") != std::string::npos)
                return line.find(" born yes ") != std::string::npos;
        ADD_FAILURE() << "no phase colour line in familiesAsArmed";
        return false;
    }
};

} // namespace

TEST_F(UserColourColumnGate, TheKeyIsReadIntoTheClosedLoopSectionAndDefaultsOff) {
    EXPECT_FALSE(load(true, false, false).getNetworkConfig().closed_loop.user_colour_own_key_only);
    EXPECT_TRUE(load(true, false, true).getNetworkConfig().closed_loop.user_colour_own_key_only);
    EXPECT_FALSE(ClosedLoopConfig{}.user_colour_own_key_only);
}

TEST_F(UserColourColumnGate, UnsetThePredicateEqualsTheFormerGatesOnProducerAndConsumer) {
    for (const bool nk : {false, true})
        for (const bool uk : {false, true}) {
            const GnssConfig producer = load(nk, uk, false);
            const GnssConfig consumer = producer.deriveClosedLoopConsumerConfig();
            for (const GnssConfig* c : {&producer, &consumer}) {
                const bool former = c->getNetworkConfig().phase_colour_state || c->userPhaseColourState();
                EXPECT_EQ(c->phaseColourColumnArmed(), former) << "network " << nk << " user " << uk;
                EXPECT_EQ(familyBorn(*c), former) << "network " << nk << " user " << uk;
                EXPECT_FALSE(c->userColourOwnKeyOnly());
            }
            // Today's consumer carries a column whenever either key is set.
            EXPECT_EQ(consumer.phaseColourColumnArmed(), nk || uk);
        }
}

TEST_F(UserColourColumnGate, SetTheNetworkKeyArmsNoColumnAtTheUserAndTheUserKeyStillDoes) {
    const GnssConfig net_only = load(true, false, true).deriveClosedLoopConsumerConfig();
    EXPECT_TRUE(net_only.userColourOwnKeyOnly());
    EXPECT_TRUE(net_only.getNetworkConfig().phase_colour_state);
    EXPECT_FALSE(net_only.phaseColourColumnArmed());
    EXPECT_FALSE(familyBorn(net_only));

    const GnssConfig both = load(true, true, true).deriveClosedLoopConsumerConfig();
    EXPECT_TRUE(both.userPhaseColourState());
    EXPECT_TRUE(both.phaseColourColumnArmed());
    EXPECT_TRUE(familyBorn(both));

    const GnssConfig user_only = load(false, true, true).deriveClosedLoopConsumerConfig();
    EXPECT_TRUE(user_only.phaseColourColumnArmed());
    EXPECT_TRUE(familyBorn(user_only));

    EXPECT_FALSE(load(false, false, true).deriveClosedLoopConsumerConfig().phaseColourColumnArmed());
}

TEST_F(UserColourColumnGate, TheProducerPathIsUnchangedByTheKey) {
    for (const bool nk : {false, true})
        for (const bool uk : {false, true}) {
            const GnssConfig off = load(nk, uk, false);
            const GnssConfig on = load(nk, uk, true);
            EXPECT_FALSE(on.userColourOwnKeyOnly());
            EXPECT_FALSE(on.userPhaseColourState());   // the producer never carries the user's state
            EXPECT_EQ(on.phaseColourColumnArmed(), off.phaseColourColumnArmed());
            EXPECT_EQ(on.phaseColourColumnArmed(), nk);
            EXPECT_EQ(familyBorn(on), familyBorn(off));
        }
}

TEST_F(UserColourColumnGate, TheTextNamesTheColumnTheUserCarries) {
    EXPECT_EQ(load(false, false, false).deriveClosedLoopConsumerConfig().phaseColourColumnText(), "none");
    EXPECT_NE(load(true, false, false).deriveClosedLoopConsumerConfig().phaseColourColumnText().find(
                  "constant column (network.phase_colour_state): sigma 2.2 mm"), std::string::npos);
    EXPECT_NE(load(true, false, true).deriveClosedLoopConsumerConfig().phaseColourColumnText().find(
                  "none (network.phase_colour_state true"), std::string::npos);
    EXPECT_NE(load(true, true, true).deriveClosedLoopConsumerConfig().phaseColourColumnText().find(
                  "the user's Gauss-Markov state"), std::string::npos);
}
