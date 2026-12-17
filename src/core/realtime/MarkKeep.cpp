/**
 * @file MarkKeep.cpp
 * @brief The keep-or-refuse decision for a single-satellite mark (card SMK).
 */
#include "realtime/MarkKeep.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <tuple>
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

namespace {

/// The robust centre and scale of a reference group: median, 1.4826 x median absolute deviation, size.
struct RobustScale { double median; double sigma; int n; };

/// The group's scale; empty with fewer than @p min_sats values or a zero spread (no test).
std::optional<RobustScale> robustScale(const std::vector<double>& v, int min_sats) {
    if (static_cast<int>(v.size()) < min_sats) return std::nullopt;
    const double m = median(v);
    std::vector<double> dev;
    dev.reserve(v.size());
    for (double x : v) dev.push_back(std::abs(x - m));
    const double sigma = 1.4826 * median(dev);
    if (!(sigma > 0.0)) return std::nullopt;
    return RobustScale{ m, sigma, static_cast<int>(v.size()) };
}

/// The ionosphere-free coefficients of a signal pair, from its wavelengths (f proportional to 1 / lambda).
struct IonoFreePair {
    double a1;          ///< f1^2 / (f1^2 - f2^2)
    double a2;          ///< 1 - a1
    double mu2;         ///< (f1 / f2)^2
    double lambda_nl;   ///< c / (f1 + f2) (m)
};

IonoFreePair ionoFreePair(double lambda1, double lambda2) {
    const double l1s = lambda1 * lambda1, l2s = lambda2 * lambda2;
    const double a1 = l2s / (l2s - l1s);
    return { a1, 1.0 - a1, l2s / l1s, lambda1 * lambda2 / (lambda1 + lambda2) };
}

/// kj of an extra signal j: the weight of (s1 - s2) in its residual s_j - s1 + kj (s1 - s2).
double extraWeight(const IonoFreePair& p, double lambda1, double lambda_j) {
    const double mu_j = (lambda_j * lambda_j) / (lambda1 * lambda1);
    return (1.0 - mu_j) / (1.0 - p.mu2);
}

/// A sample with a step and a wavelength: one the ionosphere-free quantities can use.
bool usable(const MarkKeepSample& s) { return s.has_step && s.wavelength_m > 0.0; }

/// Each satellite's signals, highest frequency (shortest wavelength) first: the first two are its pair.
using SatSignals = std::map<std::string, std::vector<const MarkKeepSample*>>;

SatSignals signalsBySatellite(const std::vector<MarkKeepSample>& samples) {
    SatSignals of;
    for (const auto& s : samples) of[s.sat].push_back(&s);
    for (auto& [sat, v] : of)
        std::stable_sort(v.begin(), v.end(), [](const MarkKeepSample* a, const MarkKeepSample* b) {
            return a->wavelength_m < b->wavelength_m;
        });
    return of;
}

/// The value of the ionosphere-free step of a pair, and of an extra signal's residual.
double ionoFreeStep(const IonoFreePair& c, const MarkKeepSample& p1, const MarkKeepSample& p2) {
    return c.a1 * p1.step_m + c.a2 * p2.step_m;
}
double extraResidual(double kj, const MarkKeepSample& p1, const MarkKeepSample& p2, const MarkKeepSample& e) {
    return e.step_m - p1.step_m + kj * (p1.step_m - p2.step_m);
}

/// The references of the ionosphere-free form, over the unmarked satellites.
struct IonoFreeReferences {
    using Group    = std::pair<char, std::string>;                                 // (constellation, signal)
    using PairKey  = std::tuple<char, std::string, std::string>;                  // (constellation, signal 1, signal 2)
    using ExtraKey = std::tuple<char, std::string, std::string, std::string>;     // ... and the extra signal
    std::map<Group, std::vector<double>>    per_signal;   ///< steps per signal (the wide-lane medians)
    std::map<PairKey, std::vector<double>>  pair;         ///< ionosphere-free steps per pair
    std::map<ExtraKey, std::vector<double>> extra;        ///< extra signals' residuals per pair and signal
};

IonoFreeReferences ionoFreeReferences(const std::vector<MarkKeepSample>& samples, const SatSignals& of,
                                      const std::set<std::string>& marked) {
    IonoFreeReferences ref;
    for (const auto& s : samples)
        if (!marked.count(s.sat) && s.has_step) ref.per_signal[{ s.constellation, s.signal }].push_back(s.step_m);
    for (const auto& [sat, v] : of) {
        if (marked.count(sat) || v.size() < 2 || !usable(*v[0]) || !usable(*v[1])) continue;
        const MarkKeepSample& p1 = *v[0];
        const MarkKeepSample& p2 = *v[1];
        const IonoFreePair c = ionoFreePair(p1.wavelength_m, p2.wavelength_m);
        ref.pair[{ p1.constellation, p1.signal, p2.signal }].push_back(ionoFreeStep(c, p1, p2));
        for (std::size_t j = 2; j < v.size(); ++j) {
            if (!usable(*v[j])) continue;
            const double kj = extraWeight(c, p1.wavelength_m, v[j]->wavelength_m);
            ref.extra[{ p1.constellation, p1.signal, p2.signal, v[j]->signal }].push_back(extraResidual(kj, p1, p2, *v[j]));
        }
    }
    return ref;
}

/// The first refusal met, in the order of MarkKeepRefusal.
struct FirstRefusal {
    MarkKeepRefusal why{ MarkKeepRefusal::None };
    void operator()(MarkKeepRefusal r) {
        if (why == MarkKeepRefusal::None || static_cast<int>(r) < static_cast<int>(why)) why = r;
    }
};

/// One quantity a marked satellite is tested on: its pair's ionosphere-free step, or an extra signal's residual.
struct IonoFreeQuantity {
    RobustScale group;      ///< the unmarked satellites' scale of the same quantity
    double      value;      ///< the satellite's own value (m)
    double      floor_m;    ///< kMarkKeepFloorSigmas sigmas of its row (m); 0 when a sigma is unknown
    double      no_power_m; ///< half a narrow-lane cycle (pair) or half the extra signal's wavelength (m)
    bool        pair;       ///< the pair's ionosphere-free step
};

/// The quantities of a marked satellite with a pair whose two steps are usable; a group without a scale is refused.
std::vector<IonoFreeQuantity> ionoFreeQuantities(const std::vector<const MarkKeepSample*>& sigs,
                                                 const IonoFreeReferences& ref, int min_sats, FirstRefusal& refuse) {
    const MarkKeepSample& p1 = *sigs[0];
    const MarkKeepSample& p2 = *sigs[1];
    const IonoFreePair c = ionoFreePair(p1.wavelength_m, p2.wavelength_m);
    const char con = p1.constellation;
    auto sq = [](double x) { return x * x; };
    std::vector<IonoFreeQuantity> out;
    const auto pg = ref.pair.find({ con, p1.signal, p2.signal });
    const auto ps = pg == ref.pair.end() ? std::nullopt : robustScale(pg->second, min_sats);
    if (!ps) refuse(MarkKeepRefusal::NoScale);
    else {
        const bool known = p1.phase_sigma_m > 0.0 && p2.phase_sigma_m > 0.0;
        const double row = std::sqrt(sq(c.a1 * p1.phase_sigma_m) + sq(c.a2 * p2.phase_sigma_m));
        out.push_back({ *ps, ionoFreeStep(c, p1, p2), known ? kMarkKeepFloorSigmas * row : 0.0, 0.5 * c.lambda_nl, true });
    }
    for (std::size_t j = 2; j < sigs.size(); ++j) {
        const MarkKeepSample& e = *sigs[j];
        if (!usable(e)) continue;   // refused by the caller as no history
        const auto eg = ref.extra.find({ con, p1.signal, p2.signal, e.signal });
        const auto es = eg == ref.extra.end() ? std::nullopt : robustScale(eg->second, min_sats);
        if (!es) { refuse(MarkKeepRefusal::NoScale); continue; }
        const double kj = extraWeight(c, p1.wavelength_m, e.wavelength_m);
        const bool known = e.phase_sigma_m > 0.0 && p1.phase_sigma_m > 0.0 && p2.phase_sigma_m > 0.0;
        const double row = std::sqrt(sq(e.phase_sigma_m) + sq((kj - 1.0) * p1.phase_sigma_m) + sq(kj * p2.phase_sigma_m));
        out.push_back({ *es, extraResidual(kj, p1, p2, e), known ? kMarkKeepFloorSigmas * row : 0.0, 0.5 * e.wavelength_m, false });
    }
    return out;
}

/// The verdict of a marked satellite with two or more phase signals.
MarkKeepVerdict decideIonoFreeSatellite(const std::string& sat, const std::vector<const MarkKeepSample*>& sigs,
                                        const IonoFreeReferences& ref, bool datum_wide, double alpha, int min_sats) {
    MarkKeepVerdict v;
    v.sat = sat;
    FirstRefusal refuse;
    if (datum_wide) refuse(MarkKeepRefusal::DatumWide);
    for (const MarkKeepSample* s : sigs) {
        if (s->marked && !s->settled)      refuse(MarkKeepRefusal::Unsettled);
        else if (!s->has_step)             refuse(MarkKeepRefusal::NoHistory);
        else if (!(s->wavelength_m > 0.0)) refuse(MarkKeepRefusal::OverBound);
    }
    const MarkKeepSample& p1 = *sigs[0];
    const MarkKeepSample& p2 = *sigs[1];
    if (usable(p1) && usable(p2)) {
        // 1. The ionosphere-free step (and each extra signal's residual): over the bound and the floor.
        const std::vector<IonoFreeQuantity> q = ionoFreeQuantities(sigs, ref, min_sats, refuse);
        const IonoFreePair c = ionoFreePair(p1.wavelength_m, p2.wavelength_m);
        bool under_floor = false;
        for (const IonoFreeQuantity& t : q) {
            const double k     = markKeepMultiplier(t.group.n, static_cast<int>(q.size()), alpha);
            const double r     = std::abs(t.value - t.group.median);
            const double bound = k * t.group.sigma;
            if (t.pair) {
                v.iono_free = true;
                v.residual_m = r;  v.bound_m = bound;  v.floor_m = t.floor_m;
                v.residual_cyc = r / c.lambda_nl;  v.bound_cyc = bound / c.lambda_nl;
                v.multiplier = k;  v.n_ref = t.group.n;
            }
            if (bound >= t.no_power_m) refuse(MarkKeepRefusal::NoPower);
            else if (r > bound) {
                if (r > t.floor_m) refuse(MarkKeepRefusal::OverBound);
                else               under_floor = true;
            }
        }
        // 2. The wide-lane step against the per-signal medians of the unmarked satellites.
        const auto m1 = ref.per_signal.find({ p1.constellation, p1.signal });
        const auto m2 = ref.per_signal.find({ p2.constellation, p2.signal });
        if (m1 == ref.per_signal.end() || m2 == ref.per_signal.end()) refuse(MarkKeepRefusal::NoScale);
        else {
            v.wide_lane_cyc = (p1.step_m - median(m1->second)) / p1.wavelength_m
                            - (p2.step_m - median(m2->second)) / p2.wavelength_m;
            if (std::abs(v.wide_lane_cyc) > kMarkKeepWideLaneLineCyc) refuse(MarkKeepRefusal::WideLane);
        }
        v.under_floor = under_floor;
    }
    v.why = refuse.why;
    v.keep = refuse.why == MarkKeepRefusal::None;
    v.under_floor = v.keep && v.under_floor;
    return v;
}

}  // namespace

