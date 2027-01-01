/**
 * @file GfArcJump.cpp
 * @brief The arc-scoped geometry-free jump trigger (slip-ladder defect 1): the
 *        per-arc test, the PASS-A drain that answers its flags, and its run-end report.
 *
 * The design (what the test is, why its reference is the last clean step, what a flag
 * frees) is in the header's file banner, include/network/slip/GfArcJump.hpp.
 */

#include "network/slip/GfArcJump.hpp"
#include "network/slip/GfArcJumpStages.hpp"   // the drain's stages: step, terms, decide

#include "common/Constants.hpp"
#include "network/driver/SetupResult.hpp"   // NetworkSetupResult::stations (run-end names)
#include "common/GnssIdentity.hpp"       // LosId (RawSlipEpoch::gf_jump_flagged)
#include "config/GnssConfig.hpp"
#include "filter/InnovationIdentification.hpp"   // chiSquareUpperQuantile
#include "network/runend/RunEnd.hpp"      // NetworkRunEndView
#include "network/driver/RunGroups.hpp"   // NetworkRunEndInputs::engines.slip_qc
#include "network/state/StationParams.hpp"   // the station's parameter set: the ambiguities of the pair
#include "rinex/MultiRinexSync.hpp"      // SyncedEpoch
#include "network/slip/LossOfLock.hpp"
#include "network/slip/StationTasks.hpp"  // forEachSlipStation
#include "network/slip/SlipQc.hpp"        // NetStation, RelevelEpochState, RelevelPend, SlipQcChannel, commonBandMayFree, NetworkRunTraces
#include "math/StudentT.hpp"              // the hybrid form's tails
#include "network/qc/CrossSectionTest.hpp"   // the hybrid form's cold fit (one owner with the post-fit monitor)

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

// =====================================================================
// The per-arc test (pure)
// =====================================================================

double gfArcJumpRobustScale(const std::deque<double>& r) {
    if (r.empty()) return 0.0;
    std::vector<double> v(r.begin(), r.end());
    const std::size_t mid = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + static_cast<long>(mid), v.end());
    const double med = v[mid];
    for (double& x : v) x = std::abs(x - med);
    std::nth_element(v.begin(), v.begin() + static_cast<long>(mid), v.end());
    return 1.4826 * v[mid];
}

double gfArcJumpMedian(std::vector<double> v) {
    if (v.empty()) return std::numeric_limits<double>::quiet_NaN();
    std::sort(v.begin(), v.end());
    const std::size_t n = v.size();
    return n % 2 == 1 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

double gfArcJumpStepScale(const std::deque<double>& steps) {
    if (steps.size() < kGfArcJumpScaleMinSteps) return std::numeric_limits<double>::quiet_NaN();
    std::vector<double> v(steps.begin(), steps.end());
    const double med = gfArcJumpMedian(v);
    for (double& x : v) x = std::abs(x - med);
    return 1.4826 * gfArcJumpMedian(std::move(v));
}

bool gfArcJumpWitnessKeeps(double abs_r, double s_sta_m, double witness_k, bool witness) {
    if (!(witness_k > 0.0) || !std::isfinite(s_sta_m)) return true;   // the rule off, or no scale
    return abs_r > witness_k * s_sta_m || witness;
}

double gfArcJumpSlantFactor(double el_deg) {
    const double z = (90.0 - el_deg) * 3.14159265358979323846 / 180.0;
    const double x = kGfArcJumpJointEarthRadiusM * std::sin(z)
                   / (kGfArcJumpJointEarthRadiusM + kGfArcJumpJointShellHeightM);
    return 1.0 / std::sqrt(1.0 - x * x);
}

double gfArcJumpQuantile(std::vector<double> v, double q) {
    if (v.empty()) return std::numeric_limits<double>::quiet_NaN();
    std::sort(v.begin(), v.end());
    const double pos = q * static_cast<double>(v.size() - 1);
    const std::size_t lo = static_cast<std::size_t>(std::floor(pos));
    const std::size_t hi = std::min(lo + 1, v.size() - 1);
    return v[lo] + (pos - static_cast<double>(lo)) * (v[hi] - v[lo]);
}

double gfArcJumpMadScale(const std::vector<double>& v) {
    if (v.empty()) return std::numeric_limits<double>::quiet_NaN();
    const double med = gfArcJumpMedian(v);
    std::vector<double> a(v.size());
    for (std::size_t k = 0; k < v.size(); ++k) a[k] = std::abs(v[k] - med);
    return 1.4826 * gfArcJumpMedian(std::move(a));
}

namespace {

/// Two carriers that form a pair: finite, above 0 and not the same.
bool gfCarriersFormAPair(double f1, double f2) {
    return std::isfinite(f1) && std::isfinite(f2) && f1 > 0.0 && f2 > 0.0 && f1 != f2;
}

/// The slip steps of one pair of carriers (GfSlipSteps::rows).
GfSlipSteps gfBuildSlipSteps(double f1, double f2) {
    GfSlipSteps out{f1, f2, {}};
    constexpr double c = Constants::SPEED_OF_LIGHT;
    const double l1 = c / f1, l2 = c / f2, lwl = c / (f1 - f2);
    const double g1 = f1 * f1 / (f1 * f1 - f2 * f2), g2 = f2 * f2 / (f1 * f1 - f2 * f2);
    for (int n2 = -kGfArcJumpJointMaxCycles; n2 <= kGfArcJumpJointMaxCycles; ++n2)
        for (int n1 = -kGfArcJumpJointMaxCycles; n1 <= kGfArcJumpJointMaxCycles; ++n1) {
            if (n1 == 0 && n2 == 0) continue;
            out.rows.push_back({n1 * l1 - n2 * l2, lwl * (n1 - n2), g1 * l1 * n1 - g2 * l2 * n2,
                                static_cast<double>(n1), static_cast<double>(n2)});
        }
    return out;
}

}  // namespace

const GfSlipSteps& gfSlipSteps(double f1_hz, double f2_hz) {
    static const GfSlipSteps none;
    // Before the lookup: a frequency that is no number has no place in the map's order and would find another pair's table.
    if (!gfCarriersFormAPair(f1_hz, f2_hz)) return none;
    static std::mutex guard;
    static std::map<std::pair<double, double>, GfSlipSteps> tables;   // a map: an entry never moves
    const std::lock_guard<std::mutex> lock(guard);
    const auto key = std::make_pair(f1_hz, f2_hz);
    const auto it  = tables.find(key);
    if (it != tables.end()) return it->second;
    return tables.emplace(key, gfBuildSlipSteps(f1_hz, f2_hz)).first->second;
}

double gfArcJumpJointStat(const GfSlipSteps& steps, const double y[3], const double s[3], int* best_n1, int* best_n2) {
    double w[3];
    int n_terms = 0;
    double h0 = 0.0;
    for (int k = 0; k < 3; ++k) {
        const bool use = std::isfinite(s[k]) && s[k] > 0.0 && std::isfinite(y[k]);
        w[k] = use ? 1.0 / (s[k] * s[k]) : 0.0;
        if (use) {
            ++n_terms;
            h0 += w[k] * y[k] * y[k];
        }
    }
    if (n_terms == 0 || steps.rows.empty()) return std::numeric_limits<double>::quiet_NaN();
    double best = std::numeric_limits<double>::infinity();
    int b1 = 0, b2 = 0;
    for (const auto& g : steps.rows) {
        double r = 0.0;
        for (int k = 0; k < 3; ++k)
            if (w[k] > 0.0) {
                const double e = y[k] - g[static_cast<std::size_t>(k)];
                r += w[k] * e * e;
            }
        if (r < best) {
            best = r;
            b1 = static_cast<int>(g[3]);
            b2 = static_cast<int>(g[4]);
        }
    }
    if (best_n1) *best_n1 = b1;
    if (best_n2) *best_n2 = b2;
    return h0 - best;
}

namespace {

/// Not-a-number for the hybrid form's per-link records.
constexpr double kGfHybNaN = std::numeric_limits<double>::quiet_NaN();

/// One-sided upper tail P(T > x) of Student's t (x may be negative).
double gfHybOneSided(double x, double nu) {
    const double half = 0.5 * StudentT::twoSidedTail(x, nu);
    return x >= 0.0 ? half : 1.0 - half;
}

/// gfHybOneSided with the tail's log normalizer given (StudentT::tailLogNorm(nu), computed once per nu by the
/// caller): the same double.
double gfHybOneSided(double x, double nu, double log_norm) {
    const double half = 0.5 * StudentT::twoSidedTail(x, nu, log_norm);
    return x >= 0.0 ? half : 1.0 - half;
}

}  // namespace

double gfArcJumpHybridPValue(const GfSlipSteps& steps, const double y[3], const double s[3], const double nu[3],
                             double* t_out) {
    const double kNaN = std::numeric_limits<double>::quiet_NaN();
    double w[3];
    bool use[3];
    int n_terms = 0;
    for (int k = 0; k < 3; ++k) {
        use[k] = std::isfinite(s[k]) && s[k] > 0.0 && std::isfinite(y[k]) && std::isfinite(nu[k]);
        w[k]   = use[k] ? 1.0 / (s[k] * s[k]) : 0.0;
        n_terms += use[k] ? 1 : 0;
    }
    if (t_out) *t_out = kNaN;
    if (n_terms == 0 || steps.rows.empty()) return kNaN;
    const double T = gfArcJumpJointStat(steps, y, s);
    if (t_out) *t_out = T;
    // The kGfArcJumpHybridNear pairs nearest no slip, by d^2 = Delta' W Delta.
    const auto& grid = steps.rows;
    std::vector<std::pair<double, std::size_t>> d2(grid.size());
    for (std::size_t g = 0; g < grid.size(); ++g) {
        double a = 0.0;
        for (int k = 0; k < 3; ++k) a += w[k] * grid[g][static_cast<std::size_t>(k)] * grid[g][static_cast<std::size_t>(k)];
        d2[g] = {a, g};
    }
    const std::size_t K = std::min(kGfArcJumpHybridNear, d2.size());
    std::nth_element(d2.begin(), d2.begin() + static_cast<std::ptrdiff_t>(K) - 1, d2.end());
    // Each term's degrees of freedom and tail normalizer are the same for every pair: computed once here.
    double nu_bj[3], norm_bj[3];
    for (int k = 0; k < 3; ++k) {
        nu_bj[k]   = use[k] ? std::max(nu[k], 1.0) : 0.0;
        norm_bj[k] = use[k] ? StudentT::tailLogNorm(nu_bj[k]) : 0.0;
    }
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
        const double p_ws = gfHybOneSided(z, nu_ws);
        double p_bj = 0.0;
        for (int k = 0; k < 3; ++k) {
            if (!use[k] || !(ak2[k] > 0.0)) continue;
            const double a = std::sqrt(ak2[k] / dn2);
            p_bj += z > 0.0 ? gfHybOneSided(z / a, nu_bj[k], norm_bj[k]) : 1.0;
        }
        p += std::max(p_ws, p_bj);
    }
    return std::min(p, 1.0);
}

