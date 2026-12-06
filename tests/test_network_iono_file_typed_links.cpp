/**
 * @file test_network_iono_file_typed_links.cpp
 * @brief NetworkIonoFile::read's integer verdicts where its whole-day sets hold typed links (the receiver and the
 *        satellite as indices, the chain's pins as sorted pairs of link and band).
 *
 * The verdict of a link at an epoch is: held or decided in the ring-fix trace, or two or more distinct bands
 * pinned with a target in the chain trace.  Cases where the typed form could differ from sets keyed by text:
 *  - one band pinned on two rows of the same link counts once (not integer);
 *  - a link both held and pinned on two bands is integer once (the counts stay per row);
 *  - the same satellite and receiver held at one epoch only: the next epoch is not integer;
 *  - a receiver listed twice keeps its rows, its verdicts and its counts;
 *  - a satellite met only in the ionosphere trace (no index in the other two) is not integer;
 *  - a receiver not listed whose rows hold or pin a listed receiver's satellite gives that receiver nothing.
 *
 * Suite NetworkIonoFileTypedLinks is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "realtime/NetworkIonoFile.hpp"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

constexpr double kT0 = 2420.0 * 604800.0 + 97200.0;   // week 2420, 03:00 on day 1 of the week

/// Write the four traces of a small network run (two epochs, 30 s apart) into a fresh folder.
fs::path writeTraces(const std::string& tag) {
    const fs::path dir = fs::temp_directory_path() / ("iono_file_typed_test_" + tag);
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::ofstream(dir / "network_ring_fix.csv")
        << "week,tow,station,sat,sig1,sig2,ring,candidate,state,refused\n"
        << "2420,97200.000,AAAA00XXX,G01,L1C,L2W,2,1,held,\n"       // G01 held at the first epoch only
        << "2420,97200.000,AAAA00XXX,G06,L1C,L2W,2,1,held,\n"       // G06 held and pinned on two bands
        << "2420,97200.000,ZZZZ00XXX,G02,L1C,L2W,2,1,held,\n";      // not listed: gives AAAA00XXX nothing
    std::ofstream(dir / "network_chain_edges.csv")
        << "week,tow,system,family,band,comp,r1,edge_sta,edge_sat,child,parent,depth,target_m,target_cyc\n"
        << "2420,97200.000,G,pair,L1C,0,R,AAAA00XXX,G03,G03,AAAA00XXX,1,0.0,0.0\n"   // G03: one band, twice
        << "2420,97200.000,G,pair,L1C,1,R,AAAA00XXX,G03,G03,AAAA00XXX,2,0.0,0.0\n"
        << "2420,97200.000,G,pair,L1C,0,R,AAAA00XXX,G06,G06,AAAA00XXX,1,0.0,0.0\n"
        << "2420,97200.000,G,pair,L2W,0,R,AAAA00XXX,G06,G06,AAAA00XXX,1,0.0,0.0\n"
        << "2420,97230.000,G,pair,L1C,0,R,AAAA00XXX,G04,G04,AAAA00XXX,1,0.0,0.0\n"   // G04: two bands, second epoch
        << "2420,97230.000,G,pair,L2W,0,R,AAAA00XXX,G04,G04,AAAA00XXX,1,0.0,0.0\n"
        << "2420,97200.000,G,pair,L1C,0,R,ZZZZ00XXX,G05,G05,ZZZZ00XXX,1,0.0,0.0\n"   // not listed
        << "2420,97200.000,G,pair,L2W,0,R,ZZZZ00XXX,G05,G05,ZZZZ00XXX,1,0.0,0.0\n";
    std::ofstream iono(dir / "network_ionosphere.csv");
    iono << "week,tow,station,sat,iono_m,elevation_deg,azimuth_deg,x_lin_m,iono_total_m\n";
    for (const char* tow : { "97200.000", "97230.000" })
        for (const char* sat : { "G01", "G02", "G03", "G04", "G05", "G06", "G07" })
            iono << "2420," << tow << ",AAAA00XXX," << sat << ",0.1,40.0,90.0,1.0,1.5\n";
    std::ofstream(dir / "network_stations.csv")
        << "station,role,ecef_x,ecef_y,ecef_z,phase_tracking\n"
        << "AAAA00XXX,network,4075580.0,931854.0,4801568.0,G:L1C L2W\n";
    return dir;
}

}  // namespace

TEST(NetworkIonoFileTypedLinks, VerdictsByLinkAndEpoch) {
    const fs::path dir = writeTraces("verdicts");
    // AAAA00XXX listed twice: the same rows, verdicts and counts as listed once.
    for (const std::vector<std::string>& listed : { std::vector<std::string>{ "AAAA00XXX" },
                                                    std::vector<std::string>{ "AAAA00XXX", "AAAA00XXX" } }) {
        std::string error;
        const NetworkIonoFile f = NetworkIonoFile::read(dir.string(), listed, error);
        ASSERT_TRUE(error.empty()) << error;
        EXPECT_EQ(f.counts().epochs, 2u);
        EXPECT_EQ(f.counts().rows, 14u);
        EXPECT_EQ(f.counts().ring_fix_rows, 2u);   // the two rows of the listed receiver
        EXPECT_EQ(f.counts().pin_rows, 6u);        // the six pin rows of the listed receiver
        const NetworkIonoEpoch* e1 = f.epochAt(kT0);
        const NetworkIonoEpoch* e2 = f.epochAt(kT0 + 30.0);
        ASSERT_NE(e1, nullptr);
        ASSERT_NE(e2, nullptr);
        const auto& a1 = e1->at("AAAA00XXX");
        const auto& a2 = e2->at("AAAA00XXX");
        EXPECT_TRUE(a1.at("G01").integer);    // held
        EXPECT_FALSE(a2.at("G01").integer);   // held at the first epoch only
        EXPECT_FALSE(a1.at("G02").integer);   // held by a receiver not listed
        EXPECT_FALSE(a1.at("G03").integer);   // one band, pinned on two rows
        EXPECT_FALSE(a1.at("G04").integer);   // two bands pinned at the second epoch only
        EXPECT_TRUE(a2.at("G04").integer);
        EXPECT_FALSE(a1.at("G05").integer);   // pinned by a receiver not listed
        EXPECT_TRUE(a1.at("G06").integer);    // held and pinned on two bands
        EXPECT_FALSE(a2.at("G06").integer);
        EXPECT_FALSE(a1.at("G07").integer);   // met only in the ionosphere trace
        EXPECT_FALSE(a2.at("G07").integer);
        EXPECT_EQ(f.counts().rows_integer, 3u);   // G01 and G06 at the first epoch, G04 at the second
    }
}
