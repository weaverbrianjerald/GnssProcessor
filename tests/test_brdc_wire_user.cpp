/**
 * @file test_brdc_wire_user.cpp
 * @brief The user of a broadcast-referenced network wire (S line "brdc:<nav>", a network on the broadcast orbit and
 *        clock): one Galileo message, the orbit pinned to the clock's stamped record, a satellite whose stamped record
 *        is not held left out, and the S line naming the Galileo source.
 *
 * Each correction of such a wire refers to the broadcast record the network evaluated.  A receiver's ephemeris store
 * runs ahead of the network (it already holds the next record) or behind it (it does not yet hold the record the
 * network has cut over to).  Ahead, the stamped record is the store's previous one: the clock gate finds it, and the
 * orbit must be pinned to it too, or the orbit is the next record's.  Behind, the store does not hold it: the clock
 * gate fails and the satellite would keep the bare broadcast clock, so the rule leaves it out until the record arrives.
 *
 * The network of such a wire may feed its store at each record's transmission time plus a switch delay; its user then
 * feeds at the transmission time plus its own lag and keeps a third record, so below the switch delay it holds every
 * record the network stamps and above it the leave-out rule acts (the cut-over cases at the end).
 *
 * The stores are process-wide singletons (the ephemeris store) or owned here (the SSR store); every case clears the
 * ephemeris store and resets its Galileo source and its third-record setting before and after use.
 */
#include <gtest/gtest.h>

#include "corrections/GnssCorrections.hpp"
#include "logging/LogManager.hpp"
#include "products/BrdcRecordFeed.hpp"
#include "products/LiveEphemerisStore.hpp"
#include "products/NetworkProductIO.hpp"
#include "products/ProductTypes.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "realtime/StampedRecordGate.hpp"
#include "rtcm/RtcmTypes.hpp"
#include "support/TestTempDir.hpp"

