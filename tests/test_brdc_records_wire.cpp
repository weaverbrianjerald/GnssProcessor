/**
 * @file test_brdc_records_wire.cpp
 * @brief The stamped broadcast records on the network wire (network.emit_brdc_records): the A record's exact round
 *        trip, the S line's brdcrec=1 and the legend, the attachment of the records to the epoch they precede, the
 *        navigation file a native broadcast clock S line names, the stamped-clock wire declaration of the
 *        correction store, the broadcast store's switch for the receiver's own records, and the key's default.
 *
 * The producer's side (the stamps noted by the seam, written once and again after a re-broadcast) is covered with
 * the seam's fixture in tests/network/test_brdc_clock_no_hold.cpp.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/ConfigLoadCapture.hpp"
#include "products/BroadcastEphemerisTypes.hpp"
#include "products/LiveEphemerisStore.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "products/NetworkProductIO.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "support/TestTempDir.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

/// A GPS record whose numbers have no short decimal form, so the round trip tests the shortest-form rule.
BroadcastEphemeris gpsRecord(const std::string& sat, int iode) {
    BroadcastEphemeris e;
    e.satellite   = sat;
    e.system      = System::GPS;
    e.iode        = iode;
    e.iodc        = iode + 256;
    e.health      = 0;
    e.data_source = 0;
    KeplerianEphemeris& k = e.kepler;
    k.toe         = GnssTime{ 2400, 7200.0 };
    k.toc         = GnssTime{ 2400, 7200.0 };
    k.sqrt_a      = 5153.6543979644775;
    k.e           = 0.1 + 0.2;                  // 0.30000000000000004
    k.i0          = 0.97284561753849;
    k.idot        = -3.5715773507e-10;
    k.omega0      = -2.0012874321452;
    k.omega_dot   = -8.1567397690e-09;
    k.omega       = 1.0 / 3.0;
    k.m0          = -std::acos(-1.0);
    k.delta_n     = 4.3237515208e-09;
    k.crs         = -1.03125;
    k.crc         = 266.21875;
    k.cus         = 7.1823596954e-06;
    k.cuc         = -5.587935447693e-07;
    k.cis         = 2.0489096641541e-08;
    k.cic         = -1.4901161193848e-08;
    k.af0         = -3.6303419619799e-04;
    k.af1         = -1.1368683772162e-12;
    k.af2         = 0.0;
    k.tgd0        = -1.0710209608078e-08;
    k.tgd1        = 0.0;
    e.fit_interval = 4.0;
    e.transmission_time     = GnssTime{ 2400, 5418.0 };
    e.has_transmission_time = true;
    return e;
}

/// Split a line on ',' as the reader does.
std::vector<std::string> fields(const std::string& line) {
    std::vector<std::string> f;
    std::size_t p = 0;
    for (;;) {
        const std::size_t c = line.find(',', p);
        f.push_back(line.substr(p, c == std::string::npos ? std::string::npos : c - p));
        if (c == std::string::npos) break;
        p = c + 1;
    }
    return f;
}

std::string readAll(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::size_t countOf(const std::string& hay, const std::string& needle) {
    std::size_t n = 0;
    for (std::size_t p = hay.find(needle); p != std::string::npos; p = hay.find(needle, p + 1)) ++n;
    return n;
}

NetworkSatSolution gpsSat(const std::string& sat, double c0, int iode) {
    NetworkSatSolution s;
    s.sat        = sat;
    s.has_clock  = true;
    s.clock_c0_m = c0;
    s.clock_iode = iode;
    return s;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// The A record
// ---------------------------------------------------------------------------------------------------------------

TEST(BrdcRecordsWire, TheRecordRoundTripsExactly) {
    const BroadcastEphemeris src = gpsRecord("G05", 71);
    const std::string line = brdcRecordToWire(src);
    ASSERT_EQ(line.rfind("A,G05,71,327,0,0,2400:7200,2400:7200,2400:5418,", 0), 0u) << line;
    EXPECT_EQ(fields(line).size(), 30u);

    BroadcastEphemeris back;
    ASSERT_TRUE(brdcRecordFromWire(fields(line), back));
    EXPECT_EQ(back.satellite, "G05");
    EXPECT_EQ(back.system, System::GPS);
    EXPECT_EQ(back.iode, 71);
    EXPECT_EQ(back.iodc, 327);
    EXPECT_TRUE(back.has_transmission_time);
    EXPECT_EQ(back.transmission_time.week, 2400);
    EXPECT_EQ(back.transmission_time.tow, 5418.0);
    const KeplerianEphemeris& a = src.kepler;
    const KeplerianEphemeris& b = back.kepler;
    // Bit for bit: every number is written in its shortest round-trip form.
    EXPECT_EQ(b.sqrt_a, a.sqrt_a);
    EXPECT_EQ(b.e, a.e);
    EXPECT_EQ(b.omega, a.omega);
    EXPECT_EQ(b.m0, a.m0);
    EXPECT_EQ(b.idot, a.idot);
    EXPECT_EQ(b.af0, a.af0);
    EXPECT_EQ(b.af1, a.af1);
    EXPECT_EQ(b.tgd0, a.tgd0);
    EXPECT_EQ(b.toe.tow, a.toe.tow);
    EXPECT_EQ(b.toc.week, a.toc.week);
    EXPECT_EQ(back.fit_interval, src.fit_interval);
    EXPECT_EQ(brdcRecordToWire(back), line);

    // Galileo, without a transmission time.
    BroadcastEphemeris gal = gpsRecord("E11", 93);
    gal.system                = System::Galileo;
    gal.data_source           = 258;
    gal.has_transmission_time = false;
    const std::string gline = brdcRecordToWire(gal);
    EXPECT_NE(gline.find(",2400:7200,2400:7200,-,"), std::string::npos) << gline;
    BroadcastEphemeris gback;
    ASSERT_TRUE(brdcRecordFromWire(fields(gline), gback));
    EXPECT_EQ(gback.system, System::Galileo);
    EXPECT_EQ(gback.data_source, 258);
    EXPECT_FALSE(gback.has_transmission_time);
    EXPECT_EQ(brdcRecordToWire(gback), gline);
}

TEST(BrdcRecordsWire, AMalformedRecordIsRefused) {
    const std::vector<std::string> good = fields(brdcRecordToWire(gpsRecord("G05", 71)));
    BroadcastEphemeris out;
    std::vector<std::string> f = good;
    f.pop_back();
    EXPECT_FALSE(brdcRecordFromWire(f, out));               // one field short
    f = good;
    f.push_back("1");
    EXPECT_FALSE(brdcRecordFromWire(f, out));               // one field too many
    f = good;
    f[1] = "R05";
    EXPECT_FALSE(brdcRecordFromWire(f, out));               // GLONASS has no Keplerian record
    f = good;
    f[6] = "2400-7200";
    EXPECT_FALSE(brdcRecordFromWire(f, out));               // a time without its colon
    f = good;
    f[10] = "x";
    EXPECT_THROW(brdcRecordFromWire(f, out), std::exception);   // a number that does not parse
}

// ---------------------------------------------------------------------------------------------------------------
// The file
// ---------------------------------------------------------------------------------------------------------------

TEST(BrdcRecordsWire, TheRecordsAttachToTheEpochTheyPrecedeAndTheKeyOffFileIsUnchanged) {
    const std::string path     = (gnss_test::tempDir() / "brdcrec_on.txt").string();
    const std::string path_off = (gnss_test::tempDir() / "brdcrec_off.txt").string();
    std::filesystem::remove(path);
    std::filesystem::remove(path_off);

    NetworkSolutionEpoch e1;
    e1.epoch_time = GnssTime{ 2400, 7230.0 };
    e1.sats.push_back(gpsSat("G05", 1.25, 71));
    e1.sats.push_back(gpsSat("G06", -0.5, 12));
    NetworkSolutionEpoch e2 = e1;
    e2.epoch_time = GnssTime{ 2400, 7260.0 };

    SbasisContract c;
    c.present      = true;
    c.brdc_records = true;
    SbasisContract c_off;
    c_off.present = true;
    {
        NetworkProductWriter w(path, c);
        ASSERT_TRUE(w.good());
        EXPECT_GT(w.writeBrdcRecord(gpsRecord("G05", 71)), 200u);
        w.writeBrdcRecord(gpsRecord("G06", 12));
        w.write(e1);
        w.write(e2);   // no record before the second epoch
        NetworkProductWriter w_off(path_off, c_off);
        ASSERT_TRUE(w_off.good());
        w_off.write(e1);
        w_off.write(e2);
    }

    const std::string on = readAll(path);
    EXPECT_EQ(countOf(on, "\nA,"), 2u);
    EXPECT_EQ(countOf(on, "# A,sat,iode,"), 1u);                // the legend's A line
    EXPECT_EQ(countOf(on, "[,brdcrec=1]"), 1u);                 // the legend's S line
    // The S line ends with the token (written last). The writer's stream is in text mode, so the line may end in
    // "\r\n": the line is compared without it.
    std::size_t s_lines = 0;
    for (std::size_t p = 0; p < on.size();) {
        const std::size_t e = on.find('\n', p);
        std::string line = on.substr(p, e == std::string::npos ? std::string::npos : e - p);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("S,", 0) == 0) {
            ++s_lines;
            const std::string tail = ",brdcrec=1";
            ASSERT_GE(line.size(), tail.size()) << line;
            EXPECT_EQ(line.substr(line.size() - tail.size()), tail) << line;
        }
        p = e == std::string::npos ? on.size() : e + 1;
    }
    EXPECT_EQ(s_lines, 1u);
    const std::string off = readAll(path_off);
    EXPECT_EQ(off.find("brdcrec"), std::string::npos);
    EXPECT_EQ(off.find("\nA,"), std::string::npos);
    EXPECT_EQ(off.find("# A,"), std::string::npos);

    bool ok = false;
    SbasisContract parsed;
    const std::vector<NetworkProductRecord> recs = NetworkProductReader::read(path, &parsed, &ok);
    ASSERT_TRUE(ok);
    EXPECT_TRUE(parsed.brdc_records);
    ASSERT_EQ(recs.size(), 2u);
    ASSERT_EQ(recs[0].brdc_records.size(), 2u);
    EXPECT_EQ(recs[0].brdc_records[0].satellite, "G05");
    EXPECT_EQ(recs[0].brdc_records[1].satellite, "G06");
    EXPECT_EQ(brdcRecordToWire(recs[0].brdc_records[0]), brdcRecordToWire(gpsRecord("G05", 71)));
    EXPECT_TRUE(recs[1].brdc_records.empty());

    SbasisContract parsed_off;
    const std::vector<NetworkProductRecord> recs_off = NetworkProductReader::read(path_off, &parsed_off, &ok);
    ASSERT_TRUE(ok);
    EXPECT_FALSE(parsed_off.brdc_records);
    ASSERT_EQ(recs_off.size(), 2u);
    EXPECT_TRUE(recs_off[0].brdc_records.empty());
}

TEST(BrdcRecordsWire, AMalformedRecordFlagsTheStream) {
    const std::string path = (gnss_test::tempDir() / "brdcrec_bad.txt").string();
    std::filesystem::remove(path);
    {
        std::ofstream out(path, std::ios::binary);
        out << "E,2400,7230,0,0,0,0\nC,G05,1.25,iode=71\n"
            << "A,G05,71,327\n"
            << "E,2400,7260,0,0,0,0\nC,G05,1.25,iode=71\n";
    }
    bool ok = true;
    NetworkProductReader::read(path, nullptr, &ok);
    EXPECT_FALSE(ok);
}

// ---------------------------------------------------------------------------------------------------------------
// The S line's navigation file, the declarations of the stores, the key
// ---------------------------------------------------------------------------------------------------------------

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

TEST(BrdcRecordsWire, TheBroadcastStoreCanIgnoreTheReceiversRecords) {
    LiveEphemerisStore& store = LiveEphemerisStore::getInstance();
    store.clear();
    ASSERT_TRUE(store.receiverRecords());
    store.setReceiverRecords(false);
    store.insert(gpsRecord("G05", 71), /*from_igs=*/false);          // the receiver's: ignored
    EXPECT_EQ(store.size(), 0u);
    EXPECT_EQ(store.receiverRecordsIgnored(), 1u);
    BroadcastEphemeris glo;
    glo.satellite = "R05";
    glo.system    = System::GLONASS;
    store.insert(glo, /*from_igs=*/false);                            // GLONASS: no wire carries it
    EXPECT_EQ(store.size(), 1u);
    store.insertTransmitted(gpsRecord("G05", 71));                    // the wire's
    EXPECT_EQ(store.size(), 2u);
    store.insert(gpsRecord("G06", 12), /*from_igs=*/true);            // a navigation file's or stream's
    EXPECT_EQ(store.size(), 3u);
    EXPECT_EQ(store.receiverRecordsIgnored(), 1u);

    store.setReceiverRecords(true);
    EXPECT_EQ(store.receiverRecordsIgnored(), 0u);
    store.clear();
    store.insert(gpsRecord("G05", 71), /*from_igs=*/false);
    EXPECT_EQ(store.size(), 1u);
    store.clear();
}

TEST(BrdcRecordsWire, TheKeyIsOffByDefaultAndLoads) {
    using TestSupport::loadNetworkConfigCapturing;
    const auto def = loadNetworkConfigCapturing("brdcrec_default", "");
    ASSERT_TRUE(def.ok) << def.text;
    EXPECT_FALSE(def.config.getNetworkConfig().emit_brdc_records);
    const auto on = loadNetworkConfigCapturing("brdcrec_on", "    \"emit_brdc_records\": true,\n");
    ASSERT_TRUE(on.ok) << on.text;
    EXPECT_TRUE(on.config.getNetworkConfig().emit_brdc_records);
}
