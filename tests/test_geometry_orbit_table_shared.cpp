/**
 * @file test_geometry_orbit_table_shared.cpp
 * @brief Geometry's orbit table (the orbit index and the per-satellite node tables) is one object per orbit
 *        record vector, shared by every Geometry on those records.
 *
 * The table depends on the orbit records alone.  A network run builds one Geometry per station model, all on the
 * product cache's single record vector; each used to build its own index and node tables (24 bytes per record
 * per station).  Geometry::sharedOrbitTable() hands every Geometry on the same vector the same table and builds
 * one only for records no living Geometry holds.  The case checks:
 *
 *  - two Geometry objects constructed on one product cache hold the same table (one address), built from the
 *    cache's record vector;
 *  - a Geometry pointed at synthetic records builds its own table (another address, holding those records), and
 *    a second Geometry on the same synthetic records shares it;
 *  - the shared table equals a direct per-object build of the same records (Geometry::buildOrbitTable()) field by
 *    field: the records handle, the index (the same record pointers in the same order) and every satellite's node
 *    table (valid nodes with their epochs, the interval, the gap bound, the unknown-IODE flag);
 *  - the build itself against the test's own records: the satellites indexed (a record without a satellite id is
 *    skipped), each satellite's records sorted by epoch, and the records the node filter drops.
 *
 * The product cache is cleared and has no product files in the unit suite, so its record vector is empty; the
 * address claim does not depend on the records' content, and the content claims are made on synthetic records.
 * GeometryOrbitTableTestAccess (befriended in ModelGeometry.hpp) reads the table and calls the build.
 */

#include <gtest/gtest.h>

#include "model/ModelGeometry.hpp"
#include "common/Constants.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "products/LiveEphemerisStore.hpp"
#include "products/ProductCache.hpp"
#include "products/ProductParser.hpp"
#include "products/ProductTypes.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "rinex/RinexParser.hpp"

#include <spdlog/spdlog.h>

#include <Eigen/Dense>

#include <cmath>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace GnssProcessor {
namespace Model {

/// Befriended in ModelGeometry.hpp: points a Geometry at other records, reads its orbit table and builds a table
/// directly, and compares two tables field by field.
struct GeometryOrbitTableTestAccess {
    using Table = Geometry::SatOrbitTable;

    static void setOrbits(Geometry& g, std::shared_ptr<const std::vector<OrbitData>> records) {
        g.orbits_ = std::move(records);
        g.loadData();
    }
    static const Table* table(const Geometry& g) { return g.orbit_table_.get(); }
    static std::shared_ptr<const Table> build(std::shared_ptr<const std::vector<OrbitData>> records) {
        return Geometry::buildOrbitTable(std::move(records));
    }
    static size_t validCount(const Table& t, const std::string& sat) { return t.nodes.at(sat).valid.size(); }

    /// Every field of @p a against @p b; doubles compared bit for bit.
    static void expectEqual(const Table& a, const Table& b) {
        EXPECT_EQ(a.records.get(), b.records.get());

        ASSERT_EQ(a.index.size(), b.index.size());
        for (const auto& kv : a.index) {
            const auto it = b.index.find(kv.first);
            ASSERT_NE(it, b.index.end()) << kv.first;
            EXPECT_EQ(kv.second, it->second) << kv.first;   // the same record pointers, in the same order
        }

        ASSERT_EQ(a.nodes.size(), b.nodes.size());
        for (const auto& kv : a.nodes) {
            const auto it = b.nodes.find(kv.first);
            ASSERT_NE(it, b.nodes.end()) << kv.first;
            const auto& x = kv.second;
            const auto& y = it->second;
            ASSERT_EQ(x.valid.size(), y.valid.size()) << kv.first;
            for (size_t i = 0; i < x.valid.size(); ++i) {
                EXPECT_EQ(x.valid[i].ptr, y.valid[i].ptr) << kv.first << " node " << i;
                EXPECT_EQ(0, std::memcmp(&x.valid[i].t, &y.valid[i].t, sizeof(double))) << kv.first << " node " << i;
            }
            EXPECT_EQ(0, std::memcmp(&x.sp3_interval, &y.sp3_interval, sizeof(double))) << kv.first;
            EXPECT_EQ(0, std::memcmp(&x.max_span, &y.max_span, sizeof(double))) << kv.first;
            EXPECT_EQ(x.iode_all_unknown, y.iode_all_unknown) << kv.first;
        }
    }
};

namespace {

constexpr int    kWeek   = 2400;
constexpr double kTow0   = 172800.0;      // Tuesday 00:00
constexpr double kRadius = 26.56e6;       // a GPS orbit radius (m), inside the node filter's shell

/// One record of a circular orbit at @p t_rel seconds after kTow0.
OrbitData record(const std::string& sat, double t_rel, double phase0, int iode = -1) {
    OrbitData o;
    o.satellite = sat;
    o.time = GnssTime{ kWeek, kTow0 + t_rel };
    const double w = 2.0 * Constants::PI / 43082.0;   // half a sidereal day
    const double a = phase0 + w * t_rel;
    o.position = Eigen::Vector3d(kRadius * std::cos(a), kRadius * std::sin(a), 0.1 * kRadius);
    o.velocity = Eigen::Vector3d(-kRadius * w * std::sin(a), kRadius * w * std::cos(a), 0.0);
    o.position_valid = true;
    o.velocity_valid = true;
    o.iode = iode;
    return o;
}

/// The synthetic records of the case: three satellites (one pushed in reverse epoch order, one with records the
/// node filter drops, one with broadcast IODEs) and one record without a satellite id.
std::vector<OrbitData> syntheticRecords() {
    std::vector<OrbitData> recs;
    for (int i = 24; i >= 0; --i) recs.push_back(record("G81", 300.0 * i, 0.2));       // reverse order
    for (int i = 0; i < 25; ++i) recs.push_back(record("G82", 300.0 * i, 1.4));
    recs[25 + 3].position_valid = false;                                                // dropped: invalid
    recs[25 + 7].position *= 0.5;                                                       // dropped: below the shell
    recs[25 + 9].position.x() = std::nan("");                                           // dropped: not finite
    for (int i = 0; i < 13; ++i) recs.push_back(record("E83", 600.0 * i, 2.9, 100 + i / 4));
    recs.push_back(record("", 0.0, 0.0));                                               // skipped: no satellite
    return recs;
}

}  // namespace

// ---------------------------------------------------------------------------------------------
// Fixture: an empty product cache and the parsers a Geometry is constructed with.
// ---------------------------------------------------------------------------------------------

class GeometryOrbitTableShared : public ::testing::Test {
protected:
    void SetUp() override {
        namespace fs = std::filesystem;
        const fs::path dir = fs::temp_directory_path() / "geometry_orbit_table_shared";
        std::error_code ec;
        fs::create_directories(dir, ec);
        // Another test may have registered these names; initialize() throws on a duplicate of
        // the default logger.  Only the names this fixture creates are dropped.
        spdlog::drop("gnss_processor");
        spdlog::drop("geometry");
        log_.initialize(dir, LogLevel::Off);

        config_.getModelCorrections().enable_ocean_tide_loading = false;   // no grid load in loadData()
        LiveEphemerisStore::getInstance().clear();
        ProductCache::getInstance().clearCache();

        parser_ = std::make_unique<ProductParser>(config_, log_);
        rinex_ = std::make_unique<RinexParser>(config_, log_, *parser_);
    }

