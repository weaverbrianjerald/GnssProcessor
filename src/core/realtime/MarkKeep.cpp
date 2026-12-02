/**
 * @file MarkKeep.cpp
 * @brief The keep-or-refuse decision for a single-satellite mark (card SMK).
 */
#include "realtime/MarkKeep.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <utility>

namespace GnssProcessor {

namespace {

double median(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    const std::size_t n = v.size();
    return (n % 2 == 1) ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

/// Continued fraction of the regularized incomplete beta function (modified Lentz).
double betaContinuedFraction(double a, double b, double x) {
    constexpr double tiny = 1e-300;
    const double qab = a + b, qap = a + 1.0, qam = a - 1.0;
    double c = 1.0;
    double d = 1.0 - qab * x / qap;
    d = 1.0 / (std::abs(d) < tiny ? tiny : d);
    double h = d;
    for (int m = 1; m < 300; ++m) {
        const int m2 = 2 * m;
        double aa = m * (b - m) * x / ((qam + m2) * (a + m2));
        d = 1.0 + aa * d;  d = 1.0 / (std::abs(d) < tiny ? tiny : d);
        c = 1.0 + aa / c;  c = std::abs(c) < tiny ? tiny : c;
        h *= d * c;
        aa = -(a + m) * (qab + m) * x / ((a + m2) * (qap + m2));
        d = 1.0 + aa * d;  d = 1.0 / (std::abs(d) < tiny ? tiny : d);
        c = 1.0 + aa / c;  c = std::abs(c) < tiny ? tiny : c;
        const double del = d * c;
        h *= del;
        if (std::abs(del - 1.0) < 1e-15) break;
    }
    return h;
}

/// The regularized incomplete beta function I_x(a, b).
double regularizedBeta(double a, double b, double x) {
    if (x <= 0.0) return 0.0;
    if (x >= 1.0) return 1.0;
    const double front = std::exp(std::lgamma(a + b) - std::lgamma(a) - std::lgamma(b)
                                  + a * std::log(x) + b * std::log(1.0 - x));
    return x < (a + 1.0) / (a + b + 2.0) ? front * betaContinuedFraction(a, b, x) / a
                                         : 1.0 - front * betaContinuedFraction(b, a, 1.0 - x) / b;
}

/// P(T > t) for Student's t with nu degrees of freedom, t >= 0.
double studentUpperTail(double t, double nu) {
    return 0.5 * regularizedBeta(0.5 * nu, 0.5, nu / (nu + t * t));
}

} // namespace

double studentUpperQuantile(double p, double nu) {
    if (!(p > 0.0) || !(nu > 0.0)) return std::numeric_limits<double>::infinity();
    if (p >= 0.5) return 0.0;
    double lo = 0.0, hi = 1e4;
    for (int i = 0; i < 200 && hi - lo > 1e-12 * std::max(1.0, hi); ++i) {
        const double mid = 0.5 * (lo + hi);
        if (studentUpperTail(mid, nu) > p) lo = mid;
        else                               hi = mid;
    }
    return 0.5 * (lo + hi);
}

double markKeepMultiplier(int n_ref, int n_tested, double alpha) {
    // The asymptotic variance of the robust scale is 1.3604 sigma^2 / n: as a chi-square scale
    // it carries nu = n / (2 x 1.3604) degrees of freedom.  The median adds pi / (2 n) to the
    // variance of the tested satellite's departure from it.
    constexpr double kMadVarianceFactor = 1.3604;
    const double nu = static_cast<double>(n_ref) / (2.0 * kMadVarianceFactor);
    const double p  = alpha / (2.0 * std::max(n_tested, 1));
    constexpr double kPi = 3.14159265358979323846;
    return studentUpperQuantile(p, nu) * std::sqrt(1.0 + kPi / (2.0 * n_ref));
}

std::vector<MarkKeepVerdict> decideMarkKeep(const std::vector<MarkKeepSample>& samples,
                                            double alpha, int min_sats) {
    std::set<std::string> all_sats, marked_sats;
    for (const auto& s : samples) {
        all_sats.insert(s.sat);
        if (s.marked) marked_sats.insert(s.sat);
    }
    std::vector<MarkKeepVerdict> out;
    if (marked_sats.empty()) return out;

    const bool datum_wide = marked_sats.size() >= 2 && 2 * marked_sats.size() >= all_sats.size();

    // The reference of each (constellation, signal): the unmarked satellites' steps.
    using Group = std::pair<char, std::string>;
    std::map<Group, std::vector<double>> ref;
    for (const auto& s : samples)
        if (!marked_sats.count(s.sat) && s.has_step) ref[{s.constellation, s.signal}].push_back(s.step_m);
    // Per group the median, the robust sigma (1.4826 x median absolute deviation, metres) and
    // the size; a group with too few steps or a zero spread has no scale and is left out.
    struct Scale { double median; double sigma; int n; };
    std::map<Group, Scale> scale;
    for (const auto& [g, v] : ref) {
        if (static_cast<int>(v.size()) < min_sats) continue;
        const double m = median(v);
        std::vector<double> dev;
        dev.reserve(v.size());
        for (double x : v) dev.push_back(std::abs(x - m));
        const double sigma = 1.4826 * median(dev);
        if (!(sigma > 0.0)) continue;   // zero spread: no scale, no test
        scale[g] = { m, sigma, static_cast<int>(v.size()) };
    }

    for (const auto& sat : marked_sats) {
        MarkKeepVerdict v;
        v.sat = sat;
        int rank = 0;   // the first refusal in the enum order wins
        auto refuse = [&](MarkKeepRefusal why) {
            const int r = static_cast<int>(why);
            if (rank == 0 || r < rank) { rank = r; v.why = why; }
        };
        if (datum_wide) refuse(MarkKeepRefusal::DatumWide);

        // The signals this satellite is tested on (the per-satellite probability is split over them).
        std::vector<const MarkKeepSample*> tested;
        for (const auto& s : samples) {
            if (s.sat != sat) continue;
            if (s.marked && !s.settled) { refuse(MarkKeepRefusal::Unsettled); continue; }
            if (!s.has_step) { refuse(MarkKeepRefusal::NoHistory); continue; }
            if (!scale.count({s.constellation, s.signal})) { refuse(MarkKeepRefusal::NoScale); continue; }
            if (!(s.wavelength_m > 0.0)) { refuse(MarkKeepRefusal::OverBound); continue; }
            tested.push_back(&s);
        }
        const int n_tested = static_cast<int>(tested.size());
        for (const MarkKeepSample* s : tested) {
            const Scale& g = scale[{s->constellation, s->signal}];
            const double k     = markKeepMultiplier(g.n, n_tested, alpha);
            const double r     = std::abs(s->step_m - g.median) / s->wavelength_m;
            const double bound = k * g.sigma / s->wavelength_m;
            if (r >= v.residual_cyc) { v.residual_cyc = r; v.bound_cyc = bound; v.multiplier = k; v.n_ref = g.n; }
            if (bound >= kMarkKeepMaxBoundCycles) refuse(MarkKeepRefusal::NoPower);
            else if (r > bound)                   refuse(MarkKeepRefusal::OverBound);
        }
        v.keep = (rank == 0);
        out.push_back(v);
    }
    return out;
}

const char* markKeepRefusalName(MarkKeepRefusal r) {
    switch (r) {
        case MarkKeepRefusal::None:          return "none";
        case MarkKeepRefusal::DatumWide:     return "datum_wide";
        case MarkKeepRefusal::Unsettled:     return "unsettled";
        case MarkKeepRefusal::NoHistory:     return "no_history";
        case MarkKeepRefusal::NoScale:       return "no_scale";
        case MarkKeepRefusal::NoPower:       return "no_power";
        case MarkKeepRefusal::OverBound:     return "over_bound";
    }
    return "none";
}

} // namespace GnssProcessor
