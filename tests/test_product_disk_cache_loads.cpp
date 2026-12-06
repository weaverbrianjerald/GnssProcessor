/**
 * @file test_product_disk_cache_loads.cpp
 * @brief The parsed-product cache's three kinds read at once (products/ProductDiskCache, ProductDiskCacheLoads):
 *        every outcome against the serial read's.
 *
 * The serial read is ProductDiskCache::readQuiet with StampTiming::Inline, the first half of
 * ProductDiskCache::load (the order the loads ran in before).  The read at once is ProductDiskCacheLoads, taken
 * in the kind order.  An outcome is compared whole: the hit flag, whether the header was read, the header
 * (version, kind, every source stamp), the stale reason, the log line (level and text) and every record bit for
 * bit.
 *
 * Locked here:
 *  1. A real cache folder (GNSS_TEST_PARSED_CACHE_DIR, skipped when unset or without the three kinds under one
 *     set of parse options): every kind is a hit on both paths, with the same outcome.
 *  2. One changed source: its kind is refused on both paths with the same stale reason and line; the other kinds
 *     are hits with the same outcome.
 *  3. One corrupt body: its kind is refused on both paths with the same checksum line and no header; the other
 *     kinds are hits with the same outcome.
 *  4. A take with other sources than the started ones, and a second take of a kind, give the serial read's
 *     outcome for the sources taken.
 */

#include <gtest/gtest.h>

#include "logging/LogManager.hpp"
#include "products/ProductDiskCache.hpp"
#include "products/ProductDiskCacheProbe.hpp"
#include "support/SameProductRecords.hpp"   // gnss_test::sameRecord
#include "support/TestTempDir.hpp"          // per-process, per-test scratch directory

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;
using gnss_test::sameRecord;
using Paths = std::vector<fs::path>;
using Timing = ProductDiskCache::StampTiming;

namespace {

void writeText(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out << text;
}

/// Two outcomes are the same in every part load() and the caller see.
template <class R>
void expectSameOutcome(const ProductDiskCache::Outcome<R>& a, const ProductDiskCache::Outcome<R>& b,
                       const std::string& tag) {
    EXPECT_EQ(a.hit, b.hit) << tag;
    EXPECT_EQ(a.header_read, b.header_read) << tag;
    EXPECT_EQ(a.header.format_version, b.header.format_version) << tag;
    EXPECT_EQ(a.header.kind, b.header.kind) << tag;
    ASSERT_EQ(a.header.sources.size(), b.header.sources.size()) << tag;
    for (std::size_t i = 0; i < a.header.sources.size(); ++i) {
        EXPECT_EQ(a.header.sources[i].path, b.header.sources[i].path) << tag;
        EXPECT_EQ(a.header.sources[i].size_bytes, b.header.sources[i].size_bytes) << tag;
        EXPECT_EQ(a.header.sources[i].write_time, b.header.sources[i].write_time) << tag;
        EXPECT_EQ(a.header.sources[i].content_hash, b.header.sources[i].content_hash) << tag;
    }
    EXPECT_EQ(a.stale_reason, b.stale_reason) << tag;
    EXPECT_EQ(a.line.warning, b.line.warning) << tag;
    EXPECT_EQ(a.line.text, b.line.text) << tag;
    ASSERT_EQ(a.records.size(), b.records.size()) << tag;
    std::size_t differ = 0;
    for (std::size_t i = 0; i < a.records.size(); ++i)
        if (!sameRecord(a.records[i], b.records[i])) ++differ;
    EXPECT_EQ(differ, 0u) << tag;
}

/// The serial outcomes and the outcomes read at once, for the same three source lists.
struct BothPaths {
    ProductDiskCache::Outcome<OrbitData> serial_orbits, together_orbits;
    ProductDiskCache::Outcome<ClockData> serial_clocks, together_clocks;
    ProductDiskCache::Outcome<AntennaData> serial_antennas, together_antennas;
};

BothPaths readBoth(ProductDiskCache& cache, const Paths& orbits, const Paths& clocks, const Paths& antennas) {
    BothPaths b;
    b.serial_orbits = cache.readQuiet<OrbitData>(orbits, Timing::Inline);
    b.serial_clocks = cache.readQuiet<ClockData>(clocks, Timing::Inline);
    b.serial_antennas = cache.readQuiet<AntennaData>(antennas, Timing::Inline);
    ProductDiskCacheLoads loads(cache, orbits, clocks, antennas);
    b.together_orbits = loads.takeOutcome<OrbitData>(orbits);
    b.together_clocks = loads.takeOutcome<ClockData>(clocks);
    b.together_antennas = loads.takeOutcome<AntennaData>(antennas);
    return b;
}

void expectAllSame(const BothPaths& b) {
    expectSameOutcome(b.serial_orbits, b.together_orbits, "orbits");
    expectSameOutcome(b.serial_clocks, b.together_clocks, "clocks");
    expectSameOutcome(b.serial_antennas, b.together_antennas, "antennas");
}

/// A cache of three small kinds in a scratch folder, each kind with a source file of its own.
struct SmallCache {
    fs::path dir = gnss_test::tempDir();
    Paths orbits{ dir / "src" / "a.SP3" }, clocks{ dir / "src" / "b.CLK" }, antennas{ dir / "src" / "c.atx" };
    LogManager log;
    ProductDiskCache cache{ dir / "cache", log };