std::vector<MarkKeepVerdict> decideMarkKeepIonoFree(const std::vector<MarkKeepSample>& samples,
                                                    double alpha, int min_sats) {
    std::set<std::string> all_sats, marked_sats;
    for (const auto& s : samples) {
        all_sats.insert(s.sat);
        if (s.marked) marked_sats.insert(s.sat);
    }
    std::vector<MarkKeepVerdict> out;
    if (marked_sats.empty()) return out;
    const bool datum_wide = marked_sats.size() >= 2 && 2 * marked_sats.size() >= all_sats.size();
    const SatSignals of = signalsBySatellite(samples);
    const IonoFreeReferences ref = ionoFreeReferences(samples, of, marked_sats);

    std::vector<MarkKeepVerdict> per_signal;   // the verdicts of satellites with one phase signal
    for (const auto& sat : marked_sats) {
        const auto& sigs = of.at(sat);
        if (sigs.size() >= 2) {
            out.push_back(decideIonoFreeSatellite(sat, sigs, ref, datum_wide, alpha, min_sats));
            continue;
        }
        if (per_signal.empty()) per_signal = decideMarkKeep(samples, alpha, min_sats);
        for (const auto& pv : per_signal)
            if (pv.sat == sat) out.push_back(pv);
    }
    return out;   // marked_sats is ordered, so the verdicts are sorted by satellite id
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
        case MarkKeepRefusal::WideLane:      return "wide_lane";
    }
    return "none";
}

} // namespace GnssProcessor
