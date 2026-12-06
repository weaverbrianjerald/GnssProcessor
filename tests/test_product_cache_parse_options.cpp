/**
 * @file test_product_cache_parse_options.cpp
 * @brief The parse options in the parsed-product cache's file names (products/ProductDiskCache,
 *        ProductParseOptions): runs that parse the same product files under different options
 *        keep separate cache files.
 *
 * The option is the exact calendar time (TimeUtils::setExactCalendarTime, the key
 * processing.exact_epoch_time), which moves the time of every orbit and clock record and of every
 * antenna's validity by up to 20 microseconds.  The product tree's times lie where the two
 * conversions differ, and each case checks that they do.
 *
 * Locked here:
 *  1. One set of product files under the two options gives two cache files per kind.  Each is read
 *     back (warm, after the other was written) bit for bit as a parse under its own option gives
 *     the records, and neither run replaces the other's file.
 *  2. A file of the name before the options entered it (the kind and the source paths alone) is
 *     neither read nor replaced: with such files in the folder, valid and parsed under the other
 *     option, a load gives the records of a parse and writes files of its own.
 *  3. The three cached readers depend on no option the list lacks (a scan of their source text).
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "products/PathResolver.hpp"
#include "products/ProductDiskCache.hpp"
#include "products/ProductParser.hpp"
#include "support/SameProductRecords.hpp"   // gnss_test::sameRecordList
#include "support/TestTempDir.hpp"          // per-process, per-test scratch directory

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <regex>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;
using gnss_test::sameRecordList;
using Kind = ProductDiskCache::Kind;

namespace {

/// The exact calendar time for one scope; the value before it comes back at the end.
struct ExactCalendarGuard {
    bool before;
    explicit ExactCalendarGuard(bool on) : before(TimeUtils::exactCalendarTime()) { TimeUtils::setExactCalendarTime(on); }
    ~ExactCalendarGuard() { TimeUtils::setExactCalendarTime(before); }
};

void writeText(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out << text;
}

std::string readBytes(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::string sp3Text() {
    return
        "#dP2024  5  8  0  0  0.00000000       2 ORBIT IGS20 FIT  TST\n"
        "## 2313 259200.00000000   300.00000000 60438 0.0000000000000\n"
        "+    1   G01  0  0  0  0  0  0  0  0  0  0  0  0  0  0  0  0\n"
        "++         5  0  0  0  0  0  0  0  0  0  0  0  0  0  0  0  0\n"
        "%c G  cc GPS ccc cccc cccc cccc cccc ccccc ccccc ccccc ccccc\n"
        "/* synthetic orbit for the parse option test               \n"
        "*  2024  5  8  0  5  0.00000000\n"
        "PG01  15000.000000  20000.000000   5000.000000    100.000000\n"
        "*  2024  5  8  0 10  0.00000000\n"
        "PG01  15100.000000  19900.000000   5100.000000    100.000000\n"
        "EOF\n";
}

std::string clkText() {
    return
        "     3.00           C                                       RINEX VERSION / TYPE\n"
        "    30.000                                                  INTERVAL\n"
        "                                                            END OF HEADER\n"
        "AS G01  2024 05 08 00 00 30.000000  1    1.234567890123E-04\n"
        "AS G01  2024 05 08 00 01  0.000000  1    1.234600000000E-04\n";
}

/// One antenna with a validity start.
std::string atxText() {
    auto col60 = [](std::string body, const std::string& tag) {
        if (body.size() < 60) body.resize(60, ' ');
        return body + tag + "\n";
    };
    std::string atx;
    atx += col60("     1.4            M", "ANTEX VERSION / SYST");
    atx += col60("", "END OF HEADER");
    atx += col60("", "START OF ANTENNA");
    atx += col60("TESTANT         NONE", "TYPE / SERIAL NO");
    atx += col60("     0.0", "DAZI");
    atx += col60("     0.0  10.0   5.0", "ZEN1 / ZEN2 / DZEN");
    atx += col60("     1", "# OF FREQUENCIES");
    atx += col60("  2020     1     7     0     5   30.0000000", "VALID FROM");
    atx += col60("   G01", "START OF FREQUENCY");
    atx += col60("     +1.41     +1.00   +155.34", "NORTH / EAST / UP");
    atx += "   NOAZI   +0.00   +0.50   +1.00\n";
    atx += col60("   G01", "END OF FREQUENCY");
    atx += col60("", "END OF ANTENNA");
    return atx;
}

/// A data tree of one day's products, and its cache.
struct ProductTree {
    fs::path root = gnss_test::tempDir() / "data";
    fs::path sp3 = root / "2024-129" / "products" / "TST0MGXFIN_20241290000_01D_05M_ORB.SP3";
    fs::path clk = root / "2024-129" / "products" / "TST0MGXFIN_20241290000_01D_30S_CLK.CLK";
    fs::path atx = root / "static" / "atx" / "test.atx";
    fs::path cache = root / "cache" / "2024-129" / "parsed_products";
    LogManager log;

    ProductTree() {
        fs::remove_all(root);
        writeText(sp3, sp3Text());
        writeText(clk, clkText());
        writeText(atx, atxText());
    }

    /// A kind's source files.
    std::vector<fs::path> sources(Kind kind) const {
        return { kind == Kind::Orbits ? sp3 : kind == Kind::Clocks ? clk : atx };
    }

    /// The cache file of a kind under a value of the exact calendar time.
    fs::path file(Kind kind, bool exact) {
        ProductParseOptions options;
        options.exact_calendar_time = exact;
        return ProductDiskCache(cache, log, options).fileFor(kind, sources(kind));
    }

    /// The name before the parse options entered it: the kind and the source paths alone, hashed.
    fs::path oldFile(Kind kind) const {
        const std::string name = kind == Kind::Orbits ? "orbits" : kind == Kind::Clocks ? "clocks" : "antennas";
        std::string key = name;
        for (const fs::path& s : sources(kind)) key += "\n" + s.generic_string();
        std::uint64_t h = 1469598103934665603ULL;
        for (unsigned char c : key) { h ^= c; h *= 1099511628211ULL; }
        char hex[17];
        std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(h));
        return cache / (name + "_" + hex + ".bin");
    }
};

const Kind kKinds[] = { Kind::Orbits, Kind::Clocks, Kind::Antennas };

struct Loaded {
    std::vector<OrbitData> orbits;
    std::vector<ClockData> clocks;
    std::vector<AntennaData> antennas;
};

/// ProductParser::loadProducts on the tree, with the cache armed or not, under a value of the exact calendar time.
Loaded load(ProductTree& tree, bool cached, bool exact) {
    const ExactCalendarGuard guard(exact);
    const fs::path path = gnss_test::tempDir() / "config.json";
    {
        std::ofstream out(path);
        out << R"({"data_source": "internal", "files": {"internal_data_root": ")" << tree.root.generic_string()
            << R"(", "enable_product_parse_cache": )" << (cached ? "true" : "false") << R"(},
                   "data_download": {"enabled": false, "year": 2024, "doy": 129}, "processing": {"mode": "ppp"}})";
    }
    GnssConfig cfg;
    PathResolver::ResolvedPaths resolved;
    EXPECT_TRUE(cfg.loadFromJson(path, tree.log));
    EXPECT_TRUE(PathResolver(cfg, tree.log).resolve(resolved));
    cfg.setProductPaths(resolved.product_paths);
    ProductParser parser(cfg, tree.log);
    parser.loadProducts();
    return { parser.getOrbits(), parser.getClocks(), parser.getAntennas() };
}

void expectSame(const Loaded& a, const Loaded& b, const std::string& what) {
    EXPECT_TRUE(sameRecordList(a.orbits, b.orbits)) << what << ": orbits";
    EXPECT_TRUE(sameRecordList(a.clocks, b.clocks)) << what << ": clocks";
    EXPECT_TRUE(sameRecordList(a.antennas, b.antennas)) << what << ": antennas";
}

/// The parses under the two options hold records and differ in every kind, so a file read under the wrong option shows.
void expectTheOptionMovesEveryKind(const Loaded& off, const Loaded& on) {
    EXPECT_EQ(off.orbits.size(), 2u);
    EXPECT_EQ(off.clocks.size(), 2u);
    EXPECT_EQ(off.antennas.size(), 1u);
    EXPECT_FALSE(sameRecordList(off.orbits, on.orbits));
    EXPECT_FALSE(sameRecordList(off.clocks, on.clocks));
    EXPECT_FALSE(sameRecordList(off.antennas, on.antennas));
}

/// Every file of the folder with its bytes and write time.
std::map<fs::path, std::pair<std::string, fs::file_time_type>> snapshot(const fs::path& folder) {
    std::map<fs::path, std::pair<std::string, fs::file_time_type>> out;
    for (const auto& e : fs::directory_iterator(folder))
        out[e.path()] = { readBytes(e.path()), fs::last_write_time(e.path()) };
    return out;
}

}  // namespace

// ---- 1. Two option sets, two files ----

TEST(ProductCacheParseOptions, EachOptionSetKeepsItsOwnFilesAndReadsThemBack) {
    ProductTree tree;
    std::map<bool, Loaded> parsed;
    for (const bool exact : { false, true }) parsed[exact] = load(tree, /*cached=*/false, exact);
    expectTheOptionMovesEveryKind(parsed[false], parsed[true]);
    ASSERT_FALSE(fs::exists(tree.cache)) << "the key false writes no cache";

    // Cold under each option: the records of a parse, and a file of its own for each kind.
    for (const bool exact : { false, true })
        expectSame(load(tree, /*cached=*/true, exact), parsed[exact], exact ? "cold, exact" : "cold, not exact");
    for (const Kind kind : kKinds) {
        EXPECT_NE(tree.file(kind, false), tree.file(kind, true));
        for (const bool exact : { false, true })
            EXPECT_TRUE(fs::exists(tree.file(kind, exact))) << tree.file(kind, exact);
    }
    const auto written = snapshot(tree.cache);
    EXPECT_EQ(written.size(), 6u) << "two files for each of the three kinds, no temporary left";

    // Warm under each option, after the other's files were written: the same records, and no file replaced.
    for (const bool exact : { false, true, false })
        expectSame(load(tree, /*cached=*/true, exact), parsed[exact], exact ? "warm, exact" : "warm, not exact");
    EXPECT_TRUE(snapshot(tree.cache) == written) << "a warm load missed or replaced a file";
}