    SmallCache() {
        writeText(orbits[0], "orbit source");
        writeText(clocks[0], "clock source");
        writeText(antennas[0], "antenna source");
        OrbitData o;
        o.satellite = "G01";
        o.time = GnssTime{ 2400, 3600.5 };
        o.position = Eigen::Vector3d(15000000.125, -20000000.5, -0.0);
        o.accuracy_sigma_m = 0.03f;
        ClockData c;
        c.satellite = "E12";
        c.time = GnssTime{ 2400, 30.0 };
        c.clock_bias = 1.25e-4;
        c.has_rate = true;
        AntennaData a;
        a.type = "TRM59800.00     SCIS";
        a.pco["G01"] = Eigen::Vector3d(0.00141, 0.001, 0.15534);
        a.pcv["G01"] = { { -1.0, 0.0, 0.0005 }, { 0.0, 0.0001 } };
        EXPECT_TRUE(cache.store(orbits, std::vector<OrbitData>{ o, o }));
        EXPECT_TRUE(cache.store(clocks, std::vector<ClockData>{ c }));
        EXPECT_TRUE(cache.store(antennas, std::vector<AntennaData>{ a }));
    }
};

}  // namespace

TEST(ProductDiskCacheLoads, ARealCacheFolderGivesTheSerialOutcomes) {
    const char* env = std::getenv("GNSS_TEST_PARSED_CACHE_DIR");
    if (env == nullptr || *env == '\0') GTEST_SKIP() << "GNSS_TEST_PARSED_CACHE_DIR not set";
    const fs::path folder = env;
    if (!fs::is_directory(folder)) GTEST_SKIP() << folder << " is not a folder";

    // Every file's kind and sources, from its own header, in name order.
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(folder))
        if (e.path().extension() == ".bin") files.push_back(e.path());
    std::sort(files.begin(), files.end());
    std::vector<std::pair<ProductDiskCache::Kind, Paths>> contents;
    for (const fs::path& f : files) {
        ProductDiskCache::Header h;
        ASSERT_TRUE(disk_cache_probe::headerOf(f, h)) << f;
        Paths sources;
        for (const ProductSourceStamp& s : h.sources) sources.push_back(s.path);
        contents.emplace_back(h.kind, sources);
    }

    // The first file of each kind that carries the name of one set of parse options, the exact calendar time first
    // (the reference files' value).  A file of another name (another set's, or an engine's before the options
    // entered the name) is no file of that cache.
    LogManager log;
    Paths orbits, clocks, antennas;
    ProductParseOptions options;
    for (const bool exact : { true, false }) {
        options.exact_calendar_time = exact;
        const ProductDiskCache named(folder, log, options);
        orbits.clear();
        clocks.clear();
        antennas.clear();
        for (std::size_t i = 0; i < files.size(); ++i) {
            const auto& [kind, sources] = contents[i];
            Paths& target = kind == ProductDiskCache::Kind::Orbits ? orbits
                          : kind == ProductDiskCache::Kind::Clocks ? clocks : antennas;
            if (target.empty() && named.fileFor(kind, sources).filename() == files[i].filename()) target = sources;
        }
        if (!orbits.empty() && !clocks.empty() && !antennas.empty()) break;
    }
    if (orbits.empty() || clocks.empty() || antennas.empty())
        GTEST_SKIP() << folder << " lacks an orbit, clock or antenna file named for one set of parse options";

    ProductDiskCache cache(folder, log, options);
    const BothPaths b = readBoth(cache, orbits, clocks, antennas);
    EXPECT_TRUE(b.serial_orbits.hit) << b.serial_orbits.line.text;
    EXPECT_TRUE(b.serial_clocks.hit) << b.serial_clocks.line.text;
    EXPECT_TRUE(b.serial_antennas.hit) << b.serial_antennas.line.text;
    expectAllSame(b);
    std::printf("[ info ] %zu orbit, %zu clock and %zu antenna records the same on both paths\n",
                b.together_orbits.records.size(), b.together_clocks.records.size(),
                b.together_antennas.records.size());
}

