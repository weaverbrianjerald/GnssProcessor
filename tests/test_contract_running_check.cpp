/**
 * @file test_contract_running_check.cpp
 * @brief The producer run on the wire (the S line's run= and runt=, the snapshot's RUN record, the head reader) and the
 *        user's running check of the S line (products/ContractRunningCheck.hpp).
 */
#include <gtest/gtest.h>

#include "products/ContractRunningCheck.hpp"
#include "products/NetworkProductIO.hpp"
#include "products/NetworkStateSnapshot.hpp"
#include "support/TestTempDir.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

using namespace GnssProcessor;

namespace {

/// A contract as a producer with the generation id writes it.
SbasisContract contractWithId(uint32_t gid, uint32_t run, const std::string& run_start) {
    SbasisContract c;
    c.decl.reference_receiver_id = "REF000XXX";
    c.apriori_product_id = "CODFIN2026316";
    c.decl.clock_pivot_sat["G"] = "G05";
    c.generation_id = gid;
    c.run_count = run;
    c.run_start = run_start;
    return c;
}

/// The first S line of a file.
std::string firstSLine(const std::filesystem::path& p) {
    std::ifstream in(p);
    std::string line;
    while (std::getline(in, line))
        if (line.rfind("S,", 0) == 0) return line;
    return {};
}

/// The S line of a contract, written by the writer and read back by the reader.
SbasisContract roundTrip(const SbasisContract& c, std::string* text = nullptr) {
    const std::filesystem::path p = gnss_test::tempDir() / "products.txt";
    { NetworkProductWriter w(p.string(), c); EXPECT_TRUE(w.good()); }
    if (text) *text = firstSLine(p);
    SbasisContract back;
    bool ok = false;
    NetworkProductReader::read(p.string(), &back, &ok);
    EXPECT_TRUE(ok);
    return back;
}

const std::string kBase =
    "S,REF000XXX,1,wu93,1,0,1,2,0.05,1,CODFIN2026316,E:E05,G:G05,gid=1478483200,run=1,runt=2444/345600,"
    "cbpin=G:L1C-L2W,cbpin=E:L1C-L5Q,pdr=AAAA00XXX,wumode=accumulated";

/// kBase with one token replaced.
std::string with(const std::string& from, const std::string& to) {
    std::string s = kBase;
    const auto at = s.find(from);
    EXPECT_NE(at, std::string::npos) << from;
    s.replace(at, from.size(), to);
    return s;
}

}  // namespace

// ---- the wire ------------------------------------------------------------------------------------------------------

TEST(RunMarkWire, NoTokenWithoutACount) {
    std::string text;
    const SbasisContract back = roundTrip(contractWithId(1478483200, 0, ""), &text);
    EXPECT_EQ(text.find("run="), std::string::npos) << text;
    EXPECT_EQ(text.find("runt="), std::string::npos) << text;
    EXPECT_EQ(back.run_count, 0u);
    EXPECT_TRUE(back.run_start.empty());
}

TEST(RunMarkWire, CountAndStartAfterTheIdAndReadBack) {
    std::string text;
    const SbasisContract back = roundTrip(contractWithId(1478483200, 3, "2444/356430"), &text);
    EXPECT_NE(text.find(",gid=1478483200,run=3,runt=2444/356430"), std::string::npos) << text;
    EXPECT_EQ(back.generation_id, 1478483200u);
    EXPECT_EQ(back.run_count, 3u);
    EXPECT_EQ(back.run_start, "2444/356430");
    EXPECT_EQ(back.s_line, text);   // the line as read, for the running check
    // A pivot entry is still a pivot: the run tokens hold no ':'.
    EXPECT_EQ(back.decl.clock_pivot_sat.size(), 1u);
}

TEST(RunMarkWire, HeadRunCountReadsTheFirstSLine) {
    const std::filesystem::path dir = gnss_test::tempDir();
    EXPECT_EQ(NetworkProductReader::headRunCount((dir / "absent.txt").string()), 0u);
    const std::filesystem::path p = dir / "products.txt";
    { NetworkProductWriter w(p.string(), contractWithId(1478483200, 5, "2444/356430")); }
    EXPECT_EQ(NetworkProductReader::headRunCount(p.string()), 5u);
    { NetworkProductWriter w(p.string(), contractWithId(1478483200, 0, "")); }
    EXPECT_EQ(NetworkProductReader::headRunCount(p.string()), 0u);
}

