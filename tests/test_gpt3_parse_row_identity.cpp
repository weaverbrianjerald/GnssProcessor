/**
 * @file test_gpt3_parse_row_identity.cpp
 * @brief Gpt3::parseRow reads every row as the row loop of Gpt3::load at 0f5cf45 did: the same return, the same
 *        column count and the same values, bit for bit.
 *
 * The reference is that loop, carried verbatim (an std::istringstream over the line, up to 64 extractions,
 * stopping at the first that fails).  Two beds:
 *  - every data row of the shipped gpt3_5.grd: the file named by the environment variable GNSS_GPT3_GRID when
 *    it is set, else where the model finds it by default (<project root>/data/static/gpt3/gpt3_5.grd).  The
 *    case skips when neither file is on disk, and a skip means this case DID NOT RUN: a build tree without
 *    data/ (a worktree) sets GNSS_GPT3_GRID to run it;
 *  - synthetic rows, each with one odd token or separator: a sign '+', nan, inf, hex, a bare exponent,
 *    trailing characters, a comma, out-of-range and subnormal values, negative zero, the smallest normal, a
 *    long token, tab / VT / FF / CR separators, a non-ASCII byte, a short row, a row with extra tokens.
 * Values are compared through their bits (a negative zero or a NaN payload cannot hide behind ==); on a false
 * return only the values read are compared (the rest are unspecified for both).
 *
 * Suite: Gpt3ParseRowIdentity.
 */

#include <gtest/gtest.h>

#include "atmosphere/Gpt3.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#ifndef GNSS_PROJECT_ROOT
#define GNSS_PROJECT_ROOT ""
#endif

using namespace GnssProcessor;

namespace {

constexpr int N_COLS = 64;

/// The row loop of Gpt3::load at 0f5cf45, verbatim: returns the number of values read.
int referenceRow(const std::string& line, double (&v)[N_COLS]) {
    std::istringstream iss(line);
    int parsed = 0;
    while (parsed < N_COLS && (iss >> v[parsed])) {
        ++parsed;
    }
    return parsed;
}

std::uint64_t bitsOf(double x) {
    std::uint64_t b = 0;
    std::memcpy(&b, &x, sizeof b);
    return b;
}

/// Compares Gpt3::parseRow with the reference on one line; returns the reference's column count.
int expectSameRow(const std::string& line, const std::string& what) {
    double ref[N_COLS];
    double got[N_COLS];
    const int n_ref = referenceRow(line, ref);
    int n_got = -1;
    const bool ok = Gpt3::parseRow(line, got, &n_got);
    EXPECT_EQ(ok, n_ref == N_COLS) << what;
    EXPECT_EQ(n_got, n_ref) << what;
    const int n = std::min(n_ref, n_got);
    for (int k = 0; k < n; ++k) {
        EXPECT_EQ(bitsOf(got[k]), bitsOf(ref[k])) << what << ", column " << k;
    }
    return n_ref;
}

/// A clean row of 64 decimal tokens in the grid's style, distinct per column.
std::vector<std::string> baseTokens() {
    std::vector<std::string> t;
    for (int k = 0; k < N_COLS; ++k) {
        std::ostringstream s;
        s.precision(6);
        s << std::fixed << ((k % 2 ? -1.0 : 1.0) * (0.137 * k + 1.0 / (k + 3)));
        t.push_back(s.str());
    }
    t[0] = "87.5";
    t[1] = "2.5";
    t[2] = "101421";
    return t;
}

std::string join(const std::vector<std::string>& t, const std::string& sep = "  ") {
    std::string s;
    for (std::size_t k = 0; k < t.size(); ++k) {
        if (k) s += sep;
        s += t[k];
    }
    return s;
}

}  // namespace

TEST(Gpt3ParseRowIdentity, EveryRowOfTheShippedGridReadsBitForBitAsBefore) {
    const char* env = std::getenv("GNSS_GPT3_GRID");
    const std::filesystem::path grid =
        (env && *env) ? std::filesystem::path(env)
                      : std::filesystem::path(GNSS_PROJECT_ROOT) / "data" / "static" / "gpt3" / "gpt3_5.grd";
    if (!std::filesystem::exists(grid))
        GTEST_SKIP() << "NOT RUN: no grid at " << grid.string() << " (set GNSS_GPT3_GRID to the grid file)";
    std::ifstream f(grid);
    ASSERT_TRUE(f.is_open());
    std::string line;
    ASSERT_TRUE(std::getline(f, line));
    ASSERT_FALSE(line.empty());
    ASSERT_EQ(line.front(), '%');
    int rows = 0;
    int full = 0;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        if (expectSameRow(line, "row " + std::to_string(rows)) == N_COLS) ++full;
        ++rows;
    }
    EXPECT_EQ(rows, 36 * 72);
    EXPECT_EQ(full, rows);
}

TEST(Gpt3ParseRowIdentity, ACleanRowAndEachOddTokenReadAsBefore) {
    const std::vector<std::string> base = baseTokens();
    EXPECT_EQ(expectSameRow(join(base), "clean"), N_COLS);

    const std::vector<std::string> odd = {
        "+1.5", "nan", "-nan", "NaN", "inf", "-inf", "infinity", "0x1p3", "0X10", "1e", "1e+", "1.5abc", "1,5",
        ".5", "5.", "-.5", "-0", "-0.00", "0", "0.000", "1e400", "-1e400", "1e-320", "4.9e-324",
        "2.2250738585072014e-308", "2.2250738585072011e-308", "1.7976931348623157e308", "00001.5", "1E5",
        "1.5e+05", "1.5e-05", "--1", "+-1", "-", ".", "e5", "1..5", "1.5.5",
        "1.00000000000000000000000000000000000001", "123456789012345678901234567890123",
        "0.1000000000000000055511151231257827021181583404541015625"};
    for (const int pos : {0, 30, 63}) {
        for (const std::string& tok : odd) {
            std::vector<std::string> t = base;
            t[pos] = tok;
            expectSameRow(join(t), "token '" + tok + "' at " + std::to_string(pos));
        }
    }
}

TEST(Gpt3ParseRowIdentity, SeparatorsShortAndLongRowsReadAsBefore) {
    const std::vector<std::string> base = baseTokens();
    for (const std::string sep : {" ", "\t", "\v", "\f", "\r", " \t ", "\xA0", ",", "  \r  "}) {
        expectSameRow(join(base, sep), "separator code " + std::to_string(static_cast<unsigned char>(sep[0])));
    }
    expectSameRow("   " + join(base) + "   \r", "leading and trailing space, CR");
    expectSameRow("\t" + join(base) + "\t", "leading and trailing tab");

    std::vector<std::string> short_row(base.begin(), base.end() - 1);   // 63 tokens
    EXPECT_EQ(expectSameRow(join(short_row), "63 tokens"), N_COLS - 1);
    EXPECT_EQ(expectSameRow(join(short_row) + "   ", "63 tokens, trailing space"), N_COLS - 1);
    EXPECT_EQ(expectSameRow("   ", "only spaces"), 0);

    std::vector<std::string> extra = base;
    extra.push_back("1.25");
    EXPECT_EQ(expectSameRow(join(extra), "65 tokens"), N_COLS);
    extra.back() = "abc";
    EXPECT_EQ(expectSameRow(join(extra), "64 tokens and a word"), N_COLS);
    extra.back() = "nan";
    EXPECT_EQ(expectSameRow(join(extra), "64 tokens and nan"), N_COLS);
    EXPECT_EQ(expectSameRow(join(base) + "abc", "trailing characters on the 64th token"), N_COLS);
}