#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace GnssProcessor {
namespace {

constexpr int kWeek = 2420;

/// A healthy GPS record of G12 with a plausible orbit; toc = toe = @p toc_tow.
BroadcastEphemeris gpsRecord(int iode, double toc_tow, double af0) {
    BroadcastEphemeris eph;
    eph.satellite = "G12";
    eph.system    = System::GPS;
    eph.iode      = iode;
    KeplerianEphemeris& k = eph.kepler;
    k.toe    = GnssTime{kWeek, toc_tow};
    k.toc    = GnssTime{kWeek, toc_tow};
    k.sqrt_a = 5153.7;
    k.e      = 0.01;
    k.i0     = 0.96;
    k.m0     = 0.3;
    k.omega0 = 1.1;
    k.omega  = 0.4;
    k.af0    = af0;
    return eph;
}

/// A healthy Galileo record of E04 whose data-source word is @p data_source.
BroadcastEphemeris galRecord(int data_source, double toc_tow, double af0) {
    BroadcastEphemeris eph;
    eph.satellite   = "E04";
    eph.system      = System::Galileo;
    eph.iode        = 50;
    eph.data_source = data_source;
    KeplerianEphemeris& k = eph.kepler;
    k.toe    = GnssTime{kWeek, toc_tow};
    k.toc    = GnssTime{kWeek, toc_tow};
    k.sqrt_a = 5440.6;
    k.e      = 0.0004;
    k.i0     = 0.97;
    k.af0    = af0;
    return eph;
}

constexpr int kFnav = 0x102;   // F/NAV E5a-I, clock for (E5a, E1)
constexpr int kInav = 0x205;   // I/NAV E1-B and E5b-I, clock for (E5b, E1)

/// The network's clock record of G12 at @p t, stamped with broadcast record @p iode (a network clock: no orbit).
SsrClockCorrection networkClock(const GnssTime& t, int iode) {
    SsrClockCorrection clk;
    clk.sat           = "G12";
    clk.c0            = 0.05;
    clk.received_time = t;
    clk.epoch_time    = t;
    clk.iode          = iode;
    return clk;
}

/// The ephemeris store, emptied and back on every Galileo record, around each case.
class BrdcWireStores : public ::testing::Test {
protected:
    void SetUp() override { reset(); }
    void TearDown() override { reset(); }
    static void reset() {
        auto& s = LiveEphemerisStore::getInstance();
        s.clear();
        s.setGalileoSource(LiveEphemerisStore::GalileoNavSource::Any);
        s.setKeepEarlierRecord(false);
    }
    LiveEphemerisStore& eph() { return LiveEphemerisStore::getInstance(); }
};

// ---------------------------------------------------------------------------
// One Galileo message (item 4).
// ---------------------------------------------------------------------------

using BrdcWireGalileoSource = BrdcWireStores;

TEST_F(BrdcWireGalileoSource, FnavKeepsTheFnavRecordAndCountsTheRest) {
    const GnssTime t{kWeek, 1200.0};
    eph().setGalileoSource(LiveEphemerisStore::GalileoNavSource::FNav);
    eph().insert(galRecord(kFnav, 1200.0, 1.0e-4));
    eph().insert(galRecord(kInav, 1200.0, 1.0e-4 + 1.0e-9));   // later in file order, same toc: ignored
    eph().insert(galRecord(-1, 1200.0, 1.0e-4 + 2.0e-9));      // no data-source word (an RTCM decode): ignored
    const auto c = eph().computeSatelliteClock("E04", t);
    ASSERT_TRUE(c.has_value());
    EXPECT_NEAR(c->bias, 1.0e-4, 1.0e-15);                      // the F/NAV clock
    EXPECT_EQ(eph().galileoSourceRejected(), 2u);
    eph().insert(gpsRecord(40, 1200.0, 3.0e-4));                // GPS is not touched
    EXPECT_TRUE(eph().computeSatelliteClock("G12", t).has_value());
}

TEST_F(BrdcWireGalileoSource, AnyKeepsTheLaterRecordOfOneToc) {
    const GnssTime t{kWeek, 1200.0};
    eph().insert(galRecord(kFnav, 1200.0, 1.0e-4));
    eph().insert(galRecord(kInav, 1200.0, 1.0e-4 + 1.0e-9));
    const auto c = eph().computeSatelliteClock("E04", t);
    ASSERT_TRUE(c.has_value());
    EXPECT_NEAR(c->bias, 1.0e-4 + 1.0e-9, 1.0e-15);             // I/NAV, as before the setting existed
    EXPECT_EQ(eph().galileoSourceRejected(), 0u);
}

TEST_F(BrdcWireGalileoSource, TheSettingSurvivesClearAndTheRecognizer) {
    eph().setGalileoSource(LiveEphemerisStore::GalileoNavSource::FNav);
    eph().clear();
    EXPECT_EQ(eph().galileoSource(), LiveEphemerisStore::GalileoNavSource::FNav);
    EXPECT_TRUE(LiveEphemerisStore::isGalileoFnav(galRecord(kFnav, 0.0, 0.0)));
    EXPECT_FALSE(LiveEphemerisStore::isGalileoFnav(galRecord(kInav, 0.0, 0.0)));
    EXPECT_FALSE(LiveEphemerisStore::isGalileoFnav(galRecord(-1, 0.0, 0.0)));
    EXPECT_STREQ(LiveEphemerisStore::galileoSourceName(LiveEphemerisStore::GalileoNavSource::FNav), "fnav");
    EXPECT_STREQ(LiveEphemerisStore::galileoSourceName(LiveEphemerisStore::GalileoNavSource::Any), "any");
}

/// The first line of @p path that starts with @p prefix ("" when none).
std::string firstLine(const fs::path& path, const char* prefix) {
    std::ifstream f(path);
    std::string ln;
    while (std::getline(f, ln))
        if (ln.rfind(prefix, 0) == 0) return ln;
    return std::string{};
}

/// Write @p c with one epoch, read it back; @p text receives the file's S line and its legend line.
SbasisContract roundTrip(const SbasisContract& c, const std::string& name, std::string* s_line,
                         std::string* legend) {
    const fs::path p = gnss_test::tempDir() / name;
    std::error_code ec;
    fs::remove(p, ec);
    {
        NetworkProductWriter w(p.string(), c);
        EXPECT_TRUE(w.good());
        NetworkSolutionEpoch sol;
        sol.epoch_time = GnssTime{kWeek, 3600.0};
        NetworkSatSolution ns;
        ns.sat = "G12"; ns.has_clock = true; ns.clock_c0_m = 1.0;
        sol.sats.push_back(ns);
        w.write(sol);
    }
    bool ok = false;
    SbasisContract parsed;
    NetworkProductReader::read(p.string(), &parsed, &ok);
    EXPECT_TRUE(ok);
    *s_line = firstLine(p, "S,");
    *legend = firstLine(p, "# S,");
    return parsed;
}

TEST(BrdcWireSLine, TheGalileoSourceRoundTripsAndIsAbsentWhenUnset) {
    SbasisContract c;
    c.decl.reference_receiver_id = "REF00XXX";
    c.apriori_product_id         = std::string(kBrdcAprioriPrefix) + "BRDC00IGS_R_20263160000_01D_MN.rnx";
    c.present                    = true;
    std::string s_line, legend;
    const SbasisContract plain = roundTrip(c, "brdc_wire_plain.txt", &s_line, &legend);
    EXPECT_TRUE(plain.galileo_source.empty());
    EXPECT_EQ(s_line.find("galsrc"), std::string::npos) << s_line;
    EXPECT_EQ(legend.find("galsrc"), std::string::npos) << legend;
    EXPECT_EQ(plain.apriori_product_id, c.apriori_product_id);

    c.galileo_source = "fnav";
    const SbasisContract fnav = roundTrip(c, "brdc_wire_fnav.txt", &s_line, &legend);
    EXPECT_EQ(fnav.galileo_source, "fnav");
    EXPECT_NE(s_line.find(",galsrc=fnav"), std::string::npos) << s_line;
    EXPECT_NE(legend.find("[,galsrc=<source>]"), std::string::npos) << legend;
}

TEST(BrdcWireSLine, TheFeedRuleAndSwitchDelayRoundTripAndAreAbsentWhenUnset) {
    SbasisContract c;
    c.decl.reference_receiver_id = "REF00XXX";
    c.apriori_product_id         = std::string(kBrdcAprioriPrefix) + "BRDC00IGS_R_20263160000_01D_MN.rnx";
    c.present                    = true;
    std::string s_line, legend;
    const SbasisContract plain = roundTrip(c, "brdc_wire_feed_plain.txt", &s_line, &legend);
    EXPECT_TRUE(plain.brdc_feed.empty());
    EXPECT_DOUBLE_EQ(plain.brdc_switch_delay_s, 0.0);
    EXPECT_EQ(s_line.find("brdcfeed"), std::string::npos) << s_line;
    EXPECT_EQ(s_line.find("brdcswitch"), std::string::npos) << s_line;
    EXPECT_EQ(legend.find("brdcfeed"), std::string::npos) << legend;

    c.brdc_feed           = "transmission";
    c.brdc_switch_delay_s = 120.0;
    const SbasisContract tx = roundTrip(c, "brdc_wire_feed_tx.txt", &s_line, &legend);
    EXPECT_EQ(tx.brdc_feed, "transmission");
    EXPECT_DOUBLE_EQ(tx.brdc_switch_delay_s, 120.0);
    EXPECT_NE(s_line.find(",brdcfeed=transmission,brdcswitch=120"), std::string::npos) << s_line;
    EXPECT_NE(legend.find("[,brdcfeed=<rule>,brdcswitch=<s>]"), std::string::npos) << legend;
}

// ---------------------------------------------------------------------------
// The orbit pinned to the clock's stamped record (item 2), the receiver ahead and behind.
// ---------------------------------------------------------------------------

using BrdcWireOrbitPin = BrdcWireStores;

// The receiver is ahead: it holds record 41 (toe 14400) and keeps 40 as previous, while the network's clock at
// 14460 still refers to 40.  The stamped IODE is 40; pinned to it the store evaluates record 40, while the
// closest-toe pick (what the orbit took before) evaluates 41.  The clock gate finds 40 too.
TEST_F(BrdcWireOrbitPin, AheadThePinEvaluatesTheStampedPreviousRecord) {
    LogManager log;
    GnssCorrections gc(log, std::vector<ClockData>{}, std::vector<ErpData>{});
    SsrCorrectionStore ssr;
    gc.setSsrStore(&ssr);
    const GnssTime t{kWeek, 14460.0};
    eph().insert(gpsRecord(40, 7200.0, 1.0e-4));
    eph().insert(gpsRecord(41, 14400.0, 1.0e-4 + 2.0e-9));
    ssr.pushClock(networkClock(t, 40), SsrHeader{});

    EXPECT_EQ(gc.broadcastWireStampedIode("G12", t), -1) << "no wire declared: nothing pinned";
    ssr.setBroadcastReferencedWire(true);
    const int stamped = gc.broadcastWireStampedIode("G12", t);
    EXPECT_EQ(stamped, 40);

    const auto pinned = eph().computeSatellitePV("G12", t, stamped);
    const auto closest = eph().computeSatellitePV("G12", t, -1);
    ASSERT_TRUE(pinned.has_value());
    ASSERT_TRUE(closest.has_value());
    EXPECT_EQ(pinned->iode, 40);
    EXPECT_EQ(closest->iode, 41);
    const auto clk = eph().computeSatelliteClock("G12", t, stamped);
    ASSERT_TRUE(clk.has_value());
    EXPECT_TRUE(SsrCorrectionStore::iodeMatches(clk->iode, stamped)) << "ahead: the stamped record is held";

    // The broadcast clock plus the network's correction, not the bare broadcast clock.
    bool broadcast_grade = true;
    (void)gc.getSatelliteClockCorrection("G12", t, &broadcast_grade);
    EXPECT_FALSE(broadcast_grade);
}

// The receiver is behind: the network's clock at 14460 refers to record 41, which the receiver has not received.
// The clock gate fails and the satellite would be at bare broadcast grade: the case the leave-out rule removes.
TEST_F(BrdcWireOrbitPin, BehindTheStampedRecordIsNotHeldAndTheClockIsBare) {
    LogManager log;
    GnssCorrections gc(log, std::vector<ClockData>{}, std::vector<ErpData>{});
    SsrCorrectionStore ssr;
    ssr.setBroadcastReferencedWire(true);
    gc.setSsrStore(&ssr);
    const GnssTime t{kWeek, 14460.0};
    eph().insert(gpsRecord(40, 7200.0, 1.0e-4));
    ssr.pushClock(networkClock(t, 41), SsrHeader{});

    const int stamped = gc.broadcastWireStampedIode("G12", t);
    EXPECT_EQ(stamped, 41);
    const auto clk = eph().computeSatelliteClock("G12", t, stamped);
    ASSERT_TRUE(clk.has_value());
    EXPECT_EQ(clk->iode, 40);
    EXPECT_FALSE(SsrCorrectionStore::iodeMatches(clk->iode, stamped));
    bool broadcast_grade = false;
    (void)gc.getSatelliteClockCorrection("G12", t, &broadcast_grade);
    EXPECT_TRUE(broadcast_grade);

    // The record arrives: held, and the correction applies.
    eph().insert(gpsRecord(41, 14400.0, 1.0e-4 + 2.0e-9));
    const auto now = eph().computeSatelliteClock("G12", t, stamped);
    ASSERT_TRUE(now.has_value());
    EXPECT_EQ(now->iode, 41);
    (void)gc.getSatelliteClockCorrection("G12", t, &broadcast_grade);
    EXPECT_FALSE(broadcast_grade);
}

// Two records ahead: the store keeps a current and a previous record only, so once 42 arrives record 40 is gone
// and a network still on 40 finds it not held, although the receiver is ahead.
TEST_F(BrdcWireOrbitPin, TwoRecordsAheadTheStampedRecordIsNoLongerHeld) {
    const GnssTime t{kWeek, 14460.0};
    eph().insert(gpsRecord(40, 7200.0, 1.0e-4));
    eph().insert(gpsRecord(41, 14400.0, 1.0e-4 + 2.0e-9));
    eph().insert(gpsRecord(42, 21600.0, 1.0e-4 + 4.0e-9));
    const auto clk = eph().computeSatelliteClock("G12", t, 40);
    ASSERT_TRUE(clk.has_value());
    EXPECT_FALSE(SsrCorrectionStore::iodeMatches(clk->iode, 40));
}

// With the third record kept (the user of a wire fed by transmission time), two records ahead the stamped record is
// still found by its IODE; the closest-toe pick is unchanged (current or previous only).
TEST_F(BrdcWireOrbitPin, TwoRecordsAheadWithTheThirdRecordKeptTheStampIsHeld) {
    const GnssTime t{kWeek, 14460.0};
    eph().setKeepEarlierRecord(true);
    eph().insert(gpsRecord(40, 7200.0, 1.0e-4));
    eph().insert(gpsRecord(41, 14400.0, 1.0e-4 + 2.0e-9));
    eph().insert(gpsRecord(42, 21600.0, 1.0e-4 + 4.0e-9));
    const auto clk = eph().computeSatelliteClock("G12", t, 40);
    ASSERT_TRUE(clk.has_value());
    EXPECT_EQ(clk->iode, 40);
    EXPECT_NEAR(clk->bias, 1.0e-4, 1.0e-15);
    const auto pv = eph().computeSatellitePV("G12", t, 40);
    ASSERT_TRUE(pv.has_value());
    EXPECT_EQ(pv->iode, 40);
    const auto closest = eph().computeSatelliteClock("G12", t, -1);
    ASSERT_TRUE(closest.has_value());
    EXPECT_EQ(closest->iode, 41);                       // as without the setting
    const auto sel = eph().selectedRecord("G12", t, 40);
    ASSERT_TRUE(sel.has_value());
    EXPECT_EQ(sel->eph.iode, 40);
    EXPECT_TRUE(sel->from_igs);
    // A fourth record pushes 40 out.
    eph().insert(gpsRecord(43, 28800.0, 1.0e-4 + 6.0e-9));
    const auto gone = eph().computeSatelliteClock("G12", t, 40);
    ASSERT_TRUE(gone.has_value());
    EXPECT_NE(gone->iode, 40);
    EXPECT_TRUE(eph().keepEarlierRecord());
    eph().clear();
    EXPECT_TRUE(eph().keepEarlierRecord()) << "configuration survives clear()";
}

// ---------------------------------------------------------------------------
// The satellite whose stamped record is not held is left out (item 3).
// ---------------------------------------------------------------------------

StampedRecordGate::SatState sat(const std::string& s, int stamped, int held_iode, bool held) {
    StampedRecordGate::SatState st;
    st.sat = s; st.stamped_iode = stamped; st.held_iode = held_iode; st.held = held;
    return st;
}

TEST(BrdcWireStampedRecord, BehindLeftOutOnceThenBackWithTheGap) {
    StampedRecordGate gate;
    std::set<std::string> out;
    // t0: both held.
    auto ev = gate.step({sat("G12", 40, 40, true), sat("G15", 70, 70, true)}, 1000.0, out);
    EXPECT_TRUE(ev.empty());
    EXPECT_TRUE(out.empty());
    // t0 + 30: the network cut G12 over to 41, the receiver still holds 40.
    ev = gate.step({sat("G12", 41, 40, false), sat("G15", 70, 70, true)}, 1030.0, out);
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].kind, StampedRecordGate::EventKind::LeftOut);
    EXPECT_EQ(ev[0].sat, "G12");
    EXPECT_EQ(ev[0].stamped_iode, 41);
    EXPECT_EQ(ev[0].held_iode, 40);
    EXPECT_EQ(out, std::set<std::string>({"G12"}));
    // t0 + 60: still behind, no second event.
    ev = gate.step({sat("G12", 41, 40, false), sat("G15", 70, 70, true)}, 1060.0, out);
    EXPECT_TRUE(ev.empty());
    EXPECT_EQ(out.count("G12"), 1u);
    // t0 + 90: the record arrived.
    ev = gate.step({sat("G12", 41, 41, true), sat("G15", 70, 70, true)}, 1090.0, out);
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].kind, StampedRecordGate::EventKind::Back);
    EXPECT_DOUBLE_EQ(ev[0].gap_s, 60.0);
    EXPECT_TRUE(out.empty());
    const auto& c = gate.counts().at("G12");
    EXPECT_EQ(c.spells, 1u);
    EXPECT_EQ(c.epochs_out, 2u);
    EXPECT_DOUBLE_EQ(c.seconds_out, 60.0);
    EXPECT_EQ(gate.counts().count("G15"), 0u);
    EXPECT_TRUE(gate.open().empty());
    EXPECT_EQ(gate.epochs(), 4u);
}

