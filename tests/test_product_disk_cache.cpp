/**
 * @file test_product_disk_cache.cpp
 * @brief The parsed-product disk cache (products/ProductDiskCache, `files.enable_product_parse_cache`):
 *        its validity rule, its file round trip, its fallbacks, and ProductParser::loadProducts
 *        through it.
 *
 * Locked here:
 *  1. The cache folder is the run's day in the date-first layout: the observation file's day
 *     (`<root>/<YYYY-DOY>/obs/<station>/<file>`), else the first product file's
 *     (`<root>/<YYYY-DOY>/products/<file>`), giving `<root>/cache/<YYYY-DOY>/parsed_products`;
 *     neither in the layout gives no folder.
 *  2. The validity rule (ProductDiskCache::staleReason) accepts only the same format version,
 *     kind and source files, each with the same path, size, write time and content, and names the
 *     first difference.
 *  3. A source stamp reads the size, the write time and an FNV-1a 64 of the content; a rewrite of
 *     the same size changes the hash.
 *  4. Orbit, clock and antenna records read back with every field and every bit (a negative zero,
 *     a NaN payload, a subnormal).
 *  5. A source changed in content (same size, write time put back), in size, or only touched is
 *     never read from the cache.
 *  6. A corrupt, truncated, empty or foreign file, and a file of an older format version with a
 *     valid checksum, are misses that leave the caller's records as they were.
 *  6b. The reader fixes raised the format version to 3: a file of version 1 or 2, holding records
 *     of the earlier SP3 and clock readers, is never read.
 *  7. ProductParser::loadProducts gives the same orbit, clock and antenna records with the key
 *     false, with the key true and the cache cold (it writes the three files), and warm (it reads
 *     them and writes nothing).
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "products/PathResolver.hpp"
#include "products/ProductDiskCache.hpp"
#include "products/ProductParser.hpp"
#include "support/SameBits.hpp"      // gnss_test::sameBits
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;
using gnss_test::sameBits;

namespace {

void writeText(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out << text;
}

std::string readBytes(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void writeBytes(const fs::path& p, const std::string& bytes) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

std::uint64_t fnv1a(const std::string& s) {
    std::uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : s) { h ^= c; h *= 1099511628211ULL; }
    return h;
}

bool sameTime(const GnssTime& a, const GnssTime& b) { return a.week == b.week && sameBits(a.tow, b.tow); }

bool sameVec(const Eigen::Vector3d& a, const Eigen::Vector3d& b) {
    return sameBits(a.x(), b.x()) && sameBits(a.y(), b.y()) && sameBits(a.z(), b.z());
}

bool sameOrbit(const OrbitData& a, const OrbitData& b) {
    return a.satellite == b.satellite && sameTime(a.time, b.time) && sameVec(a.position, b.position) &&
           sameVec(a.velocity, b.velocity) && a.position_valid == b.position_valid &&
           a.velocity_valid == b.velocity_valid && a.iode == b.iode &&
           std::memcmp(&a.accuracy_sigma_m, &b.accuracy_sigma_m, sizeof(float)) == 0;
}

bool sameClock(const ClockData& a, const ClockData& b) {
    return a.satellite == b.satellite && sameTime(a.time, b.time) && sameTime(a.start_time, b.start_time) &&
           sameTime(a.end_time, b.end_time) && sameBits(a.clock_bias, b.clock_bias) &&
           sameBits(a.clock_bias_sigma, b.clock_bias_sigma) && sameBits(a.clock_rate, b.clock_rate) &&
           sameBits(a.clock_rate_sigma, b.clock_rate_sigma) && a.has_rate == b.has_rate && a.iode == b.iode;
}

bool sameAntenna(const AntennaData& a, const AntennaData& b) {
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

template <class R, class Same>
bool sameRecords(const std::vector<R>& a, const std::vector<R>& b, Same same) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (!same(a[i], b[i])) return false;
    return true;
}

double nanWithPayload() {
    const std::uint64_t bits = 0x7FF8000000001234ULL;
    double v;
    std::memcpy(&v, &bits, sizeof v);
    return v;
}

std::vector<OrbitData> sampleOrbits() {
    OrbitData a;
    a.satellite = "G01";
    a.time = GnssTime{ 2313, 259200.0 };
    a.position = Eigen::Vector3d(15000000.125, -20000000.5, 5000000.0);
    a.velocity = Eigen::Vector3d(-0.0, 1234.5678901234, std::numeric_limits<double>::denorm_min());
    a.position_valid = true;
    a.velocity_valid = true;
    a.accuracy_sigma_m = 0.032f;
    OrbitData b = a;
    b.satellite = "E12";
    b.time.tow = 259500.0;
    b.velocity_valid = false;
    b.iode = 77;
    b.position.x() = nanWithPayload();
    return { a, b };
}

std::vector<ClockData> sampleClocks() {
    ClockData a;
    a.satellite = "G01";
    a.time = GnssTime{ 2313, 259200.0 };
    a.start_time = a.time;
    a.end_time = GnssTime{ 2313, 259230.0 };
    a.clock_bias = 1.234567890123e-4;
    a.clock_bias_sigma = 1e-11;
    ClockData b = a;
    b.satellite = "G02";
    b.clock_rate = -3.25e-12;
    b.clock_rate_sigma = 1e-14;
    b.has_rate = true;
    b.iode = 5;
    return { a, b };
}

std::vector<AntennaData> sampleAntennas() {
    AntennaData a;
    a.type = "TRM59800.00     SCIS";
    a.pco["G01"] = Eigen::Vector3d(0.00141, 0.001, 0.15534);
    a.pco["G02"] = Eigen::Vector3d(-0.0, 0.0, 0.1);
    a.pcv["G01"] = { { -1.0, 0.0, 0.0005, 0.001 }, { 0.0, 0.0001, 0.0006 } };   // NOAZI row, then a shorter row
    a.pcv["G02"] = {};
    a.dazi = 5.0;
    a.dzen = 5.0;
    a.zen1 = 0.0;
    a.valid_from = GnssTime{ 2100, 0.0 };
    a.valid_until = GnssTime{ 9999, 604799.5 };
    AntennaData b;
    b.type = "G032";
    return { a, b };
}

/** A small synthetic SP3 (three epochs, two satellites, one velocity record). */
std::string sp3Text() {
    return
        "#dP2024  5  8  0  0  0.00000000       3 ORBIT IGS20 FIT  TST\n"
        "## 2313 259200.00000000   300.00000000 60438 0.0000000000000\n"
        "+    2   G01G02  0  0  0  0  0  0  0  0  0  0  0  0  0  0  0\n"
        "++         5  6  0  0  0  0  0  0  0  0  0  0  0  0  0  0  0\n"
        "%c G  cc GPS ccc cccc cccc cccc cccc ccccc ccccc ccccc ccccc\n"
        "/* synthetic orbit for the parsed-product cache test       \n"
        "*  2024  5  8  0  0  0.00000000\n"
        "PG01  15000.000000  20000.000000   5000.000000    100.000000\n"
        "PG02 -15000.000000  10000.000000  18000.000000    -50.000000\n"
        "*  2024  5  8  0  5  0.00000000\n"
        "PG01  15100.000000  19900.000000   5100.000000    100.000000\n"
        "VG01   1000.000000   2000.000000   -500.000000      0.000000\n"
        "PG02 -15050.000000  10050.000000  17950.000000    -50.000000\n"
        "*  2024  5  8  0 10  0.00000000\n"
        "PG01  15200.000000  19800.000000   5200.000000    100.000000\n"
        "PG02 -15100.000000  10100.000000  17900.000000    -50.000000\n"
        "EOF\n";
}

