/**
 * @file test_network_gf_arc_jump_exact.cpp
 * @brief The exact null law of the geometry-free jump test's joint statistic (gfArcJumpExactPValue, card GFU):
 *        the probability, under no slip, that the statistic reaches its observed value.
 *
 * The union bound (gfArcJumpHybridPValue) adds one tail per integer pair and so over-counts where the pairs'
 * half-planes overlap.  The exact law integrates the Student t densities of the terms over the complement of the
 * acceptance region of the nearest pairs.  Cases: above the gate the union bound is returned unchanged; with the IF
 * term present the union bound is returned; one term against a hand-built interval; two terms against a
 * fixed-seed Monte Carlo of the statistic itself; the exact value never above the union bound and falling as the
 * step grows; the joint statistic returned as with the union bound.
 */

#include <gtest/gtest.h>

#include "network/slip/GfArcJump.hpp"

#include <cmath>
#include <cstdint>
#include <limits>

using namespace GnssProcessor;

namespace {

constexpr double kC     = 299792458.0;
constexpr double kF1    = 1575.42e6, kF2 = 1227.60e6;
constexpr double kLam1  = kC / kF1;
constexpr double kLam2  = kC / kF2;
const double     kNaN   = std::numeric_limits<double>::quiet_NaN();

/// The slip steps of GPS L1 and L2, the pair of every line of sight of this file.
const GfSlipSteps& gps() { return gfSlipSteps(kF1, kF2); }

/// A portable generator: 64-bit LCG and Box-Muller (the same draws on every standard library).
struct Draws {
    std::uint64_t s;
    explicit Draws(std::uint64_t seed) : s(seed) {}
    double uniform() {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        return (static_cast<double>(s >> 11) + 0.5) / 9007199254740992.0;
    }
    double gauss() { return std::sqrt(-2.0 * std::log(uniform())) * std::cos(6.283185307179586 * uniform()); }
    /// Student t with an integer number of degrees of freedom.
    double student(int nu) {
        double chi2 = 0.0;
        for (int i = 0; i < nu; ++i) {
            const double g = gauss();
            chi2 += g * g;
        }
        return gauss() / std::sqrt(chi2 / nu);
    }
};

}  // namespace

TEST(GfArcJumpExact, AboveTheGateTheUnionBoundIsReturned) {
    const double s[3]  = {0.01, 0.15, kNaN};
    const double nu[3] = {8.0, 8.0, kNaN};
    const double y[3]  = {0.004, 0.05, kNaN};
    double tu = kNaN, te = kNaN;
    const double pu = gfArcJumpHybridPValue(gps(), y, s, nu, &tu);
    ASSERT_GE(pu, kGfArcJumpExactGate);
    EXPECT_EQ(gfArcJumpExactPValue(gps(), y, s, nu, &te), pu);
    EXPECT_EQ(te, tu);
}

TEST(GfArcJumpExact, WithTheIfTermTheUnionBoundIsReturned) {
    const double s[3]  = {0.01, 0.15, 0.006};
    const double nu[3] = {8.0, 8.0, 8.0};
    const double y[3]  = {kLam1 - kLam2 + 0.003, 0.02, 0.01};
    const double pu = gfArcJumpHybridPValue(gps(), y, s, nu);
    ASSERT_LT(pu, kGfArcJumpExactGate);
    EXPECT_EQ(gfArcJumpExactPValue(gps(), y, s, nu), pu);
}

TEST(GfArcJumpExact, NoTermGivesNaN) {
    const double s[3]  = {kNaN, kNaN, kNaN};
    const double nu[3] = {8.0, 8.0, 8.0};
    const double y[3]  = {0.0, 0.0, 0.0};
    EXPECT_TRUE(std::isnan(gfArcJumpExactPValue(gps(), y, s, nu)));
}

