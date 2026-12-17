/**
 * @file test_network_iono_wire.cpp
 * @brief The network's slant ionosphere on the wire (card NIW): the K and L records written and read back, the
 *        header unchanged with the key off, the trace rounding, the tags reserved for the tile form, and the user's
 *        wire source equal to the trace reader on the same values.
 *
 * Cases:
 *  - the records round-trip at the traces' rounding (positions 4 decimals, elevation 2, slant 6), with the S token;
 *  - with the key off the header carries no token and no legend line, and the key's header is the off header plus
 *    exactly those;
 *  - the tags T and Y (reserved for the tile form) parse without flagging the stream;
 *  - the table built from the product records equals the table the trace reader builds from the four traces written
 *    with the same values, double for double, integer flags included (the ring fix's held or decided rows, or two
 *    chain-pinned bands), for the listed receivers only;
 *  - a listed receiver without an L record fails the build, as the trace reader fails without a row;
 *  - the loader takes network.closed_loop.iono_source "wire" without iono_file_logs, still needs the logs for "file",
 *    and refuses any other source.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "products/NetworkProductIO.hpp"
#include "realtime/NetworkIonoFile.hpp"
#include "realtime/NetworkRegionalWire.hpp"

#include <fmt/format.h>
#include "support/TestTempDir.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

constexpr int kWeek = 2420;
const std::vector<double> kTows = { 97200.0, 97230.0 };
const std::vector<std::string> kStations = { "AAAA00XXX", "BBBB00XXX", "CCCC00XXX" };
const std::vector<std::string> kSats = { "G01", "G02", "G03", "G04" };

/// A value with more digits than either rounding keeps.
double ionoOf(int e, int s, int k) { return 4.0 + 0.1234567891 * (s + 1) + 0.0137 * k + 0.00071 * e; }
double elevOf(int s, int k) { return 15.123456 + 9.87654 * s + 3.3 * k; }
std::array<double, 3> ecefOf(int s) { return { 4075580.123456 + 50.0 * s, 931854.987654 - 30.0 * s, 4801568.55555 }; }

/// The ring fix's state of a link: held, decided or refused, varied over the grid.
std::string ringStateOf(int e, int s, int k) {
    const int r = (e + 2 * s + 3 * k) % 4;
    return r == 0 ? "held" : r == 1 ? "decided" : r == 2 ? "refused" : "would_hold";
}
/// The chain's pinned bands of a link: none, one or two, varied over the grid.
std::vector<std::string> pinnedOf(int e, int s, int k) {
    const int r = (e + s + k) % 3;
    if (r == 0) return {};
    if (r == 1) return { "L1C" };
    return { "L1C", "L2W" };
}
/// The integer flag the producer writes: the ring fix holds or decides the link, or two bands are pinned.
bool integerOf(int e, int s, int k) {
    const std::string st = ringStateOf(e, s, k);
    return st == "held" || st == "decided" || pinnedOf(e, s, k).size() >= 2;
}

fs::path freshDir(const std::string& tag) {
    const fs::path dir = fs::temp_directory_path() / ("iono_wire_test_" + tag);
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

/// The four traces of the grid, in the writers' formats.
void writeTraces(const fs::path& dir) {
    std::ofstream rf(dir / "network_ring_fix.csv");
    std::ofstream ce(dir / "network_chain_edges.csv");
    std::ofstream io(dir / "network_ionosphere.csv");
    std::ofstream st(dir / "network_stations.csv");
    rf << "week,tow,station,sat,sig1,sig2,ring,candidate,state,refused\n";
    ce << "week,tow,system,family,band,comp,r1,edge_sta,edge_sat,child,parent,depth,target_m,target_cyc\n";
    io << "week,tow,station,sat,iono_m,elevation_deg,azimuth_deg,x_lin_m,iono_total_m\n";
    st << "station,role,ecef_x,ecef_y,ecef_z\n";
    for (std::size_t s = 0; s < kStations.size(); ++s) {
        const auto p = ecefOf(static_cast<int>(s));
        st << fmt::format("{},network,{:.4f},{:.4f},{:.4f}\n", kStations[s], p[0], p[1], p[2]);
    }
    for (std::size_t e = 0; e < kTows.size(); ++e)
        for (std::size_t s = 0; s < kStations.size(); ++s)
            for (std::size_t k = 0; k < kSats.size(); ++k) {
                const int ie = static_cast<int>(e), is = static_cast<int>(s), ik = static_cast<int>(k);
                const std::string tow = fmt::format("{:.3f}", kTows[e]);
                rf << kWeek << ',' << tow << ',' << kStations[s] << ',' << kSats[k] << ",L1C,L2W,2,1,"
                   << ringStateOf(ie, is, ik) << ",\n";
                for (const std::string& band : { std::string("L1C"), std::string("L2W") }) {
                    const auto pins = pinnedOf(ie, is, ik);
                    const bool pinned = std::find(pins.begin(), pins.end(), band) != pins.end();
                    ce << kWeek << ',' << tow << ",G,pair," << band << ",0,R," << kStations[s] << ',' << kSats[k]
                       << ',' << kSats[k] << ',' << kStations[s] << ",1,0.000000," << (pinned ? "0.000000" : "")
                       << '\n';
                }
                io << fmt::format("{},{},{},{},{:.4f},{:.2f},{:.2f},{:.6f},{:.6f}\n", kWeek, tow, kStations[s],
                                  kSats[k], ionoOf(ie, is, ik), elevOf(is, ik), 90.0, 0.0, ionoOf(ie, is, ik));
            }
}

SbasisContract contractOf(bool link_iono) {
    SbasisContract c;
    c.decl.reference_receiver_id = "AAAA00XXX";
    c.decl.clock_pivot_sat["G"] = "G01";
    c.link_iono = link_iono;
    c.present = true;
    return c;
}

/// The product of the grid: each epoch's E line, then its K records (first epoch) and L records.
void writeProduct(const fs::path& path) {
    NetworkProductWriter w(path.string(), contractOf(true));
    ASSERT_TRUE(w.good());
    for (std::size_t e = 0; e < kTows.size(); ++e) {
        NetworkSolutionEpoch sol;
        sol.epoch_time = GnssTime{ kWeek, kTows[e] };
        w.write(sol);
        std::vector<NetworkProductSite> sites;
        if (e == 0)
            for (std::size_t s = 0; s < kStations.size(); ++s)
                sites.push_back({ kStations[s], ecefOf(static_cast<int>(s)) });
        std::vector<NetworkProductLinkIono> links;
        for (std::size_t s = 0; s < kStations.size(); ++s)
            for (std::size_t k = 0; k < kSats.size(); ++k) {
                const int ie = static_cast<int>(e), is = static_cast<int>(s), ik = static_cast<int>(k);
                links.push_back({ kStations[s], kSats[k], elevOf(is, ik), ionoOf(ie, is, ik), integerOf(ie, is, ik) });
            }
        w.writeLinkIono(sites, links);
    }
}

std::vector<std::string> linesOf(const fs::path& path) {
    std::vector<std::string> out;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) out.push_back(line);
    return out;
}

}  // namespace

TEST(NetworkIonoWire, TheRecordsRoundTripAtTheTracesRounding) {
    const fs::path dir = freshDir("roundtrip");
    const fs::path path = dir / "products.txt";
    writeProduct(path);
    SbasisContract c;
    bool ok = false;
    const auto records = NetworkProductReader::read(path.string(), &c, &ok);
    ASSERT_TRUE(ok);
    EXPECT_TRUE(c.link_iono);
    ASSERT_EQ(records.size(), kTows.size());
    ASSERT_EQ(records[0].link_sites.size(), kStations.size());
    EXPECT_TRUE(records[1].link_sites.empty());
    ASSERT_EQ(records[1].link_iono.size(), kStations.size() * kSats.size());
    const NetworkProductLinkIono& l = records[1].link_iono[5];   // station 1, satellite 1
    EXPECT_EQ(l.station, kStations[1]);
    EXPECT_EQ(l.sat, kSats[1]);
    EXPECT_EQ(l.iono_m, std::stod(fmt::format("{:.6f}", ionoOf(1, 1, 1))));
    EXPECT_EQ(l.elevation_deg, std::stod(fmt::format("{:.2f}", elevOf(1, 1))));
    EXPECT_EQ(l.integer, integerOf(1, 1, 1));
    EXPECT_EQ(records[0].link_sites[2].ecef[0], std::stod(fmt::format("{:.4f}", ecefOf(2)[0])));
    // The L line's text is the trace's text of the same numbers.
    bool found = false;
    for (const std::string& line : linesOf(path))
        if (line.rfind("L," + kStations[1] + "," + kSats[1] + ",", 0) == 0) {
            EXPECT_EQ(line, fmt::format("L,{},{},{:.2f},{:.6f},{}", kStations[1], kSats[1], elevOf(1, 1),
                                        ionoOf(0, 1, 1), integerOf(0, 1, 1) ? 1 : 0));
            found = true;
            break;
        }
    EXPECT_TRUE(found);
}

TEST(NetworkIonoWire, WithTheKeyOffTheHeaderCarriesNoTokenAndNoLegendLine) {
    const fs::path dir = freshDir("keyoff");
    { NetworkProductWriter w((dir / "off.txt").string(), contractOf(false)); ASSERT_TRUE(w.good()); }
    { NetworkProductWriter w((dir / "on.txt").string(), contractOf(true)); ASSERT_TRUE(w.good()); }
    const auto off = linesOf(dir / "off.txt");
    const auto on = linesOf(dir / "on.txt");
    for (const std::string& line : off) {
        EXPECT_EQ(line.find("liono"), std::string::npos) << line;
        EXPECT_NE(line.rfind("# K,", 0), 0u) << line;
        EXPECT_NE(line.rfind("# L,", 0), 0u) << line;
    }
    // The key's header is the off header with the token, the S legend's declaration and the two legend lines added.
    std::vector<std::string> stripped;
    for (std::string line : on) {
        if (line.rfind("# K,", 0) == 0 || line.rfind("# L,", 0) == 0) continue;
        for (const std::string tok : { std::string("[,liono=1]"), std::string(",liono=1") }) {
            const auto p = line.find(tok);
            if (p != std::string::npos) line.erase(p, tok.size());
        }
        stripped.push_back(line);
    }
    EXPECT_EQ(stripped, off);
    EXPECT_EQ(on.size(), off.size() + 2);
}

TEST(NetworkIonoWire, TheTagsReservedForTheTileFormParseWithoutFlaggingTheStream) {
    const fs::path dir = freshDir("reserved");
    const fs::path path = dir / "products.txt";
    std::ofstream(path) << "# gnss_network_product v1\n"
                        << "E,2420,97200,0,0,0,0\n"
                        << "T,tile1,G01,4075580.0,931854.0,4801568.0\n"
                        << "Y,tile1,G02,0.1,0.001,0.002,0.03,7\n"
                        << "L,AAAA00XXX,G02,40.00,4.123457,1\n";
    bool ok = false;
    const auto records = NetworkProductReader::read(path.string(), &ok);
    EXPECT_TRUE(ok);
    ASSERT_EQ(records.size(), 1u);
    EXPECT_EQ(records[0].link_iono.size(), 1u);
}

TEST(NetworkIonoWire, TheWireTableEqualsTheTraceTableDoubleForDouble) {
    const fs::path dir = freshDir("equal");
    writeTraces(dir);
    writeProduct(dir / "products.txt");
    const std::vector<std::string> listed = { kStations[0], kStations[1] };   // CCCC00XXX not listed

    std::string error;
    const NetworkIonoFile from_file = NetworkIonoFile::read(dir.string(), listed, error);
    ASSERT_TRUE(error.empty()) << error;
    bool ok = false;
    const auto records = NetworkProductReader::read((dir / "products.txt").string(), &ok);
    ASSERT_TRUE(ok);
    NetworkIonoWireCounts counts;
    const NetworkIonoFile from_wire = networkIonoFileFromProducts(records, listed, counts, error);
    ASSERT_TRUE(error.empty()) << error;

    std::size_t n_integer = 0;
    for (std::size_t e = 0; e < kTows.size(); ++e) {
        const double seconds = kWeek * 604800.0 + kTows[e];
        const NetworkIonoEpoch* a = from_file.epochAt(seconds);
        const NetworkIonoEpoch* b = from_wire.epochAt(seconds);
        ASSERT_NE(a, nullptr);
        ASSERT_NE(b, nullptr);
        ASSERT_EQ(a->size(), listed.size());
        ASSERT_EQ(b->size(), a->size());
        for (const auto& [station, sats] : *a) {
            ASSERT_TRUE(b->count(station)) << station;
            const auto& wsats = b->at(station);
            ASSERT_EQ(wsats.size(), sats.size());
            for (const auto& [sat, link] : sats) {
                ASSERT_TRUE(wsats.count(sat)) << station << " " << sat;
                const NetworkIonoLink& w = wsats.at(sat);
                EXPECT_EQ(w.iono_m, link.iono_m) << station << " " << sat;
                EXPECT_EQ(w.elevation_deg, link.elevation_deg) << station << " " << sat;
                EXPECT_EQ(w.integer, link.integer) << station << " " << sat;
                if (link.integer) ++n_integer;
            }
        }
        EXPECT_EQ(b->count(kStations[2]), 0u);
    }
    EXPECT_GT(n_integer, 0u);
    EXPECT_LT(n_integer, kTows.size() * listed.size() * kSats.size());   // the grid has both flags
    for (const std::string& s : listed) {
        std::array<double, 3> pa{}, pb{};
        ASSERT_TRUE(from_file.position(s, pa));
        ASSERT_TRUE(from_wire.position(s, pb));
        EXPECT_EQ(pa, pb) << s;
    }
    EXPECT_EQ(counts.rows, from_file.counts().rows);
    EXPECT_EQ(counts.rows_integer, from_file.counts().rows_integer);
    EXPECT_EQ(counts.epochs, from_file.counts().epochs);
    EXPECT_EQ(counts.sites, listed.size());
}

TEST(NetworkIonoWire, AListedReceiverWithoutAnLRecordFailsTheBuild) {
    const fs::path dir = freshDir("missing");
    writeProduct(dir / "products.txt");
    bool ok = false;
    const auto records = NetworkProductReader::read((dir / "products.txt").string(), &ok);
    ASSERT_TRUE(ok);
    NetworkIonoWireCounts counts;
    std::string error;
    networkIonoFileFromProducts(records, { kStations[0], "ZZZZ00XXX" }, counts, error);
    EXPECT_NE(error.find("ZZZZ00XXX"), std::string::npos) << error;
}

namespace {

/// Load a network configuration whose closed loop arms the file ionosphere with @p source and @p logs; false on a
/// refusal (thrown or returned).
bool loadsIonoSource(const std::string& source, const std::string& logs, std::string& got) {
    LogManager log;
    GnssConfig config;
    const fs::path p = gnss_test::tempDir() / "iono_wire_loader.json";
    {
        std::ofstream f(p);
        f << R"({"processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS"],
                                 "signal_priorities": {"GPS": "WC"}},
                 "network": {"clock_datum_station": "AAAA",
                             "stations": [{"name": "AAAA", "position_ecef": [-2493304.99, -4655214.79, 3565497.67]},
                                          {"name": "BBBB", "position_ecef": [-2281621.75, -1453585.08, 5756964.89]}],
                             "closed_loop": {"iono_file": true, "iono_source": ")" << source
          << R"(", "iono_file_logs": ")" << logs
          << R"(", "iono_file_stations": ["AAAA00XXX", "BBBB00XXX"], "iono_file_combine": "pair",
                     "iono_file_sigma_elev_deg": [15.0, 30.0], "iono_file_sigma_m": [0.01, 0.005]}}})";
    }
    bool ok = false;
    try {
        ok = config.loadFromJson(p, log);
    } catch (const std::exception&) {
        ok = false;
    }
    std::error_code ec;
    fs::remove(p, ec);
    if (ok) got = config.getNetworkConfig().closed_loop.iono_source;
    return ok;
}

}  // namespace

TEST(NetworkIonoWire, TheLoaderTakesTheWireSourceWithoutLogsAndRefusesAnUnknownSource) {
    std::string got;
    EXPECT_TRUE(loadsIonoSource("wire", "", got));
    EXPECT_EQ(got, "wire");
    EXPECT_TRUE(loadsIonoSource("file", "D:/some/logs", got));
    EXPECT_EQ(got, "file");
    EXPECT_FALSE(loadsIonoSource("file", "", got));      // the file source still needs its logs folder
    EXPECT_FALSE(loadsIonoSource("tiles", "", got));     // not a source
}