/** A small synthetic CLK (receiver line first, then satellite records with and without rates). */
std::string clkText() {
    return
        "     3.00           C                                       RINEX VERSION / TYPE\n"
        "    30.000                                                  INTERVAL\n"
        "                                                            END OF HEADER\n"
        "AR ABCD 2024 05 08 00 00  0.000000  1    1.000000000000E-09\n"
        "AS G01  2024 05 08 00 00  0.000000  2    1.234567890123E-04  1.000000000000E-11\n"
        "AS G02  2024 05 08 00 00  0.000000  4   -2.300000000000E-05  2.000000000000E-11\n"
        "    1.000000000000E-12  3.000000000000E-14\n"
        "AS G01  2024 05 08 00 00 30.000000  1    1.234600000000E-04\n"
        "AS G02  2024 05 08 00 00 30.000000  1   -2.300100000000E-05\n";
}

/** A small synthetic ATX (one antenna, one frequency, a NOAZI row and azimuth rows). */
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
    atx += col60("    90.0", "DAZI");
    atx += col60("     0.0  10.0   5.0", "ZEN1 / ZEN2 / DZEN");
    atx += col60("     1", "# OF FREQUENCIES");
    atx += col60("   G01", "START OF FREQUENCY");
    atx += col60("     +1.41     +1.00   +155.34", "NORTH / EAST / UP");
    atx += "   NOAZI   +0.00   +0.50   +1.00\n";
    atx += "     0.0   +0.00   +0.50   +1.00\n";
    atx += "    90.0   +0.10   +0.60   +1.10\n";
    atx += "   180.0   +0.20   +0.70   +1.20\n";
    atx += "   270.0   +0.30   +0.80   +1.30\n";
    atx += "   360.0   +0.00   +0.50   +1.00\n";
    atx += col60("   G01", "END OF FREQUENCY");
    atx += col60("", "END OF ANTENNA");
    return atx;
}

