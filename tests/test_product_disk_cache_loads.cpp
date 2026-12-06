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
 *  1. A real cache folder (GNSS_TEST_PARSED_CACHE_DIR, skipped when unset): every kind is a hit on both paths,
 *     with the same outcome.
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
#include "support/SameBits.hpp"      // gnss_test::sameBits
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;
using gnss_test::sameBits;
using Paths = std::vector<fs::path>;
using Timing = ProductDiskCache::StampTiming;

namespace {

void writeText(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out << text;
}

bool sameTime(const GnssTime& a, const GnssTime& b) { return a.week == b.week && sameBits(a.tow, b.tow); }

bool sameVec(const Eigen::Vector3d& a, const Eigen::Vector3d& b) {
    return sameBits(a.x(), b.x()) && sameBits(a.y(), b.y()) && sameBits(a.z(), b.z());
}

bool same(const OrbitData& a, const OrbitData& b) {
    return a.satellite == b.satellite && sameTime(a.time, b.time) && sameVec(a.position, b.position) &&
           sameVec(a.velocity, b.velocity) && a.position_valid == b.position_valid &&
           a.velocity_valid == b.velocity_valid && a.iode == b.iode &&
           std::memcmp(&a.accuracy_sigma_m, &b.accuracy_sigma_m, sizeof(float)) == 0;
}

bool same(const ClockData& a, const ClockData& b) {
    return a.satellite == b.satellite && sameTime(a.time, b.time) && sameTime(a.start_time, b.start_time) &&
           sameTime(a.end_time, b.end_time) && sameBits(a.clock_bias, b.clock_bias) &&
           sameBits(a.clock_bias_sigma, b.clock_bias_sigma) && sameBits(a.clock_rate, b.clock_rate) &&
           sameBits(a.clock_rate_sigma, b.clock_rate_sigma) && a.has_rate == b.has_rate && a.iode == b.iode;
}

bool same(const AntennaData& a, const AntennaData& b) {
    if (a.type != b.type || a.pco.size() != b.pco.size() || a.pcv.size() != b.pcv.size()) return false;
    for (auto i = a.pco.begin(), j = b.pco.begin(); i != a.pco.end(); ++i, ++j)
        if (i->first != j->first || !sameVec(i->second, j->second)) return false;
    for (auto i = a.pcv.begin(), j = b.pcv.begin(); i != a.pcv.end(); ++i, ++j) {
        if (i->first != j->first || i->second.size() != j->second.size()) return false;
        for (std::size_t r = 0; r < i->second.size(); ++r) {
            if (i->second[r].size() != j->second[r].size()) return false;
            for (std::size_t c = 0; c < i->second[r].size(); ++c)
                if (!sameBits(i->second[r][c], j->second[r][c])) return false;
        }
    }
    return sameBits(a.dazi, b.dazi) && sameBits(a.dzen, b.dzen) && sameBits(a.zen1, b.zen1) &&
           sameTime(a.valid_from, b.valid_from) && sameTime(a.valid_until, b.valid_until);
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
        if (!same(a.records[i], b.records[i])) ++differ;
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

    // One file per kind, the first by name; its sources come from its own header.
    Paths orbits, clocks, antennas;
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(folder))
        if (e.path().extension() == ".bin") files.push_back(e.path());
    std::sort(files.begin(), files.end());
    for (const fs::path& f : files) {
        const std::string name = f.filename().string();
        Paths* target = name.rfind("orbits_", 0) == 0 ? &orbits
                      : name.rfind("clocks_", 0) == 0 ? &clocks
                      : name.rfind("antennas_", 0) == 0 ? &antennas : nullptr;
        if (target == nullptr || !target->empty()) continue;
        ProductDiskCache::Header h;
        ASSERT_TRUE(disk_cache_probe::headerOf(f, h)) << f;
        for (const ProductSourceStamp& s : h.sources) target->push_back(s.path);
    }
    if (orbits.empty() || clocks.empty() || antennas.empty())
        GTEST_SKIP() << folder << " lacks an orbit, clock or antenna file";

    LogManager log;
    ProductDiskCache cache(folder, log);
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
    EXPECT_TRUE(same(taken[0], loaded[0]));
}
