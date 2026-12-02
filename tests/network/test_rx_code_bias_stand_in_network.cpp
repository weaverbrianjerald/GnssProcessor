/**
 * @file test_rx_code_bias_stand_in_network.cpp
 * @brief The receiver code-bias reference that stands without a product pair, on the network path
 *        (estimation.receiver_code_bias_stand_in; the rule: ReceiverBiasResolver::referenceBandDigits, its own
 *        suite ReceiverBiasStandIn).
 *
 * A network configuration reads the key with the rest of the estimation section, and a built-in consumer
 * derived from it inherits the key (one key arms the producer and its built-in user together).
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "../support/TestTempDir.hpp"

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

/// A two-station GPS network configuration with @p estimation extra members (each starting with a comma).
std::string configText(const std::string& estimation) {
    return std::string("{\n")
        + "  \"processing\": {\n"
          "    \"mode\": \"ppp-rtk-network\",\n"
          "    \"active_systems\": [ \"GPS\" ],\n"
          "    \"signal_priorities\": { \"GPS\": \"WCQ\" }\n"
          "  },\n"
          "  \"estimation\": { \"estimate_ifb\": true" + estimation + " },\n"
          "  \"network\": {\n"
          "    \"clock_datum_station\": \"AAAA\",\n"
          "    \"stations\": [\n"
          "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
          "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
          "    ]\n"
          "  }\n"
          "}\n";
}

/// A loaded network configuration (the file removed after the load).
struct Loaded {
    LogManager log;
    GnssConfig cfg;
    bool       ok{false};
    Loaded(const std::string& tag, const std::string& estimation) {
        const fs::path p = gnss_test::tempDir() / ("rxcbsi_net_" + tag + ".json");
        {
            std::ofstream f(p);
            f << configText(estimation);
        }
        ok = cfg.loadFromJson(p, log);
        std::error_code ec;
        fs::remove(p, ec);
    }
};

}  // namespace

TEST(RxCodeBiasStandInNetwork, DefaultOffAndParsedOnTheNetworkPath) {
    Loaded off("off", "");
    ASSERT_TRUE(off.ok);
    EXPECT_FALSE(off.cfg.getReceiverCodeBiasStandIn());
    Loaded on("on", ", \"receiver_code_bias_stand_in\": true");
    ASSERT_TRUE(on.ok);
    EXPECT_TRUE(on.cfg.getReceiverCodeBiasStandIn());
}

TEST(RxCodeBiasStandInNetwork, TheBuiltInConsumerInheritsTheKey) {
    Loaded on("derive", ", \"receiver_code_bias_stand_in\": true");
    ASSERT_TRUE(on.ok);
    EXPECT_TRUE(on.cfg.deriveClosedLoopConsumerConfig().getReceiverCodeBiasStandIn());
    Loaded off("derive_off", "");
    ASSERT_TRUE(off.ok);
    EXPECT_FALSE(off.cfg.deriveClosedLoopConsumerConfig().getReceiverCodeBiasStandIn());
}