/** Set a file's write time back to @p t after a rewrite, so only its content differs. */
void restoreWriteTime(const fs::path& p, fs::file_time_type t) { fs::last_write_time(p, t); }

}  // namespace

// ---- 1. The folder ----

TEST(ProductDiskCache, FolderIsTheRunsDayInTheDateFirstLayout) {
    const fs::path root = fs::path("D:/data");
    // A run's product list holds the neighbouring days too: the day before comes first.
    const std::vector<fs::path> products = { root / "2024-128" / "products" / "COD128.SP3",
                                             root / "2024-129" / "products" / "COD129.SP3",
                                             root / "static" / "atx" / "igs20.atx" };
    const fs::path obs = root / "2024-129" / "obs" / "mbar00uga" / "MBAR00UGA_R_20241290000_01D_30S_MO.rnx";
    EXPECT_EQ(ProductDiskCache::folderFor(obs, products), root / "cache" / "2024-129" / "parsed_products");
    // Without an observation file in the layout, the first product file in it names the day.
    EXPECT_EQ(ProductDiskCache::folderFor(fs::path{}, products), root / "cache" / "2024-128" / "parsed_products");
    EXPECT_EQ(ProductDiskCache::folderFor(root / "elsewhere" / "x.rnx", products),
              root / "cache" / "2024-128" / "parsed_products");
    EXPECT_TRUE(ProductDiskCache::folderFor(fs::path{}, { root / "elsewhere" / "COD.SP3" }).empty());
    EXPECT_TRUE(ProductDiskCache::folderFor(fs::path{}, { root / "24-129" / "products" / "COD.SP3" }).empty());
    EXPECT_TRUE(ProductDiskCache::folderFor(fs::path{}, {}).empty());
}

// ---- 2. The validity rule ----

TEST(ProductDiskCache, ValidityRuleNamesTheFirstDifference) {
    const ProductSourceStamp src{ "D:/data/2024-129/products/COD.SP3", 2056044, 133456789012345678LL, 0x1234ULL };
    ProductDiskCache::Header h;
    h.format_version = ProductDiskCache::kFormatVersion;
    h.kind = ProductDiskCache::Kind::Orbits;
    h.sources = { src };
    const auto K = ProductDiskCache::Kind::Orbits;
    EXPECT_EQ(ProductDiskCache::staleReason(h, K, { src }), "");

    auto older = h;
    older.format_version = ProductDiskCache::kFormatVersion - 1;
    EXPECT_NE(ProductDiskCache::staleReason(older, K, { src }).find("format version"), std::string::npos);
    EXPECT_NE(ProductDiskCache::staleReason(h, ProductDiskCache::Kind::Clocks, { src }), "");
    EXPECT_NE(ProductDiskCache::staleReason(h, K, {}), "");
    EXPECT_NE(ProductDiskCache::staleReason(h, K, { src, src }), "");

    auto other = src;
    other.path = "D:/data/2024-130/products/COD.SP3";
    EXPECT_NE(ProductDiskCache::staleReason(h, K, { other }), "");
    other = src;
    other.size_bytes += 1;
    EXPECT_NE(ProductDiskCache::staleReason(h, K, { other }).find("size"), std::string::npos);
    other = src;
    other.write_time += 1;
    EXPECT_NE(ProductDiskCache::staleReason(h, K, { other }).find("written again"), std::string::npos);
    other = src;
    other.content_hash ^= 1;
    EXPECT_NE(ProductDiskCache::staleReason(h, K, { other }).find("content"), std::string::npos);
}

