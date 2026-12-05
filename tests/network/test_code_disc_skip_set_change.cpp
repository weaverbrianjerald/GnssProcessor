/**
 * @file test_code_disc_skip_set_change.cpp
 * @brief The code set-change skip (@c network.code_disc_skip_set_change): under the time-linked code
 *        datum a code channel's satellite set change no longer steps the code discontinuity counters.
 *
 * Covered:
 *  - a satellite set change steps every continuing member's code counter without the key and none with
 *    it, and the two run-end counters count the channels and the emissions it left out;
 *  - with the key, a re-seed mark (the time-linked datum's markSatDiscontinuity on the code and clock
 *    channels) still steps the marked satellite's code counters at a set-change epoch, a band-set change
 *    still steps that satellite, and the value-jump test still steps a jump;
 *  - the S-contract token cbsetskip=1 round-trips, is written (with its legend entry) only when armed,
 *    reaches the replay emitter and is reported by checkContract;
 *  - the loader refuses the key without network.code_datum_time_linked and accepts it with it.
 */
#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "ConfigLoadCapture.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "products/NetworkProductIO.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "../support/TestTempDir.hpp"   // per-process, per-test scratch directory

#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace GnssProcessor {
namespace {

using CodeSats = std::vector<std::pair<std::string, std::map<std::string, double>>>;

const GnssTime kT0{2444, 345630.0};

/// One emission of satellites with a clock and the given code biases (no phase biases).
NetworkSolutionEpoch codeEpoch(double dt_s, const CodeSats& sats) {
    NetworkSolutionEpoch sol;
    sol.epoch_time  = kT0;
    sol.epoch_time.tow += dt_s;
    sol.iod_ssr     = 3;
    sol.provider_id = 42;
    sol.solution_id = 1;
    for (const auto& [sat, biases] : sats) {
        NetworkSatSolution s;
        s.sat         = sat;
        s.has_clock   = true;
        s.clock_c0_m  = 0.0;
        s.code_bias_m = biases;
        sol.sats.push_back(s);
    }
    return sol;
}

const std::map<std::string, double> kTwoBand{{"C1C", 0.10}, {"C2W", 0.20}};

/// G01, G02, G03 at the first emission; G03 sets at the second (both channels change set).
void emitRiseThenSet(NetworkProductEmitter& em, SsrCorrectionStore& store) {
    em.emitToStore(codeEpoch(0.0, {{"G01", kTwoBand}, {"G02", kTwoBand}, {"G03", kTwoBand}}), store);
    em.emitToStore(codeEpoch(30.0, {{"G01", kTwoBand}, {"G02", kTwoBand}}), store);
}

}  // namespace

TEST(CodeDiscSkipSetChange, SetChangeStepsWithoutTheKeyAndNotWithIt) {
    SsrCorrectionStore store_off, store_on;
    NetworkProductEmitter off, on;
    on.setCodeDiscSkipSetChange(true);
    EXPECT_FALSE(off.codeDiscSkipSetChange());
    EXPECT_TRUE(on.codeDiscSkipSetChange());
    emitRiseThenSet(off, store_off);
    emitRiseThenSet(on, store_on);
    for (const char* sat : {"G01", "G02"})
        for (const char* sig : {"C1C", "C2W"}) {
            EXPECT_EQ(off.codeBiasDiscontinuityCounter(sat, sig), 1) << sat << ' ' << sig;
            EXPECT_EQ(on.codeBiasDiscontinuityCounter(sat, sig), 0) << sat << ' ' << sig;
        }
    // Two channels changed set once; four (satellite, signal) emissions were not declared.
    EXPECT_EQ(on.codeSetChangesSeen(), 2);
    EXPECT_EQ(on.codeSetStepsNotDeclared(), 4);
    // Not armed: nothing counted.
    EXPECT_EQ(off.codeSetChangesSeen(), 0);
    EXPECT_EQ(off.codeSetStepsNotDeclared(), 0);
}

TEST(CodeDiscSkipSetChange, AReseedMarkStillStepsAtASetChange) {
    SsrCorrectionStore store;
    NetworkProductEmitter em(NetworkProductEmitter::kDefaultDiscThresholdM, /*emit_clock_disc=*/true);
    em.setCodeDiscSkipSetChange(true);
    em.emitToStore(codeEpoch(0.0, {{"G01", kTwoBand}, {"G02", kTwoBand}, {"G03", kTwoBand}}), store);
    // G03 sets and G01's code datum re-seeds at the same emission (the emit site's mark).
    em.markSatDiscontinuity({"G01"}, NetworkProductEmitter::kDiscChanCodeBias
                                         | NetworkProductEmitter::kDiscChanClock);
    em.emitToStore(codeEpoch(30.0, {{"G01", kTwoBand}, {"G02", kTwoBand}}), store);
    EXPECT_EQ(em.codeBiasDiscontinuityCounter("G01", "C1C"), 1);
    EXPECT_EQ(em.codeBiasDiscontinuityCounter("G01", "C2W"), 1);
    EXPECT_EQ(em.codeBiasDiscontinuityCounter("G02", "C1C"), 0);
    EXPECT_EQ(em.codeBiasDiscontinuityCounter("G02", "C2W"), 0);
    // Only G02's two emissions are left to the set change alone.
    EXPECT_EQ(em.codeSetStepsNotDeclared(), 2);
}