TEST(BrdcWireStampedRecord, AheadOrWithoutAStampNothingHappens) {
    StampedRecordGate gate;
    std::set<std::string> out;
    // Ahead: the stamped record is the store's previous one, held.  No stamp: the rule does not apply.
    for (double t : {0.0, 30.0, 60.0}) {
        const auto ev = gate.step({sat("G12", 40, 40, true), sat("E04", -1, -1, true)}, t, out);
        EXPECT_TRUE(ev.empty());
        EXPECT_TRUE(out.empty());
    }
    EXPECT_TRUE(gate.counts().empty());
}

TEST(BrdcWireStampedRecord, OutOfViewWhileLeftOutStaysOpenAndADuplicateIsDecidedOnce) {
    StampedRecordGate gate;
    std::set<std::string> out;
    auto ev = gate.step({sat("G12", 41, 40, false), sat("G12", 41, 41, true)}, 0.0, out);
    ASSERT_EQ(ev.size(), 1u);                         // the first entry decides
    EXPECT_EQ(ev[0].kind, StampedRecordGate::EventKind::LeftOut);
    ev = gate.step({}, 30.0, out);                    // out of view: no event, still open
    EXPECT_TRUE(ev.empty());
    EXPECT_EQ(gate.open().count("G12"), 1u);
    ev = gate.step({sat("G12", 41, 41, true)}, 90.0, out);
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].kind, StampedRecordGate::EventKind::Back);
    EXPECT_DOUBLE_EQ(ev[0].gap_s, 90.0);              // includes the time out of view
    EXPECT_EQ(gate.counts().at("G12").epochs_out, 1u);
}

