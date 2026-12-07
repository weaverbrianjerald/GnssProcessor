/**
 * @file test_otl_grid_translation.cpp
 * @brief The diurnal translation taken out of the height that the EOT20 grid gives a station
 *        without a registry record (`model_corrections.otl_grid_remove_diurnal_translation`),
 *        and the line that counts the sources of the ocean tide loading.
 *
 * Covered:
 *
 *   1. the loader: the key defaults off and loads when set;
 *   2. the removal in the height alone: at WARK00NZL and NYA200NOR, on 2026 days 145 and 153, the
 *      height with and without the translation agrees to the micrometre with an independent
 *      evaluation in numpy; the west and south rows and the other constituents keep their bits,
 *      and the up rows are those of the removal in all three components;
 *   3. the source chain (Model::Geometry on a synthetic grid): with the key off a station on the
 *      grid gets exactly the grid's loading, with it on the same less the translation's height,
 *      and east and north stay zero; a station with a registry record is the same with the key
 *      on and off; a station without a source, and a run without the loading, are recorded;
 *   4. the line: its counts, its names, and the level it is printed at.
 *
 * Suite: OtlGridTranslationTest (one suite per file, per the suite ownership rule).
 */

#include <gtest/gtest.h>

#include "common/StationInfo.hpp"
#include "config/GnssConfig.hpp"
#include "corrections/OceanTideModel.hpp"
#include "corrections/OceanTideSource.hpp"
#include "logging/LogManager.hpp"
#include "math/Coordinates.hpp"
#include "math/TimeUtils.hpp"
#include "model/ModelGeometry.hpp"
#include "products/ProductCache.hpp"
#include "products/ProductParser.hpp"
#include "rinex/RinexParser.hpp"
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

#include <netcdf.h>
#include <nlohmann/json.hpp>
#include <spdlog/sinks/ostream_sink.h>

#include <Eigen/Dense>

