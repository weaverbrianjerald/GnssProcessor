/**
 * @file test_otl_grid_check.cpp
 * @brief The check that refuses the EOT20 grid for a station where it does not hold a tide
 *        (`model_corrections.otl_grid_max_departure_mm`).
 *
 * Covered:
 *
 *   1. the loader: the bound defaults to 0, loads when set, and is refused outside its range;
 *   2. the two departures (otlGridDeparture): K2 from 0.272 of S2 and P1 from 0.331 of K1, as
 *      phasors of the height, blind to every other value;
 *   3. the refusal at the grid's own values: two reference stations are taken, a station in the
 *      part of North America where the grid is false is refused, and a bound of 0 refuses nothing;
 *   4. the source chain (Model::Geometry on a synthetic grid): a sound point keeps its loading bit
 *      for bit, with the translation's key as well; one with S2 or P1 off gets none; with the bound
 *      at 0 the same point keeps the loading it has today; a registry station does not read the key;
 *   5. the count of the sources: registry, grid, refused, none.
 *
 * Suite: OtlGridCheckTest (one suite per file, per the suite ownership rule).
 */

#include <gtest/gtest.h>

#include "support/OtlGridBed.hpp"   // the source chain on synthetic files

#include "corrections/OceanTideModel.hpp"
#include "corrections/OceanTideSource.hpp"

#include <spdlog/sinks/ostream_sink.h>

#include <cmath>
#include <complex>
#include <fstream>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace GnssProcessor {
namespace {

using namespace OtlGridBed;

/// Indices of the four constituents of the check in the BLQ order, and in the EOT20 file.
enum Blq { S2 = 1, K2 = 3, K1 = 4, P1 = 6 };
enum Eot { kEotK1 = 2, kEotK2 = 3, kEotM2 = 4, kEotO1 = 9, kEotP1 = 10, kEotS2 = 13 };

/// Up amplitude [mm] and Greenwich phase lag [deg] of one constituent.
struct Up { double mm, deg; };

OtlStationCoefficients coefficients(Up s2, Up k2, Up k1, Up p1) {
    OtlStationCoefficients c;
    c.valid = true;
    auto set = [&c](Blq k, Up u) {
        c.constituents[k].amp_up   = 1e-3 * u.mm;
        c.constituents[k].phase_up = u.deg;
    };
    set(S2, s2);
    set(K2, k2);
    set(K1, k1);
    set(P1, p1);
    return c;
}

/// What the EOT20 grid holds at two stations of the reference network and at one in Vermont.
const OtlStationCoefficients kWark = coefficients({ 6.3308, 112.4837 }, { 1.8280, 109.3146 }, { 2.9766, -119.5633 }, { 0.7573, -113.6673 });
const OtlStationCoefficients kNya2 = coefficients({ 3.1682, -136.7452 }, { 1.0281, -130.6689 }, { 3.9965, 105.8385 }, { 1.1840, 108.3876 });
const OtlStationCoefficients kVtd9 = coefficients({ 256.1730, 158.5195 }, { 10.9692, 112.0410 }, { 8.7960, -170.2909 }, { 88.3420, 105.5444 });

/// A synthetic grid that holds a tide: K2 and P1 are 0.272 of S2 and 0.331 of K1.
GridValues soundGrid() {
    GridValues v{};
    v[kEotM2] = std::polar(0.020, 40.0 * kD2R);
    v[kEotS2] = std::polar(0.008, 75.0 * kD2R);
    v[kEotK2] = 0.272 * v[kEotS2];
    v[kEotK1] = std::polar(0.006, -110.0 * kD2R);
    v[kEotP1] = 0.331 * v[kEotK1];
    v[kEotO1] = std::polar(0.004, -130.0 * kD2R);
    return v;
}

const json kBound = { { "otl_grid_max_departure_mm", 2.0 } };

void expectSameBits(const Eigen::Vector3d& a, const Eigen::Vector3d& b) {
    for (int k = 0; k < 3; ++k) EXPECT_EQ(a[k], b[k]);
}

} // namespace

// ---------------------------------------------------------------------------
// 1. The loader
// ---------------------------------------------------------------------------

TEST(OtlGridCheckTest, TheBoundDefaultsToZeroAndLoadsInItsRange) {
    auto load = [](GnssConfig& cfg, const std::string& tag, const json& extra) {
        LogManager lm;
        json doc = { { "processing", { { "mode", "ppp" } } } };
        doc.merge_patch(extra);
        const fs::path p = gnss_test::tempPath(tag + ".json");
        std::ofstream(p) << doc.dump(2);
        return cfg.loadFromJson(p, lm);
    };
    GnssConfig off, on, negative;
    ASSERT_TRUE(load(off, "otl_check_off", json::object()));
    EXPECT_EQ(off.getModelCorrections().otl_grid_max_departure_mm, 0.0);
    ASSERT_TRUE(load(on, "otl_check_on", with(json::object(), kBound)));
    EXPECT_EQ(on.getModelCorrections().otl_grid_max_departure_mm, 2.0);
    EXPECT_FALSE(load(negative, "otl_check_negative", with(json::object(), { { "otl_grid_max_departure_mm", -1.0 } })));
}