// ---------------------------------------------------------------------------
// The cut-over with a network that switches a delay after transmission (network.brdc_feed transmission,
// network.brdc_switch_delay_s 120) and a user fed at the transmission time plus its own lag.
// ---------------------------------------------------------------------------

/// A Galileo record of E04 (IODnav @p iode, toc = toe = @p toc_tow) transmitted at @p ttom_tow.
BroadcastEphemeris sentGal(int iode, double toc_tow, double ttom_tow) {
    BroadcastEphemeris e = galRecord(kFnav, toc_tow, 1.0e-4 + 1.0e-10 * iode);
    e.iode                  = iode;
    e.transmission_time     = GnssTime{kWeek, ttom_tow};
    e.has_transmission_time = true;
    return e;
}

/// Records every 600 s transmitted 660 s after their toc (as Galileo in 2026), except record 14, transmitted 60 s
/// after record 13: record 13 is superseded before the switch delay is over.
std::vector<BroadcastEphemeris> cutOverRecords() {
    std::vector<BroadcastEphemeris> nav;
    for (int k = 0; k < 8; ++k) {
        const double toc  = 3600.0 + 600.0 * k;
        const double ttom = (k == 4) ? (3600.0 + 600.0 * 3 + 660.0 + 60.0) : toc + 660.0;
        nav.push_back(sentGal(10 + k, toc, ttom));
    }
    return nav;
}

