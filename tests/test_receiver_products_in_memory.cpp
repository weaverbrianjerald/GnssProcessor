/**
 * @file test_receiver_products_in_memory.cpp
 * @brief The products of a receiver that is set up while the run's products are in memory.
 *
 * A network loads its products once, into the process-wide ProductCache.  A receiver set up beside it (the built-in
 * user, a station's own receiver in the middle of the run) reads those tables.  Checked here, on a small day of
 * synthetic products:
 *  1. the tables the receiver reads are the run's own, and equal, record for record and bit for bit, to what the files
 *     and the parsed-product cache on the disk give;
 *  2. the run's tables are unchanged after receivers have read them and have ended;
 *  3. receivers that read at once from several threads get the numbers of one thread;
 *  4. a set-up opens no product file: it writes no parsed-product cache, its own parser stays empty, and it succeeds
 *     with the files gone;
 *  5. the same beside a network on broadcast orbits, whose load left the tables of orbits and clocks empty: loaded is
 *     what counts, not filled;
 *  6. with nothing loaded the set-up loads the files, as a single real-time user needs.
 *
 * Suite @c ReceiverProductsInMemory is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "model/PppModel.hpp"
#include "products/PathResolver.hpp"
#include "products/ProductCache.hpp"
#include "products/ProductParser.hpp"
#include "realtime/RealTimeEngine.hpp"
#include "support/SameBits.hpp"
#include "support/SameProductRecords.hpp"
#include "support/TestTempDir.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace GnssProcessor {

/// What a receiver's own parser holds, and the models it computes with.
struct ReceiverProductsTestAccess {
    static const ProductParser& parser(const RealTimeEngine& e) { return *e.product_parser_; }
    static const PppModel& model(const RealTimeEngine& e) { return *e.ppp_model_; }
};

namespace {

using Access = ReceiverProductsTestAccess;

constexpr int    kOrbitEpochs = 25;       // every 300 s from 00:00: two hours
constexpr int    kWeek = 2313;
constexpr double kTow0 = 259200.0;        // 2024-05-08 00:00

void writeText(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out << text;
}

/// Two satellites on circular orbits, enough epochs for the orbit interpolation.
std::string sp3Text() {
    std::string s =
        "#dP2024  5  8  0  0  0.00000000      25 ORBIT IGS20 FIT  TST\n"
        "## 2313 259200.00000000   300.00000000 60438 0.0000000000000\n"
        "+    2   G01G02  0  0  0  0  0  0  0  0  0  0  0  0  0  0  0\n"
        "++         5  6  0  0  0  0  0  0  0  0  0  0  0  0  0  0  0\n"
        "%c G  cc GPS ccc cccc cccc cccc cccc ccccc ccccc ccccc ccccc\n";
    char line[96];
    for (int k = 0; k < kOrbitEpochs; ++k) {
        const int minute = 5 * k;
        std::snprintf(line, sizeof line, "*  2024  5  8 %2d %2d  0.00000000\n", minute / 60, minute % 60);
        s += line;
        for (int sat = 1; sat <= 2; ++sat) {
            const double a = 0.9 * sat + 300.0 * k * 1.4584e-4;
            std::snprintf(line, sizeof line, "PG%02d%14.6f%14.6f%14.6f%14.6f\n", sat, 26000.0 * std::cos(a),
                          26000.0 * std::sin(a), 3000.0 + 10.0 * k, 100.0);
            s += line;
        }
    }
    return s + "EOF\n";
}

std::string clkText() {
    std::string s =
        "     3.00           C                                       RINEX VERSION / TYPE\n"
        "                                                            END OF HEADER\n";
    char line[96];
    for (int k = 0; k < 240; ++k)
        for (int sat = 1; sat <= 2; ++sat) {
            std::snprintf(line, sizeof line, "AS G%02d  2024 05 08 %02d %02d %9.6f  1   %19.12E\n", sat, k / 120,
                          (k / 2) % 60, k % 2 ? 30.0 : 0.0, 1.0e-4 * sat + 1.0e-9 * k);
            s += line;
        }
    return s;
}

std::string atxText() {
    const auto col60 = [](std::string body, const std::string& tag) {
        body.resize(60, ' ');
        return body + tag + "\n";
    };
    return col60("     1.4            M", "ANTEX VERSION / SYST") + col60("", "END OF HEADER")
         + col60("", "START OF ANTENNA") + col60("TESTANT         NONE", "TYPE / SERIAL NO")
         + col60("     0.0", "DAZI") + col60("     0.0  10.0   5.0", "ZEN1 / ZEN2 / DZEN")
         + col60("     1", "# OF FREQUENCIES") + col60("   G01", "START OF FREQUENCY")
         + col60("     +1.41     +1.00   +155.34", "NORTH / EAST / UP") + "   NOAZI   +0.00   +0.50   +1.00\n"
         + col60("   G01", "END OF FREQUENCY") + col60("", "END OF ANTENNA");
}

/// Two code biases of one satellite.
std::string biaText() {
    return
        "%=BIA 1.00 COD 2024:135:43102 COD 2024:129:00000 2024:130:00000 R 00000000\n"
        "+BIAS/SOLUTION\n"
        " OSB  G049 G01           C1C       2024:129:00000 2024:130:00000 ns                 -6.3575      0.0086\n"
        " OSB  G049 G01           C1W       2024:129:00000 2024:130:00000 ns                 -5.6718      0.0000\n"
        "-BIAS/SOLUTION\n";
}

/// Earth rotation at the two ends of the day.
std::string erpText() {
    return "  MJD      X-P      Y-P   UT1UTC\n"
           "60438.00   -5000   430000   -150000\n"
           "60439.00   -4000   431000   -151000\n";
}

/// One receiver of a station, set up as the network sets one up: on the configuration derived for a station.
struct Receiver {
    GnssConfig config;
    std::unique_ptr<RealTimeEngine> engine;
    bool ok = false;
    Receiver(const GnssConfig& run, LogManager& log) : config(run.deriveStationUserConfig({})) {
        engine = std::make_unique<RealTimeEngine>(config, log);
        ok = engine->initialize();
    }
};

/// Whether a receiver's own parser holds no record of any kind the day's files have.
::testing::AssertionResult holdsNoRecord(const Receiver& r) {
    const ProductParser& p = Access::parser(*r.engine);
    if (p.getOrbits().empty() && p.getClocks().empty() && p.getAntennas().empty() && p.getBiases().empty()
        && p.getErps().empty())
        return ::testing::AssertionSuccess();
    return ::testing::AssertionFailure() << "read from the files: " << p.getOrbits().size() << " orbits, "
                                         << p.getClocks().size() << " clocks, " << p.getAntennas().size()
                                         << " antennas, " << p.getBiases().size() << " biases, " << p.getErps().size()
                                         << " Earth rotation records";
}

/// What a receiver computes from the tables: positions, velocities and clocks over the two hours.
std::vector<double> readingsOf(const Receiver& r) {
    std::vector<double> out;
    const PppModel& model = Access::model(*r.engine);
    for (int k = 0; k < 200; ++k)
        for (const char* sat : { "G01", "G02" }) {
            const GnssTime t{ kWeek, kTow0 + 60.0 + 31.0 * k };
            const auto [pos, vel] = model.getGeometry().getSatellitePV(sat, t);
            for (int i = 0; i < 3; ++i) {
                out.push_back(pos[i]);
                out.push_back(vel[i]);
            }
            out.push_back(model.getCorrections().interpolateClock(sat, t, ProductCache::getInstance().getClocks()));
        }
    return out;
}

bool sameReadings(const std::vector<double>& a, const std::vector<double>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (!gnss_test::sameBits(a[i], b[i])) return false;
    return true;
}

class ReceiverProductsInMemory : public ::testing::Test {
protected:
    LogManager log;
    GnssConfig run;
    fs::path   root, disk_cache;

    void SetUp() override {
        ProductCache::getInstance().clearCache();   // process-wide: another case may have filled it
        root = gnss_test::tempDir() / "data";
        disk_cache = root / "cache" / "2024-129" / "parsed_products";
        writeText(root / "2024-129" / "products" / "TST0MGXFIN_20241290000_01D_05M_ORB.SP3", sp3Text());
        writeText(root / "2024-129" / "products" / "TST0MGXFIN_20241290000_01D_30S_CLK.CLK", clkText());
        writeText(root / "2024-129" / "products" / "TST0MGXFIN_20241290000_01D_01D_OSB.BIA", biaText());
        writeText(root / "2024-129" / "products" / "TST0MGXFIN_20241290000_01D_12H_ERP.ERP", erpText());
        writeText(root / "static" / "atx" / "test.atx", atxText());
        const fs::path json = gnss_test::tempDir() / "config.json";
        writeText(json, R"({"data_source": "internal",
            "files": {"internal_data_root": ")" + root.generic_string() + R"(", "enable_product_parse_cache": true},
            "data_download": {"enabled": false, "year": 2024, "doy": 129},
            "processing": {"mode": "ppp"}})");
        ASSERT_TRUE(run.loadFromJson(json, log));
        PathResolver resolver(run, log);
        PathResolver::ResolvedPaths resolved;
        ASSERT_TRUE(resolver.resolve(resolved));
        run.setProductPaths(resolved.product_paths);
    }
    void TearDown() override { ProductCache::getInstance().clearCache(); }

    /// The network's own load at the start of a run.
    void loadAsTheNetwork() {
        ProductParser parser(run, log);
        parser.loadProducts();
        ASSERT_TRUE(ProductCache::getInstance().loadProducts(parser, log));
        ASSERT_EQ(ProductCache::getInstance().getOrbitCount(), 2u * kOrbitEpochs);
        ASSERT_GT(ProductCache::getInstance().getClockCount(), 0u);
        ASSERT_EQ(ProductCache::getInstance().getAntennaCount(), 1u);
        ASSERT_EQ(ProductCache::getInstance().getBiasCount(), 2u);
        ASSERT_EQ(ProductCache::getInstance().getErpCount(), 2u);
        ASSERT_TRUE(fs::exists(disk_cache));   // the load left its parsed products on the disk
    }
};

}  // namespace

TEST_F(ReceiverProductsInMemory, TheTablesAreTheRunsOwnAndEqualToTheDisks) {
    loadAsTheNetwork();
    const ProductCache& cache = ProductCache::getInstance();
    const auto orbits = cache.getOrbitsShared();
    const auto clocks = cache.getClocksShared();
    const auto antennas = cache.getAntennasShared();
    const long orbit_owners = orbits.use_count(), clock_owners = clocks.use_count();
    {
        const Receiver r(run, log);
        ASSERT_TRUE(r.ok);
        EXPECT_EQ(cache.getOrbitsShared().get(), orbits.get());       // the run's tables stay in their place
        EXPECT_EQ(cache.getClocksShared().get(), clocks.get());
        EXPECT_EQ(cache.getAntennasShared().get(), antennas.get());
        EXPECT_GT(orbits.use_count(), orbit_owners);                  // and the receiver's models hold them
        EXPECT_GT(clocks.use_count(), clock_owners);
    }
    ProductParser disk(run, log);   // what a set-up read before: the parsed products on the disk
    disk.loadProducts();
    EXPECT_TRUE(gnss_test::sameRecordList(*orbits, disk.getOrbits()));
    EXPECT_TRUE(gnss_test::sameRecordList(*clocks, disk.getClocks()));
    EXPECT_TRUE(gnss_test::sameRecordList(*antennas, disk.getAntennas()));
}

TEST_F(ReceiverProductsInMemory, TheRunsTablesAreUnchangedByReceivers) {
    loadAsTheNetwork();
    const ProductCache& cache = ProductCache::getInstance();
    const std::vector<OrbitData> orbits = cache.getOrbits();
    const std::vector<ClockData> clocks = cache.getClocks();
    const std::vector<AntennaData> antennas = cache.getAntennas();
    std::vector<double> first;
    for (int i = 0; i < 3; ++i) {
        const Receiver r(run, log);   // ends at the end of each round
        ASSERT_TRUE(r.ok);
        const std::vector<double> now = readingsOf(r);
        if (i == 0) first = now;
        EXPECT_TRUE(sameReadings(now, first)) << "receiver " << i;
    }
    EXPECT_TRUE(cache.isLoaded());
    EXPECT_TRUE(gnss_test::sameRecordList(cache.getOrbits(), orbits));
    EXPECT_TRUE(gnss_test::sameRecordList(cache.getClocks(), clocks));
    EXPECT_TRUE(gnss_test::sameRecordList(cache.getAntennas(), antennas));
}

TEST_F(ReceiverProductsInMemory, ReceiversReadingAtOnceGetTheNumbersOfOneThread) {
    loadAsTheNetwork();
    const Receiver alone(run, log);
    ASSERT_TRUE(alone.ok);
    const std::vector<double> expected = readingsOf(alone);
    double largest = 0.0;
    for (const double v : expected) largest = std::max(largest, std::abs(v));
    ASSERT_GT(largest, 2.0e7);   // the orbits are evaluated, not refused

    constexpr std::size_t kThreads = 6;
    std::vector<std::unique_ptr<Receiver>> receivers;
    for (std::size_t i = 0; i < kThreads; ++i) {
        receivers.push_back(std::make_unique<Receiver>(run, log));
        ASSERT_TRUE(receivers.back()->ok);
    }
    std::vector<int> same(kThreads, 0);
    std::vector<std::thread> threads;
    for (std::size_t i = 0; i < kThreads; ++i)
        threads.emplace_back([&, i] {
            bool all = true;
            for (int round = 0; round < 5; ++round) all = sameReadings(readingsOf(*receivers[i]), expected) && all;
            same[i] = all ? 1 : 0;
        });
    for (std::thread& t : threads) t.join();
    for (std::size_t i = 0; i < kThreads; ++i) EXPECT_EQ(same[i], 1) << "thread " << i;
}

TEST_F(ReceiverProductsInMemory, ASetUpOpensNoProductFile) {
    loadAsTheNetwork();
    std::vector<double> expected;
    {
        fs::remove_all(disk_cache);   // a load would parse the files and write this folder again
        const Receiver r(run, log);
        ASSERT_TRUE(r.ok);
        EXPECT_FALSE(fs::exists(disk_cache)) << "the set-up read the product files";
        EXPECT_TRUE(holdsNoRecord(r));
        expected = readingsOf(r);
    }
    fs::remove_all(root / "2024-129" / "products");
    fs::remove_all(root / "static" / "atx");
    const Receiver r(run, log);
    ASSERT_TRUE(r.ok);
    EXPECT_TRUE(sameReadings(readingsOf(r), expected));
}

TEST_F(ReceiverProductsInMemory, ASetUpBesideANetworkOnBroadcastOrbitsOpensNoProductFile) {
    ProductCache& cache = ProductCache::getInstance();
    {
        ProductParser parser(run, log);
        parser.loadProducts(false, false);   // no precise orbits and no precise clocks
        ASSERT_TRUE(cache.loadProducts(parser, log));
    }
    ASSERT_TRUE(cache.isLoaded());
    ASSERT_EQ(cache.getOrbitCount(), 0u);
    ASSERT_EQ(cache.getClockCount(), 0u);
    fs::remove_all(disk_cache);
    const Receiver r(run, log);   // its own configuration would read orbits and clocks
    ASSERT_TRUE(r.ok);
    EXPECT_FALSE(fs::exists(disk_cache)) << "the set-up read the product files";
    EXPECT_TRUE(holdsNoRecord(r));
    EXPECT_EQ(cache.getOrbitCount(), 0u);
    EXPECT_EQ(cache.getClockCount(), 0u);
}

TEST_F(ReceiverProductsInMemory, WithAnEmptyCacheTheSetUpLoadsTheFiles) {
    ASSERT_FALSE(ProductCache::getInstance().isLoaded());
    const Receiver r(run, log);
    ASSERT_TRUE(r.ok);
    EXPECT_TRUE(ProductCache::getInstance().isLoaded());
    EXPECT_EQ(ProductCache::getInstance().getOrbitCount(), 2u * kOrbitEpochs);
    EXPECT_TRUE(fs::exists(disk_cache));
}

}  // namespace GnssProcessor
