#pragma once
/**
 * @file OtlGridBed.hpp
 * @brief The ocean tide loading of one station as Model::Geometry takes it, for the tests of its
 *        source chain (registry, EOT20 grid, nothing): a synthetic grid, a one-station registry and
 *        a one-epoch observation file, all in the test's own directory.
 *
 * serve() loads a configuration through the loader, builds the Geometry and returns the source it
 * recorded and the displacement it gives.
 */

#include "common/StationInfo.hpp"
#include "config/GnssConfig.hpp"
#include "corrections/OceanTideSource.hpp"
#include "logging/LogManager.hpp"
#include "math/Coordinates.hpp"
#include "math/TimeUtils.hpp"
#include "model/ModelGeometry.hpp"
#include "products/ProductCache.hpp"
#include "products/ProductParser.hpp"
#include "rinex/RinexParser.hpp"
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

#include <gtest/gtest.h>
#include <netcdf.h>
#include <nlohmann/json.hpp>

#include <Eigen/Dense>

#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace GnssProcessor {
namespace OtlGridBed {

namespace fs = std::filesystem;
using nlohmann::json;

inline constexpr double kPi  = 3.14159265358979323846;
inline constexpr double kD2R = kPi / 180.0;

/// The station of the source chain (Onsala), ECEF [m], and its marker.
inline const Eigen::Vector3d kSite(3370658.5, 711877.0, 5349786.9);
inline constexpr const char* kMarker = "SYNT00XXX";

/// 2026 day 145 at 06:00, GPS time.
inline const GnssTime kDay145{ 2420, 1 * 86400.0 + 6 * 3600.0 };

// ---------------------------------------------------------------------------
// The files of the source chain
// ---------------------------------------------------------------------------

inline std::string fwd(const fs::path& p) {
    std::string s = p.string();
    for (char& c : s) if (c == '\\') c = '/';
    return s;
}

/// hRe + i hIm of the 17 constituents of a synthetic grid [m], in the order of the EOT20 file (2n2 j1 k1 k2 m2 m4 mf mm
/// n2 o1 p1 q1 s1 s2 sa ssa t2).
using GridValues = std::array<std::complex<double>, 17>;

/// A distinct value in every constituent; not a tide.
inline GridValues busyGrid() {
    GridValues v;
    for (int e = 0; e < 17; ++e)
        v[e] = { 0.001 * (e + 1) * std::cos((-170.0 + 21.0 * e) * kD2R), 0.001 * (e + 1) * std::sin((-170.0 + 21.0 * e) * kD2R) };
    return v;
}

/// A grid of two longitudes by two latitudes around kSite, every corner the same @p values.
inline bool writeGrid(const fs::path& path, const GridValues& values = busyGrid()) {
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
            re[e * 4 + c] = values[e].real();
            im[e * 4 + c] = values[e].imag();
        }
    ok = ok && nc_put_var_double(ncid, v_lon, lon) == NC_NOERR &&
               nc_put_var_double(ncid, v_lat, lat) == NC_NOERR &&
               nc_put_var_double(ncid, v_re, re.data()) == NC_NOERR &&
               nc_put_var_double(ncid, v_im, im.data()) == NC_NOERR;
    return nc_close(ncid) == NC_NOERR && ok;
}

/// A one-station registry file whose station is kMarker at kSite.
inline fs::path writeRegistry() {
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
inline fs::path writeObservations() {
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
inline Served serve(const std::string& tag, const json& extra) {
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

inline json gridConfig(const fs::path& nc) { return { { "data_download", { { "nc_path", fwd(nc) } } } }; }

inline json with(json base, const json& model_corrections) {
    base["model_corrections"] = model_corrections;
    return base;
}

} // namespace OtlGridBed
} // namespace GnssProcessor