#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace GnssProcessor {
namespace {

namespace fs = std::filesystem;
using nlohmann::json;

constexpr double kPi  = 3.14159265358979323846;
constexpr double kD2R = kPi / 180.0;

/// The station of the source chain (Onsala), ECEF [m], and its marker.
const Eigen::Vector3d kSite(3370658.5, 711877.0, 5349786.9);
constexpr const char* kMarker = "SYNT00XXX";

/// 2026 day 145 at 06:00 and day 153 at 03:00, GPS time.
const GnssTime kDay145{ 2420, 1 * 86400.0 + 6 * 3600.0 };
const GnssTime kDay153{ 2421, 2 * 86400.0 + 3 * 3600.0 };

// ---------------------------------------------------------------------------
// Coefficients
// ---------------------------------------------------------------------------

/// One station on the EOT20 grid: the up amplitude [m] and Greenwich phase lag [deg] of M2 S2 N2 K2 K1 O1 P1 Q1 Mf Mm
/// Ssa read from the grid, and the height [m] of an independent evaluation (numpy; nodal factors and the UTC Greenwich
/// argument on) at kDay145 and kDay153, as read and with the diurnal translation taken out.
struct GridStation {
    const char* name;
    Eigen::Vector3d ecef;
    std::array<std::array<double, 2>, 11> up;
    std::array<double, 2> height_as_read;
    std::array<double, 2> height_without;
};

const std::array<GridStation, 2> kGridStations = {{
    { "WARK00NZL", Eigen::Vector3d(-5115333.5915, 477886.8682, -3767146.9767),
      {{ {{ 0.0284681, 53.6320 }},   {{ 0.0063308, 112.4837 }}, {{ 0.0052016, 27.2044 }},   {{ 0.0018280, 109.3146 }},
         {{ 0.0029766, -119.5633 }}, {{ 0.0014758, -49.3987 }}, {{ 0.0007573, -113.6673 }}, {{ 0.0003884, -15.9454 }},
         {{ 0.0007018, -8.7462 }},   {{ 0.0003822, -12.2884 }}, {{ 0.0001193, -26.5651 }} }},
      { 0.0024591, 0.0286729 }, { 0.0018466, 0.0293927 } },
    { "NYA200NOR", Eigen::Vector3d(1202379.2205, 252474.7118, 6237786.638),
      {{ {{ 0.0097109, -172.3183 }}, {{ 0.0031682, -136.7452 }}, {{ 0.0021119, 167.3199 }}, {{ 0.0010281, -130.6689 }},
         {{ 0.0039965, 105.8385 }},  {{ 0.0023537, 134.6467 }},  {{ 0.0011840, 108.3876 }}, {{ 0.0007257, 143.9726 }},
         {{ 0.0014086, 37.3039 }},   {{ 0.0009318, 23.6294 }},   {{ 0.0009658, 3.1670 }} }},
      { -0.0068007, -0.0112455 }, { -0.0049394, -0.0084932 } },
}};

OtlStationCoefficients gridCoefficients(const GridStation& s) {
    OtlStationCoefficients c;
    c.station_name = s.name;
    c.valid = true;
    for (std::size_t k = 0; k < 11; ++k) {
        c.constituents[k].amp_up   = s.up[k][0];
        c.constituents[k].phase_up = s.up[k][1];
    }
    return c;
}

/// A coefficient set with a distinct value in every row and column.
OtlStationCoefficients busyCoefficients() {
    OtlStationCoefficients c;
    c.station_name = "BUSY";
    c.valid = true;
    for (std::size_t k = 0; k < 11; ++k) {
        OtlConstituentCoeffs& d = c.constituents[k];
        d.amp_up    = 0.0100 + 0.0010 * k;  d.phase_up    = -100.0 + 7.0 * k;
        d.amp_west  = 0.0020 + 0.0001 * k;  d.phase_west  =   30.0 + 11.0 * k;
        d.amp_south = 0.0030 + 0.0002 * k;  d.phase_south = -120.0 + 13.0 * k;
    }
    return c;
}

/// The displacement of @p coeffs at @p site, local east, north, up [m], nodal corrections on.
Eigen::Vector3d enuOf(const OtlStationCoefficients& coeffs, const Eigen::Vector3d& site, const GnssTime& t) {
    LogManager lm;
    OceanTideModel model(lm);
    model.setNodalCorrections(true);
    model.setStationCoefficients(coeffs);
    return Coordinates::ecefToEnu(model.computeDisplacement(site, t), Coordinates::ecefToLlh(site));
}

// ---------------------------------------------------------------------------
// The files of the source chain
// ---------------------------------------------------------------------------

std::string fwd(const fs::path& p) {
    std::string s = p.string();
    for (char& c : s) if (c == '\\') c = '/';
    return s;
}

/// A 17-constituent grid of two longitudes by two latitudes around kSite, every corner the same value per constituent.
bool writeGrid(const fs::path& path) {
    int ncid = -1;
    if (nc_create(path.string().c_str(), NC_CLOBBER, &ncid) != NC_NOERR) return false;
    int d_const = -1, d_lat = -1, d_lon = -1;
    int v_lon = -1, v_lat = -1, v_re = -1, v_im = -1;
    bool ok = nc_def_dim(ncid, "constituents", 17, &d_const) == NC_NOERR &&
              nc_def_dim(ncid, "lat", 2, &d_lat) == NC_NOERR &&
              nc_def_dim(ncid, "lon", 2, &d_lon) == NC_NOERR;
    const int dims3[3] = { d_const, d_lat, d_lon };
    ok = ok && nc_def_var(ncid, "lon", NC_DOUBLE, 1, &d_lon, &v_lon) == NC_NOERR &&
               nc_def_var(ncid, "lat", NC_DOUBLE, 1, &d_lat, &v_lat) == NC_NOERR &&
               nc_def_var(ncid, "hRe", NC_DOUBLE, 3, dims3, &v_re) == NC_NOERR &&
               nc_def_var(ncid, "hIm", NC_DOUBLE, 3, dims3, &v_im) == NC_NOERR &&
               nc_enddef(ncid) == NC_NOERR;
    const double lon[2] = { 11.0, 13.0 };
    const double lat[2] = { 58.0, 57.0 };   // descending, as in EOT20
    std::vector<double> re(17 * 4), im(17 * 4);
    for (int e = 0; e < 17; ++e)
        for (int c = 0; c < 4; ++c) {
            re[e * 4 + c] = 0.001 * (e + 1) * std::cos((-170.0 + 21.0 * e) * kD2R);
            im[e * 4 + c] = 0.001 * (e + 1) * std::sin((-170.0 + 21.0 * e) * kD2R);
        }
    ok = ok && nc_put_var_double(ncid, v_lon, lon) == NC_NOERR &&
               nc_put_var_double(ncid, v_lat, lat) == NC_NOERR &&
               nc_put_var_double(ncid, v_re, re.data()) == NC_NOERR &&
               nc_put_var_double(ncid, v_im, im.data()) == NC_NOERR;
    return nc_close(ncid) == NC_NOERR && ok;
}

/// A one-station registry file whose station is kMarker at kSite.
fs::path writeRegistry() {
    json st = { { "ID", kMarker }, { "DOMES", "00000M000" }, { "DESCRIPTION", "synthetic" },
                { "APPROXIMATE_COORDINATES", json::array({ kSite.x(), kSite.y(), kSite.z() }) },
                { "ANTENNA", json::array() }, { "RECEIVER", json::array() },
                { "OCCUPATION", json::array() }, { "NONLINEAR_TERMS", json::object() } };
    json otl = { { "COMMENT", json::array({ "synthetic" }) } };
    for (const char* n : SIF_OTL_CONSTITUENTS)
        otl[n] = { { "UP_AMPLITUDE", 0.01 }, { "EAST_AMPLITUDE", 0.002 }, { "NORTH_AMPLITUDE", 0.003 },
                   { "UP_PHASE", -90.0 }, { "EAST_PHASE", 120.0 }, { "NORTH_PHASE", 100.0 } };
    st["OCEAN_TIDE_LOADING"] = otl;
    const json doc = { { "METADATA", { { "REFERENCE_FRAME", "ITRF2020" }, { "REFERENCE_EPOCH", 2020.0 },
                                       { "COORDINATE_UNITS", "m" }, { "VELOCITY_UNITS", "mm/y" } } },
                       { "STATIONS", json::array({ st }) } };
    const fs::path p = gnss_test::tempPath("otl_grid_SIF.json");
    std::ofstream(p) << doc.dump(2);
    return p;
}

/// A RINEX 3 observation file of one epoch from kMarker at kSite.
fs::path writeObservations() {
    const fs::path p = gnss_test::tempPath("otl_grid_site.rnx");
    char pos[64];
    std::snprintf(pos, sizeof pos, "%14.4f%14.4f%14.4f", kSite.x(), kSite.y(), kSite.z());
    std::ofstream f(p);
    f << "     3.04           OBSERVATION DATA    M                   RINEX VERSION / TYPE\n"
         "SYNT00XXX                                                   MARKER NAME\n"
         "unit test           unit test                               OBSERVER / AGENCY\n"
         "00000               TESTRX              0.0                 REC # / TYPE / VERS\n"
         "00000               TESTANT     NONE                        ANT # / TYPE\n"
      << pos << "                  APPROX POSITION XYZ\n"
         "        0.0000        0.0000        0.0000                  ANTENNA: DELTA H/E/N\n"
         "G    2 C1C L1C                                              SYS / # / OBS TYPES\n"
         "    30.000                                                  INTERVAL\n"
         "  2026     5    25     6     0    0.0000000     GPS         TIME OF FIRST OBS\n"
         "                                                            END OF HEADER\n"
         "> 2026 05 25  6  0  0.0000000  0  1\n"
         "G05  20917532.875   109921234.567  \n";
    return p;
}

// ---------------------------------------------------------------------------
// The source chain
// ---------------------------------------------------------------------------

/// What Model::Geometry made of the station: the source and the displacement at kDay145, east, north, up [m].
struct Served {
    OceanTideSource source{ OceanTideSource::Off };
    Eigen::Vector3d enu{ Eigen::Vector3d::Zero() };
};

/// Loads the configuration @p extra through the loader, reads the observation file and builds the Geometry.
Served serve(const std::string& tag, const json& extra) {
    LogManager lm;
    GnssConfig cfg;
    json doc = { { "processing", { { "mode", "ppp" } } }, { "files", { { "observation_path", fwd(writeObservations()) } } } };
    doc.merge_patch(extra);
    const fs::path p = gnss_test::tempPath(tag + ".json");
    std::ofstream(p) << doc.dump(2);
    EXPECT_TRUE(cfg.loadFromJson(p, lm));
    ProductCache::getInstance().clearCache();
    ProductParser products(cfg, lm);
    RinexParser rinex(cfg, lm, products);
    EXPECT_TRUE(rinex.parse());
    const Model::Geometry geometry(cfg, ProductCache::getInstance(), rinex, lm);
    Served s;
    s.source = geometry.oceanTideSource();
    s.enu = Coordinates::ecefToEnu(geometry.getCorrections().computeOceanTideCorrection(kSite, kDay145),
                                   Coordinates::ecefToLlh(kSite));
    return s;
}

json grid(const fs::path& nc) { return { { "data_download", { { "nc_path", fwd(nc) } } } }; }

json with(json base, const json& model_corrections) {
    base["model_corrections"] = model_corrections;
    return base;
}

/// The loading the synthetic grid gives kSite, its translation removed or not, as the model evaluates it.
Eigen::Vector3d gridEnu(const fs::path& nc, bool remove) {
    LogManager lm;
    OceanTideModel model(lm);
    OtlStationCoefficients c;
    EXPECT_TRUE(model.parseEot20Load(nc.string(), kSite, c));
    if (remove) removeOtlDiurnalTranslation(c, kSite, OtlTranslationRows::UpOnly);
    model.setStationCoefficients(c);
    return Coordinates::ecefToEnu(model.computeDisplacement(kSite, kDay145), Coordinates::ecefToLlh(kSite));
}

} // namespace