constexpr double kGridStart = 4260.0;   // the first record's transmission
constexpr double kGridEnd   = 9600.0;
constexpr double kStep      = 30.0;

/// The network's stamp at each epoch: the IODE of the record its store picks (closest toe), fed by transmission plus
/// @p switch_s.  Epochs before the first record enters carry no stamp.
std::map<double, int> networkStamps(double switch_s) {
    auto& store = LiveEphemerisStore::getInstance();
    store.clear();
    store.setKeepEarlierRecord(false);   // the network's store is as before
    BrdcRecordFeed net = BrdcRecordFeed::fromRecords(cutOverRecords(),
                                                     BrdcFeedTiming{BrdcFeedRule::Transmission, switch_s});
    std::map<double, int> stamps;
    for (double t = kGridStart; t <= kGridEnd; t += kStep) {
        net.feed(store, kWeek * 604800.0 + t);
        if (const auto c = store.computeSatelliteClock("E04", GnssTime{kWeek, t})) stamps[t] = c->iode;
    }
    return stamps;
}

/// The user's epochs whose stamped record it does not hold, fed by transmission plus @p lag_s; the stamped-record
/// rule's events go to @p gate.
std::vector<double> notHeld(const std::map<double, int>& stamps, double lag_s, bool keep_third,
                            StampedRecordGate& gate) {
    auto& store = LiveEphemerisStore::getInstance();
    store.clear();
    store.setKeepEarlierRecord(keep_third);
    BrdcRecordFeed user = BrdcRecordFeed::fromRecords(cutOverRecords(),
                                                      BrdcFeedTiming{BrdcFeedRule::Transmission, lag_s});
    std::vector<double> out_epochs;
    std::set<std::string> out;
    for (const auto& [t, stamped] : stamps) {
        user.feed(store, kWeek * 604800.0 + t);
        const auto c = store.computeSatelliteClock("E04", GnssTime{kWeek, t}, stamped);
        const bool held = c && SsrCorrectionStore::iodeMatches(c->iode, stamped);
        StampedRecordGate::SatState st;
        st.sat = "E04"; st.stamped_iode = stamped; st.held_iode = c ? c->iode : -1; st.held = held;
        gate.step({st}, t, out);
        if (!held) out_epochs.push_back(t);
    }
    return out_epochs;
}

