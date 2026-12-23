/**
 * @file test_loss_of_lock_digit.cpp
 * @brief The network's one reading of a RINEX loss-of-lock digit (network/slip/LossOfLock.hpp).
 *
 *  - which digits mean a loss of lock, for every slip mask;
 *  - the slip mask's way to the slip scan's settings;
 *  - which phases are asked for their digit, and the key that chooses;
 *  - no source of the network reads the digit by itself: a new place calls the one function.
 * The response at a return after a gap is tested in tests/test_gap_reentry_relevel.cpp (the row-level tier) and
 * tests/test_gap_reentry_coresumed.cpp (the per-signal tier).
 */
#include "network/slip/LossOfLock.hpp"

#include "config/GnssConfig.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunGroups.hpp"
#include "network/slip/SlipQc.hpp"
#include "../support/NetworkTestRun.hpp"
#include "ConfigLoadCapture.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <string>
#include <vector>

using namespace GnssProcessor;
using TestSupport::contains;
using TestSupport::loadNetworkConfigCapturing;

TEST(LossOfLockDigit, BitByBitForEveryMask) {
    for (int mask = 0; mask <= 7; ++mask)
        for (int digit = 0; digit <= 7; ++digit) {
            const bool lock_lost  = (digit & 1) != 0 && (mask & 1) != 0;   // bit 0
            const bool half_cycle = (digit & 2) != 0 && (mask & 2) != 0;   // bit 1
            // Bit 2, BOC tracking or anti-spoofing, is no loss of lock whatever the mask says.
            EXPECT_EQ(lossOfLock(digit, lossOfLockBits(mask)), lock_lost || half_cycle) << mask << " " << digit;
        }
    EXPECT_FALSE(lossOfLock(4, lossOfLockBits(3)));
    EXPECT_FALSE(lossOfLock(4, lossOfLockBits(7)));
    // Digits joined over the signals of a pair: one of them is enough.
    EXPECT_TRUE(lossOfLock(4 | 1, lossOfLockBits(3)));
    EXPECT_FALSE(lossOfLock(4 | 0, lossOfLockBits(3)));
    // An event at this epoch is bit 0 alone, where it counts at all.
    for (int digit = 0; digit <= 7; ++digit) {
        EXPECT_EQ(lossOfLock(digit, lockLostNowBits(lossOfLockBits(3))), (digit & 1) != 0) << digit;
        EXPECT_FALSE(lossOfLock(digit, lockLostNowBits(lossOfLockBits(2)))) << digit;
    }
}

TEST(LossOfLockDigit, TheScanTakesTheConfiguredMask) {
    const auto bitsOf = [](const std::string& tag, const std::string& top) {
        const auto c = loadNetworkConfigCapturing(tag, "", top);
        EXPECT_TRUE(c.ok) << c.text;
        NetworkTestRun run(c.config);
        networkSlipQcConfigure(run.run());
        return run.run().engines.slip_qc.params.lli_bits;
    };
    EXPECT_EQ(bitsOf("lln_default", ""), 3);
    const std::string head = "  \"estimation\": { \"cycle_slip\": { \"lli_slip_mask\": ";
    EXPECT_EQ(bitsOf("lln_one", head + "1 } },\n"), 1);
    EXPECT_EQ(bitsOf("lln_seven", head + "7 } },\n"), 3);
}

// Which phases are asked: every phase, or those the station's model takes.
TEST(LossOfLockDigit, TheScopeAsksThePhasesTakenOnly) {
    PppObservation obs;
    obs.satellite = "E07";
    const std::map<std::string, std::set<std::string>> taken{{"E07", {"L1C", "L5Q"}}};
    const LossOfLockScope all, own{&taken};
    for (const char* code : {"L1C", "L5Q", "L6C"}) {
        EXPECT_TRUE(lossOfLockReported(obs, code, 1, 3, all)) << code;
        EXPECT_EQ(lossOfLockReported(obs, code, 1, 3, own), std::string(code) != "L6C") << code;
        EXPECT_FALSE(lossOfLockReported(obs, code, 4, 3, all)) << code;
    }
    EXPECT_FALSE(lossOfLockReported(obs, "C1C", 1, 3, all));   // a code's digit is none
    obs.satellite = "E08";                                     // a satellite whose phases the model never took
    EXPECT_FALSE(lossOfLockReported(obs, "L1C", 1, 3, own));
    // A station without a wide-lane detector asks every phase.
    EXPECT_EQ(lossOfLockScopeOf(NetStation{}).taken, nullptr);
}

