/**
 * @file test_gf_exact_norm_identity.cpp
 * @brief The Student t tail and the geometry-free jump test's p-values are the same doubles after the log
 *        normalizers that depend only on the degrees of freedom are computed once per call (StudentT::tailLogNorm,
 *        the three-argument StudentT::twoSidedTail, and the hoisted terms of gfArcJumpHybridPValue and
 *        gfArcJumpExactPValue).
 *
 * The reference below is a verbatim copy of the code before the change: the incomplete beta function with its
 * normalizer inside the exponent, the per-node density normalizer, and the two p-value forms built on them. Every
 * comparison is of bit patterns, over a grid of degrees of freedom, values and residuals, including the cases that
 * reach the exact quadrature (union bound under kGfArcJumpExactGate) with one and with two terms.
 */

#include <gtest/gtest.h>

#include "math/StudentT.hpp"
#include "network/slip/GfArcJump.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

const double kNaN = std::numeric_limits<double>::quiet_NaN();

/// The slip steps of GPS L1 and L2, the pair of every line of sight of this file.
const GfSlipSteps& gps() { return gfSlipSteps(1575.42e6, 1227.60e6); }

/// The bit pattern of a double (equality of the patterns is equality of the doubles, NaN included).
std::uint64_t bitsOf(double v) {
    std::uint64_t b = 0;
    std::memcpy(&b, &v, sizeof b);
    return b;
}

// ---- The reference: the code before the change, verbatim ----------------------------------------------------------

constexpr double kTiny = 1.0e-300;

double refBetaContinuedFraction(double a, double b, double x) {
    const double qab = a + b;
    const double qap = a + 1.0;
    const double qam = a - 1.0;
    double c = 1.0;
    double d = 1.0 - qab * x / qap;
    d = 1.0 / (std::abs(d) < kTiny ? kTiny : d);
    double h = d;
    for (int m = 1; m <= 300; ++m) {
        const double m2 = 2.0 * m;
        double aa = m * (b - m) * x / ((qam + m2) * (a + m2));
        d = 1.0 + aa * d;
        d = 1.0 / (std::abs(d) < kTiny ? kTiny : d);
        c = 1.0 + aa / c;
        if (std::abs(c) < kTiny) c = kTiny;
        h *= d * c;
        aa = -(a + m) * (qab + m) * x / ((a + m2) * (qap + m2));
        d = 1.0 + aa * d;
        d = 1.0 / (std::abs(d) < kTiny ? kTiny : d);
        c = 1.0 + aa / c;
        if (std::abs(c) < kTiny) c = kTiny;
        const double del = d * c;
        h *= del;
        if (std::abs(del - 1.0) < 3.0e-14) break;
    }
    return h;
}

double refIncompleteBeta(double a, double b, double x) {
    if (x <= 0.0) return 0.0;
    if (x >= 1.0) return 1.0;
    const double bt = std::exp(std::lgamma(a + b) - std::lgamma(a) - std::lgamma(b) + a * std::log(x) +
                               b * std::log(1.0 - x));
    if (x < (a + 1.0) / (a + b + 2.0)) return bt * refBetaContinuedFraction(a, b, x) / a;
    return 1.0 - bt * refBetaContinuedFraction(b, a, 1.0 - x) / b;
}

double refTwoSidedTail(double x, double nu) {
    x = std::abs(x);
    if (nu >= StudentT::kStudentTNormalNu) return std::erfc(x / std::sqrt(2.0));
    return refIncompleteBeta(0.5 * nu, 0.5, nu / (nu + x * x));
}

double refHybOneSided(double x, double nu) {
    const double half = 0.5 * refTwoSidedTail(x, nu);
    return x >= 0.0 ? half : 1.0 - half;
}

const std::vector<std::array<double, 5>>& refJointGrid() {
    static const std::vector<std::array<double, 5>> grid = [] {
        constexpr double c = 299792458.0, f1 = 1575.42e6, f2 = 1227.60e6;
        const double l1 = c / f1, l2 = c / f2, lwl = c / (f1 - f2);
        const double g1 = f1 * f1 / (f1 * f1 - f2 * f2), g2 = f2 * f2 / (f1 * f1 - f2 * f2);
        std::vector<std::array<double, 5>> g;
        for (int n2 = -kGfArcJumpJointMaxCycles; n2 <= kGfArcJumpJointMaxCycles; ++n2)
            for (int n1 = -kGfArcJumpJointMaxCycles; n1 <= kGfArcJumpJointMaxCycles; ++n1) {
                if (n1 == 0 && n2 == 0) continue;
                g.push_back({n1 * l1 - n2 * l2, lwl * (n1 - n2), g1 * l1 * n1 - g2 * l2 * n2,
                             static_cast<double>(n1), static_cast<double>(n2)});
            }
        return g;
    }();
    return grid;
}

