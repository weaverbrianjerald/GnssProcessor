/**
 * @file InnovationIdentification.cpp
 * @brief The slipped satellite named from the innovations.  See InnovationIdentification.hpp.
 */

#include "filter/InnovationIdentification.hpp"

#include <fmt/format.h>

#include "common/GnssIdentity.hpp"   // SatPairId

#include <algorithm>
#include <cmath>
#include <limits>

namespace GnssProcessor {

namespace {

/// Lower regularized incomplete gamma P(a, x).
double gammaP(double a, double x) {
    if (x <= 0.0) return 0.0;
    const double gln = std::lgamma(a);
    if (x < a + 1.0) {
        double ap = a, sum = 1.0 / a, del = sum;
        for (int n = 0; n < 2000; ++n) {
            ap += 1.0; del *= x / ap; sum += del;
            if (std::abs(del) < std::abs(sum) * 1e-15) break;
        }
        return sum * std::exp(-x + a * std::log(x) - gln);
    }
    constexpr double tiny = 1e-300;
    double b = x + 1.0 - a, c = 1.0 / tiny, d = 1.0 / b, h = d;
    for (int i = 1; i < 2000; ++i) {
        const double an = -i * (i - a);
        b += 2.0;
        d = an * d + b; if (std::abs(d) < tiny) d = tiny;
        c = b + an / c; if (std::abs(c) < tiny) c = tiny;
        d = 1.0 / d;
        const double del = d * c;
        h *= del;
        if (std::abs(del - 1.0) < 1e-15) break;
    }
    return 1.0 - std::exp(-x + a * std::log(x) - gln) * h;
}

/// T = b^T N^-1 b of the hypothesis with columns C, and its estimate N^-1 b; false when N is singular.
bool hypothesis(const Eigen::MatrixXd& C, const Eigen::VectorXd& Siv, const Eigen::MatrixXd& S_inv,
                double& T, Eigen::VectorXd& est) {
    const Eigen::VectorXd b = C.transpose() * Siv;
    const Eigen::MatrixXd N = C.transpose() * S_inv * C;
    Eigen::LDLT<Eigen::MatrixXd> ldlt(N);
    if (ldlt.info() != Eigen::Success || !(ldlt.vectorD().minCoeff() > 1e-12 * N.diagonal().maxCoeff())) return false;
    est = ldlt.solve(b);
    T = b.dot(est);
    return true;
}

} // namespace

double chiSquareUpperQuantile(double p, int dof) {
    if (!(p > 0.0) || dof < 1) return std::numeric_limits<double>::infinity();
    double lo = 0.0, hi = 20.0 * dof + 200.0;
    for (int i = 0; i < 200; ++i) {
        const double mid = 0.5 * (lo + hi);
        if (1.0 - gammaP(0.5 * dof, 0.5 * mid) > p) lo = mid;
        else                                      hi = mid;
    }
    return 0.5 * (lo + hi);
}

InnovationIdentity identifySlippedSatellite(const std::vector<std::string>& row_ids,
                                            const std::vector<std::string>& row_signals,
                                            const Eigen::VectorXd& v, const Eigen::MatrixXd& S_inv,
                                            double alpha) {
    InnovationIdentity out;
    const Eigen::Index m = v.size();
    if (m == 0 || S_inv.rows() != m || S_inv.cols() != m) return out;

    // Per satellite and phase signal, the rows of its slip column and their signs.
    int phase_rows = 0;
    std::map<std::string, std::map<std::string, std::vector<std::pair<Eigen::Index, double>>>> cols;
    for (Eigen::Index i = 0; i < m; ++i) {
        const auto ui = static_cast<size_t>(i);
        if (ui >= row_ids.size() || ui >= row_signals.size()) break;
        const std::string& sig = row_signals[ui];
        if (sig.empty() || sig[0] != 'L') continue;
        ++phase_rows;
        const SatPairId pid = SatPairId::parse(row_ids[ui]);
        cols[pid.primary][sig].emplace_back(i, 1.0);
        if (!pid.reference.empty()) cols[pid.reference][sig].emplace_back(i, -1.0);
    }
    if (cols.empty()) return out;

    struct Hyp { std::string sat; std::vector<std::string> sigs; Eigen::MatrixXd C; double T{ 0.0 }; Eigen::VectorXd est; bool ok{ false }; };
    std::vector<Hyp> hyps;
    for (const auto& [sat, by_sig] : cols) {
        Hyp h;
        h.sat = sat;
        h.C = Eigen::MatrixXd::Zero(m, static_cast<Eigen::Index>(by_sig.size()));
        Eigen::Index j = 0;
        for (const auto& [sig, entries] : by_sig) {
            for (const auto& [row, sign] : entries) h.C(row, j) = sign;
            h.sigs.push_back(sig);
            ++j;
        }
        hyps.push_back(std::move(h));
    }
    const Eigen::VectorXd Siv = S_inv * v;
    for (Hyp& h : hyps) h.ok = hypothesis(h.C, Siv, S_inv, h.T, h.est);

    const Hyp* best = nullptr;
    for (const Hyp& h : hyps)
        if (h.ok && (!best || h.T > best->T)) best = &h;
    if (!best) return out;

    const double alpha0 = alpha / static_cast<double>(hyps.size());
    out.valid = true;
    out.sat   = best->sat;
    out.q     = static_cast<int>(best->C.cols());
    out.stat  = best->T;
    out.crit  = chiSquareUpperQuantile(alpha0, out.q);
    for (size_t k = 0; k < best->sigs.size(); ++k) out.slip_m[best->sigs[k]] = best->est(static_cast<Eigen::Index>(k));

    // The conditional step: every other satellite with the named one's slip in the model.
    bool all_under = true;
    double worst_ratio = -1.0;
    double third_ratio = -1.0;
    const Hyp* runner = nullptr;
    for (const Hyp& h : hyps) {
        if (&h == best || !h.ok) continue;
        Eigen::MatrixXd CAB(m, best->C.cols() + h.C.cols());
        CAB << best->C, h.C;
        double TAB = 0.0;
        Eigen::VectorXd est;
        if (!hypothesis(CAB, Siv, S_inv, TAB, est)) continue;   // not separable from the named one
        const double cond = std::max(TAB - best->T, 0.0);
        const double crit = chiSquareUpperQuantile(alpha0, static_cast<int>(h.C.cols()));
        if (cond > crit) all_under = false;
        if (cond / crit > worst_ratio) {
            if (runner) {   // the former runner-up becomes the third candidate
                out.third = out.runner_up;
                out.third_conditional = out.runner_up_conditional;
                out.third_crit = out.runner_up_crit;
                third_ratio = worst_ratio;
            }
            worst_ratio = cond / crit;
            out.runner_up = h.sat;
            out.runner_up_conditional = cond;
            out.runner_up_crit = crit;
            runner = &h;
        } else if (cond / crit > third_ratio) {
            third_ratio = cond / crit;
            out.third = h.sat;
            out.third_conditional = cond;
            out.third_crit = crit;
        }
    }
    out.clear = out.stat > out.crit && all_under;
    out.phase_rows = phase_rows;

    // Separability of the named satellite and its runner-up: the largest canonical correlation of their columns
    // and the probability that the runner-up's statistic exceeds the named one's under "the named one slipped".
    if (runner) {
        out.runner_up_corr = largestCanonicalCorrelation(best->C, runner->C, S_inv);
        const double z = std::sqrt(std::max(out.stat, 0.0)) * std::sqrt(std::max(1.0 - out.runner_up_corr, 0.0) / 2.0);
        out.misident_prob = 0.5 * std::erfc(z / std::sqrt(2.0));
    }
    return out;
}

std::string identityDefaultLogLine(const InnovationIdentity& id, int step) {
    if (!id.valid) return fmt::format("Innovation identification step {}: no phase hypothesis", step);
    std::string text = fmt::format("Innovation identification step {}: {} T {:.1f} {} {:.1f} ({})", step, id.sat,
                                   id.stat, id.stat > id.crit ? ">" : "<=", id.crit, id.clear ? "clear" : "not clear");
    if (!id.runner_up.empty())
        text += fmt::format(", runner-up {} T_cond {:.1f} {} {:.1f} (rho {:.3f}, p_mis {:.2e})", id.runner_up,
                            id.runner_up_conditional, id.runner_up_conditional > id.runner_up_crit ? ">" : "<=",
                            id.runner_up_crit, id.runner_up_corr, id.misident_prob);
    if (!id.third.empty())
        text += fmt::format(", third {} T_cond {:.1f} {} {:.1f}", id.third, id.third_conditional,
                            id.third_conditional > id.third_crit ? ">" : "<=", id.third_crit);
    return text;
}

double largestCanonicalCorrelation(const Eigen::MatrixXd& CA, const Eigen::MatrixXd& CB, const Eigen::MatrixXd& S_inv) {
    const Eigen::MatrixXd NA  = CA.transpose() * S_inv * CA;
    const Eigen::MatrixXd NB  = CB.transpose() * S_inv * CB;
    const Eigen::MatrixXd NAB = CA.transpose() * S_inv * CB;
    Eigen::LLT<Eigen::MatrixXd> la(NA), lb(NB);
    if (la.info() != Eigen::Success || lb.info() != Eigen::Success) return 1.0;
    // M = L_A^-1 N_AB L_B^-T.
    const Eigen::MatrixXd left = la.matrixL().solve(NAB);
    const Eigen::MatrixXd M = lb.matrixL().solve(left.transpose()).transpose();
    if (M.size() == 0) return 0.0;
    Eigen::JacobiSVD<Eigen::MatrixXd> svd(M);
    return std::clamp(svd.singularValues()(0), 0.0, 1.0);
}

IdentityStep decideIdentityStep(const InnovationIdentity& id, double alpha) {
    if (!id.valid || !(id.stat > id.crit)) return IdentityStep::Quiet;
    if (id.clear) return IdentityStep::Act;
    return id.misident_prob <= alpha ? IdentityStep::Act : IdentityStep::NotSeparable;
}

bool iterationBoundAllows(int acted_columns, int q, int phase_rows) {
    return 2 * (acted_columns + q) <= phase_rows;
}

UnpromptedReset decideUnpromptedReset(const InnovationIdentity& id, bool pivot, double slip_m, double limit_m) {
    if (!(limit_m > 0.0) || !id.valid || !id.clear) return UnpromptedReset::No;
    if (pivot) return UnpromptedReset::Pivot;
    if (!std::isfinite(slip_m)) return UnpromptedReset::NoSize;
    return std::abs(slip_m) >= limit_m ? UnpromptedReset::Reset : UnpromptedReset::Small;
}

double identityIonosphereFreeSlip(const InnovationIdentity& id, const std::map<std::string, double>& lambda_m) {
    const double none = std::numeric_limits<double>::quiet_NaN();
    if (id.slip_m.size() != 2) return none;
    double slip[2], lambda2[2];   // the estimate and the squared wavelength of each phase
    int k = 0;
    for (const auto& [sig, est] : id.slip_m) {
        const auto it = lambda_m.find(sig);
        if (it == lambda_m.end() || !(it->second > 0.0)) return none;
        slip[k]    = est;
        lambda2[k] = it->second * it->second;
        ++k;
    }
    if (lambda2[0] == lambda2[1]) return none;
    return (lambda2[1] * slip[0] - lambda2[0] * slip[1]) / (lambda2[1] - lambda2[0]);
}

bool identitySlipReachesFloor(const InnovationIdentity& id, const std::map<std::string, double>& lambda_m,
                              double floor_frac) {
    if (!(floor_frac > 0.0)) return true;
    for (const auto& [sig, est] : id.slip_m) {
        const auto it = lambda_m.find(sig);
        if (it != lambda_m.end() && it->second > 0.0 && std::abs(est) >= floor_frac * it->second) return true;
    }
    return false;
}

} // namespace GnssProcessor