// ---------------------------------------------------------------------------
// 1. The loader
// ---------------------------------------------------------------------------

TEST(OtlGridTranslationTest, KeyDefaultsOffAndLoadsWhenSet) {
    auto load = [](GnssConfig& cfg, const std::string& tag, const json& extra) {
        LogManager lm;
        json doc = { { "processing", { { "mode", "ppp" } } } };
        doc.merge_patch(extra);
        const fs::path p = gnss_test::tempPath(tag + ".json");
        std::ofstream(p) << doc.dump(2);
        return cfg.loadFromJson(p, lm);
    };
    GnssConfig off;
    ASSERT_TRUE(load(off, "otl_grid_key_off", json::object()));
    EXPECT_FALSE(off.getModelCorrections().otl_grid_remove_diurnal_translation);

    GnssConfig on;
    ASSERT_TRUE(load(on, "otl_grid_key_on", with(json::object(), { { "otl_grid_remove_diurnal_translation", true } })));
    EXPECT_TRUE(on.getModelCorrections().otl_grid_remove_diurnal_translation);
    EXPECT_FALSE(on.getModelCorrections().otl_remove_diurnal_translation);   // the registry's key is its own
}

// ---------------------------------------------------------------------------
// 2. The removal in the height alone
// ---------------------------------------------------------------------------