namespace {

/// The first scale c (steps of 0.05 from 1) at which y = c (d0 s0, d1 s1) brings the union bound under 0.04: a
/// point where the exact law is in use and p is large enough for a Monte Carlo of 60,000 draws.
double firstGatedScale(const double s[3], const double nu[3], double d0, double d1) {
    for (double c = 1.0; c < 12.0; c += 0.05) {
        const double y[3] = {c * d0 * s[0], std::isfinite(s[1]) ? c * d1 * s[1] : kNaN, kNaN};
        if (gfArcJumpHybridPValue(gps(), y, s, nu) < 0.04) return c;
    }
    return kNaN;
}

/// The Monte Carlo tail of the statistic under no slip: the share of draws z (Student t times the scales) whose
/// statistic reaches @p T.
double monteCarloTail(const double s[3], double T, std::uint64_t seed, int nmc) {
    Draws d(seed);
    int hits = 0;
    for (int i = 0; i < nmc; ++i) {
        const double z0 = s[0] * d.student(8);
        const double z1 = std::isfinite(s[1]) ? s[1] * d.student(8) : kNaN;
        const double z[3] = {z0, z1, kNaN};
        if (gfArcJumpJointStat(gps(), z, s) >= T) ++hits;
    }
    return static_cast<double>(hits) / nmc;
}

void expectAgreement(const double s[3], const double nu[3], double d0, double d1, std::uint64_t seed) {
    const double c0 = firstGatedScale(s, nu, d0, d1);
    ASSERT_TRUE(std::isfinite(c0));
    for (double c : {c0, c0 + 0.4}) {
        const double y[3] = {c * d0 * s[0], std::isfinite(s[1]) ? c * d1 * s[1] : kNaN, kNaN};
        double T = kNaN;
        const double pe = gfArcJumpExactPValue(gps(), y, s, nu, &T);
        const double pu = gfArcJumpHybridPValue(gps(), y, s, nu);
        ASSERT_TRUE(std::isfinite(T)) << c;   // T may be at or below 0 near the gate: its tail is still the law
        const int    nmc = 60000;
        const double pm  = monteCarloTail(s, T, seed, nmc);
        const double sd  = std::sqrt(std::max(pm, 1.0 / nmc) * (1.0 - pm) / nmc);
        EXPECT_NEAR(pe, pm, 4.0 * sd + 1e-5) << "scale " << c << ", union " << pu;
        EXPECT_LE(pe, pu * (1.0 + 1e-9)) << c;
    }
}

}  // namespace

TEST(GfArcJumpExact, TwoTermsAgreeWithAMonteCarloOfTheStatistic) {
    // GF and MW terms in the user's units (a GF scale of 9 mm, an MW scale of 0.12 m), two directions of the plane.
    const double s[3]  = {0.009, 0.12, kNaN};
    const double nu[3] = {8.0, 8.0, kNaN};
    expectAgreement(s, nu, 1.0, 0.5, 20261203);
    expectAgreement(s, nu, -0.6, 1.0, 20261204);
}

TEST(GfArcJumpExact, OneTermAgreesWithAMonteCarloOfTheStatistic) {
    const double s[3]  = {0.009, kNaN, kNaN};
    const double nu[3] = {8.0, kNaN, kNaN};
    expectAgreement(s, nu, 1.0, 0.0, 7);
}

TEST(GfArcJumpExact, NeverAboveTheUnionBoundAndFallsAsTheStepGrows) {
    // Along y = c u, T is a maximum of functions affine in c, so it grows with c once positive; the acceptance
    // region grows with T, so the exact p falls.
    const double s[3]  = {0.009, 0.12, kNaN};
    const double nu[3] = {8.0, 8.0, kNaN};
    const double c0 = firstGatedScale(s, nu, 1.0, 0.5);
    ASSERT_TRUE(std::isfinite(c0));
    double last = 2.0;
    for (int i = 0; i <= 12; ++i) {
        const double c = c0 + 0.25 * i;
        const double y[3] = {c * s[0], 0.5 * c * s[1], kNaN};
        const double pe = gfArcJumpExactPValue(gps(), y, s, nu);
        EXPECT_LE(pe, gfArcJumpHybridPValue(gps(), y, s, nu) * (1.0 + 1e-9)) << c;
        EXPECT_LE(pe, last * (1.0 + 1e-9)) << c;
        EXPECT_GE(pe, 0.0);
        last = pe;
    }
}
