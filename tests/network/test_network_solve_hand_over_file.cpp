/**
 * @file test_network_solve_hand_over_file.cpp
 * @brief Unit tests of a hand-over as a file (network/solve/SolveHandOverFile.hpp): exact to the bit, stations by name,
 *        and every damaged or foreign file refused with its reason and without a trace in the reader's hand-over.
 */
#include <gtest/gtest.h>

#include "network/solve/SolveHandOverFile.hpp"
#include "../support/TestTempDir.hpp"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

std::uint64_t bits(double v) {
    std::uint64_t b;
    std::memcpy(&b, &v, sizeof(b));
    return b;
}

SignalId sig(System sys, const char* code) { return *SignalId::fromObsCode(sys, code); }

const std::vector<std::string> kNames{"ALGO00CAN", "POHN00FSM", "WTZZ00DEU"};

/// Two satellites at station 0, one at station 2, nothing at station 1; numbers that a text form would round.
SolveHandOver sample() {
    SolveHandOver h;
    h.valid = h.complete = true;
    h.t_s = 1463702400.0 + 0.1;
    h.sigma0 = 1.0 / 3.0;
    h.shared_label = {"CLK:G05", "PB:G05:L1C", "CLK:E11"};
    h.shared_value = {1.0e-300, -0.0, 12345.678901234567};
    for (std::size_t c = 0; c < h.shared_label.size(); ++c) h.shared_place.emplace(h.shared_label[c], static_cast<int>(c));
    h.local.resize(3);
    h.sights.resize(3);
    const SatId g05 = *SatId::parse("G05"), e11 = *SatId::parse("E11");
    h.local[0][zwdRef()] = HandOverValue{0.1 + 0.2, 0.1, 0.004};
    h.local[0][rxPositionRef(2)] = HandOverValue{-0.0017, 0.0, 1.0e-3};
    h.local[0][ambiguityRef(g05, sig(System::GPS, "L1C"))] = HandOverValue{std::nextafter(7.0, 8.0), 7.0, -1.0};
    h.local[2][phaseColourRef(e11)] = HandOverValue{std::numeric_limits<double>::denorm_min(), 0.0, std::numeric_limits<double>::quiet_NaN()};
    HandOverSight s;
    s.ref = {ambiguityRef(g05, sig(System::GPS, "L1C")), ambiguityRef(g05, sig(System::GPS, "L2W")), phaseColourRef(g05)};
    s.cov = Eigen::Matrix3d{{1.0 / 7.0, 0.1, -0.2}, {0.1, 1.0 / 9.0, 0.3}, {-0.2, 0.3, 1.0 / 11.0}};
    s.arcs = {HandOverArc{sig(System::GPS, "L1C"), h.t_s - 30.0, false}, HandOverArc{sig(System::GPS, "L2W"), -1.0, true}};
    s.code = {sig(System::GPS, "C1C"), sig(System::GPS, "C2W")};
    s.phase = {sig(System::GPS, "L1C"), sig(System::GPS, "L2W")};
    s.windup_cyc = -3.0 + 1.0 / 3.0;
    s.windup_s = h.t_s;
    h.sights[0][g05] = s;
    h.sights[2][e11] = HandOverSight{};   // a line of sight without a covariance
    h.links = {HandOverLink{0, g05, sig(System::GPS, "L1C"), sig(System::GPS, "L2W"), 7, -3, h.t_s - 600.0},
               HandOverLink{2, e11, sig(System::Galileo, "L1C"), sig(System::Galileo, "L5Q"), -9007199254740993LL, 1, h.t_s}};
    return h;
}

