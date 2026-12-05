/**
 * @file test_network_iono_local.cpp
 * @brief Unit tests of the user's local ionosphere term (@c network.closed_loop.iono_file_local,
 *        realtime/NetworkIonoLocal.hpp) and its wiring in @c NetworkIonoConstraint.
 *
 * The cases:
 *   - the term against the offline reader: a fixed 8-site case, weights, value and variance equal
 *     gates/orgn_iono_user/unit_case_local.py (local_budget.py's formulas) to 1e-12 (gauss and exp);
 *   - the plane's trend cancels: w^T A = (1, 0, 0) on several layouts;
 *   - no signal: s_l^2 = 0 leaves the plane's value exactly (delta 0, w the plane's first row);
 *   - the fit: binned sums of a known Gaussian (exponential) covariance return its L, s_l^2 and sn^2 at the shares;
 *     too few values, too few bins and a non-negative slope return no fit; the accumulator's bins;
 *   - causality: an epoch's own sums never enter its own fit (the window ends before the epoch), the window is not
 *     whole before one refresh of its start, the amplitude factor's terms (epoch, recent, floor, none);
 *   - the edges through the constraint: no fit before the window is whole (plane values unchanged), the term on
 *     for every non-reference satellite from the first fit, value = plane + delta, sigma and test replaced, a site
 *     leaving and returning, a switch off when the network epoch is missing, the run-end clause; off: no term;
 *   - under the error state a switch of the term restarts the satellite's pass (IonoPassStart::LocalTerm, counted),
 *     in the pass model and through the constraint;
 *   - the loader: defaults, the keys parsed, the refusals.
 * Expected values: gates/orgn_iono_user/unit_case_local.py (unit_case_local.txt).
 *
 * Suite name @c NetworkIonoLocal is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "realtime/NetworkIonoConstraint.hpp"
#include "realtime/NetworkIonoLocal.hpp"
#include "realtime/NetworkIonoRowError.hpp"
#include "support/TestTempDir.hpp"

#include <Eigen/Dense>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

// unit_case_local.py part A.
const std::vector<std::array<double, 2>> kSites = { { -42.0, 18.0 }, { 35.0, 40.0 },  { 12.0, -55.0 }, { -20.0, -33.0 },
                                                    { 60.0, -8.0 },  { -61.0, -12.0 }, { 5.0, 66.0 },  { 28.0, 11.0 } };
const std::vector<double> kY = { 0.0123, -0.0041, 0.0310, 0.0087, -0.0152, 0.0204, -0.0009, 0.0066 };
const std::vector<double> kE = { -0.0010632577173073973, 0.0017552432115666419, 0.014878775833192692,
                                 -0.009690167553566983,  -0.013229455827502679, -0.002216908005980924,
                                 0.0038149825210796046,  0.005750787538518956 };
const std::vector<double> kWGauss = { 0.2241606785860821,   0.0735774704238949,   0.07920831736358466,
                                      0.2448412146184593,   0.01911679097403017,  -0.002827321309728459,
                                      0.029019666094474525, 0.33290318324920276 };
const std::vector<double> kWExp = { 0.17337735282983507, 0.06700753443611918, 0.09223578661447326, 0.21155705877334052,
                                    0.05184058852674475, 0.05507009131944554, 0.0634690148451148,  0.28544257265492684 };
constexpr double kDeltaGauss = 0.00047530435474098443, kVarGauss = 4.6809949830973075e-05;
constexpr double kDeltaExp = 0.0003313466274501302, kVarExp = 7.827856707583113e-05;
constexpr double kPlaneA = 0.008388571501017569, kS2 = 0.00010940950895278409;

IonoLocalFit fixedFit() {
    IonoLocalFit f;
    f.signal_m2 = 1.2e-4;
    f.length_km = 85.0;
    f.nugget_m2 = 3.0e-5;
    return f;
}

/// The plane's first row P_0 = ((A^T A)^-1 A^T)[0] of a layout about the user.
Eigen::VectorXd planeRow0(const std::vector<std::array<double, 2>>& sites) {
    Eigen::MatrixXd A(static_cast<Eigen::Index>(sites.size()), 3);
    for (std::size_t i = 0; i < sites.size(); ++i) A.row(static_cast<Eigen::Index>(i)) << 1.0, sites[i][0], sites[i][1];
    const Eigen::MatrixXd P = (A.transpose() * A).inverse() * A.transpose();
    return P.row(0).transpose();
}

/// Exact binned sums of a covariance s_l^2 rho(d) at the bin centres, 100 pairs a bin, variance @p var.
IonoLocalSums exactSums(IonoLocalShape shape, double signal, double length, double var) {
    IonoLocalSums s;
    for (std::size_t b = 0; b < kIonoLocalBins; ++b) {
        const double d = (static_cast<double>(b) + 0.5) * kIonoLocalBinKm;
        s.n_xy[b] = 100;
        s.sum_xy[b] = 100.0 * signal * ionoLocalRho(shape, d, length);
    }
    s.n_xx = 1000;
    s.sum_xx = 1000.0 * var;
    return s;
}

// unit_case_local.py part B: 9 regions on a 3 x 3 grid of 60 km, 2 x 2 groups 25 km apart, two stations 3 km apart.
double hashU(double a, double b, double c) {
    const double x = std::sin(a * 12.9898 + b * 78.233 + c * 37.719) * 43758.5453;
    return x - std::floor(x) - 0.5;
}

struct RegionalBed {
    std::vector<std::string> rx;
    IonoFileOffsets off;
    std::map<std::string, std::array<int, 3>> tag;
    std::vector<IonoFileUserSat> sats = { { "G01", 80.0 }, { "G02", 60.0 }, { "G03", 50.0 }, { "G04", 45.0 },
                                          { "G05", 40.0 } };

    RegionalBed() {
        for (int r = 0; r < 9; ++r) {
            const double rxe = (r % 3 - 1) * 60.0, rxn = (r / 3 - 1) * 60.0;
            for (int g = 0; g < 4; ++g) {
                const double ge = rxe + (g % 2 - 0.5) * 25.0, gn = rxn + (g / 2 - 0.5) * 25.0;
                for (int m = 0; m < 2; ++m) {
                    const std::string name = "S" + std::to_string(r) + std::to_string(g) + std::to_string(m);
                    rx.push_back(name);
                    off[name] = { ge + (m - 0.5) * 3.0, gn };
                    tag[name] = { r, g, m };
                }
            }
        }
    }

    double iono(const std::string& st, int k, double t) const {
        const auto& p = off.at(st);
        const auto& g3 = tag.at(st);
        const int r = g3[0], g = g3[1], m = g3[2];
        const double i = t / 30.0;
        double v = 2.0 + 0.3 * k + (0.001 + 0.0002 * k) * p[0] - 0.0007 * p[1];
        v += (0.010 * hashU(i, k, 100 + 10 * r + g) + 0.007 * hashU(i, k, 200 + 10 * r + g / 2) +
              0.005 * hashU(i, k, 300 + r) + 0.003 * hashU(i, k, 400 + 10 * r + 2 * g + m)) / 0.2887;
        return v;
    }

    /// The epoch's links; @p drop removes one (station, satellite) link.
    NetworkIonoEpoch epoch(double t, const std::string& drop_st = "", const std::string& drop_sat = "") const {
        NetworkIonoEpoch e;
        for (const auto& st : rx)
            for (int k = 0; k < 5; ++k) {
                const std::string sat = sats[static_cast<std::size_t>(k)].sat;
                if (st == drop_st && sat == drop_sat) continue;
                NetworkIonoLink l;
                l.iono_m = iono(st, k, t);
                l.elevation_deg = 45.0;
                l.integer = true;
                e[st][sat] = l;
            }
        return e;
    }

    IonoFileSettings settings(bool local, bool error_state = false) const {
        IonoFileSettings s;
        s.combine = IonoFileCombine::Plane;
        s.sigma_form = IonoFileSigmaForm::Epoch;
        s.stations = rx;
        s.min_elev_deg = 30.0;
        s.local = local;
        s.error_state = error_state;
        return s;
    }

    std::map<std::string, double> elevation() const {
        std::map<std::string, double> e;
        for (const auto& s : sats) e[s.sat] = s.elevation_deg;
        return e;
    }
};

const IonoFileCorrection* find(const std::vector<IonoFileCorrection>& c, const std::string& sat) {
    for (const auto& x : c)
        if (x.sat == sat) return &x;
    return nullptr;
}

}  // namespace

// --------------------------------------------------------------------------
// The term
// --------------------------------------------------------------------------

TEST(NetworkIonoLocal, TheTermEqualsTheOfflineReader) {
    for (const auto shape : { IonoLocalShape::Gauss, IonoLocalShape::Exp }) {
        const IonoLocalTerm t = ionoLocalTerm(kSites, kE, fixedFit(), shape);
        ASSERT_TRUE(t.ok);
        const auto& w = shape == IonoLocalShape::Gauss ? kWGauss : kWExp;
        ASSERT_EQ(t.w.size(), w.size());
        for (std::size_t i = 0; i < w.size(); ++i) EXPECT_NEAR(t.w[i], w[i], 1e-12) << i;
        EXPECT_NEAR(t.delta_m, shape == IonoLocalShape::Gauss ? kDeltaGauss : kDeltaExp, 1e-12);
        EXPECT_NEAR(t.var_m2, shape == IonoLocalShape::Gauss ? kVarGauss : kVarExp, 1e-15);
        EXPECT_NEAR(t.plane_s2_m2, kS2, 1e-15);
        // The value: w^T y equals the plane's value plus delta.
        double wy = 0.0;
        for (std::size_t i = 0; i < kY.size(); ++i) wy += t.w[i] * kY[i];
        EXPECT_NEAR(wy, kPlaneA + t.delta_m, 1e-12);
    }
}

TEST(NetworkIonoLocal, ThePlanesTrendCancels) {
    for (int layout = 0; layout < 5; ++layout) {
        std::vector<std::array<double, 2>> sites;
        std::vector<double> e;
        for (int i = 0; i < 7 + 3 * layout; ++i) {
            sites.push_back({ 120.0 * hashU(layout, i, 1.0), 120.0 * hashU(layout, i, 2.0) });
            e.push_back(0.01 * hashU(layout, i, 3.0));
        }
        const IonoLocalTerm t = ionoLocalTerm(sites, e, fixedFit(), IonoLocalShape::Gauss);
        ASSERT_TRUE(t.ok) << layout;
        double s0 = 0.0, s1 = 0.0, s2 = 0.0;
        for (std::size_t i = 0; i < sites.size(); ++i) {
            s0 += t.w[i];
            s1 += t.w[i] * sites[i][0];
            s2 += t.w[i] * sites[i][1];
        }
        EXPECT_NEAR(s0, 1.0, 1e-12) << layout;
        EXPECT_NEAR(s1, 0.0, 1e-10) << layout;   // km-scaled sums
        EXPECT_NEAR(s2, 0.0, 1e-10) << layout;
    }
}

TEST(NetworkIonoLocal, NoSignalLeavesThePlanesValue) {
    IonoLocalFit f = fixedFit();
    f.signal_m2 = 0.0;
    const IonoLocalTerm t = ionoLocalTerm(kSites, kE, f, IonoLocalShape::Gauss);
    ASSERT_TRUE(t.ok);
    EXPECT_EQ(t.delta_m, 0.0);
    const Eigen::VectorXd p0 = planeRow0(kSites);
    for (std::size_t i = 0; i < kSites.size(); ++i) EXPECT_NEAR(t.w[i], p0(static_cast<Eigen::Index>(i)), 1e-14);
    EXPECT_NEAR(t.var_m2, f.nugget_m2 * (1.0 + p0.squaredNorm()), 1e-18);
    // Fewer than four sites: no term.
    EXPECT_FALSE(ionoLocalTerm({ { 1.0, 0.0 }, { 0.0, 1.0 }, { -1.0, -1.0 } }, { 0.0, 0.0, 0.0 }, fixedFit(),
                               IonoLocalShape::Gauss).ok);
}

// --------------------------------------------------------------------------
// The fit
// --------------------------------------------------------------------------

TEST(NetworkIonoLocal, TheFitReturnsAKnownCovariance) {
    IonoLocalBudget b;
    for (const auto shape : { IonoLocalShape::Gauss, IonoLocalShape::Exp }) {
        b.shape = shape;
        IonoLocalFit f;
        ASSERT_EQ(ionoLocalFit(exactSums(shape, 1.0e-4, 80.0, 1.25e-4), b, f), IonoLocalFitCause::Ok);
        EXPECT_NEAR(f.length_km, 80.0, 0.8);   // within 1 %
        EXPECT_NEAR(f.signal_m2, 0.80 * 1.25e-4, 1e-15);
        EXPECT_NEAR(f.nugget_m2, 0.20 * 1.25e-4, 1e-15);
    }
    b.shape = IonoLocalShape::Gauss;
    IonoLocalFit f;
    IonoLocalSums few = exactSums(b.shape, 1.0e-4, 80.0, 1.25e-4);
    few.n_xx = kIonoLocalMinSiteValues - 1;
    EXPECT_EQ(ionoLocalFit(few, b, f), IonoLocalFitCause::FewValues);
    IonoLocalSums bins = exactSums(b.shape, 1.0e-4, 80.0, 1.25e-4);
    for (std::size_t k = 2; k < kIonoLocalBins; ++k) bins.n_xy[k] = kIonoLocalMinPairs - 1;
    EXPECT_EQ(ionoLocalFit(bins, b, f), IonoLocalFitCause::FewBins);
    IonoLocalSums rising = exactSums(b.shape, 1.0e-4, 80.0, 1.25e-4);
    for (std::size_t k = 0; k < kIonoLocalBins; ++k) rising.sum_xy[k] = 100.0 * 1e-6 * (1.0 + static_cast<double>(k));
    EXPECT_EQ(ionoLocalFit(rising, b, f), IonoLocalFitCause::Slope);
    // The shares are the budget's.
    b.nugget_share = 0.3;
    b.signal_share = 0.6;
    ASSERT_EQ(ionoLocalFit(exactSums(b.shape, 1.0e-4, 80.0, 1.25e-4), b, f), IonoLocalFitCause::Ok);
    EXPECT_NEAR(f.nugget_m2, 0.3 * 1.25e-4, 1e-15);
    EXPECT_NEAR(f.signal_m2, 0.6 * 1.25e-4, 1e-15);
}

TEST(NetworkIonoLocal, TheAccumulatorBinsEveryPairByDistance) {
    IonoLocalSums s;
    ionoLocalAccumulate({ { 0.0, 0.0 }, { 5.0, 0.0 }, { 0.0, 25.0 }, { 200.0, 0.0 } }, { 0.1, 0.2, 0.3, 0.4 }, s);
    EXPECT_EQ(s.n_xx, 4);
    EXPECT_NEAR(s.sum_xx, 0.01 + 0.04 + 0.09 + 0.16, 1e-15);
    EXPECT_EQ(s.n_xy[0], 1);   // 5 km
    EXPECT_NEAR(s.sum_xy[0], 0.02, 1e-15);
    EXPECT_EQ(s.n_xy[2], 2);   // 25 km and 25.5 km
    EXPECT_NEAR(s.sum_xy[2], 0.03 + 0.06, 1e-15);
    long pairs = 0;
    for (const long n : s.n_xy) pairs += n;
    EXPECT_EQ(pairs, 3);       // the three pairs with the far site are beyond the last bin
}

// --------------------------------------------------------------------------
// The window: causality, start-up, amplitude
// --------------------------------------------------------------------------

TEST(NetworkIonoLocal, AnEpochsOwnSumsNeverEnterItsOwnFit) {
    const IonoLocalBudget b;
    const IonoLocalSums good = exactSums(b.shape, 1.0e-4, 80.0, 1.25e-4);
    IonoLocalSums bad = good;   // a rising covariance large enough to turn any window's slope
    for (std::size_t k = 0; k < kIonoLocalBins; ++k) bad.sum_xy[k] = 1e6 * 100.0 * (1.0 + static_cast<double>(k));
    IonoLocalWindow w;
    for (double t = 0.0; t < 3600.0; t += 30.0) w.add(t, good, 1.0e-4, 1, b);
    w.add(3600.0, bad, 1.0e-4, 1, b);   // the epoch at 3600, added before its own fit
    IonoLocalFitCause cause;
    ASSERT_NE(w.fitAt(3600.0, b, cause), nullptr);
    EXPECT_EQ(cause, IonoLocalFitCause::Ok);
    EXPECT_NE(w.fitAt(3630.0, b, cause), nullptr);    // the cached attempt of 3600 stands within the refresh...
    EXPECT_EQ(cause, IonoLocalFitCause::Ok);
    EXPECT_EQ(w.fitAt(4200.0, b, cause), nullptr);    // ...and the next refresh includes the epoch at 3600
    EXPECT_EQ(cause, IonoLocalFitCause::Slope);
    EXPECT_EQ(w.attempts()[static_cast<std::size_t>(IonoLocalFitCause::Ok)], 1);
    EXPECT_EQ(w.attempts()[static_cast<std::size_t>(IonoLocalFitCause::Slope)], 1);
}

TEST(NetworkIonoLocal, TheWindowIsNotWholeBeforeOneRefreshOfItsStart) {
    const IonoLocalBudget b;
    const IonoLocalSums good = exactSums(b.shape, 1.0e-4, 80.0, 1.25e-4);
    IonoLocalWindow w;
    IonoLocalFitCause cause;
    EXPECT_EQ(w.fitAt(0.0, b, cause), nullptr);   // nothing added
    EXPECT_EQ(cause, IonoLocalFitCause::Short);
    for (double t = 0.0; t < 2970.0; t += 30.0) w.add(t, good, 1.0e-4, 1, b);
    EXPECT_EQ(w.fitAt(2970.0, b, cause), nullptr);   // first epoch 0 > 2970 - 3600 + 600
    EXPECT_EQ(cause, IonoLocalFitCause::Short);
    w.add(2970.0, good, 1.0e-4, 1, b);
    EXPECT_EQ(w.fitAt(3000.0, b, cause), nullptr);   // within the refresh of the attempt at 2970: unchanged
    EXPECT_NE(w.fitAt(3570.0, b, cause), nullptr);   // the next attempt: whole
    EXPECT_EQ(cause, IonoLocalFitCause::Ok);
}

TEST(NetworkIonoLocal, TheAmplitudeFactorTakesTheLargestTermEnabled) {
    IonoLocalBudget b;
    const IonoLocalSums good = exactSums(b.shape, 1.0e-4, 80.0, 1.25e-4);
    IonoLocalWindow w;
    b.amp_recent_s = 600.0;   // retention covers the window either way
    for (double t = 0.0; t < 3000.0; t += 30.0) w.add(t, good, 1.0e-4, 1, b);       // scale 1e-4
    for (double t = 3000.0; t < 3600.0; t += 30.0) w.add(t, good, 4.0e-4, 1, b);    // scale 4e-4, the last 10 min
    IonoLocalFitCause cause;
    ASSERT_NE(w.fitAt(3600.0, b, cause), nullptr);
    const double mean = w.windowMeanS2();
    EXPECT_NEAR(mean, (100.0 * 1.0e-4 + 20.0 * 4.0e-4) / 120.0, 1e-18);
    IonoLocalBudget a = b;
    a.amp_epoch = true;
    a.amp_recent_s = 0.0;
    a.amp_min = 0.0;
    EXPECT_NEAR(w.amplitude(3600.0, 2.0e-4, a), 2.0e-4 / mean, 1e-12);          // the epoch's own
    a.amp_recent_s = 600.0;
    EXPECT_NEAR(w.amplitude(3600.0, 2.0e-4, a), 4.0e-4 / mean, 1e-12);          // the recent mean, larger
    a.amp_epoch = false;
    a.amp_recent_s = 0.0;
    a.amp_min = 1.0;
    EXPECT_NEAR(w.amplitude(3600.0, 2.0e-4, a), 1.0, 1e-15);                    // the floor alone
    a.amp_min = 0.0;
    EXPECT_NEAR(w.amplitude(3600.0, 2.0e-4, a), 1.0, 1e-15);                    // none enabled
    a.amp_epoch = true;
    a.amp_min = 3.0;
    EXPECT_NEAR(w.amplitude(3600.0, 2.0e-4, a), 3.0, 1e-15);                    // the floor above the epoch's
}

// --------------------------------------------------------------------------
// The edges through the constraint
// --------------------------------------------------------------------------

TEST(NetworkIonoLocal, TheTermsEdgesThroughTheConstraint) {
    const RegionalBed bed;
    NetworkIonoConstraint on, off;
    on.setSettings(bed.settings(true));
    off.setSettings(bed.settings(false));
    int applied_epochs = 0;
    for (double t = 0.0; t <= 5400.0; t += 30.0) {
        const bool drop = t >= 4500.0 && t < 4800.0;
        const NetworkIonoEpoch links = drop ? bed.epoch(t, "S400", "G02") : bed.epoch(t);
        const auto c_on = on.corrections(&links, bed.sats, bed.off, t);
        const auto c_off = off.corrections(&links, bed.sats, bed.off, t);
        ASSERT_EQ(c_on.size(), c_off.size());
        for (std::size_t i = 0; i < c_on.size(); ++i) {
            const auto& a = c_on[i];
            const auto& p = c_off[i];
            EXPECT_FALSE(p.local);
            ASSERT_TRUE(p.valid) << p.sat << " " << t;
            if (a.sat == "G01" || t < 3000.0) {   // the plane reference, and the start-up: the plane alone
                EXPECT_FALSE(a.local) << a.sat << " " << t;
                EXPECT_EQ(a.value_m, p.value_m);
                EXPECT_EQ(a.sigma_m, p.sigma_m);
                continue;
            }
            ASSERT_TRUE(a.local) << a.sat << " " << t;
            EXPECT_NEAR(a.value_m, p.value_m + a.local_delta_m, 1e-12);
            EXPECT_EQ(a.sigma_plane_m, p.sigma_m);
            EXPECT_EQ(a.scale_m, a.sigma_m);
            EXPECT_EQ(a.t_crit, kIonoLocalTestK);
            EXPECT_GT(a.sigma_m, 0.0);
        }
        if (t >= 3000.0) ++applied_epochs;
    }
    const IonoFileCounters& c = on.counters().at('G');
    EXPECT_EQ(c.local_no_fit, 4 * 100);   // t = 0 to 2970, four satellites
    EXPECT_EQ(c.local_refused, 0);
    EXPECT_EQ(c.local_on, 4);
    EXPECT_EQ(c.local_applied, 4L * applied_epochs);
    EXPECT_EQ(c.local_site_out, 1);       // S400 leaves G02 at 4500...
    EXPECT_EQ(c.local_site_in, 1);        // ...and returns at 4800
    EXPECT_EQ(c.local_off_no_fit + c.local_off_refused + c.local_off_plane, 0);
    EXPECT_GT(c.local_sum_abs_delta_m, 0.0);
    EXPECT_NE(on.runEndLine().find("local term: applied " + std::to_string(4 * applied_epochs) + ","),
              std::string::npos) << on.runEndLine();
    EXPECT_EQ(off.runEndLine().find("local term"), std::string::npos);
    EXPECT_EQ(off.counters().at('G').local_applied, 0);
    // No network epoch: every satellite's term switches off (plane), each an edge with its event.
    on.corrections(nullptr, bed.sats, bed.off, 5430.0);
    EXPECT_EQ(on.counters().at('G').local_off_plane, 4);
    const IonoFileDecision dec = on.decide({}, {}, {});
    int offs = 0;
    for (const auto& e : dec.events) offs += e.rfind("local term off", 0) == 0 ? 1 : 0;
    EXPECT_EQ(offs, 4);
}

TEST(NetworkIonoLocal, ASwitchRestartsThePassInThePassModel) {
    IonoRowPasses passes;
    const auto row = [](bool restart) {
        return std::vector<IonoRowSigma>{ { "G02", 0.01, "a,b,c", restart }, { "G01", 0.0, "" } };
    };
    auto st = passes.step(0.0, "G01", row(false), std::nullopt);
    ASSERT_EQ(st.size(), 1u);
    EXPECT_EQ(st[0].start, IonoPassStart::First);
    st = passes.step(30.0, "G01", row(false), std::nullopt);
    EXPECT_EQ(st[0].start, IonoPassStart::None);
    st = passes.step(60.0, "G01", row(true), std::nullopt);
    EXPECT_EQ(st[0].start, IonoPassStart::LocalTerm);
    EXPECT_EQ(st[0].k, 0);
    EXPECT_TRUE(st[0].apply);   // a pass's first row is applied
    EXPECT_EQ(passes.counters().starts_local, 1);
    st = passes.step(90.0, "G01", row(false), std::nullopt);
    EXPECT_EQ(st[0].start, IonoPassStart::None);
    EXPECT_EQ(st[0].k, 1);
}

TEST(NetworkIonoLocal, ASwitchRestartsThePassThroughTheConstraint) {
    const RegionalBed bed;
    NetworkIonoConstraint con;
    con.setSettings(bed.settings(true, true));
    int local_starts_at_switch = 0;
    for (double t = 0.0; t <= 3000.0; t += 30.0) {
        const NetworkIonoEpoch links = bed.epoch(t);
        const auto corr = con.corrections(&links, bed.sats, bed.off, t);
        std::map<std::string, IonoFileUserState> state;
        for (const auto& k : corr) {   // the user's states equal to the corrections (no innovation), held
            IonoFileUserState u;
            u.x_m = k.value_m;
            u.var_m2 = 1e-6;
            u.held = true;
            state[k.sat] = u;
        }
        const IonoFileDecision dec = con.decide(corr, state, bed.elevation());
        for (const auto& s : dec.row_error)
            if (s.start == IonoPassStart::LocalTerm) {
                EXPECT_EQ(t, 3000.0) << s.sat;
                ++local_starts_at_switch;
            }
    }
    EXPECT_EQ(local_starts_at_switch, 4);
    EXPECT_EQ(con.rowError().counters().at('G').starts_local, 4);
    EXPECT_NE(con.runEndLine().find("error-state restarts 4"), std::string::npos) << con.runEndLine();
}

// --------------------------------------------------------------------------
// The loader
// --------------------------------------------------------------------------

namespace {

/// Load a network configuration with a plane file ionosphere in the same-epoch form plus @p extra closed-loop keys;
/// false on a refusal (thrown or returned).
bool loadsLocal(const std::string& extra, ClosedLoopConfig& got, const std::string& combine = "plane",
                const std::string& form = "epoch") {
    LogManager log;
    GnssConfig config;
    const fs::path p = gnss_test::tempDir() / "iono_local_loader.json";
    {
        std::ofstream f(p);
        f << R"({"processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS"],
                                 "signal_priorities": {"GPS": "WC"}},
                 "network": {"clock_datum_station": "AAAA",
                             "stations": [{"name": "AAAA", "position_ecef": [-2493304.99, -4655214.79, 3565497.67]},
                                          {"name": "BBBB", "position_ecef": [-2281621.75, -1453585.08, 5756964.89]}],
                             "closed_loop": {"iono_file": true, "iono_file_logs": "D:/some/logs",
                                             "iono_file_stations": ["A", "B", "C", "D"], "iono_file_combine": ")"
          << combine << R"(", "iono_file_sigma_form": ")" << form
          << R"(", "iono_file_sigma_elev_deg": [15.0, 30.0], "iono_file_sigma_m": [0.01, 0.005])" << extra
          << "}}}";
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

TEST(NetworkIonoLocal, TheLoaderDefaultsParsesAndRefuses) {
    ClosedLoopConfig c;
    ASSERT_TRUE(loadsLocal("", c));
    EXPECT_FALSE(c.iono_file_local);
    EXPECT_EQ(c.iono_file_local_shape, "gauss");
    EXPECT_DOUBLE_EQ(c.iono_file_local_nugget_share, 0.20);
    EXPECT_DOUBLE_EQ(c.iono_file_local_signal_share, 0.80);
    EXPECT_DOUBLE_EQ(c.iono_file_local_window_s, 3600.0);
    EXPECT_DOUBLE_EQ(c.iono_file_local_refit_s, 600.0);
    EXPECT_TRUE(c.iono_file_local_amp_epoch);
    EXPECT_DOUBLE_EQ(c.iono_file_local_amp_recent_s, 0.0);
    EXPECT_DOUBLE_EQ(c.iono_file_local_amp_min, 0.0);
    ASSERT_TRUE(loadsLocal(R"(, "iono_file_local": true, "iono_file_local_shape": "exp",
        "iono_file_local_nugget_share": 0.25, "iono_file_local_signal_share": 0.75, "iono_file_local_window_s": 7200,
        "iono_file_local_refit_s": 300, "iono_file_local_amp_epoch": false, "iono_file_local_amp_recent_s": 600,
        "iono_file_local_amp_min": 1.0)", c));
    EXPECT_TRUE(c.iono_file_local);
    EXPECT_EQ(c.iono_file_local_shape, "exp");
    EXPECT_DOUBLE_EQ(c.iono_file_local_nugget_share, 0.25);
    EXPECT_DOUBLE_EQ(c.iono_file_local_signal_share, 0.75);
    EXPECT_DOUBLE_EQ(c.iono_file_local_window_s, 7200.0);
    EXPECT_DOUBLE_EQ(c.iono_file_local_refit_s, 300.0);
    EXPECT_FALSE(c.iono_file_local_amp_epoch);
    EXPECT_DOUBLE_EQ(c.iono_file_local_amp_recent_s, 600.0);
    EXPECT_DOUBLE_EQ(c.iono_file_local_amp_min, 1.0);
    EXPECT_FALSE(loadsLocal(R"(, "iono_file_local": true)", c, "plane", "table"));       // needs the epoch form
    EXPECT_FALSE(loadsLocal(R"(, "iono_file_local": true, "iono_file_local_shape": "spherical")", c));
    EXPECT_FALSE(loadsLocal(R"(, "iono_file_local": true, "iono_file_local_nugget_share": 0.3)", c));   // sum 1.1
    EXPECT_FALSE(loadsLocal(R"(, "iono_file_local": true, "iono_file_local_refit_s": 7200)", c));
    EXPECT_FALSE(loadsLocal(R"(, "iono_file_local": true, "iono_file_local_amp_min": -1)", c));
    // Off, the budget keys are read and not checked.
    EXPECT_TRUE(loadsLocal(R"(, "iono_file_local_nugget_share": 0.9)", c));
}
