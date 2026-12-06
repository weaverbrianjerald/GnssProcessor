/**
 * @file FixingGateForms.cpp
 * @brief The fixing-gate forms in the scale of the quantity they test.  See FixingGateForms.hpp.
 */

#include "filter/FixingGateForms.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <utility>

namespace GnssProcessor {

double normalUpperQuantile(double p) {
    if (!(p > 0.0)) return std::numeric_limits<double>::infinity();
    if (p >= 0.5) return 0.0;
    // P(Z > z) = erfc(z / sqrt 2) / 2 falls monotonically in z; bisect on [0, 40].
    double lo = 0.0, hi = 40.0;
    while (hi - lo > 1e-12) {
        const double mid = 0.5 * (lo + hi);
        if (0.5 * std::erfc(mid / std::sqrt(2.0)) > p) lo = mid;
        else                                          hi = mid;
    }
    return 0.5 * (lo + hi);
}

namespace {

/// The continued fraction of the incomplete beta function (modified Lentz).
double betaContinuedFraction(double a, double b, double x) {
    constexpr double tiny = 1e-300;
    double c = 1.0, d = 1.0 - (a + b) * x / (a + 1.0);
    if (std::abs(d) < tiny) d = tiny;
    d = 1.0 / d;
    double h = d;
    for (int m = 1; m <= 500; ++m) {
        const double m2 = 2.0 * m;
        double aa = m * (b - m) * x / ((a + m2 - 1.0) * (a + m2));
        d = 1.0 + aa * d; if (std::abs(d) < tiny) d = tiny;
        c = 1.0 + aa / c; if (std::abs(c) < tiny) c = tiny;
        d = 1.0 / d; h *= d * c;
        aa = -(a + m) * (a + b + m) * x / ((a + m2) * (a + m2 + 1.0));
        d = 1.0 + aa * d; if (std::abs(d) < tiny) d = tiny;
        c = 1.0 + aa / c; if (std::abs(c) < tiny) c = tiny;
        d = 1.0 / d;
        const double del = d * c;
        h *= del;
        if (std::abs(del - 1.0) < 1e-15) break;
    }
    return h;
}

/// The regularized incomplete beta function I_x(a, b).
double incompleteBeta(double a, double b, double x) {
    if (x <= 0.0) return 0.0;
    if (x >= 1.0) return 1.0;
    const double ln_front = std::lgamma(a + b) - std::lgamma(a) - std::lgamma(b) + a * std::log(x) + b * std::log1p(-x);
    if (x < (a + 1.0) / (a + b + 2.0)) return std::exp(ln_front) * betaContinuedFraction(a, b, x) / a;
    return 1.0 - std::exp(ln_front) * betaContinuedFraction(b, a, 1.0 - x) / b;
}

} // namespace

double studentUpperQuantile(double p, int nu) {
    if (!(p > 0.0) || nu < 1) return std::numeric_limits<double>::infinity();
    if (p >= 0.5) return 0.0;
    const double v = static_cast<double>(nu);
    const auto tail = [&](double t) { return 0.5 * incompleteBeta(0.5 * v, 0.5, v / (v + t * t)); };
    double lo = 0.0, hi = 1.0;
    while (tail(hi) > p && hi < 1e12) hi *= 2.0;
    while (hi - lo > 1e-10 * std::max(1.0, hi)) {
        const double mid = 0.5 * (lo + hi);
        if (tail(mid) > p) lo = mid;
        else               hi = mid;
    }
    return 0.5 * (lo + hi);
}

PairSettleTest testPairsSettled(const std::vector<double>& y, const std::vector<double>& q,
                                const std::vector<double>& y0, const std::vector<double>& q0,
                                const std::vector<bool>& has_run, double alpha) {
    PairSettleTest out;
    const std::size_t n = std::min({ y.size(), q.size(), y0.size(), q0.size(), has_run.size() });
    std::vector<std::pair<int, double>> stats;
    for (std::size_t k = 0; k < n; ++k) {
        if (!(q[k] > kPairNewArcSigmaCyc * kPairNewArcSigmaCyc)) continue;   // held already: not a new arc
        const double dv = has_run[k] ? q0[k] - q[k] : 0.0;
        if (!has_run[k] || !(dv > 0.0) || !std::isfinite(dv)) {
            ++out.unmeasured;
            continue;
        }
        stats.emplace_back(static_cast<int>(k), (y[k] - y0[k]) / std::sqrt(dv));
    }
    out.measured = static_cast<int>(stats.size());
    if (out.measured > 0) {
        out.threshold = normalUpperQuantile(alpha / (2.0 * out.measured));
        for (const auto& [k, s] : stats)
            if (std::abs(s) > out.max_stat) { out.max_stat = std::abs(s); out.worst = k; }
    }
    out.refuse = out.unmeasured > 0 || (out.measured > 0 && out.max_stat > out.threshold);
    return out;
}

namespace {

/// A new arc of a call: not yet held under the pseudo-observation, with a finite fraction.
bool isNewArc(double frac, double sigma) { return sigma > kPairNewArcSigmaCyc && std::isfinite(frac); }

/// The new arcs of one pivot group.
int newArcCount(const PairGroup& g) {
    int n = 0;
    for (std::size_t k = 0; k < g.frac.size() && k < g.sigma.size(); ++k)
        if (isNewArc(g.frac[k], g.sigma[k])) ++n;
    return n;
}

/// A common-fraction statistic over its threshold; 0 where no test was made.
double shareOfThreshold(const PairCommonTest& t) { return t.threshold > 0.0 ? t.stat / t.threshold : 0.0; }

} // namespace

PairCommonTest testPairsCommonFraction(const std::vector<double>& frac, const std::vector<double>& sigma,
                                       double alpha) {
    PairCommonTest out;
    std::vector<double> f;
    const std::size_t n = std::min(frac.size(), sigma.size());
    for (std::size_t k = 0; k < n; ++k)
        if (isNewArc(frac[k], sigma[k])) f.push_back(frac[k]);
    out.n = static_cast<int>(f.size());
    if (out.n < kPairCommonMinArcs) return out;
    double mean = 0.0;
    for (double x : f) mean += x;
    mean /= out.n;
    double ss = 0.0;
    for (double x : f) ss += (x - mean) * (x - mean);
    const double sd = std::sqrt(ss / (out.n - 1));
    out.threshold = studentUpperQuantile(alpha / 2.0, out.n - 1);
    out.stat = sd > 0.0 ? std::abs(mean) / (sd / std::sqrt(static_cast<double>(out.n)))
                        : (mean != 0.0 ? std::numeric_limits<double>::infinity() : 0.0);
    out.refuse = out.stat > out.threshold;
    return out;
}

PairSmallCallTest testPairsSmallCallOdds(const std::vector<double>& frac, const std::vector<double>& sigma) {
    PairSmallCallTest out;
    const std::size_t n = std::min(frac.size(), sigma.size());
    out.min_log_odds = std::numeric_limits<double>::infinity();
    for (std::size_t k = 0; k < n; ++k) {
        if (!isNewArc(frac[k], sigma[k])) continue;
        ++out.n;
        const double lo = (1.0 - 2.0 * std::abs(frac[k])) / (2.0 * sigma[k] * sigma[k]);
        out.min_log_odds = std::min(out.min_log_odds, lo);
    }
    out.applies = out.n > 0 && out.n < kPairCommonMinArcs;
    out.refuse  = out.applies && out.min_log_odds < kPairSmallCallMinLogOdds;
    if (out.n == 0) out.min_log_odds = 0.0;
    return out;
}

std::vector<PairGroup> groupPairsByPivot(const std::vector<double>& frac, const std::vector<double>& sigma,
                                         const std::vector<PairPivot>& pivot) {
    std::vector<PairGroup> groups;
    const std::size_t n = std::min({ frac.size(), sigma.size(), pivot.size() });
    for (std::size_t k = 0; k < n; ++k) {
        auto g = std::find_if(groups.begin(), groups.end(),
                              [&](const PairGroup& known) { return known.pivot == pivot[k]; });
        if (g == groups.end()) g = groups.insert(groups.end(), PairGroup{ pivot[k], {}, {} });
        g->frac.push_back(frac[k]);
        g->sigma.push_back(sigma[k]);
    }
    return groups;
}

GroupsCommonTest testGroupsCommonFraction(const std::vector<PairGroup>& groups, double alpha) {
    GroupsCommonTest out;
    for (const PairGroup& g : groups)
        if (newArcCount(g) >= kPairCommonMinArcs) ++out.tested;
    const double alpha_group = alpha / std::max(out.tested, 1);
    for (const PairGroup& g : groups) {
        const PairCommonTest t = testPairsCommonFraction(g.frac, g.sigma, alpha_group);
        if (t.refuse) ++out.refused;
        if (out.by_group.empty() || shareOfThreshold(t) > shareOfThreshold(out.worst)) out.worst = t;
        out.by_group.push_back(t);
    }
    out.refuse = out.refused > 0;
    return out;
}

GroupsSmallCallTest testGroupsSmallCallOdds(const std::vector<PairGroup>& groups) {
    GroupsSmallCallTest out;
    for (const PairGroup& g : groups) {
        const PairSmallCallTest t = testPairsSmallCallOdds(g.frac, g.sigma);
        if (t.applies) ++out.tested;
        if (t.refuse) ++out.refused;
        const bool worse = t.applies && (!out.worst.applies || t.min_log_odds < out.worst.min_log_odds);
        if (out.by_group.empty() || worse) out.worst = t;
        out.by_group.push_back(t);
    }
    out.refuse = out.refused > 0;
    return out;
}

double searchLogOdds(double s1, double s2) {
    if (!std::isfinite(s1) || !std::isfinite(s2)) return -std::numeric_limits<double>::infinity();
    return 0.5 * (s2 - s1);
}

ExtraWideLaneCall decideExtraWideLaneCall(const std::vector<double>& e, const std::vector<double>& sigma,
                                          const std::vector<double>& e0, const std::vector<double>& q0,
                                          const std::vector<bool>& has_run, double alpha) {
    ExtraWideLaneCall out;
    const std::size_t n = std::min({ e.size(), sigma.size(), e0.size(), q0.size(), has_run.size() });
    out.n = static_cast<int>(n);
    if (n == 0) return out;
    std::vector<double> frac(n), q(n);
    out.min_log_odds = std::numeric_limits<double>::infinity();
    for (std::size_t k = 0; k < n; ++k) {
        frac[k] = e[k] - std::round(e[k]);
        q[k]    = sigma[k] * sigma[k];
        if (!(sigma[k] > 0.0) || !std::isfinite(e[k])) { out.odds_refuse = true; continue; }
        out.max_fit = std::max(out.max_fit, std::abs(frac[k]) / sigma[k]);
        out.min_log_odds = std::min(out.min_log_odds, (1.0 - 2.0 * std::abs(frac[k])) / (2.0 * q[k]));
    }
    out.fit_refuses    = out.max_fit > normalUpperQuantile(alpha / (2.0 * static_cast<double>(n)));
    out.odds_refuse    = out.odds_refuse || out.min_log_odds < kPairSmallCallMinLogOdds;
    out.settle_refuses = testPairsSettled(e, q, e0, q0, has_run, kPairConditionAlpha).refuse;
    out.common_refuses = testPairsCommonFraction(frac, sigma, kPairConditionAlpha).refuse;
    out.admit = !out.fit_refuses && !out.odds_refuse && !out.settle_refuses && !out.common_refuses;
    return out;
}

PairSigmaTest testPairsBySigma(const std::vector<double>& frac, const std::vector<double>& sigma,
                               double scale, double alpha_call) {
    PairSigmaTest out;
    const int n = static_cast<int>(std::min(frac.size(), sigma.size()));
    if (n == 0) return out;
    out.threshold = normalUpperQuantile(alpha_call / (2.0 * n));
    for (int k = 0; k < n; ++k) {
        const double s = sigma[k];
        if (!(s > 0.0) || !std::isfinite(s)) {
            ++out.no_scale;
            continue;
        }
        const double stat = std::abs(frac[k]) / (scale * s);
        if (out.worst < 0 || stat > out.max_stat) {
            out.max_stat = stat;
            out.worst    = k;
        }
    }
    out.refuse = out.worst >= 0 && out.max_stat > out.threshold;
    return out;
}

bool wlCodeAdmitsBySigma(double w, double sigma_w, double scale, double alpha) {
    if (!std::isfinite(w) || !std::isfinite(sigma_w) || !(sigma_w > 0.0)) return false;
    const double d     = std::abs(w - std::round(w));
    const double reach = normalUpperQuantile(0.5 * alpha) * scale * sigma_w;
    return d <= reach && 1.0 - d >= reach;
}

double wlRoundingFailureProbability(double w, double sigma_w) {
    if (!std::isfinite(w) || !std::isfinite(sigma_w) || !(sigma_w > 0.0)) return 1.0;
    const double d   = w - std::round(w);
    const double two_s2 = 2.0 * sigma_w * sigma_w;
    const int    kmax = static_cast<int>(std::min(200.0, std::max(4.0, std::ceil(6.0 * sigma_w) + 2.0)));
    double s = 0.0;   // the neighbours' posterior weights relative to W0's
    for (int k = 1; k <= kmax; ++k) {
        const double kk = static_cast<double>(k);
        s += std::exp(-(kk * kk - 2.0 * kk * d) / two_s2);   // integer W0 + k
        s += std::exp(-(kk * kk + 2.0 * kk * d) / two_s2);   // integer W0 - k
    }
    return s / (1.0 + s);
}

bool wlCodeAdmitsByRounding(double w, double sigma_w, double alpha) {
    if (!std::isfinite(w) || !std::isfinite(sigma_w) || !(sigma_w > 0.0)) return false;
    return wlRoundingFailureProbability(w, sigma_w) <= alpha;
}

std::string receiverClassWord(const std::string& receiver_type) {
    const auto b = std::find_if_not(receiver_type.begin(), receiver_type.end(),
                                    [](unsigned char c) { return std::isspace(c); });
    const auto e = std::find_if(b, receiver_type.end(),
                                [](unsigned char c) { return std::isspace(c); });
    std::string word(b, e);
    for (char& c : word) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return word;
}

double receiverClassScale(const std::map<std::string, double>& table, const std::string& receiver_type) {
    const std::string cls = receiverClassWord(receiver_type);
    if (cls.empty()) return 0.0;
    for (const auto& [key, value] : table) {
        if (receiverClassWord(key) != cls) continue;
        if (!(value > 0.0) || !std::isfinite(value)) return 0.0;
        return std::max(value, 1.0);
    }
    return 0.0;
}

std::vector<HeldLane> rekeyExtraWideLanes(const std::vector<HeldLane>& held, const std::vector<HeldLane>& wanted) {
    // The held integer of (a, b) on two signals, if any: E(a, b), or -E(b, a).
    const auto lookup = [&held](const std::string& a, const std::string& b, const std::string& lo,
                                const std::string& x, long& out) {
        for (const auto& h : held) {
            if (h.sig_lo != lo || h.sig_x != x) continue;
            if (h.sat_i == a && h.sat_ref == b) { out = h.ewl; return true; }
            if (h.sat_i == b && h.sat_ref == a) { out = -h.ewl; return true; }
        }
        return false;
    };
    std::vector<HeldLane> out;
    for (const auto& w : wanted) {
        bool done = false;
        for (const auto& h : held) {   // a common old reference o: any satellite a held lane is formed against
            if (done || h.sig_lo != w.sig_lo || h.sig_x != w.sig_x) continue;
            const std::string& o = h.sat_ref;
            if (o == w.sat_ref) continue;   // not a change of reference
            long e_io = 0, e_no = 0;
            const bool io = (w.sat_i == o) ? (e_io = 0, true) : lookup(w.sat_i, o, w.sig_lo, w.sig_x, e_io);
            if (io && lookup(w.sat_ref, o, w.sig_lo, w.sig_x, e_no)) {
                HeldLane r = w;
                r.ewl = e_io - e_no;
                r.via_ref = o;
                out.push_back(r);
                done = true;
            }
        }
    }
    return out;
}

double pairIntegerLogOdds(double frac, double sigma) {
    if (!(sigma > 0.0)) return std::numeric_limits<double>::infinity();
    return (1.0 - 2.0 * std::abs(frac)) / (2.0 * sigma * sigma);
}

PairOddsTest testPairsByOdds(const std::vector<double>& frac, const std::vector<double>& sigma,
                             double min_success_rate) {
    PairOddsTest t;
    t.log_level = -std::log(1.0 - min_success_rate);
    t.min_log_odds = std::numeric_limits<double>::infinity();
    for (std::size_t k = 0; k < frac.size() && k < sigma.size(); ++k) {
        const double lo = pairIntegerLogOdds(frac[k], sigma[k]);
        if (lo < t.min_log_odds) {
            t.min_log_odds = lo;
            t.worst = static_cast<int>(k);
        }
    }
    t.refuse = t.worst >= 0 && t.min_log_odds < t.log_level;
    return t;
}

} // namespace GnssProcessor