using BrdcWireCutOver = BrdcWireStores;

// A record superseded before the switch delay is over still enters the network's store at its own instant and is
// stamped until the next one enters: record 13 (transmitted at 6060) enters at 6180, record 14 (6120) at 6240.
TEST_F(BrdcWireCutOver, ARecordSupersededBeforeItsDelayIsStillStampedUntilTheNextEnters) {
    const auto stamps = networkStamps(120.0);
    EXPECT_EQ(stamps.at(6150.0), 12);
    EXPECT_EQ(stamps.at(6180.0), 13);
    EXPECT_EQ(stamps.at(6210.0), 13);
    EXPECT_EQ(stamps.at(6240.0), 14);
    EXPECT_EQ(stamps.begin()->first, kGridStart + 120.0) << "nothing is stamped before the first record enters";
}

// At lag 0 and 60 s (below the switch delay) the user holds every stamped record; at lag 0 without the third record
// it does not, while records 13 and 14 have both arrived and the network still stamps 12.
TEST_F(BrdcWireCutOver, BelowTheSwitchDelayEveryStampIsHeldWithTheThirdRecord) {
    const auto stamps = networkStamps(120.0);
    ASSERT_FALSE(stamps.empty());
    for (double lag : {0.0, 60.0}) {
        StampedRecordGate gate;
        EXPECT_TRUE(notHeld(stamps, lag, /*keep_third=*/true, gate).empty()) << "lag " << lag;
        EXPECT_TRUE(gate.counts().empty()) << "lag " << lag;
    }
    StampedRecordGate gate;
    const auto out = notHeld(stamps, 0.0, /*keep_third=*/false, gate);
    EXPECT_EQ(out, (std::vector<double>{6120.0, 6150.0}));
}