TEST(OtlGridTranslationTest, HeightAgreesWithTheIndependentEvaluationAtTwoStations) {
    for (const GridStation& s : kGridStations) {
        SCOPED_TRACE(s.name);
        const OtlStationCoefficients as_read = gridCoefficients(s);
        OtlStationCoefficients without = as_read;
        removeOtlDiurnalTranslation(without, s.ecef, OtlTranslationRows::UpOnly);
        const std::array<GnssTime, 2> epochs = { kDay145, kDay153 };
        for (std::size_t i = 0; i < epochs.size(); ++i) {
            SCOPED_TRACE(i == 0 ? "day 145" : "day 153");
            const Eigen::Vector3d a = enuOf(as_read, s.ecef, epochs[i]);
            const Eigen::Vector3d b = enuOf(without, s.ecef, epochs[i]);
            EXPECT_NEAR(a.z(), s.height_as_read[i], 1e-6);
            EXPECT_NEAR(b.z(), s.height_without[i], 1e-6);
            EXPECT_NEAR(b.x(), 0.0, 1e-12);
            EXPECT_NEAR(b.y(), 0.0, 1e-12);
        }
    }
}

TEST(OtlGridTranslationTest, UpOnlyChangesTheDiurnalHeightAlone) {
    const OtlStationCoefficients in = busyCoefficients();
    OtlStationCoefficients all = in, by_default = in, up = in;
    removeOtlDiurnalTranslation(all, kSite, OtlTranslationRows::All);
    removeOtlDiurnalTranslation(by_default, kSite);
    removeOtlDiurnalTranslation(up, kSite, OtlTranslationRows::UpOnly);
    for (std::size_t k = 0; k < 11; ++k) {
        SCOPED_TRACE("constituent " + std::to_string(k));
        const bool diurnal = k >= 4 && k <= 7;   // K1 O1 P1 Q1
        const OtlConstituentCoeffs &c0 = in.constituents[k], &ca = all.constituents[k],
                                   &cd = by_default.constituents[k], &cu = up.constituents[k];
        // The height: that of the removal in all three components, moved in the diurnal rows only.
        EXPECT_EQ(cu.amp_up, ca.amp_up);
        EXPECT_EQ(cu.phase_up, ca.phase_up);
        EXPECT_EQ(cu.amp_up != c0.amp_up, diurnal);
        // West and south: the input's bits.
        EXPECT_EQ(cu.amp_west, c0.amp_west);
        EXPECT_EQ(cu.phase_west, c0.phase_west);
        EXPECT_EQ(cu.amp_south, c0.amp_south);
        EXPECT_EQ(cu.phase_south, c0.phase_south);
        // The registry's call, without the argument, is the removal in all three.
        EXPECT_EQ(ca.amp_west != c0.amp_west, diurnal);
        EXPECT_EQ(cd.amp_up, ca.amp_up);
        EXPECT_EQ(cd.amp_west, ca.amp_west);
        EXPECT_EQ(cd.phase_west, ca.phase_west);
        EXPECT_EQ(cd.amp_south, ca.amp_south);
        EXPECT_EQ(cd.phase_south, ca.phase_south);
    }
}