// ---------------------------------------------------------------------------
// 2. The departures
// ---------------------------------------------------------------------------

TEST(OtlGridCheckTest, TheDeparturesAreTheLengthsOfThePhasorDifferences) {
    // In the ratio and with the same lag, also across 180 degrees: nothing.
    const OtlGridDeparture none = otlGridDeparture(coefficients({ 10.0, 179.0 }, { 2.72, -181.0 }, { 10.0, -60.0 }, { 3.31, 300.0 }));
    EXPECT_NEAR(none.k2_mm, 0.0, 1e-9);
    EXPECT_NEAR(none.p1_mm, 0.0, 1e-9);

    // An amplitude off by 3 mm, and a lag off by 90 degrees; each is seen by its own pair.
    const OtlGridDeparture k2 = otlGridDeparture(coefficients({ 10.0, 30.0 }, { 5.72, 30.0 }, { 10.0, -60.0 }, { 3.31, -60.0 }));
    EXPECT_NEAR(k2.k2_mm, 3.0, 1e-9);
    EXPECT_NEAR(k2.p1_mm, 0.0, 1e-9);
    const OtlGridDeparture p1 = otlGridDeparture(coefficients({ 10.0, 30.0 }, { 2.72, 30.0 }, { 10.0, -60.0 }, { 3.31, 30.0 }));
    EXPECT_NEAR(p1.k2_mm, 0.0, 1e-9);
    EXPECT_NEAR(p1.p1_mm, 3.31 * std::sqrt(2.0), 1e-9);

    // The bound is the larger of the two, met at the bound and not above it.
    EXPECT_TRUE((OtlGridDeparture{ 1.0, 2.0 }.within(2.0)));
    EXPECT_FALSE((OtlGridDeparture{ 1.0, 2.1 }.within(2.0)));
    EXPECT_FALSE((OtlGridDeparture{ 2.1, 1.0 }.within(2.0)));
    EXPECT_FALSE((OtlGridDeparture{ std::numeric_limits<double>::quiet_NaN(), 0.0 }.within(2.0)));
}

TEST(OtlGridCheckTest, TheOtherConstituentsAndTheHorizontalsAreNotRead) {
    const OtlGridDeparture before = otlGridDeparture(kWark);
    OtlStationCoefficients c = kWark;
    for (std::size_t k = 0; k < 11; ++k) {
        OtlConstituentCoeffs& d = c.constituents[k];
        d.amp_west = d.amp_south = 0.5;
        if (k != S2 && k != K2 && k != K1 && k != P1) d.amp_up = 0.5;
    }
    const OtlGridDeparture after = otlGridDeparture(c);
    EXPECT_EQ(after.k2_mm, before.k2_mm);
    EXPECT_EQ(after.p1_mm, before.p1_mm);
}

// ---------------------------------------------------------------------------
// 3. The refusal at the grid's own values
// ---------------------------------------------------------------------------

TEST(OtlGridCheckTest, TwoReferenceStationsAreTakenAndOneInVermontIsRefused) {
    EXPECT_EQ(oceanTideGridRefusal(kWark, 2.0, "WARK"), "");
    EXPECT_EQ(oceanTideGridRefusal(kNya2, 2.0, "NYA2"), "");
    // The station, the two departures and the bound.
    EXPECT_EQ(oceanTideGridRefusal(kVtd9, 2.0, "VTD9"),
              "Ocean tide loading: the EOT20 grid is refused for marker 'VTD9': its K2 is 62.6 mm from 0.272 of S2, its P1 "
              "88.1 mm from 0.331 of K1, the bound is 2 mm (model_corrections.otl_grid_max_departure_mm); no displacement "
              "is applied");
    EXPECT_EQ(oceanTideGridRefusal(kVtd9, 89.0, "VTD9"), "");
    EXPECT_EQ(oceanTideGridRefusal(kVtd9, 0.0, "VTD9"), "");   // off
}

// ---------------------------------------------------------------------------
// 4. The source chain
// ---------------------------------------------------------------------------

