/**
 * @file test_brdc_toc_feed.cpp
 * @brief The broadcast feed by toc (products/BrdcTocFeed.hpp): the rule by which the brdc_rts network fills its
 *        ephemeris store, which a consumer replaying its product must repeat.
 *
 * Pinned here: records are staged stably by toc with unnamed records dropped; a feed inserts exactly the records
 * whose toc the epoch has reached; of two records of one satellite with one toc, the store keeps the later in file
 * order (the IGS merged files put a Galileo I/NAV record after the F/NAV record of the same toc, and their clocks
 * differ by the group delay difference).
 */
#include <gtest/gtest.h>

#include "products/BrdcTocFeed.hpp"
#include "products/LiveEphemerisStore.hpp"

#include <string>
#include <vector>

namespace GnssProcessor {
namespace {

constexpr int kWeek = 2420;

/// A healthy Galileo record with a plausible orbit; only the satellite, IODnav, toc and af0 vary between tests.
BroadcastEphemeris galRecord(const std::string& sat, int iode, double toc_tow, double af0) {
    BroadcastEphemeris eph;
    eph.satellite = sat;
    eph.system    = System::Galileo;
    eph.iode      = iode;
    KeplerianEphemeris& k = eph.kepler;
    k.toe = GnssTime{kWeek, toc_tow};
    k.toc = GnssTime{kWeek, toc_tow};
    k.sqrt_a = 5440.607572555542;
    k.e      = 0.0004;
    k.i0     = 0.97;
    k.af0    = af0;
    return eph;
}

double gps(double tow) { return kWeek * 604800.0 + tow; }

TEST(BrdcTocFeedTest, StagesStablyByTocAndDropsUnnamedRecords) {
    std::vector<BroadcastEphemeris> nav;
    nav.push_back(galRecord("E04", 50, 1200.0, 1e-4));
    nav.push_back(galRecord("E05", 60, 600.0, 2e-4));
    nav.push_back(galRecord("", 61, 0.0, 3e-4));
    nav.push_back(galRecord("E04", 49, 600.0, 4e-4));
    const BrdcTocFeed f = BrdcTocFeed::fromRecords(nav);
    ASSERT_EQ(f.staged.size(), 3u);
    EXPECT_EQ(f.staged[0].satellite, "E05");   // toc 600, first in file order
    EXPECT_EQ(f.staged[1].satellite, "E04");   // toc 600, second in file order
    EXPECT_EQ(f.staged[1].iode, 49);
    EXPECT_EQ(f.staged[2].iode, 50);           // toc 1200
    EXPECT_EQ(f.cursor, 0u);
}

TEST(BrdcTocFeedTest, FeedsTheReachedRecordsAndKeepsTheLaterOfOneToc) {
    auto& store = LiveEphemerisStore::getInstance();
    const double af0_fnav = 1.0e-4;
    const double af0_inav = af0_fnav + 1.0e-9;   // about 0.3 m apart, the size the IGS files show

    // F/NAV alone: the clock the store gives at the toc.
    store.clear();
    BrdcTocFeed only_f = BrdcTocFeed::fromRecords({galRecord("E04", 50, 1200.0, af0_fnav)});
    ASSERT_EQ(only_f.feed(store, gps(1200.0)), 1u);
    const auto c_f = store.computeSatelliteClock("E04", GnssTime{kWeek, 1200.0});
    ASSERT_TRUE(c_f.has_value());

    // F/NAV then I/NAV of the same toc, then the next IODnav: nothing before the toc, both at it, the next later.
    store.clear();
    BrdcTocFeed f = BrdcTocFeed::fromRecords({galRecord("E04", 50, 1200.0, af0_fnav),
                                              galRecord("E04", 50, 1200.0, af0_inav),
                                              galRecord("E04", 51, 1800.0, af0_inav)});
    EXPECT_EQ(f.feed(store, gps(1199.0)), 0u);
    EXPECT_EQ(f.feed(store, gps(1200.0)), 2u);
    const auto c_both = store.computeSatelliteClock("E04", GnssTime{kWeek, 1200.0});
    ASSERT_TRUE(c_both.has_value());
    EXPECT_NEAR(c_both->bias - c_f->bias, 1.0e-9, 1.0e-15);   // the I/NAV record, the later in file order, stays
    EXPECT_EQ(f.feed(store, gps(1799.0)), 0u);
    EXPECT_EQ(f.feed(store, gps(1800.0)), 1u);
    EXPECT_EQ(f.cursor, f.staged.size());
    EXPECT_EQ(f.feed(store, gps(9999.0)), 0u);
    store.clear();
}

} // namespace
} // namespace GnssProcessor