    void TearDown() override {
        rinex_.reset();
        parser_.reset();
        LiveEphemerisStore::getInstance().clear();
        spdlog::drop("gnss_processor");
        spdlog::drop("geometry");
    }

    std::unique_ptr<Geometry> makeGeometry() {
        return std::make_unique<Geometry>(config_, ProductCache::getInstance(), *rinex_, log_);
    }

    LogManager log_;
    GnssConfig config_;
    std::unique_ptr<ProductParser> parser_;
    std::unique_ptr<RinexParser> rinex_;
};

using Access = GeometryOrbitTableTestAccess;

TEST_F(GeometryOrbitTableShared, OneTablePerRecordVectorEqualToAPerObjectBuild) {
    // Two Geometry objects on one product cache: one table, built from the cache's records.
    auto on_cache_a = makeGeometry();
    auto on_cache_b = makeGeometry();
    const auto* cache_table = Access::table(*on_cache_a);
    ASSERT_NE(cache_table, nullptr);
    EXPECT_EQ(cache_table, Access::table(*on_cache_b));
    EXPECT_EQ(cache_table->records.get(), ProductCache::getInstance().getOrbitsShared().get());

    // A Geometry on synthetic records builds its own table; a second one on the same records shares it.
    const auto records = std::make_shared<const std::vector<OrbitData>>(syntheticRecords());
    auto synth_a = makeGeometry();
    auto synth_b = makeGeometry();
    Access::setOrbits(*synth_a, records);
    const auto* synth_table = Access::table(*synth_a);
    ASSERT_NE(synth_table, nullptr);
    EXPECT_NE(synth_table, cache_table);
    EXPECT_EQ(synth_table->records.get(), records.get());
    Access::setOrbits(*synth_b, records);
    EXPECT_EQ(Access::table(*synth_b), synth_table);
    EXPECT_EQ(Access::table(*on_cache_a), cache_table);   // the cache's Geometry objects keep theirs

    // The shared table against a per-object build of the same records: a separate object, equal field by field.
    const auto own = Access::build(records);
    ASSERT_NE(own.get(), synth_table);
    Access::expectEqual(*synth_table, *own);
    Access::expectEqual(*cache_table, *Access::build(ProductCache::getInstance().getOrbitsShared()));

    // The build against the test's own records.
    ASSERT_EQ(own->index.size(), 3u);                     // G81, G82, E83; the record without an id is skipped
    EXPECT_EQ(own->index.count(""), 0u);
    for (const auto& kv : own->index) {
        for (size_t i = 0; i + 1 < kv.second.size(); ++i) {
            EXPECT_LT(TimeUtils::continuousGpsSeconds(kv.second[i]->time),
                      TimeUtils::continuousGpsSeconds(kv.second[i + 1]->time)) << kv.first << " record " << i;
        }
        for (const OrbitData* p : kv.second) {            // every pointer points into the records
            EXPECT_GE(p, records->data());
            EXPECT_LT(p, records->data() + records->size());
        }
    }
    EXPECT_EQ(own->index.at("G81").size(), 25u);
    EXPECT_EQ(Access::validCount(*own, "G81"), 25u);
    EXPECT_EQ(Access::validCount(*own, "G82"), 22u);      // 25 records, 3 dropped by the node filter
    EXPECT_EQ(Access::validCount(*own, "E83"), 13u);
}

}  // namespace Model
}  // namespace GnssProcessor