namespace {

/// The log normalizer of Student's t density, lgamma((nu + 1) / 2) - lgamma(nu / 2) - log(nu pi) / 2: it depends on
/// nu only, so the quadrature computes it once per call.
double gfExactDensityLogNorm(double nu) {
    return std::lgamma(0.5 * (nu + 1.0)) - std::lgamma(0.5 * nu) - 0.5 * std::log(nu * 3.14159265358979323846);
}

/// Student's t density (the normal density above kStudentTNormalNu), given lc = gfExactDensityLogNorm(nu).
double gfExactDensity(double x, double nu, double lc) {
    if (nu >= StudentT::kStudentTNormalNu) return std::exp(-0.5 * x * x) / std::sqrt(2.0 * 3.14159265358979323846);
    return std::exp(lc - 0.5 * (nu + 1.0) * std::log1p(x * x / nu));
}

/// P(Z > x) and P(Z < x) for Z ~ t(nu), given the tail's log normalizer StudentT::tailLogNorm(nu); infinite x
/// handled.
double gfExactUpper(double x, double nu, double log_norm) {
    if (x == std::numeric_limits<double>::infinity()) return 0.0;
    if (x == -std::numeric_limits<double>::infinity()) return 1.0;
    return gfHybOneSided(x, nu, log_norm);
}
double gfExactLower(double x, double nu, double log_norm) { return gfExactUpper(-x, nu, log_norm); }

}  // namespace

double gfArcJumpExactPValue(const GfSlipSteps& steps, const double y[3], const double s[3], const double nu[3],
                            double* t_out) {
    const double union_p = gfArcJumpHybridPValue(steps, y, s, nu, t_out);
    if (!(std::isfinite(union_p) && union_p < kGfArcJumpExactGate)) return union_p;
    bool use[3];
    for (int k = 0; k < 3; ++k)
        use[k] = std::isfinite(s[k]) && s[k] > 0.0 && std::isfinite(y[k]) && std::isfinite(nu[k]);
    if (use[2]) return union_p;   // the ionosphere-free term: the union bound (the exact law covers two terms)
    const double T = gfArcJumpJointStat(steps, y, s);
    // The pairs nearest no slip in the standardized space: a_q = Delta_q / s, c_q = |a_q|^2.
    const auto& grid = steps.rows;
    std::vector<std::array<double, 3>> pairs(grid.size());   // a0, a1, c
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
    // The acceptance region {z : 2 a_q . z < T + c_q for every q} is convex; p is the null mass outside it.
    if (use[0] != use[1]) {   // one term: an interval
        const int k = use[0] ? 0 : 1;
        double lo = -inf, hi = inf;
        for (const auto& q : pairs) {
            const double a = q[static_cast<std::size_t>(k)], b = T + q[2];
            if (a > 0.0) hi = std::min(hi, b / (2.0 * a));
            else if (a < 0.0) lo = std::max(lo, b / (2.0 * a));
            else if (!(b > 0.0)) return 1.0;
        }
        if (!(hi > lo)) return 1.0;
        const double norm_k = StudentT::tailLogNorm(nu[k]);
        return std::min(1.0, gfExactUpper(hi, nu[k], norm_k) + gfExactLower(lo, nu[k], norm_k));
    }
    // Two terms: z0 = tan(theta) on a midpoint rule over (-pi/2, pi/2); for each z0 the region is an interval of z1.
    const double pi = 3.14159265358979323846;
    // The normalizers depend on nu only: computed once for the kGfArcJumpExactNodes nodes.
    const double dens_norm0 = gfExactDensityLogNorm(nu[0]);
    const double tail_norm1 = StudentT::tailLogNorm(nu[1]);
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
        const double outside =
            open && hi > lo ? gfExactUpper(hi, nu[1], tail_norm1) + gfExactLower(lo, nu[1], tail_norm1) : 1.0;
        p += gfExactDensity(z0, nu[0], dens_norm0) * sec * sec * outside;
    }
    p *= pi / kGfArcJumpExactNodes;
    return std::clamp(p, 0.0, 1.0);
}