// ---- 3. The stamp ----

TEST(ProductDiskCache, StampReadsSizeTimeAndContent) {
    const fs::path f = gnss_test::tempDir() / "stamp.txt";
    writeText(f, "abc");
    ProductSourceStamp s;
    ASSERT_TRUE(ProductDiskCache::stampSource(f, s));
    EXPECT_EQ(s.path, f.generic_string());
    EXPECT_EQ(s.size_bytes, 3u);
    EXPECT_EQ(s.content_hash, fnv1a("abc"));
    EXPECT_EQ(s.write_time, static_cast<std::int64_t>(fs::last_write_time(f).time_since_epoch().count()));

    writeText(f, "abd");
    ProductSourceStamp t;
    ASSERT_TRUE(ProductDiskCache::stampSource(f, t));
    EXPECT_EQ(t.size_bytes, s.size_bytes);
    EXPECT_NE(t.content_hash, s.content_hash);

    ProductSourceStamp missing;
    EXPECT_FALSE(ProductDiskCache::stampSource(gnss_test::tempDir() / "absent.txt", missing));
}

// ---- 4. The round trip ----

TEST(ProductDiskCache, RecordsReadBackBitForBit) {
    const fs::path dir = gnss_test::tempDir();
    const fs::path src = dir / "2024-129" / "products" / "source.txt";
    writeText(src, "source bytes");
    LogManager log;
    ProductDiskCache cache(dir / "cache", log);

    const auto orbits = sampleOrbits();
    const auto clocks = sampleClocks();
    const auto antennas = sampleAntennas();
    ASSERT_TRUE(cache.store({ src }, orbits));
    ASSERT_TRUE(cache.store({ src }, clocks));
    ASSERT_TRUE(cache.store({ src }, antennas));

    std::vector<OrbitData> o;
    std::vector<ClockData> c;
    std::vector<AntennaData> a;
    ASSERT_TRUE(cache.load({ src }, o));
    ASSERT_TRUE(cache.load({ src }, c));
    ASSERT_TRUE(cache.load({ src }, a));
    EXPECT_TRUE(sameRecords(o, orbits, sameOrbit));
    EXPECT_TRUE(sameRecords(c, clocks, sameClock));
    EXPECT_TRUE(sameRecords(a, antennas, sameAntenna));

    // One file per kind, named after the kind.
    EXPECT_EQ(cache.fileFor(ProductDiskCache::Kind::Orbits, { src }).filename().string().rfind("orbits_", 0), 0u);
    EXPECT_NE(cache.fileFor(ProductDiskCache::Kind::Orbits, { src }),
              cache.fileFor(ProductDiskCache::Kind::Clocks, { src }));

    // An empty record set is a valid entry too.
    ASSERT_TRUE(cache.store({ src }, std::vector<ClockData>{}));
    std::vector<ClockData> none = clocks;
    ASSERT_TRUE(cache.load({ src }, none));
    EXPECT_TRUE(none.empty());
}

// ---- 5. A changed source is never read ----

