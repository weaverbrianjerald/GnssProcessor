/**
 * @file UnsettledFloat.cpp
 * @brief The keep-or-reset decision and the covariance edit of the unsettled float.
 */
#include "realtime/UnsettledFloat.hpp"

#include "filter/AmbiguityResolverStages.hpp"   // isHeldByAnyPair

#include <algorithm>
#include <cmath>
#include <map>

namespace GnssProcessor {

namespace {

double usfMedian(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    const std::size_t n = v.size();
    return (n % 2 == 1) ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

/// A settled reference satellite: flags up now and before, no counter step, a step.
bool usfIsSettledReference(const UnsettledFloatSample& s) {
    return s.flagged_now && s.flagged_before && !s.stepped && s.has_step;
}

/// The epoch's reference of one constellation: the median step and the settled scale.
struct UsfReference {
    bool   available{false};
    double median_m{0.0};
    double sigma_m{kUnsettledSigmaSettledFloorM};
};

std::map<char, UsfReference> usfReferences(const std::vector<UnsettledFloatSample>& samples) {
    std::map<char, std::vector<double>> steps;
    for (const auto& s : samples)
        if (usfIsSettledReference(s)) steps[s.constellation].push_back(s.step_m);
    std::map<char, UsfReference> out;
    for (auto& [c, v] : steps) {
        if (static_cast<int>(v.size()) < kUnsettledMinRefSats) continue;
        UsfReference r;
        r.available = true;
        r.median_m  = usfMedian(v);
        std::vector<double> dev;
        dev.reserve(v.size());
        for (double x : v) dev.push_back(std::abs(x - r.median_m));
        r.sigma_m = std::max(kUnsettledSigmaSettledFloorM, 1.4826 * usfMedian(dev));
        out[c] = r;
    }
    return out;
}

} // namespace

std::optional<UnsettledFloatMode> parseUnsettledFloatMode(const std::string& s) {
    if (s == "off")            return UnsettledFloatMode::Off;
    if (s == "step_variance")  return UnsettledFloatMode::StepVariance;
    if (s == "fixed_variance") return UnsettledFloatMode::FixedVariance;
    return std::nullopt;
}

const char* unsettledFloatModeName(UnsettledFloatMode m) {
    switch (m) {
        case UnsettledFloatMode::Off:           return "off";
        case UnsettledFloatMode::StepVariance:  return "step_variance";
        case UnsettledFloatMode::FixedVariance: return "fixed_variance";
    }
    return "off";
}

const char* unsettledFloatActionName(UnsettledFloatAction a) {
    switch (a) {
        case UnsettledFloatAction::None:           return "none";
        case UnsettledFloatAction::Keep:           return "keep";
        case UnsettledFloatAction::Settle:         return "settle";
        case UnsettledFloatAction::ResetOverBound: return "reset_over_bound";
        case UnsettledFloatAction::ResetNoHistory: return "reset_no_history";
        case UnsettledFloatAction::ResetReference: return "reset_reference";
        case UnsettledFloatAction::ResetHeld:      return "reset_held";
    }
    return "none";
}

bool unsettledFloatDecides(const UnsettledFloatSample& s) {
    return s.stepped && !(s.flagged_now && s.flagged_before);
}

bool unsettledFloatLacksReference(const std::vector<UnsettledFloatSample>& samples, char constellation) {
    int n = 0;
    for (const auto& s : samples)
        if (s.constellation == constellation && usfIsSettledReference(s)) ++n;
    return n < kUnsettledMinRefSats;
}

std::vector<UnsettledFloatVerdict> decideUnsettledFloat(const std::vector<UnsettledFloatSample>& samples,
                                                        UnsettledFloatMode mode) {
    std::vector<UnsettledFloatVerdict> out;
    if (mode == UnsettledFloatMode::Off) return out;
    const auto ref = usfReferences(samples);
    for (const auto& s : samples) {
        if (!unsettledFloatDecides(s)) continue;   // not this seam's
        const bool settling = s.flagged_now;       // the flags rose this epoch
        UnsettledFloatVerdict v;
        v.sat = s.sat;
        const auto it = ref.find(s.constellation);
        const bool referenced = it != ref.end() && it->second.available;
        const double sigma_settled = referenced ? it->second.sigma_m : kUnsettledSigmaSettledFloorM;
        v.referenced = referenced;
        v.step_m = s.has_step ? (referenced ? s.step_m - it->second.median_m : s.step_m) : 0.0;
        if (s.is_reference) {
            v.action = UnsettledFloatAction::ResetReference;
        } else if (s.is_held) {
            v.action = UnsettledFloatAction::ResetHeld;
        } else if (!s.has_step) {
            v.action = UnsettledFloatAction::ResetNoHistory;
        } else {
            const double a = std::abs(v.step_m);
            if (mode == UnsettledFloatMode::StepVariance) {
                v.bound_m = s.reset_scale_m;
                v.q_m2 = std::max(kUnsettledQFloorM * kUnsettledQFloorM,
                                  v.step_m * v.step_m - sigma_settled * sigma_settled);
            } else {
                v.bound_m = kUnsettledFixedBoundM;
                v.q_m2 = kUnsettledFixedQM * kUnsettledFixedQM;
            }
            if (a <= v.bound_m) {
                v.action = settling ? UnsettledFloatAction::Settle : UnsettledFloatAction::Keep;
            } else {
                v.action = UnsettledFloatAction::ResetOverBound;
                v.q_m2 = 0.0;
            }
        }
        out.push_back(v);
    }
    std::sort(out.begin(), out.end(),
              [](const UnsettledFloatVerdict& x, const UnsettledFloatVerdict& y) { return x.sat < y.sat; });
    return out;
}

const char* unsettledFloatInertReason(bool differenced, bool require_integer, bool step_translate,
                                      bool disc_carry) {
    if (!differenced)     return "the user is undifferenced (estimation.between_satellite_sd.enabled false)";
    if (!require_integer) return "network.require_signal_integer_for_ar is off, so an unflagged float could be searched";
    if (step_translate)   return "the phase-bias step translation owns the counter reaction";
    if (disc_carry)       return "the declared-step carry owns the counter reaction";
    return nullptr;
}

std::pair<double, double> ionoFreeCoefficients(double f1_hz, double f2_hz) {
    const double f1s = f1_hz * f1_hz, f2s = f2_hz * f2_hz;
    return { f1s / (f1s - f2s), -f2s / (f1s - f2s) };
}

double unsettledFloatResetScale(double a1, double a2, double code_sigma_m) {
    return std::sqrt(a1 * a1 + a2 * a2) * code_sigma_m;
}

bool unsettledFloatPairHeld(const Eigen::MatrixXd& P, int i1, const std::vector<int>& partners1, int i2,
                            const std::vector<int>& partners2, double hold_variance_m2) {
    const Eigen::Index n = P.rows();
    if (P.cols() != n || i1 < 0 || i2 < 0 || i1 >= n || i2 >= n) return false;
    const auto held = [&](int i, const std::vector<int>& partners) {
        std::vector<std::pair<double, double>> others;   // each partner's variance and its covariance with i
        others.reserve(partners.size());
        for (const int j : partners)
            if (j >= 0 && j < n && j != i) others.emplace_back(P(j, j), P(i, j));
        return isHeldByAnyPair(P(i, i), others, hold_variance_m2);
    };
    return held(i1, partners1) || held(i2, partners2);
}

bool unsettledFloatCovarianceEdit(Eigen::MatrixXd& P, int i1, int i2, double a1, double a2, double sigma_r,
                                  double q_m2, bool refloat) {
    const Eigen::Index n = P.rows();
    if (P.cols() != n || i1 < 0 || i2 < 0 || i1 == i2 || i1 >= n || i2 >= n) return false;
    if (refloat) {
        // Unit null direction of the IF functional f = (a1, a2).
        const double norm = std::hypot(a1, a2);
        const double d1 = -a2 / norm, d2 = a1 / norm;
        // u = P e, s = e^T P e; (I - e e^T) P (I - e e^T) = P - e u^T - u e^T + s e e^T.
        const Eigen::VectorXd u = P.col(i1) * d1 + P.col(i2) * d2;
        const double s = d1 * u(i1) + d2 * u(i2);
        // P - u e^T - e u^T: columns i1, i2 and rows i1, i2.
        P.col(i1) -= u * d1;
        P.col(i2) -= u * d2;
        P.row(i1) -= u.transpose() * d1;
        P.row(i2) -= u.transpose() * d2;
        // + (s + sigma_r^2) e e^T on the 2 x 2 block.
        const double w = s + sigma_r * sigma_r;
        P(i1, i1) += w * d1 * d1;
        P(i1, i2) += w * d1 * d2;
        P(i2, i1) += w * d2 * d1;
        P(i2, i2) += w * d2 * d2;
    }
    if (q_m2 > 0.0) {
        const double f2 = a1 * a1 + a2 * a2;
        const double c = q_m2 / (f2 * f2);
        P(i1, i1) += c * a1 * a1;
        P(i1, i2) += c * a1 * a2;
        P(i2, i1) += c * a2 * a1;
        P(i2, i2) += c * a2 * a2;
    }
    return true;
}

} // namespace GnssProcessor