TEST(LossOfLockDigit, TheKeyIsOffUnlessSetAndSaysWhenItHasNothingToActOn) {
    const auto off = loadNetworkConfigCapturing("lln_scope_off", "");
    EXPECT_TRUE(off.ok) << off.text;
    EXPECT_FALSE(off.config.networkCycleSlipLliModelledOnly());
    EXPECT_FALSE(contains(off.text, "lli_modelled_signals_only"));
    const auto on = loadNetworkConfigCapturing(
        "lln_scope_on", "    \"cycle_slip\": { \"mw_detect\": true, \"lli_modelled_signals_only\": true },\n");
    EXPECT_TRUE(on.ok) << on.text;
    EXPECT_TRUE(on.config.networkCycleSlipLliModelledOnly());
    EXPECT_TRUE(contains(on.text, "a digit counts only on a phase the station's model takes")) << on.text;
    const auto inert = loadNetworkConfigCapturing(
        "lln_scope_inert", "    \"cycle_slip\": { \"lli_modelled_signals_only\": true },\n");
    EXPECT_TRUE(inert.ok) << inert.text;
    EXPECT_TRUE(contains(inert.text, "lli_modelled_signals_only is INERT")) << inert.text;
}

TEST(LossOfLockDigit, NoPlaceOfTheNetworkReadsTheDigitByItself) {
    // A test of a digit's bits, or of a digit against 0, outside the one function: `lli & 1`, `g.lli2 != 0`.  In a
    // source that names the flags' map, the same under another name as well: `flag & 0x01`, `it->second != 0`.
    const std::regex own_test(R"((\blli(_of_sig|[12])?\b|->lli\b|\.lli\b)\s*(\)\s*)*(&\s*(0x)?[0-9]|[!=]=\s*0\b))");
    ASSERT_TRUE(std::regex_search("if (lli & 1)", own_test));
    ASSERT_TRUE(std::regex_search("(g.lli1 != 0 || g.lli2 != 0)", own_test));
    ASSERT_TRUE(std::regex_search("((o[0]->lli | o[2]->lli) & 1) != 0", own_test));
    ASSERT_TRUE(std::regex_search("v.lli = qc.gap_reentry_lli && lli_of_sig != 0;", own_test));
    ASSERT_FALSE(std::regex_search("lossOfLock(g.lli1 | g.lli2, bits)", own_test));
    ASSERT_FALSE(std::regex_search("o.lli_flags[code] |= 0x1;", own_test));
    const std::regex bit_zero(R"([^&|]&\s*(0x0*)?1u?\b)");
    ASSERT_TRUE(std::regex_search("if (isPhaseKey(key) && (flag & 0x01))", bit_zero));
    ASSERT_TRUE(std::regex_search("(it->second & 1) != 0", bit_zero));
    ASSERT_FALSE(std::regex_search("a.count(k) && 1", bit_zero));
    const std::regex any_digit(R"((\bflag\b|->second\b)\s*(\)\s*)*[!=]=\s*0\b(?!\.))");
    ASSERT_TRUE(std::regex_search("if (isPhaseKey(key) && flag != 0)", any_digit));
    ASSERT_TRUE(std::regex_search("return it != end && it->second != 0;", any_digit));
    ASSERT_FALSE(std::regex_search("if (it->second != 0.0)", any_digit));
    const std::filesystem::path root(GNSS_PROJECT_ROOT);
    int files = 0;
    for (const char* sub : {"src/core/network", "include/network"})
        for (const auto& entry : std::filesystem::recursive_directory_iterator(root / sub)) {
            const std::string ext = entry.path().extension().string();
            if (!entry.is_regular_file() || (ext != ".cpp" && ext != ".hpp")) continue;
            ++files;
            std::vector<std::string> lines;
            std::ifstream in(entry.path());
            for (std::string line; std::getline(in, line);) lines.push_back(line);
            const bool names_the_map = std::any_of(lines.begin(), lines.end(), [](const std::string& l) {
                return l.find("lli_flags") != std::string::npos;
            });
            for (std::size_t n = 0; n < lines.size(); ++n) {
                const std::string code = lines[n].substr(0, lines[n].find("//"));
                const std::size_t first = code.find_first_not_of(" \t");
                if (first == std::string::npos || code[first] == '*') continue;   // empty, or inside a block comment
                EXPECT_FALSE(std::regex_search(code, own_test)
                             || (names_the_map
                                 && (std::regex_search(code, bit_zero) || std::regex_search(code, any_digit))))
                    << entry.path().filename().string() << ":" << n + 1 << ": " << lines[n]
                    << "\nA place that reads a loss-of-lock digit calls lossOfLock (network/slip/LossOfLock.hpp).";
            }
        }
    EXPECT_GT(files, 100);
}