TEST(ProductDiskCache, ChangedSourceIsNeverRead) {
    const fs::path dir = gnss_test::tempDir();
    const fs::path src = dir / "source.txt";
    writeText(src, "0123456789");
    LogManager log;
    ProductDiskCache cache(dir / "cache", log);
    ASSERT_TRUE(cache.store({ src }, sampleOrbits()));
    const auto stored_time = fs::last_write_time(src);

    std::vector<OrbitData> o;
    writeText(src, "0123456780");                  // same size, other content
    restoreWriteTime(src, stored_time);           // and the same write time
    EXPECT_FALSE(cache.load({ src }, o));

    writeText(src, "0123456789");                 // the stored content again ...
    restoreWriteTime(src, stored_time);
    EXPECT_TRUE(cache.load({ src }, o));          // ... is valid again

    writeText(src, "01234567890");                // another size
    EXPECT_FALSE(cache.load({ src }, o));

    writeText(src, "0123456789");                 // the stored content, written again (touched)
    restoreWriteTime(src, stored_time + std::chrono::seconds(5));
    EXPECT_FALSE(cache.load({ src }, o));

    // Another list of sources (here: the source twice) is another file, absent.
    restoreWriteTime(src, stored_time);
    EXPECT_FALSE(cache.load({ src, src }, o));
}

// ---- 6. Corrupt and older files are misses ----

TEST(ProductDiskCache, CorruptTruncatedForeignAndOlderFilesAreMisses) {
    const fs::path dir = gnss_test::tempDir();
    const fs::path src = dir / "source.txt";
    writeText(src, "source bytes");
    LogManager log;
    ProductDiskCache cache(dir / "cache", log);
    ASSERT_TRUE(cache.store({ src }, sampleClocks()));
    const fs::path file = cache.fileFor(ProductDiskCache::Kind::Clocks, { src });
    const std::string good = readBytes(file);
    ASSERT_GT(good.size(), 40u);

    // The caller's records stay as they were on every miss.
    const std::vector<ClockData> sentinel = { sampleClocks().back() };
    auto missLeavesRecords = [&](const std::string& bytes) {
        writeBytes(file, bytes);
        std::vector<ClockData> out = sentinel;
        const bool hit = cache.load({ src }, out);
        return !hit && sameRecords(out, sentinel, sameClock);
    };

    std::string flipped = good;
    flipped[flipped.size() / 2] ^= 0x01;
    EXPECT_TRUE(missLeavesRecords(flipped));
    EXPECT_TRUE(missLeavesRecords(good.substr(0, good.size() - 3)));
    EXPECT_TRUE(missLeavesRecords(""));
    EXPECT_TRUE(missLeavesRecords("not a cache file at all, but long enough to have a checksum"));

    // An older format version with a valid checksum: the version sits after the 8-byte magic.
    std::string older = good.substr(0, good.size() - 8);
    const std::uint32_t version = ProductDiskCache::kFormatVersion - 1;
    std::memcpy(older.data() + 8, &version, sizeof version);
    const std::uint64_t sum = fnv1a(older);
    older.append(reinterpret_cast<const char*>(&sum), sizeof sum);
    EXPECT_TRUE(missLeavesRecords(older));

    writeBytes(file, good);
    std::vector<ClockData> out;
    EXPECT_TRUE(cache.load({ src }, out));
}

// ---- 6b. Files of the readers before their fixes ----

TEST(ProductDiskCache, AFileWrittenByTheReadersBeforeTheirFixesIsNotRead) {
    // Version 2 came with the SP3 reader keeping each file's first epoch, version 3 with the clock
    // reader keeping the first record after the header (ProductParser's class comment states the rule).
    EXPECT_GE(ProductDiskCache::kFormatVersion, 3u);

    const fs::path dir = gnss_test::tempDir();
    const fs::path src = dir / "source.txt";
    writeText(src, "source bytes");
    LogManager log;
    ProductDiskCache cache(dir / "cache", log);
    ASSERT_TRUE(cache.store({ src }, sampleOrbits()));
    const fs::path file = cache.fileFor(ProductDiskCache::Kind::Orbits, { src });
    const std::string good = readBytes(file);

    for (const std::uint32_t version : { 1u, 2u }) {
        // The same file with an earlier version and a valid checksum (the version follows the magic).
        std::string older = good.substr(0, good.size() - 8);
        std::memcpy(older.data() + 8, &version, sizeof version);
        const std::uint64_t sum = fnv1a(older);
        older.append(reinterpret_cast<const char*>(&sum), sizeof sum);
        writeBytes(file, older);
        std::vector<OrbitData> out;
        EXPECT_FALSE(cache.load({ src }, out)) << "version " << version;
        EXPECT_TRUE(out.empty()) << "version " << version;
    }
}