// ---- 2. The old name ----

TEST(ProductCacheParseOptions, AFileOfTheOldNameIsNeitherReadNorReplaced) {
    for (const bool exact : { false, true }) {
        ProductTree tree;
        const Loaded parsed = load(tree, /*cached=*/false, exact);
        const Loaded other = load(tree, /*cached=*/false, !exact);
        expectTheOptionMovesEveryKind(parsed, other);

        // Valid files of the old name, holding the other option's records: the new files under that option, renamed.
        load(tree, /*cached=*/true, !exact);
        for (const Kind kind : kKinds) {
            EXPECT_NE(tree.oldFile(kind), tree.file(kind, false));
            EXPECT_NE(tree.oldFile(kind), tree.file(kind, true));
            ASSERT_TRUE(fs::exists(tree.file(kind, !exact)));
            fs::rename(tree.file(kind, !exact), tree.oldFile(kind));
        }
        const auto old_files = snapshot(tree.cache);
        ASSERT_EQ(old_files.size(), 3u);

        for (const char* pass : { "cold", "warm" })
            expectSame(load(tree, /*cached=*/true, exact), parsed, pass);
        const auto after = snapshot(tree.cache);
        EXPECT_EQ(after.size(), 6u) << "the three old files and three of this option";
        for (const auto& [file, content] : old_files) {
            ASSERT_EQ(after.count(file), 1u) << file;
            EXPECT_TRUE(after.at(file) == content) << file << " replaced";
        }
        for (const Kind kind : kKinds) EXPECT_TRUE(fs::exists(tree.file(kind, exact))) << tree.file(kind, exact);
    }
}