std::size_t gfArcJumpLooCentreScale(const std::vector<double>& x, std::size_t k, double& med, double& s) {
    med = s = std::numeric_limits<double>::quiet_NaN();
    std::vector<double> o;
    o.reserve(x.size());
    for (std::size_t j = 0; j < x.size(); ++j)
        if (j != k && std::isfinite(x[j])) o.push_back(x[j]);
    if (o.size() < kGfArcJumpHybridMinOthers) return o.size();
    med = gfArcJumpMedian(o);
    s   = gfArcJumpMadScale(o) * std::sqrt(1.0 + 3.14159265358979323846 / (2.0 * static_cast<double>(o.size())));
    return o.size();
}

double gfArcJumpLeastOwnShare(int m, double nu) {
    if (!std::isfinite(nu) || !(nu > 0.0)) return 0.0;
    const int    dof = std::max(m, 1);
    const double d1  = static_cast<double>(dof);
    if (nu >= StudentT::kStudentTNormalNu) return std::sqrt(chiSquareUpperQuantile(1.0 - kGfArcJumpHybridAlpha, dof) / d1);
    // P(F < f) = I_y(m / 2, nu / 2) with y = m f / (m f + nu): y by bisection, then f.
    const double log_alpha = std::log(kGfArcJumpHybridAlpha);
    double lo = 0.0, hi = 1.0;
    for (int i = 0; i < 100 && hi - lo > 1.0e-12 * hi; ++i) {
        const double y = 0.5 * (lo + hi);
        (StudentT::logIncompleteBeta(0.5 * d1, 0.5 * nu, y) < log_alpha ? lo : hi) = y;
    }
    const double y = 0.5 * (lo + hi);
    return std::sqrt(nu * y / (d1 * (1.0 - y)));
}

bool gfArcJumpOwnScaleBelieved(double own, double station, double network, double least) {
    return !(own < least * std::min(station, network));
}

GfArcJumpVerdict gfArcJumpStep(GfArcJumpArc& arc, long long epoch_idx, double t_s,
                               const std::string& sig1, const std::string& sig2,
                               double gf_m, const GfArcJumpParams& p, double mw_m) {
    GfArcJumpVerdict v = gfArcJumpAdvance(arc, epoch_idx, t_s, sig1, sig2, gf_m, p, mw_m);
    gfArcJumpSettle(arc, v, v.flagged, p);
    return v;
}

GfArcJumpVerdict gfArcJumpAdvance(GfArcJumpArc& arc, long long epoch_idx, double t_s,
                                  const std::string& sig1, const std::string& sig2,
                                  double gf_m, const GfArcJumpParams& p, double mw_m) {
    GfArcJumpVerdict v;
    const bool   had_sample = arc.last_epoch >= 0;
    const double span_s     = t_s - arc.last_t_s;

    // (1) Continuity: the previous processed epoch, the same primary pair, and (once a
    //     reference exists) the reference step's span.  Anything else restarts the arc
    //     at this sample, which then opens it.
    const bool continuous = had_sample
                         && epoch_idx == arc.last_epoch + 1
                         && arc.sig1 == sig1 && arc.sig2 == sig2
                         && std::isfinite(gf_m)
                         && (!arc.has_ref
                             || std::abs(span_s - arc.ref_span_s) <= kGfArcJumpSpanTolS);
    if (!continuous) {
        v.restarted = had_sample;
        arc = GfArcJumpArc{};
        // A non-finite sample cannot open an arc: the arc stays empty, so the next
        // finite sample opens it instead of stepping from a NaN level.
        if (!std::isfinite(gf_m)) return v;
        arc.last_epoch = epoch_idx;
        arc.last_t_s   = t_s;
        arc.sig1       = sig1;
        arc.sig2       = sig2;
        arc.gf_m       = gf_m;
        if (std::isfinite(mw_m)) arc.mw.push_back(mw_m);
        if (p.jointArmed() && std::isfinite(mw_m)) arc.mw_joint.push_back(mw_m);
        if (p.hybrid_m > 0 && std::isfinite(mw_m)) {
            arc.hyb_last_mw_m     = mw_m;
            arc.hyb_last_mw_epoch = epoch_idx;
        }
        return v;
    }

    const double step_m = gf_m - arc.gf_m;
    arc.last_epoch = epoch_idx;
    arc.last_t_s   = t_s;
    arc.gf_m       = gf_m;
    v.step_m       = step_m;
    // The witness rule's per-arc evidence, formed before this sample enters it: the arc's
    // own ionospheric scale from its recent steps (flagged or not), and the MW deviation.
    v.s_link_m = gfArcJumpStepScale(arc.steps);
    arc.steps.push_back(step_m);
    while (arc.steps.size() > kGfArcJumpScaleSteps) arc.steps.pop_front();
    if (std::isfinite(mw_m)) {
        if (arc.mw.size() >= kGfArcJumpMwMin)
            v.mw_dev_m = std::abs(mw_m - gfArcJumpMedian(std::vector<double>(arc.mw.begin(), arc.mw.end())));
        arc.mw.push_back(mw_m);
        while (arc.mw.size() > kGfArcJumpMwWindow) arc.mw.pop_front();
    }
    // The hybrid form's one-epoch MW step, then the joint form's per-arc evidence, formed before this sample enters
    // it: the second difference (the station scale's input) and the wide-lane residual in the arc's own scale.
    if (p.hybrid_m > 0) {
        if (std::isfinite(mw_m) && arc.hyb_last_mw_epoch == epoch_idx - 1) v.mw_step_m = mw_m - arc.hyb_last_mw_m;
        if (std::isfinite(mw_m)) {
            arc.hyb_last_mw_m     = mw_m;
            arc.hyb_last_mw_epoch = epoch_idx;
        }
    }
    if (p.jointArmed()) {
        if (arc.has_prev_step) v.y2_m = step_m - arc.prev_step_m;
        arc.prev_step_m   = step_m;
        arc.has_prev_step = true;
        if (std::isfinite(mw_m)) {
            if (arc.mw_joint.size() >= kGfArcJumpJointMwMin) {
                const std::vector<double> win(arc.mw_joint.begin(), arc.mw_joint.end());
                v.mw_y_m = mw_m - gfArcJumpMedian(win);
                v.mw_s_m = (gfArcJumpQuantile(win, 0.75) - gfArcJumpQuantile(win, 0.25)) / 1.349;
            }
            arc.mw_joint.push_back(mw_m);
            while (arc.mw_joint.size() > kGfArcJumpJointMwWindow) arc.mw_joint.pop_front();
        }
    }

    // (2) The arc's first step (or the first after a re-seed) is the reference: there
    //     is nothing to compare it with.
    if (!arc.has_ref) {
        arc.has_ref    = true;
        arc.ref_step_m = step_m;
        arc.ref_span_s = span_s;
        arc.flag_run   = 0;
        return v;
    }

    // (3) Test against the last clean step, with the threshold formed before this
    //     sample can enter the scale.
    v.tested     = true;
    v.ref_step_m = arc.ref_step_m;
    v.r_m        = step_m - arc.ref_step_m;
    const int min_count = std::max(1, p.min_count);
    if (p.k > 0.0 && static_cast<int>(arc.clean_r.size()) >= min_count) {
        v.scale_m = gfArcJumpRobustScale(arc.clean_r);
        v.n_clean = static_cast<int>(arc.clean_r.size());
    }
    v.thr_m   = std::max(p.floor_m, p.k * v.scale_m);
    v.flagged = std::abs(v.r_m) > v.thr_m;
    return v;
}