TEST(RunMarkWire, NextRunCountIsOneWithoutACountedSnapshot) {
    EXPECT_EQ(NetworkProductReader::nextRunCount(0, 0), 1u);
    EXPECT_EQ(NetworkProductReader::nextRunCount(0, 7), 1u);   // a cold start after a counted file: run 1 of its own
}

TEST(RunMarkWire, NextRunCountFollowsTheLargerCountAtAResume) {
    EXPECT_EQ(NetworkProductReader::nextRunCount(1, 0), 2u);   // the first resume
    EXPECT_EQ(NetworkProductReader::nextRunCount(3, 2), 4u);   // the snapshot is newer than the file's run
    // A step back: run 3 wrote the file, the start resumes a snapshot of run 1; the count moves on to 4, not to 2.
    EXPECT_EQ(NetworkProductReader::nextRunCount(1, 3), 4u);
}

// ---- the snapshot --------------------------------------------------------------------------------------------------

TEST(RunMarkSnapshot, RecordOnlyWithACountAndReadBack) {
    NetworkStateSnapshot s;
    s.snap_week = 2444;
    s.snap_tow = 356430.0;
    std::ostringstream none;
    NetworkStateSnapshotIO::serialize(none, s);
    EXPECT_EQ(none.str().find("RUN,"), std::string::npos);

    s.run_count = 4;
    std::ostringstream os;
    NetworkStateSnapshotIO::serialize(os, s);
    EXPECT_NE(os.str().find("\nRUN,4\n"), std::string::npos);
    NetworkStateSnapshot r;
    std::string err;
    std::istringstream is(os.str());
    ASSERT_TRUE(NetworkStateSnapshotIO::parse(is, r, &err)) << err;
    EXPECT_EQ(r.run_count, 4u);

    // A snapshot without the record reads 0.
    NetworkStateSnapshot r0;
    std::istringstream is0(none.str());
    ASSERT_TRUE(NetworkStateSnapshotIO::parse(is0, r0, &err)) << err;
    EXPECT_EQ(r0.run_count, 0u);
}

TEST(RunMarkSnapshot, ACountOfZeroIsRefused) {
    NetworkStateSnapshot s;
    s.run_count = 4;
    std::ostringstream os;
    NetworkStateSnapshotIO::serialize(os, s);
    std::string text = os.str();
    text.replace(text.find("\nRUN,4\n"), 7, "\nRUN,0\n");
    NetworkStateSnapshot r;
    std::string err;
    std::istringstream is(text);
    EXPECT_FALSE(NetworkStateSnapshotIO::parse(is, r, &err));
    EXPECT_NE(err.find("RUN"), std::string::npos) << err;
}

// ---- the running check ---------------------------------------------------------------------------------------------

TEST(ContractRunningCheck, EqualLinesAreSame) {
    ContractRunningCheck c;
    EXPECT_EQ(contractRunningObserve(c, kBase, 0.0).event, ContractRunningEvent::First);
    EXPECT_EQ(contractRunningObserve(c, kBase, 30.0).event, ContractRunningEvent::Same);
    // The repeated cbpin= tokens in another order, a new datum receiver and a new realized pivot are not the contract.
    const std::string moved = with("cbpin=G:L1C-L2W,cbpin=E:L1C-L5Q,pdr=AAAA00XXX", "cbpin=E:L1C-L5Q,cbpin=G:L1C-L2W,"
                                   "pdr=BBBB00XXX");
    EXPECT_EQ(contractRunningObserve(c, with("G:G05", "G:G07"), 60.0).event, ContractRunningEvent::Same);
    EXPECT_EQ(contractRunningObserve(c, moved, 90.0).event, ContractRunningEvent::Same);
    EXPECT_EQ(c.n_checked, 3);
    EXPECT_EQ(c.n_same, 3);
    EXPECT_EQ(c.n_different, 0);
}