// ---------------------------------------------------------------------------
// 3. The source chain
// ---------------------------------------------------------------------------

TEST(OtlGridTranslationTest, TheGridIsReadAsItIsWithTheKeyOffAndWithoutTheTranslationWithItOn) {
    const fs::path nc = gnss_test::tempPath("otl_grid.nc");
    ASSERT_TRUE(writeGrid(nc));

    const Served off = serve("otl_grid_off", grid(nc));
    EXPECT_EQ(off.source, OceanTideSource::Grid);
    const Served registry_key = serve("otl_grid_registry_key",
                                      with(grid(nc), { { "otl_remove_diurnal_translation", true } }));
    EXPECT_EQ(registry_key.source, OceanTideSource::Grid);   // the registry's key does not reach the grid
    const Served on = serve("otl_grid_on", with(grid(nc), { { "otl_grid_remove_diurnal_translation", true } }));
    EXPECT_EQ(on.source, OceanTideSource::GridWithoutTranslation);

    const Eigen::Vector3d as_read = gridEnu(nc, false), without = gridEnu(nc, true);
    for (int k = 0; k < 3; ++k) {
        EXPECT_EQ(off.enu[k], as_read[k]);            // today's value, bit for bit
        EXPECT_EQ(registry_key.enu[k], as_read[k]);
        EXPECT_EQ(on.enu[k], without[k]);
    }
    EXPECT_GT(std::abs(on.enu.z() - off.enu.z()), 1e-4);
    EXPECT_NEAR(on.enu.x(), 0.0, 1e-12);
    EXPECT_NEAR(on.enu.y(), 0.0, 1e-12);
}