void gfArcJumpSettle(GfArcJumpArc& arc, GfArcJumpVerdict& v, bool flagged, const GfArcJumpParams& p) {
    if (!v.tested) return;
    v.flagged = flagged;
    // (4) A flagged step never becomes the reference or enters the scale; a full flag
    //     run re-seeds the reference from the next step.  A clean step does both.
    if (v.flagged) {
        if (++arc.flag_run >= kGfArcJumpMaxFlagRun) {
            v.reseeded   = true;
            arc.has_ref  = false;
            arc.flag_run = 0;
        }
    } else {
        if (p.hybrid_m > 0) {
            std::deque<double>* hist[3] = {&arc.hyb_gf, &arc.hyb_mw, &arc.hyb_if};
            for (int k = 0; k < 3; ++k) {
                if (!std::isfinite(v.hyb_val[k])) continue;
                hist[k]->push_back(v.hyb_val[k]);
                while (hist[k]->size() > static_cast<std::size_t>(p.hybrid_m)) hist[k]->pop_front();
            }
        }
        arc.flag_run   = 0;
        arc.ref_step_m = v.step_m;
        arc.clean_r.push_back(v.r_m);
        const std::size_t cap = static_cast<std::size_t>(std::max(1, p.window));
        while (arc.clean_r.size() > cap) arc.clean_r.pop_front();
    }
}

// =====================================================================
// The PASS-A drain
// =====================================================================

namespace {

/// What answering one flag did to the pair's ambiguities.
struct GfJumpAction {
    int         matched{0};     ///< Live ambiguities of the pair found.
    int         freed{0};       ///< ...freed by this drain.
    int         coincident{0};  ///< ...already freed this epoch by an earlier drain (cause bit added).
    int         cb_kept{0};     ///< ...kept pinned by the common-band verdict.
    std::string cb_kept_sigs;   ///< Their signals, '+'-joined, for the event row.
};

/// Free the live ambiguities of (@p i, @p sat) on @p sig1 / @p sig2, as the IF-TD pair
/// refloat does (header banner, "The response").
GfJumpAction gfJumpFreePair(SlipQcChannel& qc, NetStation& st, int i,
                            const std::string& sat, const std::string& sig1,
                            const std::string& sig2, bool carry_invariant, bool carry_warm,
                            std::set<std::pair<int, std::string>>& carry_slipped_ambs,
                            RelevelEpochState* relevel,
                            std::map<std::tuple<int, std::string, std::string>,
                                     RelevelPend>* relevel_pend,
                            const CommonBandEpoch* common_band) {
    GfJumpAction act;
    for (const auto& [arc, slot] : st.params.amb) {
        (void)slot;
        if (net::satKey(arc.sat) != sat) continue;
        const std::string arc_signal = net::signalKey(arc.signal);
        if (arc_signal != sig1 && arc_signal != sig2) continue;
        const std::string amb_key = net::ambKey(arc);
        ++act.matched;
        if (!commonBandMayFree(common_band, i, sat, arc_signal)) {
            ++act.cb_kept;
            if (!act.cb_kept_sigs.empty()) act.cb_kept_sigs += "+";
            act.cb_kept_sigs += arc_signal;
            continue;
        }
        const std::pair<int, std::string> key{i, amb_key};
        // Already freed this epoch by an earlier drain: record that this tier saw it
        // too, and leave the response (and any pend that drain created) as it was.
        if (relevel && relevel->free_ambs.count(key)) {
            relevel->free_cause[key] |= RelevelEpochState::kCauseGfJump;
            ++act.coincident;
            continue;
        }
        // The DD invariant carry owns its own funnel and is live from epoch 1,
        // as at every other freeing site.
        if (carry_invariant) carry_slipped_ambs.insert(key);
        if (!carry_warm) continue;
        markPendingReseed(st.params, amb_key);
        ++act.freed;
        if (relevel) {
            relevel->free_ambs.insert(key);
            relevel->free_cause[key] |= RelevelEpochState::kCauseGfJump;
            ++qc.counters.relevel_free_marked;
        }
    }
    // A fresh mark makes the pre-slip capture of any outstanding bridge pend of this
    // (station, satellite) stale (the rule every freeing drain applies).
    if (act.freed > 0 && relevel_pend)
        for (auto pit = relevel_pend->begin(); pit != relevel_pend->end();)
            if (std::get<0>(pit->first) == i && std::get<1>(pit->first) == sat) {
                ++qc.counters.bridge_pend_voided;
                pit = relevel_pend->erase(pit);
            } else {
                ++pit;
            }
    return act;
}

/// Keep the largest |r| and its identity.
void gfJumpTrackMax(double abs_r, double& max_m, std::string& max_id,
                    const std::string& station, const std::string& sat, double tow,
                    double el_deg) {
    if (!(abs_r > max_m)) return;
    max_m  = abs_r;
    max_id = fmt::format("{}|{}@{:.0f}|el={:.1f}", station, sat, tow, el_deg);
}

}  // namespace

std::vector<GfStationStep> gfStepStations(SlipQcChannel& qc, const std::vector<bool>& present, int n_live,
                                          double now_s, bool parallel_on, int n_threads) {
    const GfArcJumpParams& p = qc.params.gf_jump;
    GfArcJumpCounters& C = qc.counters.gf_jump;
    const bool witness_rule = p.witness_k > 0.0;
    const bool joint        = p.jointArmed();
    std::vector<GfStationStep> steps(static_cast<std::size_t>(std::max(n_live, 0)));
    forEachSlipStation(n_live, parallel_on, n_threads, [&](int i) {
        if (i < static_cast<int>(present.size()) && !present[i]) return;
        RawSlipHistory& h = qc.hist[static_cast<std::size_t>(i)];
        GfStationStep& S = steps[static_cast<std::size_t>(i)];
        S.live = true;
        for (const RawSlipObs& row : qc.epoch.rows[static_cast<std::size_t>(i)]) {
            if (!row.dual) continue;
            GfArcJumpArc& arc = h.gf_arcs[row.satellite];
            const double mw_in = (witness_rule || joint) ? row.mw_m : kGfHybNaN;
            if (!joint) {
                S.stepped.emplace_back(&row, gfArcJumpStep(arc, qc.epoch_idx, now_s, row.sig1, row.sig2, row.gf_m,
                                                           p, mw_in));
            } else {
                S.stepped.emplace_back(&row, gfArcJumpAdvance(arc, qc.epoch_idx, now_s, row.sig1, row.sig2,
                                                              row.gf_m, p, mw_in));
                S.arcs.push_back(&arc);
            }
        }
    });
    for (const GfStationStep& S : steps) C.samples += static_cast<long long>(S.stepped.size());
    return steps;
}