// ---- 7. ProductParser::loadProducts through the cache ----

namespace {

/** The data tree of the parser case: one day of synthetic products and an antenna file. */
fs::path makeProductTree() {
    const fs::path root = gnss_test::tempDir() / "data";
    writeText(root / "2024-129" / "products" / "TST0MGXFIN_20241290000_01D_05M_ORB.SP3", sp3Text());
    writeText(root / "2024-129" / "products" / "TST0MGXFIN_20241290000_01D_30S_CLK.CLK", clkText());
    writeText(root / "static" / "atx" / "test.atx", atxText());
    return root;
}

/** A configuration on @p root with the products PathResolver finds there; @p files_extra is added
 *  to the files object (starting with a comma). */
bool configOn(const fs::path& root, const std::string& files_extra, GnssConfig& cfg, LogManager& log) {
    const fs::path path = gnss_test::tempDir() / "config.json";
    {
        std::ofstream out(path);
        out << R"({
            "data_source": "internal",
            "files": {"internal_data_root": ")" << root.generic_string() << R"(")" << files_extra << R"(},
            "data_download": {"enabled": false, "year": 2024, "doy": 129},
            "processing": {"mode": "ppp"}
        })";
    }
    if (!cfg.loadFromJson(path, log)) return false;
    PathResolver resolver(cfg, log);
    PathResolver::ResolvedPaths resolved;
    if (!resolver.resolve(resolved)) return false;
    cfg.setProductPaths(resolved.product_paths);
    return true;
}

struct Loaded {
    std::vector<OrbitData> orbits;
    std::vector<ClockData> clocks;
    std::vector<AntennaData> antennas;
};

Loaded loadWith(const GnssConfig& cfg, LogManager& log) {
    ProductParser parser(cfg, log);
    parser.loadProducts();
    return { parser.getOrbits(), parser.getClocks(), parser.getAntennas() };
}

}  // namespace

TEST(ProductDiskCacheParser, LoadProductsIsTheSameOffColdAndWarm) {
    const fs::path root = makeProductTree();
    LogManager log;
    GnssConfig off, on;
    ASSERT_TRUE(configOn(root, "", off, log));
    ASSERT_TRUE(configOn(root, R"(, "enable_product_parse_cache": true)", on, log));
    EXPECT_FALSE(off.enableProductParseCache());
    EXPECT_TRUE(on.enableProductParseCache());

    const fs::path folder = root / "cache" / "2024-129" / "parsed_products";
    fs::remove_all(folder);

    const Loaded parsed = loadWith(off, log);
    ASSERT_FALSE(parsed.orbits.empty());
    ASSERT_FALSE(parsed.clocks.empty());
    ASSERT_FALSE(parsed.antennas.empty());
    EXPECT_FALSE(fs::exists(folder)) << "the key false writes no cache";

    const Loaded cold = loadWith(on, log);
    EXPECT_TRUE(sameRecords(cold.orbits, parsed.orbits, sameOrbit));
    EXPECT_TRUE(sameRecords(cold.clocks, parsed.clocks, sameClock));
    EXPECT_TRUE(sameRecords(cold.antennas, parsed.antennas, sameAntenna));
    ASSERT_TRUE(fs::exists(folder));
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(folder)) files.push_back(e.path());
    ASSERT_EQ(files.size(), 3u) << "one file each for orbits, clocks and antennas, no temporary left";
    auto ticks = [](const fs::path& f) { return fs::last_write_time(f).time_since_epoch().count(); };
    std::vector<decltype(ticks(files[0]))> written;
    for (const auto& f : files) written.push_back(ticks(f));

    const Loaded warm = loadWith(on, log);
    EXPECT_TRUE(sameRecords(warm.orbits, parsed.orbits, sameOrbit));
    EXPECT_TRUE(sameRecords(warm.clocks, parsed.clocks, sameClock));
    EXPECT_TRUE(sameRecords(warm.antennas, parsed.antennas, sameAntenna));
    for (std::size_t i = 0; i < files.size(); ++i)
        EXPECT_EQ(ticks(files[i]), written[i]) << files[i].string() << " rewritten: the warm load missed";
}