TEST(OtlGridTranslationTest, AStationWithARegistryRecordDoesNotReadTheKey) {
    const fs::path nc = gnss_test::tempPath("otl_grid.nc");
    ASSERT_TRUE(writeGrid(nc));
    json base = grid(nc);
    base["files"] = { { "station_info_path", fwd(writeRegistry()) } };
    for (const bool removed : { false, true }) {
        SCOPED_TRACE(removed ? "registry translation removed" : "registry as it is");
        json mc = { { "otl_from_sif", true }, { "otl_remove_diurnal_translation", removed } };
        const Served off = serve("otl_registry_off", with(base, mc));
        mc["otl_grid_remove_diurnal_translation"] = true;
        const Served on = serve("otl_registry_on", with(base, mc));
        EXPECT_EQ(off.source, OceanTideSource::Registry);
        EXPECT_EQ(on.source, OceanTideSource::Registry);
        for (int k = 0; k < 3; ++k) EXPECT_EQ(on.enu[k], off.enu[k]);
        EXPECT_GT(off.enu.norm(), 1e-4);
    }
}

TEST(OtlGridTranslationTest, AStationWithoutASourceAndARunWithoutLoadingAreRecorded) {
    const fs::path nc = gnss_test::tempPath("otl_grid.nc");
    ASSERT_TRUE(writeGrid(nc));
    const json key = { { "otl_grid_remove_diurnal_translation", true } };

    const Served none = serve("otl_none", with(json::object(), key));
    EXPECT_EQ(none.source, OceanTideSource::None);
    EXPECT_EQ(none.enu.norm(), 0.0);

    const Served missing = serve("otl_missing_file", with(grid(gnss_test::tempPath("no_such_grid.nc")), key));
    EXPECT_EQ(missing.source, OceanTideSource::None);

    json off = key;
    off["enable_ocean_tide_loading"] = false;
    EXPECT_EQ(serve("otl_off", with(grid(nc), off)).source, OceanTideSource::Off);
}

// ---------------------------------------------------------------------------
// 4. The line
// ---------------------------------------------------------------------------

TEST(OtlGridTranslationTest, TheLineCountsTheSourcesAndNamesTheGridAndTheNone) {
    using S = OceanTideSource;
    EXPECT_EQ(oceanTideSourceLine({ { "A", S::Registry }, { "B", S::Registry }, { "C", S::BlqFile } }),
              "Ocean tide loading by source: registry 2, BLQ file 1, grid 0, none 0");
    EXPECT_EQ(oceanTideSourceLine({ { "A", S::Grid }, { "B", S::Registry }, { "C", S::None }, { "D", S::Grid }, { "E", S::None } }),
              "Ocean tide loading by source: registry 1, BLQ file 0, grid 2 (height only: A, D), none 2 (no displacement applied: C, E)");
    EXPECT_EQ(oceanTideSourceLine({ { "A", S::GridWithoutTranslation }, { "B", S::GridWithoutTranslation } }),
              "Ocean tide loading by source: registry 0, BLQ file 0, grid 2 (height only, diurnal translation removed at 2: A, B), none 0");
}

TEST(OtlGridTranslationTest, TheLineIsAWarningOnlyWhenAStationHasNoSource) {
    using S = OceanTideSource;
    std::ostringstream out;
    auto log = std::make_shared<spdlog::logger>("otl_grid_line", std::make_shared<spdlog::sinks::ostream_sink_mt>(out));
    log->set_pattern("%l|%v");
    auto printed = [&](const std::vector<OceanTideStation>& stations) {
        out.str("");
        logOceanTideSources(log, "Network: ", stations);
        return out.str();
    };
    EXPECT_EQ(printed({ { "A", S::Registry }, { "B", S::Grid } }).rfind("info|Network: Ocean tide loading by source: registry 1, ", 0), 0u);
    EXPECT_EQ(printed({ { "A", S::Registry }, { "B", S::None } }).rfind("warning|Network: Ocean tide loading by source: registry 1, ", 0), 0u);
    EXPECT_EQ(printed({ { "A", S::Off }, { "B", S::Off } }), "");
    EXPECT_EQ(printed({}), "");

    out.str("");
    logOceanTideSource(log, "[end of replay] ", S::None);
    EXPECT_EQ(out.str().rfind("warning|[end of replay] Ocean tide loading by source: registry 0, BLQ file 0, grid 0, none 1 (no displacement applied: this receiver)", 0), 0u);
    logOceanTideSources(nullptr, "", { { "A", S::None } });   // a null logger prints nothing
}

} // namespace GnssProcessor