namespace {

/// The hybrid form's terms at station @p i.  Writes its terms @p hyb (sized here), its verdicts' history values and
/// @p out, what it gives to the network's pool, alone.
void gfStationTerms(const GfArcJumpParams& p, const decltype(RawSlipEpoch::if_td_sample)& if_td_sample, int i,
                    GfStationStep& S, std::vector<GfHybridLink>& hyb, GfHybridPool& out) {
    hyb.resize(S.stepped.size());
    std::vector<double> val[3];
    for (int t = 0; t < 3; ++t) val[t].assign(S.stepped.size(), kGfHybNaN);
    for (std::size_t k = 0; k < S.stepped.size(); ++k) {
        auto& [row_ptr, v] = S.stepped[k];
        if (!v.tested) continue;
        const RawSlipObs& row = *row_ptr;
        GfHybridLink& L = hyb[k];
        L.unit[0] = gfArcJumpSlantFactor(row.elev_deg);
        L.unit[2] = ifElevMap(row.elev_deg);
        L.raw[0]  = v.r_m;
        L.raw[1]  = v.mw_step_m;
        const auto itf = if_td_sample.find({i, row.satellite, row.sig1 + "_" + row.sig2});
        if (itf != if_td_sample.end()) L.raw[2] = itf->second.first;
        const std::deque<double>* own[3] = {&S.arcs[k]->hyb_gf, &S.arcs[k]->hyb_mw, &S.arcs[k]->hyb_if};
        for (int t = 0; t < 3; ++t) {
            val[t][k]    = L.raw[t] / L.unit[t];
            v.hyb_val[t] = val[t][k];
            if (own[t]->size() >= static_cast<std::size_t>(p.hybrid_m)) {
                double ss = 0.0;
                for (double x : *own[t]) ss += x * x;
                L.s_own[t] = L.unit[t] * std::sqrt(ss / static_cast<double>(own[t]->size()));
            }
        }
    }
    for (std::size_t k = 0; k < S.stepped.size(); ++k) {
        if (!S.stepped[k].second.tested) continue;
        GfHybridLink& L = hyb[k];
        for (int t = 0; t < 3; ++t) {
            if (!std::isfinite(val[t][k])) continue;
            gfArcJumpLooCentreScale(val[t], k, L.med[t], L.s_cs[t]);
            if (std::isfinite(L.s_cs[t]) && L.s_cs[t] > 0.0)
                out.value[t].push_back(std::abs(val[t][k] - L.med[t]) / L.s_cs[t]);
        }
        if (p.own_scale_check && L.s_cs[2] > 0.0) out.station_if.push_back(L.s_cs[2]);
    }
}

}  // namespace

std::vector<std::vector<GfHybridLink>> gfHybridTerms(const SlipQcChannel& qc, std::vector<GfStationStep>& steps,
                                                     GfHybridPool& pool, bool parallel_on, int n_threads) {
    std::vector<std::vector<GfHybridLink>> hyb(steps.size());
    std::vector<GfHybridPool> own(steps.size());
    forEachSlipStation(static_cast<int>(steps.size()), parallel_on, n_threads, [&](int i) {
        const std::size_t si = static_cast<std::size_t>(i);
        if (steps[si].live)
            gfStationTerms(qc.params.gf_jump, qc.epoch.if_td_sample, i, steps[si], hyb[si], own[si]);
    });
    for (const GfHybridPool& o : own) {
        for (int t = 0; t < 3; ++t) pool.value[t].insert(pool.value[t].end(), o.value[t].begin(), o.value[t].end());
        pool.station_if.insert(pool.station_if.end(), o.station_if.begin(), o.station_if.end());
    }
    return hyb;
}

GfHybridFit gfFitHybridTerms(SlipQcChannel& qc, const GfHybridPool& pool) {
    const GfArcJumpParams& p = qc.params.gf_jump;
    GfArcJumpCounters& C = qc.counters.gf_jump;
    GfHybridFit fit;
    for (int t = 0; t < 3; ++t) {
        const CrossSectionTail tail = crossSectionTail(pool.value[t], kGfArcJumpHybridFitP2, kGfArcJumpHybridAlpha);
        if (!tail.formed) continue;
        fit.nu[t] = std::max(tail.nu, StudentT::kStudentTMinNu);
        fit.k[t]  = gfArcJumpMedian(pool.value[t]) / StudentT::twoSidedQuantile(0.5, fit.nu[t]);
        if (t == 2 && p.own_scale_check) {
            fit.least_own  = gfArcJumpLeastOwnShare(p.hybrid_m, fit.nu[t]);
            fit.network_if = gfArcJumpMedian(pool.station_if);
        }
        ++C.hybrid_fits;
        if (tail.cold) ++C.hybrid_fits_cold_nu;
        C.hybrid_nu_sum += fit.nu[t];
    }
    return fit;
}

namespace {

/// The hybrid form at one station: every tested line of sight's decision from its three terms, then its arc settles
/// on it.  Writes the station's own step, arcs and decisions alone.
void gfHybridDecide(const GfArcJumpParams& p, GfStationStep& S, const std::vector<GfHybridLink>& hyb,
                    const GfHybridFit& fit, GfJointDecisions& d) {
    GfDecisionCounts& C = d.counts;
    auto& stepped = S.stepped;
    for (std::size_t k = 0; k < stepped.size(); ++k) {
        auto& v = stepped[k].second;
        if (!v.tested) continue;
        const GfHybridLink& L = hyb[k];
        double y[3], sc[3], nu[3];
        for (int t = 0; t < 3; ++t) {
            y[t] = sc[t] = nu[t] = kGfHybNaN;
            if (!std::isfinite(L.raw[t])) { ++C.terms_none; continue; }
            const bool has_own  = std::isfinite(L.s_own[t]) && L.s_own[t] > 0.0;
            const bool has_cold = std::isfinite(L.s_cs[t]) && L.s_cs[t] > 0.0 && std::isfinite(fit.nu[t]);
            // The ionosphere-free value is what a fit by medians left: m nothings in a row are no noise.
            const bool refused  = t == 2 && fit.least_own > 0.0 && has_own && has_cold
                               && !gfArcJumpOwnScaleBelieved(L.s_own[t], L.unit[t] * L.s_cs[t] * fit.k[t],
                                                             L.unit[t] * fit.network_if * fit.k[t], fit.least_own);
            if (refused) ++C.own_refused;
            if (has_own && !refused) {
                y[t] = L.raw[t]; sc[t] = L.s_own[t]; nu[t] = static_cast<double>(p.hybrid_m);
                ++C.terms_warm;
            } else if (has_cold) {
                y[t]  = L.unit[t] * (L.raw[t] / L.unit[t] - L.med[t]);
                sc[t] = L.unit[t] * L.s_cs[t] * fit.k[t];
                nu[t] = fit.nu[t];
                ++C.terms_cold;
            } else {
                ++C.terms_none;
            }
        }
        d.has_if[k] = std::isfinite(y[2]) && std::isfinite(sc[2]) && sc[2] > 0.0;
        const RawSlipObs&  row   = *stepped[k].first;
        const GfSlipSteps& slips = gfSlipSteps(row.f1_hz, row.f2_hz);
        d.p[k]  = gfArcJumpHybridPValue(slips, y, sc, nu, &d.t[k]);
        if (std::isfinite(d.t[k])) gfArcJumpJointStat(slips, y, sc, &d.pair[k].first, &d.pair[k].second);
        d.present[k] = v.flagged ? 1 : 0;
        // A slip is declared only where a slip explains the step better than no slip (T > 0, the likelihood
        // ratio's decision point) and no slip is rejected at alpha: a step no integer pair fits is not a slip.
        const bool flag = std::isfinite(d.p[k]) && d.p[k] < kGfArcJumpHybridAlpha && d.t[k] > 0.0;
        if (std::isfinite(d.p[k]) && d.p[k] < kGfArcJumpHybridAlpha && !(d.t[k] > 0.0))
            ++C.rejects_no_pair;
        gfArcJumpSettle(*S.arcs[k], v, flag, p);
    }
}

/// The joint form at station @p i: every tested line of sight's decision from its three residuals, then the arcs
/// settle on it (GfArcJump.hpp, "The joint form").  Writes the station's own step, arcs, trailing scales (@p h) and
/// decisions alone.
void gfJointDecide(const GfArcJumpParams& p, const RawSlipEpoch& epoch, int i, RawSlipHistory& h, GfStationStep& S,
                   GfJointDecisions& d) {
    auto& stepped = S.stepped;
    // The station's disturbance level: each arc's second difference over its slant factor.
    std::vector<double> vs(stepped.size(), std::numeric_limits<double>::quiet_NaN());
    std::vector<double> finite;
    for (std::size_t k = 0; k < stepped.size(); ++k) {
        const auto& [row, v] = stepped[k];
        if (std::isfinite(v.y2_m)) {
            vs[k] = v.y2_m / gfArcJumpSlantFactor(row->elev_deg);
            finite.push_back(vs[k]);
        }
    }
    // The trailing span: the median of the station's last all-arc scales (before this epoch's).
    std::vector<double> trail;
    for (double x : h.gf_joint_sta_scales)
        if (std::isfinite(x)) trail.push_back(x);
    const double s_trail = trail.size() >= kGfArcJumpJointTrailMin ? gfArcJumpMedian(trail)
                                                                   : std::numeric_limits<double>::quiet_NaN();
    h.gf_joint_sta_scales.push_back(finite.size() >= 2 ? gfArcJumpMadScale(finite)
                                                       : std::numeric_limits<double>::quiet_NaN());
    while (h.gf_joint_sta_scales.size() > kGfArcJumpJointTrailEpochs) h.gf_joint_sta_scales.pop_front();
    for (std::size_t k = 0; k < stepped.size(); ++k) {
        auto& [row_ptr, v] = stepped[k];
        const RawSlipObs& row = *row_ptr;
        if (!v.tested) continue;
        // Leave-one-out: the other arcs of the station at this epoch.
        double s_epoch = std::numeric_limits<double>::quiet_NaN();
        if (std::isfinite(vs[k]) && finite.size() >= kGfArcJumpJointStaMinOthers + 1) {
            std::vector<double> others;
            others.reserve(finite.size());
            for (std::size_t j = 0; j < stepped.size(); ++j)
                if (j != k && std::isfinite(vs[j])) others.push_back(vs[j]);
            s_epoch = gfArcJumpMadScale(others);
        }
        const double s_level = std::isfinite(s_epoch) && std::isfinite(s_trail) ? std::max(s_epoch, s_trail)
                             : std::isfinite(s_epoch) ? s_epoch : s_trail;
        double y[3] = {v.r_m, v.mw_y_m, std::numeric_limits<double>::quiet_NaN()};
        double sc[3] = {gfArcJumpSlantFactor(row.elev_deg) * s_level, v.mw_s_m,
                        std::numeric_limits<double>::quiet_NaN()};
        const auto itf = epoch.if_td_sample.find({i, row.satellite, row.sig1 + "_" + row.sig2});
        if (itf != epoch.if_td_sample.end()) {
            y[2]  = itf->second.first;
            sc[2] = itf->second.second;
        }
        d.has_if[k] = std::isfinite(y[2]) && std::isfinite(sc[2]) && sc[2] > 0.0;
        d.t[k]  = gfArcJumpJointStat(gfSlipSteps(row.f1_hz, row.f2_hz), y, sc, &d.pair[k].first, &d.pair[k].second);
        d.present[k] = v.flagged ? 1 : 0;
        const bool flag = std::isfinite(d.t[k]) && d.t[k] > p.joint_bar;
        gfArcJumpSettle(*S.arcs[k], v, flag, p);
    }
}

}  // namespace

