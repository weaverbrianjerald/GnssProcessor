/**
 * @file test_station_info_fast_scan.cpp
 * @brief The SIF scan's fast path (products/StationInfoFile.cpp, FastSifTokenizer): its outcome against the
 *        nlohmann pass it stands in for.
 *
 * The scan of a SIF file's text first tries a strict tokenizer that accepts a subset of JSON (ASCII strings
 * without escapes, bounded numbers, a root object); outside the subset it runs the nlohmann pass from the first
 * byte.  The outcome compared here is everything load() takes from a scan: the failed flag, the parser's error
 * text, the METADATA span, epoch (bit for bit) and frame, whether STATIONS is an array, and each record's text span, ID
 * and DOMES.
 *
 * Locked here:
 *  1. Both real SIF files take the fast path, with the outcome of the nlohmann pass (else the gain could vanish
 *     unseen), and the METADATA span's two offsets are compared one by one: the span starts at its '{' and ends
 *     one past its '}' on both paths (the claim on where nlohmann's cursor stands at the object events).
 *  2. Edge texts (empty, a root array, a BOM, escapes, surrogates, control characters, UTF-8, number edges,
 *     repeated keys, non-object STATIONS elements, trailing text, deep nesting, broken syntax) give the outcome of
 *     the nlohmann pass; a text with a byte of 0x80 or above and a text with a backslash take the fallback.
 *  3. Every single-byte mutation (a set of replacement bytes, and a deletion, at every position) of a small valid
 *     SIF gives the outcome of the nlohmann pass; both paths are exercised.
 */
#include <gtest/gtest.h>

#include "products/StationInfoScanProbe.hpp"

#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace {

using GnssProcessor::sif_scan_probe::scanOutcome;

/// The automatic path's outcome equals the forced nlohmann pass's; returns whether the fast path was taken.
bool expectSameOutcome(const std::string& text, const std::string& tag) {
    bool fast = false, forced_fast = true;
    const std::string automatic = scanOutcome(text, false, &fast);
    const std::string reference = scanOutcome(text, true, &forced_fast);
    EXPECT_FALSE(forced_fast) << tag;
    EXPECT_EQ(automatic, reference) << tag;
    return fast;
}

/// A small SIF holding every construct of the real files: METADATA, arrays of numbers, nested objects, null,
/// booleans, exponents, negative numbers and repeated keys.
const std::string kSmallSif =
    "{\"METADATA\":{\"REFERENCE_EPOCH\":2015.25,\"REFERENCE_FRAME\":\"ITRF2014\",\"N\":2},\n"
    " \"STATIONS\":[\n"
    "  {\"ID\":\"AAAA00XXX\",\"DOMES\":\"12345M001\",\"APPROXIMATE_COORDINATES\":[4075580.0,-931854.5,4.8e6],\n"
    "   \"OCCUPATION\":[{\"START\":\"2020-01-01\",\"END\":null,\"DO_NOT_USE\":false,\"SIGMA\":[1.2e-05,-0,7]}]},\n"
    "  {\"ID\":\"BBBB00XXX\",\"ID\":\"CCCC00XXX\",\"DOMES\":\"\",\"FLAG\":true,\"V\":{\"A\":[[1,2],[]]}},\n"
    "  {\"DOMES\":\"99999M999\"}\n"
    " ]}";

std::string readTextMode(const std::filesystem::path& p) {
    std::ifstream f(p);   // text mode, as StationInfoFile::load reads
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

/// The METADATA span of an outcome: whether its value is an object, and its first and one-past-last offsets.
struct MetaSpan {
    bool found{ false };
    std::string object;
    std::size_t begin{ 0 }, end{ 0 };
};

MetaSpan metaSpanOf(const std::string& outcome) {
    MetaSpan m;
    const std::size_t at = outcome.find("\nmeta_span ");
    if (at == std::string::npos) return m;
    std::istringstream line(outcome.substr(at + 11, outcome.find('\n', at + 1) - (at + 11)));
    m.found = static_cast<bool>(line >> m.object >> m.begin >> m.end);
    return m;
}

}  // namespace

