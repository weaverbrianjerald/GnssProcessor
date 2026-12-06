/**
 * @file test_network_iono_file_read_edges.cpp
 * @brief NetworkIonoFile::read on the line and field cases the block reader must read as the getline + std::stod
 *        reader did: CRLF line ends, comment and blank lines, a last line without a newline, short rows, a row
 *        whose receiver column is not listed although the line contains a listed name, and number fields that
 *        std::from_chars does not take whole (a leading '+' or space, trailing text, hex, inf, out of range,
 *        empty), which go to std::stod as before.
 *
 * The expected values follow the std::stod reader: a field is a number when std::stod parses a non-empty prefix to
 * a finite value (so "+1.5", " 2.25", "1.75abc" and "0x1p-2" are numbers; "inf", "1e400" and "" are not).
 */
#include <gtest/gtest.h>

#include "realtime/NetworkIonoFile.hpp"

#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

constexpr double kT0 = 2420.0 * 604800.0 + 97200.0;

void writeBinary(const fs::path& p, const std::string& bytes) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << bytes;
}

/// Four traces with CRLF line ends, comments, blank lines and no newline after the last line of each.
fs::path writeEdgeTraces(const std::string& tag) {
    const fs::path dir = fs::temp_directory_path() / ("iono_file_edges_" + tag);
    fs::remove_all(dir);
    fs::create_directories(dir);
    writeBinary(dir / "network_ring_fix.csv",
                "# a comment before the header\r\n"
                "week,tow,station,sat,sig1,sig2,ring,candidate,state,refused\r\n"
                "\r\n"
                "2420,97200.000,AAAA00XXX,G01,L1C,L2W,2,1,held,\r\n"
                "# a comment row naming AAAA00XXX\r\n"
                "2420,97200.000,AAAA00XXXB,G02,L1C,L2W,2,1,held,\r\n"        // the listed name is only a substring
                "2420,97200.000,CCCC00XXX,G03,L1C,L2W,2,1,held,AAAA00XXX\r\n"  // a listed name in another column
                "2420,97200.000,AAAA00XXX\r\n"                                 // short row
                "2420,+97200.000,AAAA00XXX,G04,L1C,L2W,2,1,decided,");         // '+' sign, no final newline
    writeBinary(dir / "network_chain_edges.csv",
                "week,tow,system,family,band,comp,r1,edge_sta,edge_sat,child,parent,depth,target_m,target_cyc\r\n"
                "2420,97200.000,G,pair,L1C,0,R,AAAA00XXX,G05,G05,AAAA00XXX,1,0.0,0.0\r\n"
                "2420, 97200.000,G,pair,L2W,0,R,AAAA00XXX,G05,G05,AAAA00XXX,1,0.0,0.0\r\n"   // leading space
                "2420,97200.000,G,pair,L1C,0,R,CCCC00XXX,G06,G06,AAAA00XXX,1,0.0,0.0\r\n"
                "\r\n");
    writeBinary(dir / "network_ionosphere.csv",
                "week,tow,station,sat,iono_m,elevation_deg,azimuth_deg,x_lin_m,iono_total_m\r\n"
                "2420,97200.000,AAAA00XXX,G01,0.1,40.0,90.0,1.0,1.5\r\n"
                "2420,97200.000,AAAA00XXX,G02,0.1,40.0,90.0,1.0,1.75abc\r\n"    // trailing text: 1.75
                "2420,97200.000,AAAA00XXX,G03,0.1,40.0,90.0,1.0,0x1p-2\r\n"     // hex: 0.25
                "2420,97200.000,AAAA00XXX,G04,0.1,40.0,90.0,1.0,inf\r\n"        // not finite: dropped
                "2420,97200.000,AAAA00XXX,G05,0.1,40.0,90.0,1.0,1e400\r\n"      // out of range: dropped
                "2420,97200.000,AAAA00XXX,G06,0.1,40.0,90.0,1.0,\r\n"           // empty: dropped
                "2420,97200.000,AAAA00XXX,G07,0.1, 41.5,90.0,1.0,+2.25\r\n"     // leading space and '+'
                "2420,97200.000,AAAA00XXXB,G08,0.1,40.0,90.0,1.0,9.0\r\n"
                "2420,97200.000,AAAA00XXX,G09,0.1,40.0,90.0,1.0,-0.0\r\n"
                "2420,97200.000,AAAA00XXX,G10,0.1,40.0,90.0");                  // short row, no final newline
    writeBinary(dir / "network_stations.csv",
                "station,role,ecef_x,ecef_y,ecef_z,phase_tracking\r\n"
                "AAAA00XXX,network,4075580.0,931854.0,+4801568.0,G:L1C L2W\r\n"
                "AAAA00XXXB,network,1.0,2.0,3.0,G:L1C L2W");
    return dir;
}

}  // namespace

TEST(NetworkIonoFileReadEdges, LinesFieldsAndNumbersAsTheStodReader) {
    const fs::path dir = writeEdgeTraces("read");
    std::string error;
    const NetworkIonoFile f = NetworkIonoFile::read(dir.string(), { "AAAA00XXX" }, error);
    ASSERT_TRUE(error.empty()) << error;
    EXPECT_EQ(f.counts().ring_fix_rows, 2u);   // G01 held, G04 decided ('+97200.000' is a number)
    EXPECT_EQ(f.counts().pin_rows, 2u);        // both G05 bands (' 97200.000' is a number)
    EXPECT_EQ(f.counts().rows, 5u);            // G01, G02, G03, G07, G09
    EXPECT_EQ(f.counts().epochs, 1u);
    EXPECT_EQ(f.counts().rows_integer, 1u);    // G01 (the G04 and G05 rows are dropped: inf, out of range)
    const NetworkIonoEpoch* e = f.epochAt(kT0);
    ASSERT_NE(e, nullptr);
    const auto& a = e->at("AAAA00XXX");
    EXPECT_EQ(a.size(), 5u);
    EXPECT_DOUBLE_EQ(a.at("G01").iono_m, 1.5);
    EXPECT_TRUE(a.at("G01").integer);
    EXPECT_DOUBLE_EQ(a.at("G02").iono_m, 1.75);
    EXPECT_DOUBLE_EQ(a.at("G03").iono_m, 0.25);
    EXPECT_DOUBLE_EQ(a.at("G07").iono_m, 2.25);
    EXPECT_DOUBLE_EQ(a.at("G07").elevation_deg, 41.5);
    EXPECT_EQ(a.at("G09").iono_m, 0.0);
    EXPECT_TRUE(std::signbit(a.at("G09").iono_m));
    EXPECT_EQ(a.count("G04"), 0u);
    EXPECT_EQ(a.count("G05"), 0u);
    EXPECT_EQ(a.count("G06"), 0u);
    EXPECT_EQ(e->count("AAAA00XXXB"), 0u);
    std::array<double, 3> p{};
    EXPECT_TRUE(f.position("AAAA00XXX", p));
    EXPECT_DOUBLE_EQ(p[2], 4801568.0);
    EXPECT_FALSE(f.position("AAAA00XXXB", p));
    fs::remove_all(dir);
}
