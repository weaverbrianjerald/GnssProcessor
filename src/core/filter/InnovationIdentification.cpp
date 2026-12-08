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

/// The slip columns of the satellites.
struct SlipRows {
    /// Per satellite and phase signal, the rows of the column and their signs.
    std::map<std::string, std::map<std::string, std::vector<std::pair<Eigen::Index, double>>>> by_satellite;
    int phase_rows{ 0 };   ///< Rows that are phases.
};

/// The slip columns on @p m rows.
SlipRows slipRows(const std::vector<std::string>& row_ids, const std::vector<std::string>& row_signals, Eigen::Index m) {
    SlipRows out;
    for (Eigen::Index i = 0; i < m; ++i) {
        const auto ui = static_cast<size_t>(i);
        if (ui >= row_ids.size() || ui >= row_signals.size()) break;
        const std::string& sig = row_signals[ui];
        if (sig.empty() || sig[0] != 'L') continue;
        ++out.phase_rows;
        const SatPairId pid = SatPairId::parse(row_ids[ui]);
        out.by_satellite[pid.primary][sig].emplace_back(i, 1.0);
        if (!pid.reference.empty()) out.by_satellite[pid.reference][sig].emplace_back(i, -1.0);
    }
    return out;
}

/// The columns of one satellite as a matrix of @p m rows, a column per signal.
Eigen::MatrixXd slipColumns(const std::map<std::string, std::vector<std::pair<Eigen::Index, double>>>& by_signal,
                            Eigen::Index m) {
    Eigen::MatrixXd C = Eigen::MatrixXd::Zero(m, static_cast<Eigen::Index>(by_signal.size()));
    Eigen::Index j = 0;
    for (const auto& [sig, entries] : by_signal) {
        for (const auto& [row, sign] : entries) C(row, j) = sign;
        ++j;
    }
    return C;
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

    const SlipRows slip_rows = slipRows(row_ids, row_signals, m);
    if (slip_rows.by_satellite.empty()) return out;

    struct Hyp { std::string sat; std::vector<std::string> sigs; Eigen::MatrixXd C; double T{ 0.0 }; Eigen::VectorXd est; bool ok{ false }; };
    std::vector<Hyp> hyps;
    for (const auto& [sat, by_sig] : slip_rows.by_satellite) {
        Hyp h;
        h.sat = sat;
        h.C = slipColumns(by_sig, m);
        for (const auto& [sig, entries] : by_sig) h.sigs.push_back(sig);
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
    out.phase_rows = slip_rows.phase_rows;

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

UnpromptedReset decideUnpromptedReset(const InnovationIdentity& id, const UnpromptedEvidence& evidence, double limit_m) {
    if (!(limit_m > 0.0) || !id.valid || !id.clear) return UnpromptedReset::No;
    if (evidence.pivot) return UnpromptedReset::Pivot;
    if (!std::isfinite(evidence.slip_m)) return UnpromptedReset::NoSize;
    if (evidence.held) return UnpromptedReset::Held;
    if (!std::isfinite(evidence.before_m)) return UnpromptedReset::NoStep;
    if (std::abs(evidence.stepM()) < limit_m) return UnpromptedReset::SmallStep;
    if (std::abs(evidence.slip_m) < limit_m) return UnpromptedReset::Small;
    return evidence.others < kUnpromptedOthers ? UnpromptedReset::NoSpare : UnpromptedReset::Reset;
}

std::string unpromptedEvidenceText(const UnpromptedEvidence& evidence) {
    // To the millimetre; the added 0 takes the sign off a zero.
    const auto metres = [](double value, const char* unit) {
        return std::isfinite(value) ? fmt::format("{:+.3f}{}", std::round(1000.0 * value) / 1000.0 + 0.0, unit)
                                    : std::string("none");
    };
    const int needed = kUnpromptedOthers - 1;   // those that measure the displacement
    return fmt::format("ionosphere-free slip {}, before {}, step {}; {} others, {} to spare",
                       metres(evidence.slip_m, " m"), metres(evidence.before_m, ""), metres(evidence.stepM(), ""),
                       evidence.others, std::max(evidence.others - needed, 0));
}

PhaseResiduals phaseResiduals(const std::vector<std::string>& row_ids, const std::vector<std::string>& row_signals,
                              const Eigen::VectorXd& residuals) {
    PhaseResiduals out;
    const size_t rows = std::min({ row_ids.size(), row_signals.size(), static_cast<size_t>(residuals.size()) });
    for (size_t i = 0; i < rows; ++i) {
        const std::string& sig = row_signals[i];
        const double value = residuals(static_cast<Eigen::Index>(i));
        if (sig.empty() || sig[0] != 'L' || !std::isfinite(value)) continue;
        const SatPairId pid = SatPairId::parse(row_ids[i]);
        out[pid.primary][sig] = value;
        if (!pid.reference.empty()) out[pid.reference][sig] = 0.0;
    }
    return out;
}

Eigen::VectorXd residualsOnRows(const PhaseResiduals& before, const std::vector<std::string>& row_ids,
                                const std::vector<std::string>& row_signals) {
    const double none = std::numeric_limits<double>::quiet_NaN();
    const auto at = [&](const std::string& sat, const std::string& sig) {
        const auto own = before.find(sat);
        if (own == before.end()) return none;
        const auto value = own->second.find(sig);
        return value == own->second.end() ? none : value->second;
    };
    Eigen::VectorXd out = Eigen::VectorXd::Constant(static_cast<Eigen::Index>(row_ids.size()), none);
    for (size_t i = 0; i < row_ids.size() && i < row_signals.size(); ++i) {
        const SatPairId pid = SatPairId::parse(row_ids[i]);
        out(static_cast<Eigen::Index>(i)) =
            at(pid.primary, row_signals[i]) - (pid.reference.empty() ? 0.0 : at(pid.reference, row_signals[i]));
    }
    return out;
}

std::map<std::string, double> satelliteSlip(const std::string& sat, const std::vector<std::string>& row_ids,
                                            const std::vector<std::string>& row_signals, const Eigen::VectorXd& v,
                                            const Eigen::MatrixXd& S_inv) {
    const Eigen::Index m = v.size();
    if (m == 0 || S_inv.rows() != m || S_inv.cols() != m) return {};
    const SlipRows slip_rows = slipRows(row_ids, row_signals, m);
    const auto own = slip_rows.by_satellite.find(sat);
    if (own == slip_rows.by_satellite.end()) return {};
    for (const auto& [sig, entries] : own->second)
        if (std::none_of(entries.begin(), entries.end(), [&](const auto& e) { return std::isfinite(v(e.first)); }))
            return {};

    Eigen::VectorXd known = v;
    for (Eigen::Index i = 0; i < m; ++i)
        if (!std::isfinite(known(i))) known(i) = 0.0;
    double T = 0.0;
    Eigen::VectorXd est;
    if (!hypothesis(slipColumns(own->second, m), S_inv * known, S_inv, T, est)) return {};
    std::map<std::string, double> out;
    Eigen::Index j = 0;
    for (const auto& [sig, entries] : own->second) out[sig] = est(j++);
    return out;
}

int otherSatellites(const std::string& sat, const std::vector<std::string>& row_ids, const Eigen::VectorXd& before) {
    std::map<std::string, int> phases;   // with a residual at the epoch before
    for (size_t i = 0; i < row_ids.size() && static_cast<Eigen::Index>(i) < before.size(); ++i)
        if (std::isfinite(before(static_cast<Eigen::Index>(i)))) ++phases[SatPairId::parse(row_ids[i]).primary];
    phases.erase(sat);
    return static_cast<int>(std::count_if(phases.begin(), phases.end(), [](const auto& p) { return p.second >= 2; }));
}

double ionosphereFreeSlip(const std::map<std::string, double>& slip_m, const std::map<std::string, double>& lambda_m) {
    const double none = std::numeric_limits<double>::quiet_NaN();
    if (slip_m.size() != 2) return none;
    double slip[2], lambda2[2];   // the estimate and the squared wavelength of each phase
    int k = 0;
    for (const auto& [sig, est] : slip_m) {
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