double refHybridPValue(const double y[3], const double s[3], const double nu[3], double* t_out) {
    const double kNaN_ = std::numeric_limits<double>::quiet_NaN();
    double w[3];
    bool use[3];
    int n_terms = 0;
    for (int k = 0; k < 3; ++k) {
        use[k] = std::isfinite(s[k]) && s[k] > 0.0 && std::isfinite(y[k]) && std::isfinite(nu[k]);
        w[k]   = use[k] ? 1.0 / (s[k] * s[k]) : 0.0;
        n_terms += use[k] ? 1 : 0;
    }
    if (t_out) *t_out = kNaN_;
    if (n_terms == 0) return kNaN_;
    const double T = gfArcJumpJointStat(gps(), y, s);
    if (t_out) *t_out = T;
    const auto& grid = refJointGrid();
    std::vector<std::pair<double, std::size_t>> d2(grid.size());
    for (std::size_t g = 0; g < grid.size(); ++g) {
        double a = 0.0;
        for (int k = 0; k < 3; ++k) a += w[k] * grid[g][static_cast<std::size_t>(k)] * grid[g][static_cast<std::size_t>(k)];
        d2[g] = {a, g};
    }
    const std::size_t K = std::min(kGfArcJumpHybridNear, d2.size());
    std::nth_element(d2.begin(), d2.begin() + static_cast<std::ptrdiff_t>(K) - 1, d2.end());
    double p = 0.0;
    for (std::size_t q = 0; q < K; ++q) {
        const double dn2 = std::max(d2[q].first, 1e-300);
        const auto&  g   = grid[d2[q].second];
        double ak2[3], sum = 0.0, den = 0.0;
        for (int k = 0; k < 3; ++k) {
            ak2[k] = w[k] * g[static_cast<std::size_t>(k)] * g[static_cast<std::size_t>(k)];
            sum += ak2[k];
            if (use[k]) den += ak2[k] * ak2[k] / std::max(nu[k], 1.0);
        }
        const double nu_ws = std::clamp(den > 0.0 ? sum * sum / den : StudentT::kStudentTNormalNu, 1.0,
                                        StudentT::kStudentTNormalNu);
        const double dn = std::sqrt(dn2);
        const double z  = (T + dn2) / (2.0 * dn);
        const double p_ws = refHybOneSided(z, nu_ws);
        double p_bj = 0.0;
        for (int k = 0; k < 3; ++k) {
            if (!use[k] || !(ak2[k] > 0.0)) continue;
            const double a = std::sqrt(ak2[k] / dn2);
            p_bj += z > 0.0 ? refHybOneSided(z / a, std::max(nu[k], 1.0)) : 1.0;
        }
        p += std::max(p_ws, p_bj);
    }
    return std::min(p, 1.0);
}

double refExactDensity(double x, double nu) {
    if (nu >= StudentT::kStudentTNormalNu) return std::exp(-0.5 * x * x) / std::sqrt(2.0 * 3.14159265358979323846);
    const double lc = std::lgamma(0.5 * (nu + 1.0)) - std::lgamma(0.5 * nu) - 0.5 * std::log(nu * 3.14159265358979323846);
    return std::exp(lc - 0.5 * (nu + 1.0) * std::log1p(x * x / nu));
}

double refExactUpper(double x, double nu) {
    if (x == std::numeric_limits<double>::infinity()) return 0.0;
    if (x == -std::numeric_limits<double>::infinity()) return 1.0;
    return refHybOneSided(x, nu);
}
double refExactLower(double x, double nu) { return refExactUpper(-x, nu); }

