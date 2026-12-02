/**
 * @file test_receiver_bias_stand_in.cpp
 * @brief The receiver code-bias reference that stands when no product names one (card GL5U, U2;
 *        measurement/ReceiverBias): without a clock-reference pair and with the key off no code
 *        signal has a receiver column (today); with the key on only a band outside the
 *        constellation's primary bands gets its IFB column (GPS C5Q, C5X), the pair's own bands
 *        none (no DCB, so a dual-frequency receiver is unchanged); a product pair, when present,
 *        keeps today's columns and the stand-in is not used.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "measurement/ReceiverBias.hpp"
#include "support/ModelStack.hpp"

#include <cmath>
#include <string>

using namespace GnssProcessor;

namespace {
bool hasColumn(const ReceiverBiasEntry& e) { return e.has_key && std::isfinite(e.coefficient); }
}

TEST(ReceiverBiasStandIn, WithoutAProductPairAndWithTheKeyOffNoSignalHasAColumn) {
    LogManager log;
    gnss_test::ModelStack ms;
    ASSERT_TRUE(ms.load(log, "rbsi_off", "ppp-rtk", "", R"(, "receiver_code_bias_stand_in": false)", false));
    const ReceiverBiasResolver rb(ms.config, *ms.ppp, log);
    const ClockRefMap none;
    EXPECT_FALSE(rb.referenceBandDigits(System::GPS, none).has_value());
    for (const char* c : { "C1C", "C2W", "C5Q" })
        EXPECT_FALSE(hasColumn(rb.resolveReceiverBias(c, System::GPS, "G01", none))) << c;
}

TEST(ReceiverBiasStandIn, TheStandInPairGivesOnlyTheThirdBandAColumn) {
    LogManager log;
    gnss_test::ModelStack ms;
    ASSERT_TRUE(ms.load(log, "rbsi_on", "ppp-rtk", "", R"(, "receiver_code_bias_stand_in": true)", false));
    const ReceiverBiasResolver rb(ms.config, *ms.ppp, log);
    const ClockRefMap none;
    const auto pair = rb.referenceBandDigits(System::GPS, none);
    ASSERT_TRUE(pair.has_value());
    EXPECT_EQ(pair->first, '1');
    EXPECT_EQ(pair->second, '2');
    EXPECT_FALSE(pair->from_product);
    EXPECT_FALSE(hasColumn(rb.resolveReceiverBias("C1C", System::GPS, "G01", none)));   // no DCB column
    EXPECT_FALSE(hasColumn(rb.resolveReceiverBias("C2W", System::GPS, "G01", none)));
    const ReceiverBiasEntry q = rb.resolveReceiverBias("C5Q", System::GPS, "G01", none);
    const ReceiverBiasEntry x = rb.resolveReceiverBias("C5X", System::GPS, "G01", none);
    ASSERT_TRUE(hasColumn(q));
    EXPECT_EQ(q.state_key, "GPS_IFB5");
    EXPECT_DOUBLE_EQ(q.coefficient, 1.0);
    EXPECT_EQ(x.state_key, q.state_key);   // one band, one column
    // Galileo's primary pair is E1/E5a: its band 5 is a reference band and gets no column.
    EXPECT_FALSE(hasColumn(rb.resolveReceiverBias("C5Q", System::Galileo, "E01", none)));
}

TEST(ReceiverBiasStandIn, AProductPairKeepsTodaysColumns) {
    LogManager log;
    gnss_test::ModelStack ms;
    ASSERT_TRUE(ms.load(log, "rbsi_prod", "ppp-rtk", "", R"(, "receiver_code_bias_stand_in": true)", false));
    const ReceiverBiasResolver rb(ms.config, *ms.ppp, log);
    ClockRefMap refs;
    refs['G'] = ClockRefSignals{ "C1W", "C2W" };
    const auto pair = rb.referenceBandDigits(System::GPS, refs);
    ASSERT_TRUE(pair.has_value());
    EXPECT_TRUE(pair->from_product);
    const ReceiverBiasEntry c1 = rb.resolveReceiverBias("C1C", System::GPS, "G01", refs);
    ASSERT_TRUE(hasColumn(c1));
    EXPECT_EQ(c1.state_key, "GPS_DCB");   // the product pair's DCB column, as without the key
}
