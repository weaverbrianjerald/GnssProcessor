/**
 * @file test_product_disk_cache_bulk_read.cpp
 * @brief The parsed-product cache's file reads (products/ProductDiskCache): the cache file read
 *        whole with one @c std::fread, and a source stamped in 1 MB @c std::fread chunks, give
 *        the bytes and hashes of the @c std::ifstream reads they replaced.
 *
 * Locked here:
 *  1. A source's stamp is the FNV-1a 64 of every byte, at sizes on both sides of the 4 KB and the
 *     1 MB boundaries (0, 1, 4095, 4096, 4097, 1 MB - 1, 1 MB, 1 MB + 1, 2 MB + 5 bytes), with the
 *     size read back and the stamp valid.
 *  2. A cache file of several MB, not a multiple of 4 KB, reads back record for record, field
 *     for field; one changed byte in its last 4 KB is a checksum miss.
 *  3. A file another stream holds open for writing is still read, as @c std::ifstream read it
 *     (the file is opened shared).
 *  4. A path outside the ASCII range (a wide path on Windows; accented Latin letters, see the case)
 *     is read.
 */

#include <gtest/gtest.h>

#include "logging/LogManager.hpp"
#include "products/ProductDiskCache.hpp"
#include "support/SameBits.hpp"      // gnss_test::sameBits
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;
using gnss_test::sameBits;

namespace {

/** @brief Bytes that differ at every position (so that a lost or repeated chunk changes the hash). */
std::string patternBytes(std::size_t n) {
    std::string s(n, '\0');
    std::uint32_t x = 2463534242u;
    for (std::size_t i = 0; i < n; ++i) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        s[i] = static_cast<char>(x & 0xFF);
    }
    return s;
}

void writeBytes(const fs::path& p, const std::string& bytes) {
    fs::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

std::string readBytes(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::uint64_t fnv1a(const std::string& s) {
    std::uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : s) { h ^= c; h *= 1099511628211ULL; }
    return h;
}

/** @brief @p n orbit records, every field distinct, satellite names of 3 and of 20 characters. */
std::vector<OrbitData> manyOrbits(std::size_t n) {
    std::vector<OrbitData> v(n);
    for (std::size_t i = 0; i < n; ++i) {
        OrbitData& o = v[i];
        o.satellite = (i % 7 == 0) ? std::string(20, static_cast<char>('A' + i % 26)) : "G" + std::to_string(i % 32);
        o.time.week = static_cast<int>(2400 + i % 3);
        o.time.tow = 0.125 * static_cast<double>(i);
        o.position = Eigen::Vector3d(1.0e7 + i, -2.0e7 - 0.5 * i, 3.3e6 + 1.0 / (1.0 + i));
        o.velocity = Eigen::Vector3d(0.1 * i, -0.2 * i, 1.0e-9 * i);
        o.position_valid = (i % 2) == 0;
        o.velocity_valid = (i % 3) == 0;
        o.iode = static_cast<int>(i % 255);
        o.accuracy_sigma_m = 0.01f * static_cast<float>(i % 100);
    }
    return v;
}

bool sameOrbit(const OrbitData& a, const OrbitData& b) {
    return a.satellite == b.satellite && a.time.week == b.time.week && sameBits(a.time.tow, b.time.tow)
        && sameBits(a.position.x(), b.position.x()) && sameBits(a.position.y(), b.position.y())
        && sameBits(a.position.z(), b.position.z()) && sameBits(a.velocity.x(), b.velocity.x())
        && sameBits(a.velocity.y(), b.velocity.y()) && sameBits(a.velocity.z(), b.velocity.z())
        && a.position_valid == b.position_valid && a.velocity_valid == b.velocity_valid && a.iode == b.iode
        && std::memcmp(&a.accuracy_sigma_m, &b.accuracy_sigma_m, sizeof(float)) == 0;
}

bool sameOrbits(const std::vector<OrbitData>& a, const std::vector<OrbitData>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (!sameOrbit(a[i], b[i])) return false;
    return true;
}

}  // namespace

// ---- 1. The stamp at the chunk boundaries ----

