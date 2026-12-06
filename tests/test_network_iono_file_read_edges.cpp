/**
 * @file test_network_iono_file_read_edges.cpp
 * @brief NetworkIonoFile::read on the line and field cases the block reader must read as the getline + std::stod
 *        reader did: CRLF line ends, comment and blank lines, a last line without a newline, short rows, a row
 *        whose receiver column is not listed although the line contains a listed name, and number fields that
 *        std::from_chars does not take whole (a leading '+' or space, trailing text, hex, inf, out of range,
 *        empty), which go to std::stod as before.
 *
 * The traces are read in 4 MB blocks, one block held at a time, the unfinished last line carried into the next
 * block.  A second case reads traces longer than a block: a line whose newline is a block's last byte, a line that
 * crosses a block's end, a CRLF pair whose CR and LF fall on the two sides of a block's end, a last line without a
 * newline that ends exactly at a block's end, and two empty traces (a header with and without its newline).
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

namespace {

/// The reader's block (NetworkIonoFile.cpp, TraceLines): 4 MB of the trace after its header.
constexpr std::size_t kTraceBlock = std::size_t{1} << 22;

/// An ionosphere trace whose rows are numbered: row i is satellite G(i % 32 + 1) at epoch i / 32 (30 s apart),
/// with iono_total_m = i.  The unused azimuth field pads a row to a chosen length.
struct NumberedIonoTrace {
    std::string data;      ///< Everything after the header line.
    std::size_t rows{ 0 };

    static std::string sat(std::size_t i) {
        const std::size_t n = i % 32 + 1;
        return (n < 10 ? "G0" : "G") + std::to_string(n);
    }
    static double gpsSeconds(std::size_t i) { return kT0 + 30.0 * static_cast<double>(i / 32); }

    std::string row(std::size_t pad, const char* eol) const {
        const std::size_t i = rows;
        return "2420," + std::to_string(97200 + 30 * (i / 32)) + ".000,AAAA00XXX," + sat(i) + ",0.1,40.0,90.0"
             + std::string(pad, '0') + ",1.0," + std::to_string(i) + eol;
    }
    std::size_t add(std::size_t pad = 0, const char* eol = "\n") {
        data += row(pad, eol);
        return rows++;
    }
    /// Rows until the data ends exactly at @p end; the last row ends with @p eol.  Returns that row's number.
    std::size_t addUntil(std::size_t end, const char* eol = "\n") {
        while (data.size() + 3 * row(0, eol).size() < end) add();   // leaves room for one row and its padding
        const std::size_t base = row(0, eol).size();
        return add(end - data.size() - base, eol);
    }
};

}  // namespace

TEST(NetworkIonoFileReadEdges, TracesLongerThanABlockReadLineByLine) {
    // The trace is read in 4 MB blocks with the unfinished last line carried into the next block.  Offsets below
    // count from the first byte after the header line, where the first block starts.
    const fs::path dir = fs::temp_directory_path() / "iono_file_edges_blocks";
    fs::remove_all(dir);
    fs::create_directories(dir);

    NumberedIonoTrace t;
    const std::size_t at_end_1 = t.addUntil(kTraceBlock);                 // its '\n' is the block's last byte
    const std::size_t after_1 = t.add();
    t.addUntil(2 * kTraceBlock - 10);
    const std::size_t straddling = t.add();                               // crosses the second block's end
    const std::size_t crlf = t.addUntil(3 * kTraceBlock + 1, "\r\n");     // CR at 3 blocks - 1, LF at 3 blocks
    const std::size_t after_3 = t.add();
    const std::size_t last = t.add();
    ASSERT_GT(t.data.size(), 3 * kTraceBlock);
    writeBinary(dir / "network_ionosphere.csv",
                "week,tow,station,sat,iono_m,elevation_deg,azimuth_deg,x_lin_m,iono_total_m\n" + t.data);

    // The receivers: 4 MB of rows of unlisted receivers, then the listed one, its line without a newline ending
    // exactly at the block's end (its ecef_z padded with zeros).
    std::string stations;
    for (std::size_t k = 0; stations.size() + 200 < kTraceBlock; ++k)
        stations += "Z" + std::to_string(k) + "00XXX,network,1.0,2.0,3.0,G:L1C L2W\n";
    const std::string head = "AAAA00XXX,network,4075580.0,931854.0,4801568.0";
    const std::string tail = ",G:L1C L2W";
    stations += head + std::string(kTraceBlock - stations.size() - head.size() - tail.size(), '0') + tail;
    ASSERT_EQ(stations.size(), kTraceBlock);
    writeBinary(dir / "network_stations.csv", "station,role,ecef_x,ecef_y,ecef_z,phase_tracking\n" + stations);

    // Two empty traces: a header with its newline and nothing after it, and a header without a newline.
    writeBinary(dir / "network_ring_fix.csv", "week,tow,station,sat,sig1,sig2,ring,candidate,state,refused\n");
    writeBinary(dir / "network_chain_edges.csv",
                "week,tow,system,family,band,comp,r1,edge_sta,edge_sat,child,parent,depth,target_m,target_cyc");

    std::string error;
    const NetworkIonoFile f = NetworkIonoFile::read(dir.string(), { "AAAA00XXX" }, error);
    ASSERT_TRUE(error.empty()) << error;
    EXPECT_EQ(f.counts().rows, t.rows);   // every row once: none lost or split at a block's end
    EXPECT_EQ(f.counts().epochs, (t.rows + 31) / 32);
    EXPECT_EQ(f.counts().ring_fix_rows, 0u);
    EXPECT_EQ(f.counts().pin_rows, 0u);
    EXPECT_EQ(f.counts().rows_integer, 0u);
    for (const std::size_t i : { std::size_t{ 0 }, at_end_1, after_1, straddling, crlf, after_3, last }) {
        const NetworkIonoEpoch* e = f.epochAt(NumberedIonoTrace::gpsSeconds(i));
        ASSERT_NE(e, nullptr) << i;
        const auto& links = e->at("AAAA00XXX");
        ASSERT_EQ(links.count(NumberedIonoTrace::sat(i)), 1u) << i;
        EXPECT_EQ(links.at(NumberedIonoTrace::sat(i)).iono_m, static_cast<double>(i)) << i;
        EXPECT_EQ(links.at(NumberedIonoTrace::sat(i)).elevation_deg, 40.0) << i;
    }
    std::array<double, 3> p{};
    ASSERT_TRUE(f.position("AAAA00XXX", p));
    EXPECT_EQ(p[2], 4801568.0);
    fs::remove_all(dir);
}