std::vector<GfJointDecisions> gfDecideStations(SlipQcChannel& qc, std::vector<GfStationStep>& steps,
                                               const std::vector<std::vector<GfHybridLink>>& hyb,
                                               const GfHybridFit& fit, bool parallel_on, int n_threads) {
    const GfArcJumpParams& p = qc.params.gf_jump;
    std::vector<GfJointDecisions> decided(steps.size());
    if (!p.jointArmed()) return decided;   // the present test decided as it stepped
    const RawSlipEpoch& epoch = qc.epoch;
    const int n_sta = static_cast<int>(steps.size());
    #pragma omp parallel for schedule(dynamic) num_threads(n_threads) if(parallel_on)
    for (int i = 0; i < n_sta; ++i) {
        const std::size_t si = static_cast<std::size_t>(i);
        GfStationStep& S = steps[si];
        if (!S.live) continue;
        GfJointDecisions& d = decided[si];
        try {
            d = GfJointDecisions(S.stepped.size());
            if (p.hybrid_m > 0) gfHybridDecide(p, S, hyb[si], fit, d);
            else                gfJointDecide(p, epoch, i, qc.hist[si], S, d);
        } catch (...) {
            d.error = std::current_exception();   // must not leave the parallel region: rethrown at the station's answer
        }
    }
    return decided;
}

namespace {

/// Add one station's decision counts to the run's.
void gfAddDecisionCounts(GfArcJumpCounters& C, const GfDecisionCounts& n) {
    C.hybrid_terms_none      += n.terms_none;
    C.hybrid_terms_warm      += n.terms_warm;
    C.hybrid_terms_cold      += n.terms_cold;
    C.hybrid_own_refused     += n.own_refused;
    C.hybrid_rejects_no_pair += n.rejects_no_pair;
}

/// The counters of one tested line of sight under the joint or hybrid form.
void gfCountJointTest(GfArcJumpCounters& C, const GfJointDecisions& d, std::size_t kk, const RawSlipObs& row,
                      const GfArcJumpVerdict& v, const std::string& sta_name, double tow) {
    if (!std::isfinite(d.t[kk])) {
        ++C.joint_no_term;
    } else {
        ++C.joint_tests;
        if (d.has_if[kk]) ++C.joint_tests_if;
        if (d.present[kk]) {
            ++C.joint_present_flag;
            if (v.flagged) ++C.joint_both;
        } else if (v.flagged) {
            ++C.joint_only;
        }
        if (d.t[kk] > C.joint_max_t || C.joint_max_t_id.empty()) {
            C.joint_max_t    = d.t[kk];
            C.joint_max_t_id = fmt::format("{}|{}@{:.0f}|el={:.1f}", sta_name, row.satellite,
                                           tow, row.elev_deg);
        }
    }
}

/// The witness rule: a flag within what the station's ionosphere makes by itself
/// stands only with a second witness on this line of sight at this epoch.  Returns whether the flag stands.
bool gfFlagStands(SlipQcChannel& qc, int i, const RawSlipObs& row, const GfArcJumpVerdict& v, double abs_r,
                  double s_sta_m, const std::string& sta_name, const SyncedEpoch& se, NetworkRunTraces& traces) {
    const GfArcJumpParams& p = qc.params.gf_jump;
    GfArcJumpCounters& C = qc.counters.gf_jump;
    const auto itd = qc.epoch.if_td_ratio.find({i, row.satellite});
    const bool witness =
        (itd != qc.epoch.if_td_ratio.end() && itd->second > kGfArcJumpIfTdWitnessFrac)
        || lossOfLock(row.lli1 | row.lli2, qc.params.lli_bits)
        || v.mw_dev_m > kGfArcJumpMwWitnessCyc * row.lambda_wl_m;
    if (!gfArcJumpWitnessKeeps(abs_r, s_sta_m, p.witness_k, witness)) {
        ++C.flags_unwitnessed;
        traces.emitEvent(se.time, "T1_gf_jump", "gf_jump_unwitnessed", row.satellite, sta_name,
                         abs_r, p.witness_k * s_sta_m, "kept_out",
                         fmt::format("{};{};r={:+.4f};bar={:.4f};s_sta={:.4f};s_link={:.4f};"
                                     "mw_dev={:.3f};el={:.1f}",
                                     row.sig1, row.sig2, v.r_m, v.thr_m, s_sta_m, v.s_link_m,
                                     v.mw_dev_m, row.elev_deg));
        return false;
    }
    if (std::isfinite(s_sta_m) && abs_r <= p.witness_k * s_sta_m) ++C.flags_witnessed;
    return true;
}

}  // namespace