TEST(StationInfoFastScan, BothRealSifFilesTakeTheFastPathWithTheSameOutcome) {
    const std::string data_dir = GNSS_TEST_DATA_DIR;
    const std::filesystem::path sif = std::filesystem::path(data_dir) / "static" / "sif";
    const std::filesystem::path igs = sif / "igs20_SIF.json", ncn = sif / "ncn20_SIF.json";
    if (data_dir.empty() || !std::filesystem::exists(igs) || !std::filesystem::exists(ncn))
        GTEST_SKIP() << "igs20_SIF.json / ncn20_SIF.json not present";
    for (const auto& p : { igs, ncn }) {
        const std::string text = readTextMode(p);
        ASSERT_FALSE(text.empty()) << p;
        EXPECT_TRUE(expectSameOutcome(text, p.string())) << p << " left the fast path";
        bool fast = false, forced_fast = true;
        const std::string automatic = scanOutcome(text, false, &fast);
        const std::string reference = scanOutcome(text, true, &forced_fast);
        EXPECT_NE(automatic.find("failed false"), std::string::npos) << p;

        // The METADATA span, position by position: the fast path's cursor must stand where nlohmann's does at the
        // start_object and end_object events, one past the '{' and one past the '}'.
        const MetaSpan a = metaSpanOf(automatic), r = metaSpanOf(reference);
        ASSERT_TRUE(a.found) << p;
        ASSERT_TRUE(r.found) << p;
        EXPECT_EQ(a.object, "true") << p;
        EXPECT_EQ(r.object, "true") << p;
        EXPECT_EQ(a.begin, r.begin) << p;
        EXPECT_EQ(a.end, r.end) << p;
        ASSERT_LT(a.begin, a.end) << p;
        ASSERT_LE(a.end, text.size()) << p;
        EXPECT_EQ(text[a.begin], '{') << p;
        EXPECT_EQ(text[a.end - 1], '}') << p;
    }
}

TEST(StationInfoFastScan, EdgeTextsGiveTheOutcomeOfTheNlohmannPass) {
    EXPECT_TRUE(expectSameOutcome(kSmallSif, "small SIF"));

    // A byte of 0x80 or above, and a backslash: the fallback, with the same outcome.
    EXPECT_FALSE(expectSameOutcome("{\"STATIONS\":[{\"ID\":\"A\xC3\xA9\"}]}", "UTF-8 in an ID"));
    EXPECT_FALSE(expectSameOutcome("{\"STATIONS\":[{\"ID\":\"A\\\"B\"}]}", "an escaped quote in an ID"));

    const std::vector<std::string> texts = {
        "", "   ", "{}", "[]", "[{\"ID\":\"A\"}]", "null", "\"x\"",
        "\xEF\xBB\xBF{\"STATIONS\":[{\"ID\":\"A\"}]}",                    // a byte order mark
        "{\"STATIONS\":[{\"ID\":\"A\\u0042C\"}]}",                         // \u escape
        "{\"STATIONS\":[{\"I\\u0044\":\"A\"}]}",                           // an escape in a key
        "{\"STATIONS\":[{\"ID\":\"\\ud83d\\ude00\"}]}",                    // a surrogate pair
        "{\"STATIONS\":[{\"ID\":\"\\ud83d\"}]}",                           // a lone surrogate
        "{\"STATIONS\":[{\"ID\":\"\\x\"}]}",                               // an invalid escape
        "{\"STATIONS\":[{\"ID\":\"A\x01" "B\"}]}",                         // a control character
        "{\"STATIONS\":[{\"ID\":\"A\tB\"}]}",                              // a raw tab in a string
        "{\"STATIONS\":[{\"ID\":\"A\x7F" "B\"}]}",                         // DEL
        "{\"STATIONS\":[{\"ID\":\"\xC3\x28\"}]}",                          // invalid UTF-8
        "{\"STATIONS\":[{\"ID\":\"\xF0\x9F\x98\x80\"}]}",                  // a four-byte UTF-8 character
        "{\"N\":1e999,\"STATIONS\":[]}", "{\"N\":-1e999,\"STATIONS\":[]}",
        "{\"N\":1e280,\"STATIONS\":[]}", "{\"N\":1e281,\"STATIONS\":[]}", "{\"N\":9.9e307,\"STATIONS\":[]}",
        "{\"N\":1.5e-400,\"STATIONS\":[]}", "{\"N\":-0,\"STATIONS\":[]}", "{\"N\":-0.0,\"STATIONS\":[]}",
        "{\"N\":01,\"STATIONS\":[]}", "{\"N\":1.,\"STATIONS\":[]}", "{\"N\":.5,\"STATIONS\":[]}",
        "{\"N\":-,\"STATIONS\":[]}", "{\"N\":1e,\"STATIONS\":[]}", "{\"N\":1e+,\"STATIONS\":[]}",
        "{\"N\":+1,\"STATIONS\":[]}", "{\"N\":1E-5,\"STATIONS\":[]}", "{\"N\":1e0005,\"STATIONS\":[]}",
        "{\"N\":123456789012345678,\"STATIONS\":[]}", "{\"N\":1234567890123456789,\"STATIONS\":[]}",
        "{\"N\":18446744073709551616,\"STATIONS\":[]}", "{\"N\":-9223372036854775809,\"STATIONS\":[]}",
        "{\"N\":0x10,\"STATIONS\":[]}", "{\"N\":NaN,\"STATIONS\":[]}", "{\"N\":Infinity,\"STATIONS\":[]}",
        "{\"N\":1.5x,\"STATIONS\":[]}",
        "{\"STATIONS\":[{\"ID\":\"A\"}],\"STATIONS\":[{\"ID\":\"B\"}]}",    // a repeated STATIONS
        "{\"METADATA\":{\"REFERENCE_EPOCH\":2015.0},\"METADATA\":{\"REFERENCE_FRAME\":\"F\"},\"STATIONS\":[]}",
        "{\"METADATA\":5,\"STATIONS\":[]}", "{\"METADATA\":[],\"STATIONS\":[]}",
        "{\"STATIONS\":[{\"ID\":1},{\"ID\":{\"X\":\"Y\"}},{\"ID\":[\"Z\"]},{\"ID\":null},{\"DOMES\":true}]}",
        "{\"STATIONS\":[1,\"x\",{\"ID\":\"A\"},[2],null]}",               // non-object elements
        "{\"STATIONS\":{\"ID\":\"A\"}}", "{\"STATIONS\":\"A\"}", "{\"NOSTATIONS\":[]}",
        "{\"STATIONS\":[]} trailing text", "{\"STATIONS\":[]}}", "{\"STATIONS\":[]}{",
        "{\"STATIONS\":[{\"ID\":\"A\"}]", "{\"STATIONS\":[{\"ID\":\"A\"}", "{\"STATIONS\":[{\"ID\":\"A}]}",
        "{\"STATIONS\" [{\"ID\":\"A\"}]}", "{\"STATIONS\":[{\"ID\":\"A\",}]}", "{\"STATIONS\":[{\"ID\":\"A\"},]}",
        "{\"STATIONS\":[{\"ID\":\"A\"} {\"ID\":\"B\"}]}", "{\"STATIONS\":[{\"ID\" \"A\"}]}",
        "{\"STATIONS\":[{\"ID\":\"A\",\"X\":tru}]}", "{\"STATIONS\":[{\"ID\":\"A\",\"X\":nul}]}",
        "{\"STATIONS\":[{\"ID\":\"A\",\"X\":truex}]}", "{\"STATIONS\":[{\"ID\":\"A\",\"X\":false}]}",
        "\r\n\t {\r\n\"STATIONS\"\t:\r\n[ {\"ID\" : \"A\" } ]\r\n}\r\n",   // every whitespace
        "{\"STATIONS\":[{\"ID\":\"A\",\"X\":\f1}]}",                       // a form feed is not whitespace
        "{ }", "{\"\":[]}", "{\"STATIONS\":[{}]}", "{\"STATIONS\":[{\"ID\":\"\"}]}",
    };
    std::size_t fast = 0;
    for (std::size_t i = 0; i < texts.size(); ++i)
        if (expectSameOutcome(texts[i], "edge text " + std::to_string(i))) ++fast;
    EXPECT_GT(fast, 0u);
    EXPECT_LT(fast, texts.size());

    // Nesting past the fast path's depth: the fallback, with the same outcome.
    std::string deep = "{\"STATIONS\":[{\"ID\":\"A\",\"X\":";
    for (int d = 0; d < 70; ++d) deep += "[";
    for (int d = 0; d < 70; ++d) deep += "]";
    deep += "}]}";
    EXPECT_FALSE(expectSameOutcome(deep, "70 nested arrays"));
}