// At lag 180 s (60 s above the switch delay) the user is behind at every switch: the leave-out rule acts for 60 s at
// each one (120 s where record 13 is superseded within the delay), with one event at each edge.
TEST_F(BrdcWireCutOver, AboveTheSwitchDelayTheLeaveOutRuleActsAtEachSwitch) {
    const auto stamps = networkStamps(120.0);
    StampedRecordGate gate;
    const auto out = notHeld(stamps, 180.0, /*keep_third=*/true, gate);
    ASSERT_FALSE(out.empty());
    const auto& c = gate.counts().at("E04");
    EXPECT_EQ(c.spells, 7u);                      // records 10, 11, 12, 13 with 14 (one spell), 15, 16, 17
    EXPECT_EQ(c.epochs_out, 7u * 2u + 2u);        // 2 epochs at each switch, 2 more at record 13
    EXPECT_DOUBLE_EQ(c.seconds_out, 7.0 * 60.0 + 60.0);
    EXPECT_TRUE(gate.open().empty());
}

// The fit interval: under the delay the network keeps the record it holds until the new one is the delay old.  When
// that record passes its fit interval first (GPS 4 h), the store gives no clock and no orbit: the network has no a
// priori for the satellite at that epoch (it is not modelled and gets no clock record), and the user's rule sees no
// stamp.  The new record restores it when it enters.
TEST_F(BrdcWireCutOver, ThePreviousRecordPastItsFitIntervalGivesNoClockAndNoOrbit) {
    BroadcastEphemeris r40 = gpsRecord(40, 7200.0, 1.0e-4);
    r40.transmission_time = GnssTime{kWeek, 0.0};
    r40.has_transmission_time = true;
    BroadcastEphemeris r41 = gpsRecord(41, 21600.0, 1.0e-4 + 2.0e-9);
    r41.transmission_time = GnssTime{kWeek, 21540.0};      // a late upload, 60 s before its toc
    r41.has_transmission_time = true;
    BrdcRecordFeed net = BrdcRecordFeed::fromRecords({r40, r41}, BrdcFeedTiming{BrdcFeedRule::Transmission, 120.0});
    const auto at = [&](double tow) {
        net.feed(eph(), kWeek * 604800.0 + tow);
        return std::make_pair(eph().computeSatelliteClock("G12", GnssTime{kWeek, tow}),
                              eph().computeSatellitePV("G12", GnssTime{kWeek, tow}));
    };
    const auto before = at(21600.0);                       // 40 is 4 h old: inside its fit interval
    ASSERT_TRUE(before.first.has_value());
    EXPECT_EQ(before.first->iode, 40);
    const auto gap = at(21630.0);                          // 40 is past it, 41 is not yet 120 s old
    EXPECT_FALSE(gap.first.has_value());
    EXPECT_FALSE(gap.second.has_value());
    const auto after = at(21660.0);                        // 41 enters
    ASSERT_TRUE(after.first.has_value());
    EXPECT_EQ(after.first->iode, 41);
}

} // namespace
} // namespace GnssProcessor