TEST(ProductDiskCacheLoads, AChangedSourceIsRefusedWithTheSameReason) {
    SmallCache c;
    writeText(c.clocks[0], "clock source, rewritten");
    const BothPaths b = readBoth(c.cache, c.orbits, c.clocks, c.antennas);
    EXPECT_TRUE(b.together_orbits.hit);
    EXPECT_TRUE(b.together_antennas.hit);
    EXPECT_FALSE(b.serial_clocks.hit);
    EXPECT_FALSE(b.together_clocks.hit);
    EXPECT_TRUE(b.together_clocks.header_read);
    EXPECT_NE(b.together_clocks.stale_reason.find("changed size"), std::string::npos) << b.together_clocks.stale_reason;
    expectAllSame(b);
}

TEST(ProductDiskCacheLoads, ACorruptBodyIsRefusedWithTheSameLine) {
    SmallCache c;
    const fs::path file = c.cache.fileFor(ProductDiskCache::Kind::Antennas, c.antennas);
    std::string bytes;
    {
        std::ifstream in(file, std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    ASSERT_GT(bytes.size(), 40u);
    bytes[bytes.size() / 2] ^= 0x5A;
    {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }
    const BothPaths b = readBoth(c.cache, c.orbits, c.clocks, c.antennas);
    EXPECT_TRUE(b.together_orbits.hit);
    EXPECT_TRUE(b.together_clocks.hit);
    EXPECT_FALSE(b.serial_antennas.hit);
    EXPECT_FALSE(b.together_antennas.hit);
    EXPECT_FALSE(b.together_antennas.header_read);
    EXPECT_TRUE(b.together_antennas.line.warning);
    EXPECT_NE(b.together_antennas.line.text.find("fails its checksum"), std::string::npos);
    expectAllSame(b);
}

TEST(ProductDiskCacheLoads, OtherSourcesOrASecondTakeReadSerially) {
    SmallCache c;
    ProductDiskCacheLoads loads(c.cache, c.orbits, c.clocks, c.antennas);

    // Orbits taken with a longer list: no cache file for it, as the serial read says.
    const Paths longer{ c.orbits[0], c.clocks[0] };
    expectSameOutcome(c.cache.readQuiet<OrbitData>(longer, Timing::Inline), loads.takeOutcome<OrbitData>(longer),
                      "orbits, other sources");

    // Clocks taken twice: both times the serial read's hit.
    const auto serial = c.cache.readQuiet<ClockData>(c.clocks, Timing::Inline);
    EXPECT_TRUE(serial.hit);
    expectSameOutcome(serial, loads.takeOutcome<ClockData>(c.clocks), "clocks, first take");
    expectSameOutcome(serial, loads.takeOutcome<ClockData>(c.clocks), "clocks, second take");

    // take() hands the records over as load() does.
    std::vector<AntennaData> taken, loaded;
    EXPECT_TRUE(loads.take(c.antennas, taken));
    EXPECT_TRUE(c.cache.load(c.antennas, loaded));
    ASSERT_EQ(taken.size(), loaded.size());
    EXPECT_TRUE(sameRecord(taken[0], loaded[0]));
}
