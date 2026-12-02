/**
 * @file FixingGateForms.cpp
 * @brief The fixing-gate forms in the scale of the quantity they test.  See FixingGateForms.hpp.
 */

#include "filter/FixingGateForms.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>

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

} // namespace GnssProcessor