void networkSlipDrainGfArcJump(SlipQcChannel& qc,
                               std::vector<NetStation>& stations,
                               const std::vector<bool>& present,
                               int i_lo, int n_sta_total,
                               bool carry_invariant, bool carry_warm,
                               std::set<std::pair<int, std::string>>& carry_slipped_ambs,
                               const SyncedEpoch& se, NetworkRunTraces& traces,
                               const std::shared_ptr<spdlog::logger>& log,
                               RelevelEpochState* relevel,
                               std::map<std::tuple<int, std::string, std::string>,
                                        RelevelPend>* relevel_pend,
                               const CommonBandEpoch* common_band,
                               bool parallel_on, int n_threads) {
    const GfArcJumpParams& p = qc.params.gf_jump;
    if (!p.armed || !qc.epoch.computed) return;
    if (qc.hist.size() < qc.epoch.rows.size()) qc.hist.resize(qc.epoch.rows.size());
    GfArcJumpCounters& C = qc.counters.gf_jump;
    const double now_s = static_cast<double>(se.time.week) * 604800.0 + se.time.tow;

    int n_flag = 0;
    std::string log_detail;
    const int n_rows = std::min(n_sta_total, static_cast<int>(qc.epoch.rows.size()));
    const int n_live = std::min(n_rows, static_cast<int>(stations.size()));
    const bool witness_rule = p.witness_k > 0.0;
    const bool joint        = p.jointArmed();
    const bool hybrid       = p.hybrid_m > 0;

    // Every station steps before any decides: the hybrid form's cold terms are fitted on the whole network's pool.
    std::vector<GfStationStep> steps = gfStepStations(qc, present, n_live, now_s, parallel_on, n_threads);
    GfHybridPool pool;
    const std::vector<std::vector<GfHybridLink>> hyb =
        hybrid ? gfHybridTerms(qc, steps, pool, parallel_on, n_threads)
               : std::vector<std::vector<GfHybridLink>>(steps.size());
    const GfHybridFit fit = hybrid ? gfFitHybridTerms(qc, pool) : GfHybridFit{};

    // The decisions, each station by its own task: no answer below writes anything a decision reads.
    const std::vector<GfJointDecisions> decided = gfDecideStations(qc, steps, hyb, fit, parallel_on, n_threads);

    // The answers, station by station in order.
    for (int i = 0; i < n_live; ++i) {
        const GfStationStep& S = steps[static_cast<std::size_t>(i)];
        if (!S.live) continue;
        RawSlipHistory& h = qc.hist[static_cast<std::size_t>(i)];
        const std::string& sta_name = stations[static_cast<std::size_t>(i)].name;
        const auto& stepped = S.stepped;
        const GfJointDecisions& d = decided[static_cast<std::size_t>(i)];
        if (d.error) std::rethrow_exception(d.error);
        gfAddDecisionCounts(C, d.counts);
        double s_sta_m = std::numeric_limits<double>::quiet_NaN();
        if (witness_rule) {
            std::vector<double> scales;
            for (const auto& [row, v] : stepped)
                if (v.tested && std::isfinite(v.s_link_m)) scales.push_back(v.s_link_m);
            s_sta_m = gfArcJumpMedian(std::move(scales));
        }
        for (std::size_t kk = 0; kk < stepped.size(); ++kk) {
            const RawSlipObs& row    = *stepped[kk].first;
            const GfArcJumpVerdict& v = stepped[kk].second;
            if (v.restarted) ++C.restarts;
            if (v.reseeded)  ++C.reseeds;
            if (!v.tested) continue;
            ++C.tests;
            ++h.gf_jump_tests;
            if (joint) gfCountJointTest(C, d, kk, row, v, sta_name, se.time.tow);
            if (v.n_clean > 0) {
                ++C.scale_tests;
                if (p.k * v.scale_m > p.floor_m) ++C.scale_bound;
            }
            const double abs_r = std::abs(v.r_m);
            gfJumpTrackMax(abs_r, C.max_abs_r_m, C.max_abs_r_id, sta_name, row.satellite,
                           se.time.tow, row.elev_deg);
            if (!v.flagged) {
                gfJumpTrackMax(abs_r, C.max_clean_r_m, C.max_clean_r_id, sta_name,
                               row.satellite, se.time.tow, row.elev_deg);
                continue;
            }

            if (witness_rule && !gfFlagStands(qc, i, row, v, abs_r, s_sta_m, sta_name, se, traces)) continue;

            // A flag: answer it.
            ++C.flags;
            ++h.gf_jump_flags;
            if (joint) ++(d.has_if[kk] ? C.joint_flags_if : C.joint_flags_no_if);
            if (const auto sat_id = SatId::parse(row.satellite))
                qc.epoch.gf_jump_flagged.insert(LosId{StationId{i}, *sat_id});
            const char* action = "diagnostic";
            GfJumpAction act;
            if (i < i_lo) {
                // A gauge-pinned station index (legacy pivot datum): its ambiguities are
                // never refloated locally.
                ++C.flags_pivot;
                action = "pivot";
            } else {
                act = gfJumpFreePair(qc, stations[static_cast<std::size_t>(i)], i,
                                     row.satellite, row.sig1, row.sig2, carry_invariant,
                                     carry_warm, carry_slipped_ambs, relevel, relevel_pend,
                                     common_band);
                C.bands_freed      += act.freed;
                C.bands_coincident += act.coincident;
                C.bands_cb_kept    += act.cb_kept;
                if (!carry_warm)             { ++C.flags_cold;       action = "diagnostic"; }
                else if (act.matched == 0)   { ++C.flags_no_arc;     action = "no_arc"; }
                else if (act.freed > 0)      { ++C.flags_freed;      action = "refloat"; }
                else if (act.coincident > 0) { ++C.flags_coincident; action = "coincident"; }
                else                         { ++C.flags_cb_kept;    action = "cb_kept"; }
            }
            traces.emitEvent(se.time, "T1_gf_jump", "gf_jump", row.satellite, sta_name,
                             hybrid ? d.p[kk] : joint ? d.t[kk] : abs_r,
                             hybrid ? kGfArcJumpHybridAlpha : joint ? p.joint_bar : v.thr_m, action,
                             fmt::format("{};{};r={:+.4f};step={:+.4f};ref={:+.4f};"
                                         "scale={:.4f};n={};el={:.1f}",
                                         row.sig1, row.sig2, v.r_m, v.step_m,
                                         v.ref_step_m, v.scale_m, v.n_clean, row.elev_deg)
                                 + (act.cb_kept_sigs.empty()
                                        ? std::string{}
                                        : ";cb_kept=" + act.cb_kept_sigs)
                                 + (joint ? fmt::format(";joint;pair=({},{});if={};present={}",
                                                        d.pair[kk].first, d.pair[kk].second,
                                                        d.has_if[kk] ? 1 : 0, d.present[kk] ? 1 : 0)
                                          : std::string{})
                                 + (hybrid ? fmt::format(";hybrid;T={:.1f};p={:.2e}", d.t[kk], d.p[kk])
                                           : std::string{}));
            if (++n_flag <= 12)
                log_detail += fmt::format("{}{}/{} r={:+.3f}", log_detail.empty() ? "" : ", ",
                                          sta_name, row.satellite, v.r_m);
        }
    }
    if (n_flag > 0)
        log->info("Network[GF arc jump]: TOW {:.1f} flagged {} arc(s){} [{}]",
                  se.time.tow, n_flag,
                  carry_warm ? " for refloat" : " (carry cold; diagnostic)", log_detail);
}