TEST(ProductDiskCacheBulkRead, StampHashesEveryByteAtTheChunkBoundaries) {
    const std::size_t MB = std::size_t{ 1 } << 20;
    for (std::size_t n : { std::size_t{ 0 }, std::size_t{ 1 }, std::size_t{ 4095 }, std::size_t{ 4096 },
                           std::size_t{ 4097 }, MB - 1, MB, MB + 1, 2 * MB + 5 }) {
        const fs::path f = gnss_test::tempDir() / ("source_" + std::to_string(n) + ".bin");
        const std::string bytes = patternBytes(n);
        writeBytes(f, bytes);
        ProductSourceStamp s;
        ASSERT_TRUE(ProductDiskCache::stampSource(f, s)) << n;
        EXPECT_EQ(s.size_bytes, n);
        EXPECT_EQ(s.content_hash, fnv1a(bytes)) << n;
        EXPECT_EQ(s.content_hash, fnv1a(readBytes(f))) << n;
    }
}

// ---- 2. A cache file of several MB ----

TEST(ProductDiskCacheBulkRead, ALargeCacheFileReadsBackWhole) {
    const fs::path dir = gnss_test::tempDir();
    const fs::path src = dir / "source.sp3";
    writeBytes(src, patternBytes(3 * (std::size_t{ 1 } << 20) + 17));
    LogManager log;
    ProductDiskCache cache(dir / "cache", log);
    const auto orbits = manyOrbits(60000);
    ASSERT_TRUE(cache.store({ src }, orbits));

    const fs::path file = cache.fileFor(ProductDiskCache::Kind::Orbits, { src });
    const auto size = fs::file_size(file);
    EXPECT_GT(size, 4u * (std::uint64_t{ 1 } << 20));
    EXPECT_NE(size % 4096u, 0u);

    std::vector<OrbitData> back;
    ASSERT_TRUE(cache.load({ src }, back));
    EXPECT_TRUE(sameOrbits(back, orbits));

    // One byte changed near the end (inside the last 4 KB, before the checksum): a miss.
    std::string bytes = readBytes(file);
    bytes[bytes.size() - 100] ^= 0x01;
    writeBytes(file, bytes);
    std::vector<OrbitData> kept = { orbits[0] };
    EXPECT_FALSE(cache.load({ src }, kept));
    ASSERT_EQ(kept.size(), 1u);
    EXPECT_TRUE(sameOrbit(kept[0], orbits[0]));
}

// ---- 3. A file held open for writing ----

TEST(ProductDiskCacheBulkRead, AFileHeldOpenForWritingIsRead) {
    const fs::path dir = gnss_test::tempDir();
    const fs::path src = dir / "open_source.clk";
    const std::string bytes = patternBytes(10000);
    std::ofstream held(src, std::ios::binary | std::ios::trunc);
    held.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    held.flush();
    ASSERT_TRUE(held.good());

    ProductSourceStamp s;
    ASSERT_TRUE(ProductDiskCache::stampSource(src, s));
    EXPECT_EQ(s.content_hash, fnv1a(bytes));

    LogManager log;
    ProductDiskCache cache(dir / "cache", log);
    const auto orbits = manyOrbits(10);
    ASSERT_TRUE(cache.store({ src }, orbits));
    std::ofstream held_cache(cache.fileFor(ProductDiskCache::Kind::Orbits, { src }), std::ios::binary | std::ios::app);
    ASSERT_TRUE(held_cache.good());
    std::vector<OrbitData> back;
    ASSERT_TRUE(cache.load({ src }, back));
    EXPECT_TRUE(sameOrbits(back, orbits));
}

// ---- 4. A path outside the ASCII range ----

// Accented Latin letters only: the cache's log lines spell the path with path::string(), which
// throws on Windows for a character outside the ANSI code page (Greek, for one), before and after
// the change of reader.
TEST(ProductDiskCacheBulkRead, APathOutsideAsciiIsRead) {
    const fs::path dir = gnss_test::tempDir() / fs::u8path(u8"répertoire_ç");
    const fs::path src = dir / fs::u8path(u8"source_ü.sp3");
    const std::string bytes = patternBytes(5000);
    writeBytes(src, bytes);
    ProductSourceStamp s;
    ASSERT_TRUE(ProductDiskCache::stampSource(src, s));
    EXPECT_EQ(s.content_hash, fnv1a(bytes));

    LogManager log;
    ProductDiskCache cache(dir / fs::u8path(u8"caché"), log);
    const auto orbits = manyOrbits(100);
    ASSERT_TRUE(cache.store({ src }, orbits));
    std::vector<OrbitData> back;
    ASSERT_TRUE(cache.load({ src }, back));
    EXPECT_TRUE(sameOrbits(back, orbits));
}
