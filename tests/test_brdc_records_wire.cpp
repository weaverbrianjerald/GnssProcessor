/**
 * @file test_brdc_records_wire.cpp
 * @brief The broadcast records of a stamped-clock wire: the navigation file a native broadcast clock S line names
 *        and the stamped-clock wire declaration of the correction store.
 */

#include <gtest/gtest.h>

#include "products/NetworkProductIO.hpp"
#include "products/SsrCorrectionStore.hpp"

#include <string>

using namespace GnssProcessor;

TEST(BrdcRecordsWire, TheNavigationFileANativeBroadcastClockNames) {
    EXPECT_EQ(nbpNavigationName("sp3+brdc:COD0OPSULT_2026316.SP3|BRDC00IGS_R_20263160000_01D_MN.rnx|ttom"),
              "BRDC00IGS_R_20263160000_01D_MN.rnx");
    EXPECT_EQ(nbpNavigationName("sp3+brdc:?|BRDC.rnx|ttom"), "BRDC.rnx");
    EXPECT_EQ(nbpNavigationName("sp3+brdc:A.SP3|B.rnx"), "B.rnx");
    EXPECT_EQ(nbpNavigationName("sp3+brdc:A.SP3"), "");
    EXPECT_EQ(nbpNavigationName("brdc:BRDC.rnx"), "");
    EXPECT_EQ(nbpNavigationName(""), "");
}

TEST(BrdcRecordsWire, TheStampedClockWireCoversBothBroadcastWires) {
    SsrCorrectionStore s;
    EXPECT_FALSE(s.stampedClockWire());
    s.setStampedClockWire(true);
    EXPECT_TRUE(s.stampedClockWire());
    EXPECT_FALSE(s.broadcastReferencedWire());   // the orbit does not follow the record on this wire
    s.clear();
    EXPECT_TRUE(s.stampedClockWire());           // a declaration, kept across clear()
    s.setStampedClockWire(false);
    EXPECT_FALSE(s.stampedClockWire());

    SsrCorrectionStore b;
    b.setBroadcastReferencedWire(true);          // the broadcast orbit and clock wire stamps the clock too
    EXPECT_TRUE(b.stampedClockWire());
}