void expectSameSight(const HandOverSight& a, const HandOverSight& b) {
    ASSERT_EQ(a.ref.size(), b.ref.size());
    for (std::size_t k = 0; k < a.ref.size(); ++k) EXPECT_TRUE(a.ref[k] == b.ref[k]);
    ASSERT_EQ(a.cov.rows(), b.cov.rows());
    ASSERT_EQ(a.cov.cols(), b.cov.cols());
    for (Eigen::Index k = 0; k < a.cov.size(); ++k) EXPECT_EQ(bits(a.cov.data()[k]), bits(b.cov.data()[k]));
    ASSERT_EQ(a.arcs.size(), b.arcs.size());
    for (std::size_t k = 0; k < a.arcs.size(); ++k) {
        EXPECT_TRUE(a.arcs[k].signal == b.arcs[k].signal);
        EXPECT_EQ(bits(a.arcs[k].start_s), bits(b.arcs[k].start_s));
        EXPECT_EQ(a.arcs[k].released, b.arcs[k].released);
    }
    EXPECT_EQ(a.code, b.code);
    EXPECT_EQ(a.phase, b.phase);
    EXPECT_EQ(bits(a.windup_cyc), bits(b.windup_cyc));
    EXPECT_EQ(bits(a.windup_s), bits(b.windup_s));
}

void expectSameStation(const SolveHandOver& a, std::size_t i, const SolveHandOver& b, std::size_t j) {
    ASSERT_EQ(a.local[i].size(), b.local[j].size());
    for (const auto& [ref, v] : a.local[i]) {
        const auto it = b.local[j].find(ref);
        ASSERT_NE(it, b.local[j].end()) << describe(ref);
        EXPECT_EQ(bits(v.value), bits(it->second.value));
        EXPECT_EQ(bits(v.x_lin), bits(it->second.x_lin));
        EXPECT_EQ(bits(v.sigma), bits(it->second.sigma));
    }
    ASSERT_EQ(a.sights[i].size(), b.sights[j].size());
    for (const auto& [sat, s] : a.sights[i]) expectSameSight(s, b.sights[j].at(sat));
}

std::string slurp(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

void spill(const fs::path& p, const std::string& s) { std::ofstream(p, std::ios::binary | std::ios::trunc) << s; }

fs::path written(const char* name) {
    const fs::path p = gnss_test::tempDir() / name;
    std::string why;
    EXPECT_TRUE(writeSolveHandOver(p, sample(), kNames, why)) << why;
    return p;
}

}  // namespace

TEST(SolveHandOverFile, ComesBackExactToTheBit) {
    const fs::path p = written("exact.bin");
    EXPECT_FALSE(fs::exists(p.string() + ".part"));
    const SolveHandOver a = sample();
    SolveHandOver b;
    const SolveHandOverRead r = readSolveHandOver(p, kNames, b);
    ASSERT_TRUE(r.ok) << r.why;
    EXPECT_EQ(r.stations, 3);
    EXPECT_EQ(r.stations_unknown, 0);
    EXPECT_TRUE(b.valid && b.complete);
    EXPECT_EQ(b.sol, nullptr);
    EXPECT_EQ(bits(a.t_s), bits(b.t_s));
    EXPECT_EQ(bits(a.sigma0), bits(b.sigma0));
    EXPECT_EQ(a.shared_label, b.shared_label);
    EXPECT_EQ(a.shared_place, b.shared_place);
    for (std::size_t c = 0; c < a.shared_value.size(); ++c) EXPECT_EQ(bits(a.shared_value[c]), bits(b.shared_value[c]));
    for (std::size_t i = 0; i < 3; ++i) expectSameStation(a, i, b, i);
    ASSERT_EQ(b.links.size(), 2u);
    EXPECT_EQ(b.links[1].station, 2);
    EXPECT_TRUE(b.links[1].signal_2 == a.links[1].signal_2);
    EXPECT_EQ(b.links[1].n1, a.links[1].n1);
    EXPECT_EQ(bits(b.links[0].decided_s), bits(a.links[0].decided_s));
    // Written again from what was read: the same file.
    std::string why;
    ASSERT_TRUE(writeSolveHandOver(gnss_test::tempDir() / "again.bin", b, kNames, why)) << why;
    EXPECT_EQ(slurp(gnss_test::tempDir() / "again.bin"), slurp(p));
}