// ---- 3. The list of options is complete ----

TEST(ProductCacheParseOptions, TheCachedReadersReadNoOptionTheListLacks) {
    // Read in text mode, so a line ends in '\n' whatever the checkout wrote.
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "src" / "core" / "products" / "ProductParser.cpp");
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    ASSERT_FALSE(text.empty());

    // gregorianGpsToGpsTime is the one switched helper (ProductParseOptions::exact_calendar_time); the others have
    // no switch.
    const std::set<std::string> known = { "gregorianGpsToGpsTime", "continuousGpsSeconds", "SECONDS_IN_WEEK" };
    const std::regex time_utils(R"(TimeUtils::(\w+))");
    for (const char* reader : { "parseSp3", "parseClk", "parseAtx" }) {
        const std::size_t at = text.find(std::string("bool ProductParser::") + reader + "(");
        ASSERT_NE(at, std::string::npos) << reader;
        const std::size_t end = text.find("\n    }\n", at);   // a member function's closing brace
        ASSERT_NE(end, std::string::npos) << reader;
        const std::string body = text.substr(at, end - at);
        EXPECT_NE(body.find("TimeUtils::gregorianGpsToGpsTime"), std::string::npos) << reader << ": body not found";

        for (const char* source : { "config_", "getenv" })
            EXPECT_EQ(body.find(source), std::string::npos)
                << reader << " reads " << source << ": an option that changes its records belongs in ProductParseOptions";
        for (auto m = std::sregex_iterator(body.begin(), body.end(), time_utils); m != std::sregex_iterator(); ++m)
            EXPECT_EQ(known.count((*m)[1].str()), 1u)
                << reader << " calls TimeUtils::" << (*m)[1].str()
                << ": if a switch changes its result, the switch belongs in ProductParseOptions; add it here then";
    }
}