TEST(CodeDiscSkipSetChange, BandSetChangeAndValueJumpStillStep) {
    SsrCorrectionStore store;
    NetworkProductEmitter em(NetworkProductEmitter::kDefaultDiscThresholdM, false, 0.0,
                             /*code_bias_jump_test=*/true);
    em.setCodeDiscSkipSetChange(true);
    em.emitToStore(codeEpoch(0.0, {{"G01", {{"C1C", 0.1}, {"C2W", 0.2}, {"C5Q", 0.3}}},
                                   {"G02", {{"C1C", 0.1}, {"C5Q", 0.3}}},
                                   {"G03", {{"C1C", 0.1}, {"C5Q", 0.3}}}}), store);
    // G01 drops C2W (its band set changes; the C1C and C5Q sets do not), G02 jumps 0.5 m on C1C.
    em.emitToStore(codeEpoch(30.0, {{"G01", {{"C1C", 0.1}, {"C5Q", 0.3}}},
                                    {"G02", {{"C1C", 0.6}, {"C5Q", 0.3}}},
                                    {"G03", {{"C1C", 0.1}, {"C5Q", 0.3}}}}), store);
    EXPECT_EQ(em.codeBiasDiscontinuityCounter("G01", "C1C"), 1);
    EXPECT_EQ(em.codeBiasDiscontinuityCounter("G01", "C5Q"), 1);
    EXPECT_EQ(em.codeBiasDiscontinuityCounter("G02", "C1C"), 1);
    EXPECT_EQ(em.codeBiasDiscontinuityCounter("G02", "C5Q"), 0);
    EXPECT_EQ(em.codeBiasDiscontinuityCounter("G03", "C1C"), 0);
    EXPECT_EQ(em.codeSetChangesSeen(), 0);
}

TEST(CodeDiscSkipSetChange, ContractTokenRoundTripsAndOffIsByteIdentical) {
    const fs::path with_p    = gnss_test::tempDir() / "cbsetskip_with.txt";
    const fs::path without_p = gnss_test::tempDir() / "cbsetskip_without.txt";
    std::error_code ec; fs::remove(with_p, ec); fs::remove(without_p, ec);
    SbasisContract base;
    base.decl.reference_receiver_id = "MBAR00UGA";
    base.disc_threshold_m           = 0.05;
    base.present                    = true;
    SbasisContract armed = base;
    armed.code_disc_skip_set_change = true;
    { NetworkProductWriter w(without_p.string(), base);  ASSERT_TRUE(w.good()); }
    { NetworkProductWriter w(with_p.string(),    armed); ASSERT_TRUE(w.good()); }
    const auto pick = [](const fs::path& p, const char* prefix) {
        std::ifstream f(p);
        std::string ln;
        while (std::getline(f, ln))
            if (ln.rfind(prefix, 0) == 0) return ln;
        return std::string{};
    };
    const std::string a = pick(without_p, "S,"), b = pick(with_p, "S,");
    ASSERT_FALSE(a.empty());
    EXPECT_EQ(a.find("cbsetskip="), std::string::npos);
    EXPECT_EQ(b, a + ",cbsetskip=1");
    EXPECT_EQ(pick(without_p, "# S,").find("cbsetskip"), std::string::npos);
    EXPECT_NE(pick(with_p, "# S,").find("[,cbsetskip=1]"), std::string::npos);

    bool ok = false;
    SbasisContract parsed_on, parsed_off;
    NetworkProductReader::read(with_p.string(),    &parsed_on,  &ok);  ASSERT_TRUE(ok);
    NetworkProductReader::read(without_p.string(), &parsed_off, &ok);  ASSERT_TRUE(ok);
    EXPECT_TRUE(parsed_on.code_disc_skip_set_change);
    EXPECT_FALSE(parsed_off.code_disc_skip_set_change);
    EXPECT_TRUE(NetworkProductReader::makeReplayEmitter(parsed_on).codeDiscSkipSetChange());
    EXPECT_FALSE(NetworkProductReader::makeReplayEmitter(parsed_off).codeDiscSkipSetChange());
    std::vector<std::string> mism;
    EXPECT_FALSE(NetworkProductReader::checkContract(parsed_on, parsed_off, &mism));
    ASSERT_EQ(mism.size(), 1u);
    EXPECT_NE(mism[0].find("code_disc_skip_set_change"), std::string::npos);
    fs::remove(with_p, ec); fs::remove(without_p, ec);
}

TEST(CodeDiscSkipSetChange, LoaderRefusesItWithoutTheTimeLinkedDatum) {
    {
        GnssConfig d;
        EXPECT_FALSE(d.networkCodeDiscSkipSetChange());
    }
    const auto refused = TestSupport::loadNetworkConfigCapturing(
        "cbsetskip_refused", "    \"code_disc_skip_set_change\": true,\n");
    EXPECT_FALSE(refused.ok);
    EXPECT_TRUE(TestSupport::contains(refused.text, "requires network.code_datum_time_linked")) << refused.text;

    const auto armed = TestSupport::loadNetworkConfigCapturing(
        "cbsetskip_armed", "    \"code_datum_time_linked\": true,\n"
                           "    \"code_disc_skip_set_change\": true,\n");
    ASSERT_TRUE(armed.ok) << armed.text;
    EXPECT_TRUE(armed.config.networkCodeDiscSkipSetChange());
    EXPECT_TRUE(TestSupport::contains(armed.text, "network.code_disc_skip_set_change ON")) << armed.text;
}

}  // namespace GnssProcessor
