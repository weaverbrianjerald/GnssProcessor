/**
 * @file WlReceiverScale.cpp
 * @brief The receiver's own scale of the wide-lane error (@ref WlReceiverScale.hpp).
 */

#include "filter/WlReceiverScale.hpp"

#include <algorithm>
#include <cmath>

namespace GnssProcessor {

std::optional<double> wlScaleValue(double f_hi, double f_lo, const WlPairResiduals& r) {
    const double phase = (f_hi * r.phase_hi - f_lo * r.phase_lo) / (f_hi - f_lo);
    const double code  = (f_hi * r.code_hi + f_lo * r.code_lo) / (f_hi + f_lo);
    const double sigma = std::hypot(f_hi * r.sigma_code_hi, f_lo * r.sigma_code_lo) / (f_hi + f_lo);
    const double value = (phase - code) / sigma;
    if (!(sigma > 0.0) || !std::isfinite(value)) return std::nullopt;
    return value;
}

WlReceiverScale WlScaleWindow::step(double t_s, const std::map<std::string, double>& values) {
    if (!epochs_.empty() && !(t_s > epochs_.back().t_s)) {
        epochs_.clear();
        last_.clear();
    }
    const bool in_a_row = !epochs_.empty() && t_s - epochs_.back().t_s <= kWlScaleMaxStepS;

    Epoch now;
    now.t_s = t_s;
    for (const auto& [pair, value] : values) {
        ++now.values;
        now.square += value * value;
        const auto before = in_a_row ? last_.find(pair) : last_.end();
        if (before == last_.end()) continue;
        ++now.pairs;
        now.product    += value * before->second;
        now.later_sq   += value * value;
        now.earlier_sq += before->second * before->second;
    }
    epochs_.push_back(now);
    while (!(t_s - epochs_.front().t_s < kWlScaleWindowS)) epochs_.pop_front();
    last_ = values;

    Epoch sum;
    for (const Epoch& e : epochs_) {
        sum.values     += e.values;
        sum.pairs      += e.pairs;
        sum.square     += e.square;
        sum.product    += e.product;
        sum.later_sq   += e.later_sq;
        sum.earlier_sq += e.earlier_sq;
    }
    WlReceiverScale out;
    out.values = sum.values;
    out.pairs  = sum.pairs;
    if (sum.values > 0) out.rms = std::sqrt(sum.square / static_cast<double>(sum.values));
    if (sum.pairs < kWlScaleMinPairs) return out;
    const double norm = std::sqrt(sum.later_sq * sum.earlier_sq);
    out.rho = norm > 0.0 ? sum.product / norm : 0.0;
    const double rho = std::clamp(out.rho, 0.0, kWlScaleMaxRho);
    out.scale = out.rms * std::sqrt((1.0 + rho) / (1.0 - rho));
    return out;
}

void WlScaleCensus::add(double scale) {
    ++epochs;
    if (scale > 1.0) ++over_one;
    ++hundredths[std::lround(100.0 * scale)];
}

double WlScaleCensus::at(double share) const {
    const double place = share * static_cast<double>(epochs - 1);   // counted from 0
    long long below = 0;
    for (const auto& [scale, n] : hundredths) {
        below += n;
        if (place < static_cast<double>(below)) return 0.01 * static_cast<double>(scale);
    }
    return std::numeric_limits<double>::quiet_NaN();
}

} // namespace GnssProcessor