TEST(OtlGridCheckTest, ASoundPointKeepsItsLoadingBitForBit) {
    const fs::path nc = gnss_test::tempPath("otl_sound.nc");
    ASSERT_TRUE(writeGrid(nc, soundGrid()));
    const Served off = serve("otl_sound_off", gridConfig(nc));
    const Served on  = serve("otl_sound_on", with(gridConfig(nc), kBound));
    EXPECT_EQ(off.source, OceanTideSource::Grid);
    EXPECT_EQ(on.source, OceanTideSource::Grid);
    EXPECT_GT(off.enu.norm(), 1e-4);
    expectSameBits(on.enu, off.enu);

    // With the translation's key: the check reads the grid before the translation is taken out.
    json shift = { { "otl_grid_remove_diurnal_translation", true } };
    const Served shift_off = serve("otl_sound_shift_off", with(gridConfig(nc), shift));
    shift.update(kBound);
    const Served shift_on = serve("otl_sound_shift_on", with(gridConfig(nc), shift));
    EXPECT_EQ(shift_on.source, OceanTideSource::GridWithoutTranslation);
    expectSameBits(shift_on.enu, shift_off.enu);
}

TEST(OtlGridCheckTest, APointWithS2OrP1OffIsRefusedAndGetsNoLoading) {
    for (const Eot bad : { kEotS2, kEotP1 }) {
        SCOPED_TRACE(bad == kEotS2 ? "S2" : "P1");
        GridValues values = soundGrid();
        values[bad] += std::polar(0.030, 200.0 * kD2R);
        const fs::path nc = gnss_test::tempPath(bad == kEotS2 ? "otl_bad_s2.nc" : "otl_bad_p1.nc");
        ASSERT_TRUE(writeGrid(nc, values));

        const Served refused = serve("otl_bad_on", with(gridConfig(nc), kBound));
        EXPECT_EQ(refused.source, OceanTideSource::GridRefused);
        EXPECT_EQ(refused.enu.norm(), 0.0);

        // At 0 the point is served as it is today: what the key absent gives, which is not zero.
        const Served absent = serve("otl_bad_absent", gridConfig(nc));
        const Served zero   = serve("otl_bad_zero", with(gridConfig(nc), { { "otl_grid_max_departure_mm", 0.0 } }));
        EXPECT_EQ(absent.source, OceanTideSource::Grid);
        EXPECT_EQ(zero.source, OceanTideSource::Grid);
        EXPECT_GT(absent.enu.norm(), 1e-4);
        expectSameBits(zero.enu, absent.enu);
        // And that is the grid's loading as the model evaluates it.
        LogManager lm;
        OceanTideModel model(lm);
        OtlStationCoefficients c;
        ASSERT_TRUE(model.parseEot20Load(nc.string(), kSite, c));
        model.setStationCoefficients(c);
        expectSameBits(absent.enu, Coordinates::ecefToEnu(model.computeDisplacement(kSite, kDay145), Coordinates::ecefToLlh(kSite)));
    }
}

TEST(OtlGridCheckTest, AStationWithARegistryRecordDoesNotReadTheKey) {
    const fs::path nc = gnss_test::tempPath("otl_busy.nc");
    ASSERT_TRUE(writeGrid(nc));   // not a tide: refused, were it read
    json base = gridConfig(nc);
    base["files"] = { { "station_info_path", fwd(writeRegistry()) } };
    json mc = { { "otl_from_sif", true } };
    const Served off = serve("otl_check_registry_off", with(base, mc));
    mc.update(kBound);
    const Served on = serve("otl_check_registry_on", with(base, mc));
    EXPECT_EQ(off.source, OceanTideSource::Registry);
    EXPECT_EQ(on.source, OceanTideSource::Registry);
    EXPECT_GT(off.enu.norm(), 1e-4);
    expectSameBits(on.enu, off.enu);
}

// ---------------------------------------------------------------------------
// 5. The count
// ---------------------------------------------------------------------------

TEST(OtlGridCheckTest, TheRefusedStationsAreCountedApartAndAreAWarning) {
    using S = OceanTideSource;
    const std::vector<OceanTideStation> stations = { { "A", S::Registry }, { "B", S::GridRefused }, { "C", S::Grid },
                                                     { "D", S::None }, { "E", S::GridRefused } };
    EXPECT_EQ(oceanTideSourceLine(stations),
              "Ocean tide loading by source: registry 1, BLQ file 0, grid 1 (height only: C), grid refused 2 (no displacement "
              "applied: B, E), none 1 (no displacement applied: D)");

    std::ostringstream out;
    auto log = std::make_shared<spdlog::logger>("otl_check_line", std::make_shared<spdlog::sinks::ostream_sink_mt>(out));
    log->set_pattern("%l|%v");
    logOceanTideSources(log, "", { { "A", S::Registry }, { "B", S::GridRefused } });
    EXPECT_EQ(out.str().rfind("warning|Ocean tide loading by source: registry 1, ", 0), 0u);
}

} // namespace GnssProcessor