TEST(SolveHandOverFile, StationsGoByName) {
    const fs::path p = written("names.bin");
    const SolveHandOver a = sample();
    SolveHandOver b;
    const SolveHandOverRead r = readSolveHandOver(p, {"WTZZ00DEU", "CEDU00AUS", "POHN00FSM"}, b);
    ASSERT_TRUE(r.ok) << r.why;
    EXPECT_EQ(r.stations, 2);
    EXPECT_EQ(r.stations_unknown, 1);   // ALGO
    ASSERT_EQ(b.local.size(), 3u);
    expectSameStation(a, 2, b, 0);
    EXPECT_TRUE(b.local[1].empty());    // CEDU is not in the file
    EXPECT_TRUE(b.local[2].empty());
    ASSERT_EQ(b.links.size(), 1u);      // ALGO's pair went with it
    EXPECT_EQ(b.links[0].station, 0);
}

TEST(SolveHandOverFile, ADamagedOrForeignFileIsRefusedAndLeavesTheReaderAlone) {
    const std::string whole = slurp(written("damaged.bin"));
    const fs::path p = gnss_test::tempDir() / "damaged.bin";
    const auto refused = [&](const std::string& text, const std::string& reason) {
        spill(p, text);
        SolveHandOver h;
        h.t_s = 42.0;
        const SolveHandOverRead r = readSolveHandOver(p, kNames, h);
        EXPECT_FALSE(r.ok) << reason;
        EXPECT_NE(r.why.find(reason), std::string::npos) << r.why;
        EXPECT_EQ(h.t_s, 42.0);
        EXPECT_FALSE(h.valid);
    };
    refused("", "not a hand-over file");
    refused("E,2420,172800.0\n" + std::string(100, 'x'), "not a hand-over file");
    refused(whole.substr(0, whole.size() - 1), "length");
    refused(whole + "x", "length");
    std::string s = whole;
    s[s.size() / 2] = static_cast<char>(s[s.size() / 2] ^ 1);   // one bit
    refused(s, "hash");
    s = whole;
    s[8] = static_cast<char>(kSolveHandOverFileVersion + 1);
    refused(s, "version");
    fs::remove(p);
    SolveHandOver h;
    EXPECT_EQ(readSolveHandOver(p, kNames, h).why, "cannot be opened");
}

TEST(SolveHandOverFile, OnlyACompleteHandOverIsWritten) {
    const fs::path p = gnss_test::tempDir() / "incomplete.bin";
    SolveHandOver h = sample();
    std::string why;
    h.complete = false;
    EXPECT_FALSE(writeSolveHandOver(p, h, kNames, why));
    h.complete = true;
    EXPECT_FALSE(writeSolveHandOver(p, h, {"ALGO00CAN"}, why));
    EXPECT_FALSE(writeSolveHandOver(gnss_test::tempDir() / "no_such_folder" / "x.bin", h, kNames, why));
    EXPECT_FALSE(why.empty());
    EXPECT_FALSE(fs::exists(p));
}

TEST(SolveHandOverFile, ItsNameIsItsEpoch) {
    EXPECT_EQ(solveHandOverFileName(2420.0 * 604800.0 + 183600.0), "hand_over_2420_183600000.bin");
    EXPECT_EQ(solveHandOverFileName(2420.0 * 604800.0 + 30.0), "hand_over_2420_000030000.bin");
    EXPECT_EQ(solveHandOverFileName(2420.0 * 604800.0 + 1.25), "hand_over_2420_000001250.bin");
}

TEST(SolveHandOverFile, AFolderNamesItsEpochsInTheOrderOfTime) {
    const fs::path folder = gnss_test::tempDir() / "epochs_of_a_folder";
    EXPECT_TRUE(solveHandOverEpochs(folder).empty());
    fs::create_directories(folder);
    const double a = 2420.0 * 604800.0 - 30.0, b = 2420.0 * 604800.0, c = 2420.0 * 604800.0 + 1.25;   // over the end of a week
    for (const double t_s : {c, a, b}) std::ofstream(folder / solveHandOverFileName(t_s)) << "x";
    for (const char* other : {"hand_over_2420_000030000.bin.part", "hand_over_2420.bin", "xhand_over_2420_000030000.bin", "products.txt"})
        std::ofstream(folder / other) << "x";
    EXPECT_EQ(solveHandOverEpochs(folder), (std::vector<double>{a, b, c}));
}