TEST(ContractRunningCheck, AWarmResumeIsANewRunOnce) {
    ContractRunningCheck c;
    contractRunningObserve(c, kBase, 0.0);
    const std::string warm = with("run=1,runt=2444/345600", "run=2,runt=2444/356430");
    const ContractRunningStep s = contractRunningObserve(c, warm, 10830.0);
    EXPECT_EQ(s.event, ContractRunningEvent::NewRun);
    EXPECT_TRUE(s.diff.changed.empty());
    EXPECT_TRUE(s.diff.run_changed);
    EXPECT_FALSE(s.diff.generation_changed);
    // Its re-broadcast is the same run: not counted again.
    EXPECT_EQ(contractRunningObserve(c, warm, 10860.0).event, ContractRunningEvent::Same);
    EXPECT_EQ(c.n_run, 1);
}

TEST(ContractRunningCheck, AColdStartIsANewGeneration) {
    ContractRunningCheck c;
    contractRunningObserve(c, kBase, 0.0);
    const std::string cold = with("gid=1478483200,run=1,runt=2444/345600", "gid=1478494230,run=2,runt=2444/356430");
    const ContractRunningStep s = contractRunningObserve(c, cold, 10830.0);
    EXPECT_EQ(s.event, ContractRunningEvent::NewGeneration);
    EXPECT_TRUE(s.diff.changed.empty());
    EXPECT_EQ(c.n_generation, 1);
    EXPECT_EQ(c.n_run, 1);
}

TEST(ContractRunningCheck, AChangedFieldIsRefusedUntilALineMatches) {
    ContractRunningCheck c;
    contractRunningObserve(c, kBase, 1000.0);
    const std::string other = with("CODFIN2026316", "CODFIN2026317");
    const ContractRunningStep s = contractRunningObserve(c, other, 1030.0);
    EXPECT_EQ(s.event, ContractRunningEvent::Refused);
    ASSERT_EQ(s.diff.changed_keys.size(), 1u);
    EXPECT_EQ(s.diff.changed_keys[0], "apriori_product_id");
    EXPECT_EQ(s.diff.changed[0], "apriori_product_id 'CODFIN2026316' -> 'CODFIN2026317'");
    EXPECT_TRUE(c.refused);
    EXPECT_EQ(contractRunningObserve(c, other, 1060.0).event, ContractRunningEvent::StillRefused);
    EXPECT_EQ(contractRunningObserve(c, kBase, 1330.0).event, ContractRunningEvent::Restored);
    EXPECT_FALSE(c.refused);
    EXPECT_DOUBLE_EQ(c.refused_total_s, 300.0);
    EXPECT_EQ(c.n_different, 2);
    EXPECT_EQ(c.n_restored, 1);
}

TEST(ContractRunningCheck, ATokenThisReaderDoesNotKnowIsCompared) {
    ContractRunningCheck c;
    contractRunningObserve(c, kBase, 0.0);
    // A field a later producer adds (an orbit file's hash): compared with no change of the check.
    const ContractRunningStep s = contractRunningObserve(c, kBase + ",orbh=9f2c", 30.0);
    EXPECT_EQ(s.event, ContractRunningEvent::Refused);
    ASSERT_EQ(s.diff.changed_keys.size(), 1u);
    EXPECT_EQ(s.diff.changed_keys[0], "orbh");
    // A token gone is a difference too.
    ContractRunningCheck d;
    contractRunningObserve(d, kBase, 0.0);
    EXPECT_EQ(contractRunningObserve(d, with(",wumode=accumulated", ""), 30.0).event, ContractRunningEvent::Refused);
}

TEST(ContractRunningCheck, RunEndLineCountsARefusalInForce) {
    ContractRunningCheck c;
    contractRunningObserve(c, kBase, 0.0);
    contractRunningObserve(c, with("wumode=accumulated", "wumode=fractional"), 100.0);
    const std::string line = contractRunningRunEndLine(c, 400.0);
    EXPECT_NE(line.find("S lines read 2 (1 checked after the first): equal 0, different 1 (wumode)"), std::string::npos)
        << line;
    EXPECT_NE(line.find("one in force at the end"), std::string::npos) << line;
    EXPECT_NE(line.find("data seconds under a refused contract 300"), std::string::npos) << line;
}