// =====================================================================
// Run-end report
// =====================================================================

int networkGfArcJumpRunEnd(const NetworkRunEndView& v) {
    const SlipQcChannel& slip_qc = v.run.engines.slip_qc;
    const GfArcJumpParams& p = slip_qc.params.gf_jump;
    if (!p.armed) return 0;
    const GfArcJumpCounters& C = slip_qc.counters.gf_jump;
    const auto& stations = v.setup.stations;

    v.log->info("Network (GF arc jump): {} test(s) over {} dual-band sample(s); "
                "{} flag(s) ({:.2e} per test): {} freed ({} band(s)), {} coincident with an "
                "earlier drain ({} band(s)), {} kept whole by the common-band verdict ({} "
                "band(s)), {} with no live arc, {} cold (diagnostic), {} at a pinned station.  "
                "Bar max({:.3f} m, {}*1.4826*MAD) over {} clean value(s) once {} are held: the "
                "scale was active on {} test(s) and set the bar on {}.  {} arc restart(s), {} "
                "reference re-seed(s) after {} consecutive flags.  Largest |r| {:.4f} m at {}; "
                "largest unflagged |r| {:.4f} m at {}.",
                C.tests, C.samples, C.flags,
                C.tests > 0 ? static_cast<double>(C.flags) / static_cast<double>(C.tests) : 0.0,
                C.flags_freed, C.bands_freed, C.flags_coincident, C.bands_coincident,
                C.flags_cb_kept, C.bands_cb_kept, C.flags_no_arc, C.flags_cold,
                C.flags_pivot, p.floor_m, p.k, p.window, p.min_count,
                C.scale_tests, C.scale_bound, C.restarts, C.reseeds, kGfArcJumpMaxFlagRun,
                C.max_abs_r_m, C.max_abs_r_id.empty() ? std::string("none") : C.max_abs_r_id,
                C.max_clean_r_m,
                C.max_clean_r_id.empty() ? std::string("none") : C.max_clean_r_id);

    // The stations with the most flags (a false-flag rate concentrates on a few
    // receivers, so the list is what a field arm is read by).
    std::vector<std::pair<long long, std::size_t>> by_sta;
    for (std::size_t i = 0; i < slip_qc.hist.size(); ++i)
        if (slip_qc.hist[i].gf_jump_flags > 0)
            by_sta.emplace_back(slip_qc.hist[i].gf_jump_flags, i);
    std::stable_sort(by_sta.begin(), by_sta.end(),
                     [](const auto& a, const auto& b) { return a.first > b.first; });
    std::string top;
    for (std::size_t k = 0; k < by_sta.size() && k < 10; ++k) {
        const std::size_t i = by_sta[k].second;
        const std::string name = i < stations.size() ? stations[i].name : fmt::format("#{}", i);
        top += fmt::format("{}{} {}/{}", top.empty() ? "" : ", ", name, by_sta[k].first,
                           slip_qc.hist[i].gf_jump_tests);
    }
    v.log->info("Network (GF arc jump): {} station(s) flagged; top (flags/tests): {}.",
                by_sta.size(), top.empty() ? std::string("none") : top);
    if (p.witness_k > 0.0)
        v.log->info("Network (GF arc jump): witness rule k {}: {} flag(s) within the station's ionospheric scale "
                    "kept out for want of a second witness (no response; events gf_jump_unwitnessed), {} kept by "
                    "a witness (IF-TD above {} of its bar, loss of lock, or MW off its median by {} wide-lane "
                    "cycle).",
                    p.witness_k, C.flags_unwitnessed, C.flags_witnessed, kGfArcJumpIfTdWitnessFrac,
                    kGfArcJumpMwWitnessCyc);

    if (p.joint_bar > 0.0 && p.hybrid_m == 0)
        v.log->info("Network (GF arc jump): JOINT FORM, bar {} on the log-likelihood ratio of the geometry-free, "
                    "wide-lane and ionosphere-free steps (card GFI): {} test(s) with a term ({} with the "
                    "ionosphere-free term), {} line(s) of sight with no scale for any term (not tested); {} flag(s): "
                    "{} with the ionosphere-free term, {} without it (the IF-TD reference satellite or no sample).  "
                    "Against the present bar max({:.3f} m, {}*1.4826*MAD) on the same tests: it would have flagged {}, "
                    "{} of them flagged by the joint form too; {} joint flag(s) it would not have raised.  Largest T "
                    "{:.1f} at {}.",
                    p.joint_bar, C.joint_tests, C.joint_tests_if, C.joint_no_term, C.flags, C.joint_flags_if,
                    C.joint_flags_no_if, p.floor_m, p.k, C.joint_present_flag, C.joint_both, C.joint_only,
                    C.joint_max_t, C.joint_max_t_id.empty() ? std::string("none") : C.joint_max_t_id);

    if (p.hybrid_m > 0)
        v.log->info("Network (GF arc jump): HYBRID FORM, m {}, alpha {} (card GFI2): {} test(s) with a term ({} with "
                    "the ionosphere-free term), {} with no term; {} flag(s): {} with the ionosphere-free term, {} "
                    "without it; {} step(s) with p below alpha that no integer pair fits better than no slip (not "
                    "flagged).  Terms in the line of sight's own variance {}, in the station's cross-section {}, "
                    "absent {}.  Cold fits on the network's pool: {} term-epoch(s), {} with nu fixed (small pool), "
                    "mean nu {:.2f}.  Against the present bar on the same tests: it would have flagged {}, {} of "
                    "them flagged here too; {} flag(s) it would not have raised.  Largest T {:.1f} at {}.",
                    p.hybrid_m, kGfArcJumpHybridAlpha, C.joint_tests, C.joint_tests_if, C.joint_no_term, C.flags,
                    C.joint_flags_if, C.joint_flags_no_if, C.hybrid_rejects_no_pair, C.hybrid_terms_warm,
                    C.hybrid_terms_cold,
                    C.hybrid_terms_none, C.hybrid_fits, C.hybrid_fits_cold_nu,
                    C.hybrid_fits > 0 ? C.hybrid_nu_sum / static_cast<double>(C.hybrid_fits) : 0.0,
                    C.joint_present_flag, C.joint_both, C.joint_only, C.joint_max_t,
                    C.joint_max_t_id.empty() ? std::string("none") : C.joint_max_t_id);
    if (p.hybrid_m > 0 && p.own_scale_check)
        v.log->info("Network (GF arc jump): own ionosphere-free scale not believed beside the station's other lines of sight "
                    "and the network's (the ratio of the variances under its quantile at {:g}) at {} of {} term(s); theirs stood in.",
                    kGfArcJumpHybridAlpha, C.hybrid_own_refused, C.joint_tests_if);

    if (C.tests == 0)
        v.log->warn("Network (GF arc jump): network.cycle_slip.gf_arc_jump is armed "
                    "and tested NOTHING.  The raw observables were not computed, or no arc "
                    "held three consecutive dual-band samples: the trigger is inert this run "
                    "(standing invariant 4).");
    return 0;
}

} // namespace GnssProcessor