TEST(StationInfoFastScan, SingleByteMutationsGiveTheOutcomeOfTheNlohmannPass) {
    const std::string replacements = std::string("{}[],:\"\\0129-.eE+xtn \n\t") + '\x80' + '\x01' + '\x7F';
    std::size_t mutations = 0, fast = 0;
    for (std::size_t pos = 0; pos < kSmallSif.size(); ++pos) {
        for (const char c : replacements) {
            if (kSmallSif[pos] == c) continue;
            std::string m = kSmallSif;
            m[pos] = c;
            ++mutations;
            if (expectSameOutcome(m, "byte " + std::to_string(pos) + " to " + std::to_string(int(c)))) ++fast;
        }
        std::string d = kSmallSif;
        d.erase(pos, 1);
        ++mutations;
        if (expectSameOutcome(d, "byte " + std::to_string(pos) + " deleted")) ++fast;
        if (::testing::Test::HasFailure()) break;   // the first failing position is enough to read
    }
    // Both paths are exercised: some mutations stay inside the subset, many leave it.
    EXPECT_GT(fast, 0u) << mutations << " mutations";
    EXPECT_LT(fast, mutations) << mutations << " mutations";
    std::printf("[ info ] %zu mutations, %zu on the fast path\n", mutations, fast);
}
