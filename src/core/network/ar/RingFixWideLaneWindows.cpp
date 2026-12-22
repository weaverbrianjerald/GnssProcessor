/**
 * @file RingFixWideLaneWindows.cpp
 * @brief The window test of a ring-fix decision's wide lane (network.ring_fix.wl_window_test): one epoch's own lane,
 *        the running sums of an arc, the variance of its mean from windows, and the odds of the decision's pair.
 */

#include "network/ar/RingFixWideLaneWindows.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace GnssProcessor {

namespace {

/// A variance below this (cycles^2) stands for it: a spread of exactly zero would make the odds infinite.
constexpr double kMinVarianceCyc2 = 1.0e-12;

}  // namespace

const char* ringFixWlWindowModeName(RingFixWlWindowMode m) {
    switch (m) {
        case RingFixWlWindowMode::Off:    return "off";
        case RingFixWlWindowMode::Count:  return "count";
        case RingFixWlWindowMode::Refuse: return "refuse";
    }
    return "?";
}

RingFixWlEpoch ringFixWlEpoch(double f1, double f2, double lambda1, double lambda2, double v1, double w1, double v2,
                              double w2) {
    RingFixWlEpoch e;
    if (!(std::isfinite(f1) && std::isfinite(f2) && std::isfinite(v1) && std::isfinite(v2) && std::isfinite(w1)
          && std::isfinite(w2)))
        return e;
    if (!(lambda1 > 0.0 && lambda2 > lambda1 && w1 > 0.0 && w2 > 0.0)) return e;
    const double g = (lambda2 / lambda1) * (lambda2 / lambda1);
    const double c = g / lambda2 - 1.0 / lambda1;   // cycles of wide lane a metre of band-1 ionosphere
    const double info = w1 + g * g * w2;
    const double d = (w1 * v1 + g * w2 * v2) / info;
    e.lane = f1 - f2 - c * d;
    e.weight = info / (c * c);
    e.ok = true;
    return e;
}

void RingFixWlSums::clear() {
    std::vector<double>().swap(w);
    std::vector<double>().swap(wx);
    per = 1;
    n = 0;
    since_s = -1.0;
}

double RingFixWlSums::add(const RingFixWlEpoch& e, double mean, double now_s) {
    if (n == 0) {
        w.assign(static_cast<std::size_t>(kRingFixWlSums), 0.0);
        wx.assign(static_cast<std::size_t>(kRingFixWlSums), 0.0);
        since_s = now_s;
    }
    int run = n / per;
    if (run == kRingFixWlSums) {   // full: neighbours merged two by two
        const int half = kRingFixWlSums / 2;
        for (int i = 0; i < half; ++i) {
            const std::size_t a = static_cast<std::size_t>(2 * i), to = static_cast<std::size_t>(i);
            w[to] = w[a] + w[a + 1];
            wx[to] = wx[a] + wx[a + 1];
        }
        std::fill(w.begin() + half, w.end(), 0.0);
        std::fill(wx.begin() + half, wx.end(), 0.0);
        per *= 2;
        run = n / per;
    }
    double shift = 0.0;
    double lane = mean;   // the first epoch stands where the float stands, whatever lies behind it
    if (n > 0) {
        double sum_w = 0.0, sum_wx = 0.0;
        for (int i = 0; i <= run; ++i) {
            sum_w += w[static_cast<std::size_t>(i)];
            sum_wx += wx[static_cast<std::size_t>(i)];
        }
        lane = e.lane;
        shift = ((sum_w + e.weight) * mean - e.weight * lane - sum_wx) / sum_w;
        for (int i = 0; i <= run; ++i) wx[static_cast<std::size_t>(i)] += shift * w[static_cast<std::size_t>(i)];
    }
    w[static_cast<std::size_t>(run)] += e.weight;
    wx[static_cast<std::size_t>(run)] += e.weight * lane;
    ++n;
    return shift;
}

double RingFixWlSums::varianceOfMean(int windows) const {
    constexpr double kInf = std::numeric_limits<double>::infinity();
    if (windows < 2 || n < windows * kRingFixWlWindowMinEpochs) return kInf;
    const int runs = (n + per - 1) / per;
    double sum_w = 0.0, sum_wx = 0.0;
    for (int i = 0; i < runs; ++i) {
        sum_w += w[static_cast<std::size_t>(i)];
        sum_wx += wx[static_cast<std::size_t>(i)];
    }
    if (!(sum_w > 0.0)) return kInf;
    const double mean = sum_wx / sum_w;
    double spread = 0.0;
    int from = 0;
    for (int k = 1; k <= windows; ++k) {
        // The k-th edge at k n / windows epochs, on the nearest run's edge (a half goes to the even one).
        const int to = k == windows ? runs
                                    : std::min(runs, static_cast<int>(std::nearbyint(
                                                         static_cast<double>(k) * n / windows / per)));
        if (to <= from) return kInf;
        double win_w = 0.0, win_wx = 0.0;
        for (int i = from; i < to; ++i) {
            win_w += w[static_cast<std::size_t>(i)];
            win_wx += wx[static_cast<std::size_t>(i)];
        }
        const double off = win_wx / win_w - mean;
        spread += win_w * off * off;
        from = to;
    }
    return spread / (windows - 1) / sum_w;
}

std::string ringFixWlVerdictText(const RingFixWlVerdict& v) {
    if (!v.formed) return "young";
    return fmt::format("{}:{:.3f}:{:.2f}", v.pass ? "pass" : "fail", v.sigma, v.log_odds);
}

RingFixWlVerdict ringFixWlWindowTest(const RingFixWlSums& s, double f1, double f2, double lambda1, double lambda2,
                                     double sigma_if, long long wl, long long n1, double min_log_odds) {
    RingFixWlVerdict v;
    v.epochs = s.n;
    const double var = s.varianceOfMean(kRingFixWlWindows);
    if (!std::isfinite(var) || !(lambda1 > 0.0 && lambda2 > lambda1) || !std::isfinite(sigma_if)) return v;
    v.formed = true;
    v.sigma = std::sqrt(var);
    const double r = lambda2 / lambda1;
    const double lane = f1 - f2;
    const double row = (r * f1 - f2) / (r - 1.0);   // the ionosphere-free row before the wide lane is taken out
    const double var_if = std::max(sigma_if * sigma_if, kMinVarianceCyc2);
    const double var_wl = std::max(var, kMinVarianceCyc2);
    const double freedom = kRingFixWlWindows - 1.0;
    const auto score = [&](long long z, double n) {
        const double d_if = row - static_cast<double>(z) / (r - 1.0) - n;
        const double d_wl = lane - static_cast<double>(z);
        return -d_if * d_if / (2.0 * var_if) - 0.5 * (freedom + 1.0) * std::log1p(d_wl * d_wl / (freedom * var_wl));
    };
    const double own = score(wl, static_cast<double>(n1));
    double other = -std::numeric_limits<double>::infinity();
    const long long nearest = std::llround(lane);
    for (long long z = nearest - kRingFixWlLanesAside; z <= nearest + kRingFixWlLanesAside; ++z) {
        const double low = std::floor(row - static_cast<double>(z) / (r - 1.0));
        for (const double n : {low, low + 1.0})
            if (z != wl || std::llround(n) != n1) other = std::max(other, score(z, n));
    }
    v.log_odds = own - other;
    v.pass = v.log_odds >= min_log_odds;
    return v;
}

}  // namespace GnssProcessor
