/**
 * @file test_network_iono_nearest.cpp
 * @brief Unit tests of the "nearest" combination of the user's file ionosphere (@c network.closed_loop.iono_file_combine
 *        "nearest" with @c iono_file_nearest_sites; realtime/NetworkIonoSameEpoch.hpp): the same-epoch plane over only
 *        the sites nearest the user.
 *
 * The cases:
 *   - ten sites, six near the user on a plane with noise and four far ones off it: the nearest form equals an
 *     independent least-squares plane through the six near sites (prediction, leverage, scale, nu = 3, the kept sites
 *     named, the mean network elevation over the kept sites only), and lies closer to the near plane's value than
 *     the plane over all ten;
 *   - the hull test reads the kept sites: six nearest all east of the user give OutsideHull where the plane over all
 *     sites (far ones west) is inside;
 *   - with no more sites than the count, the nearest form equals the plane form exactly;
 *   - the error state's residuals are the kept sites' (six per satellite);
 *   - the run-end line names the form and its count;
 *   - the loader: default 6, parsed, refused below 6, without the epoch form and with fewer stations than the count;
 *     the error state accepted with "nearest"; the count ignored by "plane".
 *
 * Suite name @c NetworkIonoNearest is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "realtime/NetworkIonoConstraint.hpp"
#include "realtime/NetworkIonoSameEpoch.hpp"
#include "support/TestTempDir.hpp"

#include <Eigen/Dense>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

const IonoFileCorrection& corrOf(const std::vector<IonoFileCorrection>& c, const std::string& sat) {
    for (const auto& x : c)
        if (x.sat == sat) return x;
    throw std::runtime_error("no correction for " + sat);
}

NetworkIonoLink link(double iono, double elevation = 45.0) {
    NetworkIonoLink l;
    l.iono_m = iono;
    l.elevation_deg = elevation;
    l.integer = true;
    return l;
}

/// Six sites near the user (N1 to N6, about it on every side) and four far ones (F1 to F4, 300 km out). G01 is the
/// plane reference (highest at the user, linear); G02 to G04 carry a curvature that is small at the near sites and
/// large at the far ones, plus a deterministic noise. The near sites see every satellite at 45 deg, the far ones at
/// 60 deg (the mean network elevation tells the kept sites from all).
struct Field {
    std::vector<std::string> rx = { "N1", "N2", "N3", "N4", "N5", "N6", "F1", "F2", "F3", "F4" };
    IonoFileOffsets off = { { "N1", { 30.0, 10.0 } },  { "N2", { -20.0, 25.0 } }, { "N3", { -35.0, -15.0 } },
                            { "N4", { 10.0, -40.0 } }, { "N5", { 45.0, -20.0 } }, { "N6", { -5.0, 50.0 } },
                            { "F1", { 300.0, 0.0 } },  { "F2", { 0.0, 300.0 } },  { "F3", { -300.0, 0.0 } },
                            { "F4", { 0.0, -300.0 } } };
    std::vector<IonoFileUserSat> sats = { { "G01", 75.0 }, { "G02", 55.0 }, { "G03", 45.0 }, { "G04", 38.0 } };
    NetworkIonoEpoch epoch;

    Field() { fill(); }

    /// The links of every listed receiver from the field below (call again after a change of the offsets).
    void fill() {
        epoch.clear();
        const std::map<std::string, std::array<double, 4>> f = {   // a, b, c (per km), curvature (per km^2)
            { "G01", { 3.0, 0.002, -0.001, 0.0 } },   { "G02", { 2.2, -0.003, 0.001, 1.0e-6 } },
            { "G03", { 4.1, 0.001, 0.003, -1.5e-6 } }, { "G04", { 5.0, 0.004, -0.002, 2.0e-6 } } };
        for (std::size_t k = 0; k < rx.size(); ++k) {
            const double e = off.at(rx[k])[0], n = off.at(rx[k])[1];
            for (const auto& [sat, c] : f) {
                const double noise = sat == "G01" ? 0.0 : 0.003 * std::sin(1.3 * static_cast<double>(k) + sat[2]);
                epoch[rx[k]][sat] = link(0.4 * static_cast<double>(k) + c[0] + c[1] * e + c[2] * n
                                             + c[3] * (e * e + n * n) + noise,
                                         rx[k][0] == 'N' ? 45.0 : 60.0);
            }
        }
    }

    IonoFileSettings settings(IonoFileCombine combine, std::size_t k = 6) const {
        IonoFileSettings s;
        s.combine = combine;
        s.sigma_form = IonoFileSigmaForm::Epoch;
        s.stations = rx;
        s.min_elev_deg = 30.0;
        s.nearest_sites = k;
        return s;
    }

    std::vector<IonoFileCorrection> corrections(IonoFileCombine combine, std::size_t k = 6,
                                                std::vector<IonoSiteResidual>* residuals = nullptr) const {
        IonoSameEpochPools pools;
        std::vector<IonoFileCorrection> out(sats.size());
        std::vector<std::size_t> idx;
        for (std::size_t i = 0; i < sats.size(); ++i) {
            out[i].sat = sats[i].sat;
            idx.push_back(i);
        }
        ionoSameEpochCorrections(settings(combine, k), epoch, idx, sats, off, 0.0, pools, out, residuals);
        return out;
    }
};

/// An independent least-squares plane through @p names for @p sat against G01: prediction at the user, leverage
/// (A^T A)^-1 [0, 0], residual standard deviation.
std::array<double, 3> planeThrough(const Field& f, const std::vector<std::string>& names, const std::string& sat) {
    Eigen::MatrixXd A(static_cast<Eigen::Index>(names.size()), 3);
    Eigen::VectorXd y(static_cast<Eigen::Index>(names.size()));
    for (std::size_t j = 0; j < names.size(); ++j) {
        const auto& en = f.off.at(names[j]);
        const auto J = static_cast<Eigen::Index>(j);
        A(J, 0) = 1.0;
        A(J, 1) = en[0];
        A(J, 2) = en[1];
        y(J) = f.epoch.at(names[j]).at(sat).iono_m - f.epoch.at(names[j]).at("G01").iono_m;
    }
    const Eigen::Matrix3d N_inv = (A.transpose() * A).inverse();
    const Eigen::Vector3d beta = N_inv * (A.transpose() * y);
    const double s = std::sqrt((y - A * beta).squaredNorm() / static_cast<double>(names.size() - 3));
    return { beta(0), N_inv(0, 0), s };
}

}  // namespace

TEST(NetworkIonoNearest, FitsOnlyTheNearestSites) {
    const Field f;
    const auto near = f.corrections(IonoFileCombine::Nearest);
    const auto all = f.corrections(IonoFileCombine::Plane);
    const std::vector<std::string> six = { "N1", "N2", "N3", "N4", "N5", "N6" };
    for (const char* sat : { "G02", "G03", "G04" }) {
        const IonoFileCorrection& c = corrOf(near, sat);
        ASSERT_TRUE(c.valid) << sat;
        const auto ex = planeThrough(f, six, sat);
        EXPECT_NEAR(c.value_m, ex[0], 1e-12) << sat;
        EXPECT_NEAR(c.leverage_u, ex[1], 1e-12) << sat;
        EXPECT_NEAR(c.scale_m, ex[2] * std::sqrt(1.0 + ex[1]), 1e-12) << sat;
        EXPECT_DOUBLE_EQ(c.nu, 3.0) << sat;
        EXPECT_EQ(c.n_sites, 6) << sat;
        EXPECT_EQ(c.sites, "N1,N2,N3,N4,N5,N6") << sat;
        EXPECT_TRUE(c.inside) << sat;
        EXPECT_DOUBLE_EQ(c.elevation_net_deg, 45.0) << sat;                 // the kept six only
        EXPECT_DOUBLE_EQ(corrOf(all, sat).elevation_net_deg, 51.0) << sat;  // (6 x 45 + 4 x 60) / 10
        // The far sites' curvature pulls the plane over all ten away from the near plane's value.
        EXPECT_EQ(corrOf(all, sat).n_sites, 10) << sat;
        EXPECT_GT(std::abs(corrOf(all, sat).value_m - ex[0]), 10.0 * std::abs(c.value_m - ex[0]) + 1e-3) << sat;
    }
    EXPECT_EQ(corrOf(near, "G01").reference, "G01");
    EXPECT_TRUE(corrOf(near, "G01").valid);
    EXPECT_DOUBLE_EQ(corrOf(near, "G01").value_m, 0.0);
}

TEST(NetworkIonoNearest, HullReadsTheKeptSites) {
    Field f;
    // The six nearest all east of the user; the far sites west of it still close the hull of all ten.
    f.off = { { "N1", { 20.0, 10.0 } },  { "N2", { 25.0, -15.0 } }, { "N3", { 35.0, 20.0 } },
              { "N4", { 40.0, -25.0 } }, { "N5", { 50.0, 5.0 } },   { "N6", { 30.0, 0.0 } },
              { "F1", { 300.0, 0.0 } },  { "F2", { -300.0, 200.0 } }, { "F3", { -300.0, -200.0 } },
              { "F4", { -250.0, 0.0 } } };
    f.fill();
    const auto near = f.corrections(IonoFileCombine::Nearest);
    const auto all = f.corrections(IonoFileCombine::Plane);
    for (const char* sat : { "G02", "G03", "G04" }) {
        EXPECT_EQ(corrOf(near, sat).cause, IonoFileCause::OutsideHull) << sat;
        EXPECT_FALSE(corrOf(near, sat).valid) << sat;
        EXPECT_GT(corrOf(near, sat).sigma_m, 0.0) << sat;   // the numbers stay in the trace
        EXPECT_TRUE(corrOf(all, sat).valid) << sat;
    }
}

TEST(NetworkIonoNearest, NoMoreSitesThanTheCountEqualsThePlane) {
    const Field f;
    const auto near = f.corrections(IonoFileCombine::Nearest, 10);
    const auto all = f.corrections(IonoFileCombine::Plane);
    for (const char* sat : { "G02", "G03", "G04" }) {
        EXPECT_EQ(corrOf(near, sat).value_m, corrOf(all, sat).value_m) << sat;
        EXPECT_EQ(corrOf(near, sat).sigma_m, corrOf(all, sat).sigma_m) << sat;
        EXPECT_EQ(corrOf(near, sat).sites, corrOf(all, sat).sites) << sat;
    }
}

TEST(NetworkIonoNearest, ErrorStateResidualsAreTheKeptSites) {
    const Field f;
    std::vector<IonoSiteResidual> res;
    f.corrections(IonoFileCombine::Nearest, 6, &res);
    ASSERT_EQ(res.size(), 18u);   // three satellites, six sites each
    for (const auto& r : res) EXPECT_EQ(r.site[0], 'N') << r.site;
}

TEST(NetworkIonoNearest, RunEndLineNamesTheForm) {
    const Field f;
    NetworkIonoConstraint owner;
    owner.setSettings(f.settings(IonoFileCombine::Nearest));
    owner.corrections(&f.epoch, f.sats, f.off, 0.0);
    EXPECT_NE(owner.runEndLine().find("Network iono file (nearest 6, same-epoch sigma"), std::string::npos);
    IonoFileCombine parsed = IonoFileCombine::Pair;
    EXPECT_TRUE(parseIonoFileCombine("nearest", parsed));
    EXPECT_EQ(parsed, IonoFileCombine::Nearest);
}

namespace {

/// Load a network configuration with a file ionosphere of @p n_stations receivers, @p combine and @p form, plus
/// @p extra closed-loop keys; false on a refusal (thrown or returned).
bool loadsNearest(const std::string& extra, ClosedLoopConfig& got, const std::string& combine = "nearest",
                  const std::string& form = "epoch", int n_stations = 6) {
    LogManager log;
    GnssConfig config;
    const fs::path p = gnss_test::tempDir() / "iono_nearest_loader.json";
    std::string stations;
    for (int k = 0; k < n_stations; ++k) stations += (k ? ", \"S" : "\"S") + std::to_string(k) + "\"";
    {
        std::ofstream f(p);
        f << R"({"processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS"],
                                 "signal_priorities": {"GPS": "WC"}},
                 "network": {"clock_datum_station": "AAAA",
                             "stations": [{"name": "AAAA", "position_ecef": [-2493304.99, -4655214.79, 3565497.67]},
                                          {"name": "BBBB", "position_ecef": [-2281621.75, -1453585.08, 5756964.89]}],
                             "closed_loop": {"iono_file": true, "iono_file_logs": "D:/some/logs",
                                             "iono_file_stations": [)"
          << stations << R"(], "iono_file_combine": ")" << combine << R"(", "iono_file_sigma_form": ")" << form
          << R"(", "iono_file_sigma_elev_deg": [15.0, 30.0], "iono_file_sigma_m": [0.01, 0.005])" << extra << "}}}";
    }
    bool ok = false;
    try {
        ok = config.loadFromJson(p, log);
    } catch (const std::exception&) {
        ok = false;
    }
    std::error_code ec;
    fs::remove(p, ec);
    if (ok) got = config.getNetworkConfig().closed_loop;
    return ok;
}

}  // namespace

TEST(NetworkIonoNearest, TheLoaderDefaultsParsesAndRefuses) {
    ClosedLoopConfig c;
    ASSERT_TRUE(loadsNearest("", c));
    EXPECT_EQ(c.iono_file_combine, "nearest");
    EXPECT_EQ(c.iono_file_nearest_sites, 6);
    ASSERT_TRUE(loadsNearest(R"(, "iono_file_nearest_sites": 8)", c, "nearest", "epoch", 10));
    EXPECT_EQ(c.iono_file_nearest_sites, 8);
    EXPECT_FALSE(loadsNearest(R"(, "iono_file_nearest_sites": 5)", c));                // below 6
    EXPECT_FALSE(loadsNearest("", c, "nearest", "table"));                              // needs the epoch form
    EXPECT_FALSE(loadsNearest(R"(, "iono_file_nearest_sites": 8)", c));                // 6 stations for 8 sites
    EXPECT_FALSE(loadsNearest("", c, "nearest", "epoch", 5));                           // 5 stations for 6 sites
    EXPECT_TRUE(loadsNearest(R"(, "iono_file_error_state": true)", c));                 // the error state takes it
    EXPECT_FALSE(loadsNearest(R"(, "iono_file_local": true)", c));                      // the local term: plane only
    EXPECT_TRUE(loadsNearest(R"(, "iono_file_nearest_sites": 3)", c, "plane", "epoch", 4));   // ignored by plane
    EXPECT_EQ(c.iono_file_combine, "plane");
    EXPECT_FALSE(loadsNearest("", c, "nearby"));                                        // an unknown name
}
