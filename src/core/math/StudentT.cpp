/**
 * @file StudentT.cpp
 * @brief Student's t distribution (see math/StudentT.hpp).
 */

#include "math/StudentT.hpp"

#include <algorithm>
#include <cmath>

namespace GnssProcessor {
namespace StudentT {

namespace {

constexpr double kTiny = 1.0e-300;

/// The continued fraction of the incomplete beta function (modified Lentz).
double betaContinuedFraction(double a, double b, double x) {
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

/// The regularized incomplete beta function I_x(a, b).
double incompleteBeta(double a, double b, double x) {
    if (x <= 0.0) return 0.0;
    if (x >= 1.0) return 1.0;
    const double bt = std::exp(std::lgamma(a + b) - std::lgamma(a) - std::lgamma(b) + a * std::log(x) +
                               b * std::log(1.0 - x));
    if (x < (a + 1.0) / (a + b + 2.0)) return bt * betaContinuedFraction(a, b, x) / a;
    return 1.0 - bt * betaContinuedFraction(b, a, 1.0 - x) / b;
}

}  // namespace

double twoSidedTail(double x, double nu) {
    x = std::abs(x);
    if (nu >= kStudentTNormalNu) return std::erfc(x / std::sqrt(2.0));
    return incompleteBeta(0.5 * nu, 0.5, nu / (nu + x * x));
}

double twoSidedQuantile(double p2, double nu) {
    double lo = 0.0, hi = 1.0;
    while (twoSidedTail(hi, nu) > p2 && hi < 1.0e12) hi *= 2.0;
    for (int i = 0; i < 200 && hi - lo > 1.0e-12 * hi; ++i) {
        const double mid = 0.5 * (lo + hi);
        (twoSidedTail(mid, nu) > p2 ? lo : hi) = mid;
    }
    return 0.5 * (lo + hi);
}

double criticalOverMedian(double alpha, double nu) {
    return twoSidedQuantile(alpha, nu) / twoSidedQuantile(0.5, nu);
}

double nuFromQuantileRatio(double ratio, double p2_fit) {
    const auto r = [&](double nu) { return twoSidedQuantile(p2_fit, nu) / twoSidedQuantile(0.5, nu); };
    if (!(ratio > r(kStudentTNormalNu))) return kStudentTNormalNu;
    if (ratio >= r(kStudentTMinNu)) return kStudentTMinNu;
    double lo = std::log(kStudentTMinNu), hi = std::log(kStudentTNormalNu);   // r falls as nu rises
    for (int i = 0; i < 60; ++i) {
        const double mid = 0.5 * (lo + hi);
        (r(std::exp(mid)) > ratio ? lo : hi) = mid;
    }
    return std::exp(0.5 * (lo + hi));
}

}  // namespace StudentT
}  // namespace GnssProcessor