double refExactPValue(const double y[3], const double s[3], const double nu[3], double* t_out) {
    const double union_p = refHybridPValue(y, s, nu, t_out);
    if (!(std::isfinite(union_p) && union_p < kGfArcJumpExactGate)) return union_p;
    bool use[3];
    for (int k = 0; k < 3; ++k)
        use[k] = std::isfinite(s[k]) && s[k] > 0.0 && std::isfinite(y[k]) && std::isfinite(nu[k]);
    if (use[2]) return union_p;
    const double T = gfArcJumpJointStat(gps(), y, s);
    const auto& grid = refJointGrid();
    std::vector<std::array<double, 3>> pairs(grid.size());
    for (std::size_t g = 0; g < grid.size(); ++g) {
        const double a0 = use[0] ? grid[g][0] / s[0] : 0.0;
        const double a1 = use[1] ? grid[g][1] / s[1] : 0.0;
        pairs[g] = {a0, a1, a0 * a0 + a1 * a1};
    }
    const std::size_t K = std::min(kGfArcJumpExactPairs, pairs.size());
    std::nth_element(pairs.begin(), pairs.begin() + static_cast<std::ptrdiff_t>(K) - 1, pairs.end(),
                     [](const auto& a, const auto& b) { return a[2] < b[2]; });
    pairs.resize(K);
    const double inf = std::numeric_limits<double>::infinity();
    if (use[0] != use[1]) {
        const int k = use[0] ? 0 : 1;
        double lo = -inf, hi = inf;
        for (const auto& q : pairs) {
            const double a = q[static_cast<std::size_t>(k)], b = T + q[2];
            if (a > 0.0) hi = std::min(hi, b / (2.0 * a));
            else if (a < 0.0) lo = std::max(lo, b / (2.0 * a));
            else if (!(b > 0.0)) return 1.0;
        }
        if (!(hi > lo)) return 1.0;
        return std::min(1.0, refExactUpper(hi, nu[k]) + refExactLower(lo, nu[k]));
    }
    const double pi = 3.14159265358979323846;
    double p = 0.0;
    for (int i = 0; i < kGfArcJumpExactNodes; ++i) {
        const double th = -0.5 * pi + (i + 0.5) * pi / kGfArcJumpExactNodes;
        const double z0 = std::tan(th), sec = 1.0 / std::cos(th);
        double lo = -inf, hi = inf;
        bool open = true;
        for (const auto& q : pairs) {
            const double b = T + q[2] - 2.0 * q[0] * z0;
            if (q[1] > 0.0) hi = std::min(hi, b / (2.0 * q[1]));
            else if (q[1] < 0.0) lo = std::max(lo, b / (2.0 * q[1]));
            else if (!(b > 0.0)) { open = false; break; }
        }
        const double outside = open && hi > lo ? refExactUpper(hi, nu[1]) + refExactLower(lo, nu[1]) : 1.0;
        p += refExactDensity(z0, nu[0]) * sec * sec * outside;
    }
    p *= pi / kGfArcJumpExactNodes;
    return std::clamp(p, 0.0, 1.0);
}

// ---- The grids -----------------------------------------------------------------------------------------------------

const std::vector<double>& nuGrid() {
    static const std::vector<double> v = {1.0,  1.25, 1.5,  2.0,   2.5,    3.0,    3.7,   4.0,     5.0,    6.0,
                                          7.3,  8.0,  10.0, 12.5,  16.0,   20.0,   30.0,  47.5,    64.0,   100.0,
                                          250., 1e3,  1e4,  1e5,   999999.0, 1e6, 2e6};
    return v;
}

}  // namespace

TEST(GfExactNormIdentity, StudentTailsAreTheSameDoubles) {
    std::vector<double> xs = {0.0, -0.0, 1e-300, 1e-12, 1e-6, -1e-3, 0.01, 0.1, -0.25, 0.5, 0.6745, 1.0, -1.5, 1.96,
                              2.0, 2.576, 3.0, -4.0, 5.0, 7.5, 10.0, 31.6, 100.0, 1e4, 1e8,
                              std::numeric_limits<double>::infinity()};
    for (int i = 1; i <= 200; ++i) xs.push_back(0.037 * i * i / 10.0);
    int compared = 0;
    for (const double nu : nuGrid()) {
        const double norm = StudentT::tailLogNorm(nu);
        for (const double x : xs) {
            const double ref = refTwoSidedTail(x, nu);
            EXPECT_EQ(bitsOf(StudentT::twoSidedTail(x, nu)), bitsOf(ref)) << "x " << x << " nu " << nu;
            EXPECT_EQ(bitsOf(StudentT::twoSidedTail(x, nu, norm)), bitsOf(ref)) << "x " << x << " nu " << nu;
            ++compared;
        }
    }
    EXPECT_GT(compared, 6000);
}

