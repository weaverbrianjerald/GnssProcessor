/**
 * @file test_cross_section_small.cpp
 * @brief Unit tests for the small cross-section test of network/qc/CrossSectionTest (one value against the others of
 *        its epoch, the scale pooled over the last epochs without it), in its three forms: equal weights, relative
 *        variances per value, a full relative covariance.
 *
 * The arithmetic of each form on fixed inputs against an independent computation (numpy, card GL5U2 section 13); empty
 * weights reproduce the equal-weight form bit for bit; the scale floor; behaviour on small fixed-seed samples: an offset
 * value refused once the pool has epochs, a 10 cm fault on a converged value refused with weights where equal weights
 * lose it, the pivot rarely refused under a common error 2 sd off with the full covariance where diagonal weights refuse
 * it; below the minimum there is no test. The false-alarm rates (3 to 8 values, pool full and filling, one loose value,
 * a common error) are a Python null simulation whose table is in the card, not a unit case (a Monte Carlo at alpha 1e-3
 * takes minutes in a Debug build).
 *
 * Suite @c CrossSectionSmall is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "math/StudentT.hpp"
#include "network/qc/CrossSectionTest.hpp"

#include <cmath>
#include <limits>
#include <random>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kAlpha = 1e-3;

std::vector<std::string> idsOf(int n) {
    std::vector<std::string> ids;
    for (int i = 0; i < n; ++i) ids.push_back("G" + std::to_string(10 + i));
    return ids;
}

CrossSectionSmallEpoch gaussianEpoch(const std::vector<std::string>& ids, std::mt19937_64& rng, double sigma) {
    std::normal_distribution<double> g(0.0, sigma);
    CrossSectionSmallEpoch e;
    e.ids = ids;
    for (std::size_t i = 0; i < ids.size(); ++i) e.x.push_back(g(rng));
    return e;
}

/// The fixed pool of the arithmetic cases: three epochs of four values (G10 to G13), with relative variances and a full
/// covariance (G11 to G13 correlated, G10 not).
CrossSectionSmallPool fixedPool(bool weights, bool full) {
    const double X[3][4] = { { 1.000, 1.013, 0.991, 1.004 }, { 2.000, 2.021, 1.987, 2.009 },
                             { 0.500, 0.508, 0.479, 0.522 } };
    const std::vector<double> w2{ 0.0004, 0.0009, 0.0016, 0.0004 };
    const std::vector<double> cov{ 0.0004, 0, 0, 0, 0, 0.0009, 0.0003, 0.0002, 0, 0.0003, 0.0016, 0.0004, 0, 0.0002, 0.0004,
                                   0.0025 };
    CrossSectionSmallPool pool;
    for (const auto& row : X) {
        CrossSectionSmallEpoch e;
        e.ids = idsOf(4);
        e.x.assign(row, row + 4);
        if (weights) e.w2 = w2;
        if (full) e.cov = cov;
        crossSectionSmallPush(pool, e);
    }
    return pool;
}

/// Today's equal-weight statistic written out literally (the reference for the bit-for-bit case).
CrossSectionSmallTest equalWeightReference(const CrossSectionSmallPool& pool, const std::string& id, double alpha) {
    CrossSectionSmallTest r;
    const auto others = [&id](const CrossSectionSmallEpoch& e) {
        std::vector<double> o;
        for (std::size_t i = 0; i < e.x.size(); ++i)
            if (e.ids[i] != id && std::isfinite(e.x[i])) o.push_back(e.x[i]);
        return o;
    };
    const CrossSectionSmallEpoch& now = pool.epochs.back();
    double x_id = std::numeric_limits<double>::quiet_NaN();
    for (std::size_t i = 0; i < now.x.size(); ++i)
        if (now.ids[i] == id && std::isfinite(now.x[i])) x_id = now.x[i];
    const std::vector<double> o_now = others(now);
    r.n = o_now.size() + 1;
    double ss = 0.0, dof = 0.0;
    for (const auto& e : pool.epochs) {
        const std::vector<double> o = others(e);
        if (o.size() < 2) continue;
        double mean = 0.0;
        for (double v : o) mean += v;
        mean /= static_cast<double>(o.size());
        for (double v : o) ss += (v - mean) * (v - mean);
        dof += static_cast<double>(o.size() - 1);
    }
    double mean_now = 0.0;
    for (double v : o_now) mean_now += v;
    const double m = static_cast<double>(o_now.size());
    mean_now /= m;
    r.formed = true;
    r.nu = dof;
    r.scale = std::sqrt(ss / dof);
    r.t = (x_id - mean_now) / (r.scale * std::sqrt(1.0 + 1.0 / m));
    r.crit = StudentT::twoSidedQuantile(alpha, r.nu);
    r.refused = std::abs(r.t) > r.crit;
    return r;
}

/// An epoch of n values: value 1 loose (sd 0.8 m), the others sd @p sd_tight; a common level; relative variances set
/// when @p weighted.
CrossSectionSmallEpoch looseEpoch(const std::vector<std::string>& ids, std::mt19937_64& rng, double sd_tight,
                                  bool weighted) {
    std::normal_distribution<double> g(0.0, 1.0);
    CrossSectionSmallEpoch e;
    e.ids = ids;
    const double level = 5.0 * g(rng);
    for (std::size_t i = 0; i < ids.size(); ++i) {
        const double sd = i == 1 ? 0.8 : sd_tight;
        e.x.push_back(level + sd * g(rng));
        if (weighted) e.w2.push_back(sd * sd);
    }
    return e;
}

/// An epoch with a frame error common to every value but the first (the pivot): correction noise sd 2 cm on every
/// value, a common error sd @p sd_frame and an own error sd 0.5 cm on the others; the covariance set when @p full, else
/// the diagonal as relative variances.
CrossSectionSmallEpoch frameEpoch(const std::vector<std::string>& ids, std::mt19937_64& rng, double sd_frame,
                                  bool full, double frame_offset = 0.0) {
    std::normal_distribution<double> g(0.0, 1.0);
    const double sc = 0.02, so = 0.005;
    const std::size_t m = ids.size();
    CrossSectionSmallEpoch e;
    e.ids = ids;
    const double level = 3.0 * g(rng);
    const double frame = sd_frame * g(rng) + frame_offset;
    for (std::size_t i = 0; i < m; ++i)
        e.x.push_back(level + sc * g(rng) + (i == 0 ? 0.0 : frame + so * g(rng)));
    if (full) {
        e.cov.assign(m * m, 0.0);
        for (std::size_t i = 0; i < m; ++i)
            for (std::size_t j = 0; j < m; ++j) {
                if (i == j) e.cov[i * m + j] = sc * sc + (i == 0 ? 0.0 : sd_frame * sd_frame + so * so);
                else if (i != 0 && j != 0) e.cov[i * m + j] = sd_frame * sd_frame;
            }
    } else {
        for (std::size_t i = 0; i < m; ++i) e.w2.push_back(sc * sc + (i == 0 ? 0.0 : sd_frame * sd_frame + so * so));
    }
    return e;
}

}  // namespace

TEST(CrossSectionSmall, EachFormMatchesItsFormulaOnFixedInputs) {
    // Reference values from an independent numpy computation of the three forms on the same pool.
    const CrossSectionSmallTest eq = crossSectionSmallTest(fixedPool(false, false), "G10", kAlpha);
    ASSERT_TRUE(eq.formed);
    EXPECT_DOUBLE_EQ(eq.nu, 6.0);
    EXPECT_NEAR(eq.t, -0.149944475289603, 1e-12);
    EXPECT_NEAR(eq.scale, 0.017326921891156, 1e-14);
    EXPECT_NEAR(eq.crit, 5.95881617881876, 1e-6);
    const CrossSectionSmallTest w = crossSectionSmallTest(fixedPool(true, false), "G10", kAlpha);
    ASSERT_TRUE(w.formed);
    EXPECT_NEAR(w.t, -0.918514473439683, 1e-12);
    EXPECT_NEAR(w.scale, 0.517309665111223, 1e-12);
    const CrossSectionSmallTest f0 = crossSectionSmallTest(fixedPool(true, true), "G10", kAlpha);
    const CrossSectionSmallTest f1 = crossSectionSmallTest(fixedPool(true, true), "G11", kAlpha);
    ASSERT_TRUE(f0.formed && f1.formed);
    EXPECT_NEAR(f0.t, -0.197416065205072, 1e-12);
    EXPECT_NEAR(f0.scale, 0.510847419137062, 1e-12);
    EXPECT_NEAR(f1.t, 0.992591426719514, 1e-12);
    EXPECT_NEAR(f1.scale, 0.366115688921437, 1e-12);
}

TEST(CrossSectionSmall, TheFloorKeepsTheScaleAtOneAndReportsTheRawScale) {
    const CrossSectionSmallTest a = crossSectionSmallTest(fixedPool(true, true), "G11", kAlpha);
    const CrossSectionSmallTest b = crossSectionSmallTest(fixedPool(true, true), "G11", kAlpha, kCrossSectionSmallMin, true);
    ASSERT_TRUE(a.formed && b.formed);
    EXPECT_FALSE(a.floored);
    EXPECT_TRUE(b.floored);
    EXPECT_DOUBLE_EQ(b.scale, 1.0);
    EXPECT_DOUBLE_EQ(b.scale_raw, a.scale);
    EXPECT_NEAR(b.t, a.t * a.scale, 1e-15);
}

TEST(CrossSectionSmall, EmptyWeightsAreTheEqualWeightFormBitForBit) {
    std::mt19937_64 rng(31);
    for (int n = 3; n <= 8; ++n) {
        const std::vector<std::string> ids = idsOf(n);
        CrossSectionSmallPool pool;
        for (int e = 0; e < 14; ++e) {
            crossSectionSmallPush(pool, gaussianEpoch(ids, rng, 0.02));
            for (const auto& id : ids) {
                const CrossSectionSmallTest a = crossSectionSmallTest(pool, id, kAlpha);
                const CrossSectionSmallTest b = equalWeightReference(pool, id, kAlpha);
                ASSERT_TRUE(a.formed);
                EXPECT_EQ(a.t, b.t);
                EXPECT_EQ(a.scale, b.scale);
                EXPECT_EQ(a.nu, b.nu);
                EXPECT_EQ(a.crit, b.crit);
                EXPECT_EQ(a.refused, b.refused);
            }
        }
    }
}

TEST(CrossSectionSmall, APivotOffBySeveralScalesIsRefusedOnceThePoolHasEpochs) {
    std::mt19937_64 rng(7);
    const std::vector<std::string> ids = idsOf(4);
    CrossSectionSmallPool pool;
    CrossSectionSmallTest t;
    for (int e = 0; e < 10; ++e) {
        CrossSectionSmallEpoch ep = gaussianEpoch(ids, rng, 0.02);
        ep.x[0] += 0.30;   // the tested value 15 scales off, every epoch
        crossSectionSmallPush(pool, ep);
        t = crossSectionSmallTest(pool, ids[0], kAlpha);
    }
    ASSERT_TRUE(t.formed);
    EXPECT_TRUE(t.refused) << "|T| " << t.t << " crit " << t.crit;
    EXPECT_LT(t.scale, 0.04);   // the offset value is in no epoch's scale
}

TEST(CrossSectionSmall, WeightedATenCentimetreFaultOnAConvergedValueIsStillRefused) {
    // 300 fixed-seed trials (the Python mirror: weighted 0.87, equal weights 0.000).
    std::mt19937_64 rng(47);
    const std::vector<std::string> ids = idsOf(8);
    long trials = 0, weighted = 0, equal = 0;
    for (int k = 0; k < 300; ++k) {
        CrossSectionSmallPool pw, pe;
        for (std::size_t e = 0; e < kCrossSectionPoolEpochs; ++e) {
            CrossSectionSmallEpoch ep = looseEpoch(ids, rng, 0.02, true);
            if (e + 1 == kCrossSectionPoolEpochs) ep.x[0] += 0.10;   // the fault, this epoch, on a converged value
            CrossSectionSmallEpoch eq = ep;
            eq.w2.clear();
            crossSectionSmallPush(pw, ep);
            crossSectionSmallPush(pe, eq);
        }
        ++trials;
        weighted += crossSectionSmallTest(pw, ids[0], kAlpha).refused;
        equal += crossSectionSmallTest(pe, ids[0], kAlpha).refused;
    }
    EXPECT_GE(weighted, trials * 3 / 4) << "weighted: " << weighted << " of " << trials;
    EXPECT_LE(equal, trials / 20) << "equal weights (the loose value widens the scale): " << equal;
}

TEST(CrossSectionSmall, FullCovarianceThePivotIsRarelyRefusedWhenTheCommonLevelIsOffWithinItsVariance) {
    // The others' common error 2 sd (10 cm) off this epoch: within its stated variance. 300 fixed-seed trials (the
    // Python mirror: full covariance 6 %, a shift of about 2 sd of the prediction error at a critical value near 3.5;
    // diagonal weights, blind to the correlation, 88 %).
    std::mt19937_64 rng(59);
    const std::vector<std::string> ids = idsOf(7);
    long trials = 0, full_refused = 0, diag_refused = 0;
    for (int k = 0; k < 300; ++k) {
        CrossSectionSmallPool pf, pd;
        for (std::size_t e = 0; e < kCrossSectionPoolEpochs; ++e) {
            const double off = (e + 1 == kCrossSectionPoolEpochs) ? 0.10 : 0.0;
            std::mt19937_64 r1 = rng, r2 = rng;   // the same draws for both forms
            crossSectionSmallPush(pf, frameEpoch(ids, r1, 0.05, true, off));
            crossSectionSmallPush(pd, frameEpoch(ids, r2, 0.05, false, off));
            rng = r1;
        }
        ++trials;
        full_refused += crossSectionSmallTest(pf, ids[0], kAlpha).refused;
        diag_refused += crossSectionSmallTest(pd, ids[0], kAlpha).refused;
    }
    EXPECT_LE(full_refused, trials * 15 / 100) << "full covariance: " << full_refused << " of " << trials;
    EXPECT_GE(diag_refused, trials / 2) << "diagonal weights: " << diag_refused << " of " << trials;
}

TEST(CrossSectionSmall, BelowTheMinimumOrWithoutTheTestedValueThereIsNoTest) {
    std::mt19937_64 rng(11);
    CrossSectionSmallPool pool;
    crossSectionSmallPush(pool, gaussianEpoch(idsOf(2), rng, 0.02));
    EXPECT_FALSE(crossSectionSmallTest(pool, "G10", kAlpha).formed);   // two values
    crossSectionSmallPush(pool, gaussianEpoch(idsOf(3), rng, 0.02));
    EXPECT_TRUE(crossSectionSmallTest(pool, "G10", kAlpha).formed);
    EXPECT_FALSE(crossSectionSmallTest(pool, "G99", kAlpha).formed);   // absent
    EXPECT_FALSE(crossSectionSmallTest(pool, "G10", kAlpha, 4).formed); // a caller's larger minimum
}