TEST(GfExactNormIdentity, QuantilesAreTheSameDoubles) {
    // twoSidedQuantile bisects on twoSidedTail: the same tails give the same bisection.
    for (const double nu : nuGrid()) {
        for (const double p2 : {0.5, 0.1, 0.05, 0.01, 0.001}) {
            double lo = 0.0, hi = 1.0;
            while (refTwoSidedTail(hi, nu) > p2 && hi < 1.0e12) hi *= 2.0;
            for (int i = 0; i < 200 && hi - lo > 1.0e-12 * hi; ++i) {
                const double mid = 0.5 * (lo + hi);
                (refTwoSidedTail(mid, nu) > p2 ? lo : hi) = mid;
            }
            EXPECT_EQ(bitsOf(StudentT::twoSidedQuantile(p2, nu)), bitsOf(0.5 * (lo + hi))) << p2 << " " << nu;
        }
    }
}

TEST(GfExactNormIdentity, TheL1L2StepsAreTheFormerTableToTheBit) {
    // The one table of before 2026-12-22 (refJointGrid), which the receiver's armed jump test reads as well.
    const auto& ref = refJointGrid();
    const auto& now = gps().rows;
    ASSERT_EQ(now.size(), ref.size());
    for (std::size_t g = 0; g < ref.size(); ++g)
        for (std::size_t k = 0; k < 5; ++k) ASSERT_EQ(bitsOf(now[g][k]), bitsOf(ref[g][k])) << g << ", " << k;
}

TEST(GfExactNormIdentity, HybridPValuesAreTheSameDoubles) {
    const double scales[][3] = {{0.009, 0.12, kNaN}, {0.009, kNaN, kNaN}, {kNaN, 0.12, kNaN},
                                {0.01, 0.15, 0.006}, {0.004, 0.30, 0.02}};
    const double nus[][3] = {{8.0, 8.0, 8.0}, {1.0, 3.0, 5.0}, {0.5, 2.5, 40.0}, {1e6, 6.0, 1e6}, {30.0, 1.2, 2e6}};
    int compared = 0;
    for (const auto& s : scales)
        for (const auto& nu : nus)
            for (int a = 0; a < 12; ++a)
                for (int c = 0; c < 10; ++c) {
                    const double ang = 0.5235987755982988 * a;
                    const double r   = 0.4 * c;
                    const double y[3] = {r * std::cos(ang) * (std::isfinite(s[0]) ? s[0] : 1.0),
                                         r * std::sin(ang) * (std::isfinite(s[1]) ? s[1] : 1.0),
                                         0.3 * r * (std::isfinite(s[2]) ? s[2] : 1.0)};
                    double t_ref = kNaN, t_new = kNaN;
                    const double ref = refHybridPValue(y, s, nu, &t_ref);
                    EXPECT_EQ(bitsOf(gfArcJumpHybridPValue(gps(), y, s, nu, &t_new)), bitsOf(ref));
                    EXPECT_EQ(bitsOf(t_new), bitsOf(t_ref));
                    ++compared;
                }
    EXPECT_EQ(compared, 3000);
}

TEST(GfExactNormIdentity, ExactPValuesAreTheSameDoubles) {
    // GF and MW scales of the user's units; one-term and two-term cases; directions round the plane and step sizes
    // across the gate, so that many reach the quadrature.
    const double scales[][3] = {{0.009, 0.12, kNaN}, {0.006, 0.20, kNaN}, {0.009, kNaN, kNaN}, {kNaN, 0.12, kNaN}};
    const double nus[][3]    = {{8.0, 8.0, kNaN}, {2.5, 13.0, kNaN}, {1.0, 1e6, kNaN}, {1e6, 4.0, kNaN}};
    int compared = 0, quadrature = 0;
    for (const auto& s : scales)
        for (const auto& nu : nus)
            for (int a = 0; a < 6; ++a)
                for (const double c : {2.0, 3.5, 5.0, 8.0}) {
                    const double ang = 1.0471975511965976 * a + 0.2;
                    const double y[3] = {std::isfinite(s[0]) ? c * std::cos(ang) * s[0] : kNaN,
                                         std::isfinite(s[1]) ? c * std::sin(ang) * s[1] : kNaN, kNaN};
                    double t_ref = kNaN, t_new = kNaN;
                    const double ref = refExactPValue(y, s, nu, &t_ref);
                    const double got = gfArcJumpExactPValue(gps(), y, s, nu, &t_new);
                    EXPECT_EQ(bitsOf(got), bitsOf(ref)) << "c " << c << " a " << a << " p " << ref;
                    EXPECT_EQ(bitsOf(t_new), bitsOf(t_ref));
                    ++compared;
                    if (std::isfinite(ref) && refHybridPValue(y, s, nu, nullptr) < kGfArcJumpExactGate) ++quadrature;
                }
    EXPECT_EQ(compared, 384);
    EXPECT_GE(quadrature, 80) << "too few cases reached the exact law";   // about 130 do
}
