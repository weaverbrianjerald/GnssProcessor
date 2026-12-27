/**
 * @file GrossRowTest.cpp
 * @brief The consumer's gross-error test of each satellite's code before the epoch's update: the
 *        statistic, its null, the abstention and the exclusion episodes (GrossRowTest.hpp).
 */

#include "realtime/GrossRowTest.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>

namespace GnssProcessor {

GrossRowMode parseGrossRowMode(const std::string& text) {
    if (text == "measure") return GrossRowMode::Measure;
    if (text == "act") return GrossRowMode::Act;
    return GrossRowMode::Off;
}

const char* grossRowModeName(GrossRowMode mode) {
    switch (mode) {
        case GrossRowMode::Measure: return "measure";
        case GrossRowMode::Act:     return "act";
        default:                    return "off";
    }
}

namespace gross_row {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kMadScale = 1.4826;

/// Upper tail of the chi-square distribution, exact (closed forms for even and odd dof).
double chiSquareUpper(double x, int k) {
    if (x <= 0.0) return 1.0;
    if (k % 2 == 0) {
        double term = 1.0, sum = 1.0;
        for (int i = 1; i < k / 2; ++i) { term *= (x / 2.0) / i; sum += term; }
        return std::exp(-x / 2.0) * sum;
    }
    double sum = std::erfc(std::sqrt(x / 2.0));
    double term = std::sqrt(2.0 * x / kPi) * std::exp(-x / 2.0);
    for (int i = 1; i <= (k - 1) / 2; ++i) { sum += term; term *= x / (2.0 * i + 1.0); }
    return sum;
}

double median(std::vector<double> v) {
    if (v.empty()) return 0.0;
    const std::size_t n = v.size();
    std::nth_element(v.begin(), v.begin() + n / 2, v.end());
    const double hi = v[n / 2];
    if (n % 2 == 1) return hi;
    const double lo = *std::max_element(v.begin(), v.begin() + n / 2);
    return 0.5 * (lo + hi);
}

/// 1.4826 times the median absolute deviation about @p centre.
double robustSpread(const std::vector<double>& v, double centre) {
    std::vector<double> dev;
    dev.reserve(v.size());
    for (double x : v) dev.push_back(std::fabs(x - centre));
    return kMadScale * median(dev);
}

double ionoCoefficient(double f_ref, double f) { return (f_ref / f) * (f_ref / f); }

/// The key of a satellite's band set ("125"): satellites with the same key share the residual basis.
std::string bandKey(const SatInput& s) {
    std::string k;
    for (const auto& b : s.code) k.push_back(b.digit);
    std::sort(k.begin(), k.end());
    return k;
}

/**
 * An orthonormal basis (columns) of the complement of span{1, mu} in R^n, n >= 3, by Gram-Schmidt
 * over the unit vectors.  Bands are taken in ascending digit order so satellites with the same band
 * set share the basis.
 */
std::vector<std::vector<double>> nullBasis(const std::vector<double>& mu) {
    const std::size_t n = mu.size();
    std::vector<std::vector<double>> q;
    auto addIfIndependent = [&](std::vector<double> v) {
        for (const auto& b : q) {
            const double d = std::inner_product(v.begin(), v.end(), b.begin(), 0.0);
            for (std::size_t i = 0; i < n; ++i) v[i] -= d * b[i];
        }
        const double nrm = std::sqrt(std::inner_product(v.begin(), v.end(), v.begin(), 0.0));
        if (nrm < 1e-9) return false;
        for (double& x : v) x /= nrm;
        q.push_back(std::move(v));
        return true;
    };
    addIfIndependent(std::vector<double>(n, 1.0));
    addIfIndependent(mu);
    const std::size_t n_range = q.size();
    for (std::size_t i = 0; i < n && q.size() < n; ++i) {
        std::vector<double> e(n, 0.0);
        e[i] = 1.0;
        addIfIndependent(e);
    }
    return {q.begin() + static_cast<long>(n_range), q.end()};
}

/// z^T C^-1 z for a small symmetric positive-definite C (Gaussian elimination).
double quadForm(std::vector<std::vector<double>> C, std::vector<double> z) {
    const std::size_t n = z.size();
    std::vector<double> x = z;
    for (std::size_t k = 0; k < n; ++k) {
        std::size_t p = k;
        for (std::size_t i = k + 1; i < n; ++i)
            if (std::fabs(C[i][k]) > std::fabs(C[p][k])) p = i;
        std::swap(C[k], C[p]);
        std::swap(x[k], x[p]);
        if (std::fabs(C[k][k]) < 1e-30) return 0.0;
        for (std::size_t i = k + 1; i < n; ++i) {
            const double f = C[i][k] / C[k][k];
            for (std::size_t j = k; j < n; ++j) C[i][j] -= f * C[k][j];
            x[i] -= f * x[k];
        }
    }
    for (std::size_t k = n; k-- > 0;) {
        for (std::size_t j = k + 1; j < n; ++j) x[k] -= C[k][j] * x[j];
        x[k] /= C[k][k];
    }
    return std::inner_product(z.begin(), z.end(), x.begin(), 0.0);
}

/// One satellite's code bands in ascending digit order.
std::vector<CodeBand> sortedBands(const SatInput& s) {
    std::vector<CodeBand> b = s.code;
    std::sort(b.begin(), b.end(), [](const CodeBand& a, const CodeBand& c) { return a.digit < c.digit; });
    return b;
}

/// The cross-section test of one constellation's code (range statistic and band-fit residual).
void testCode(const std::vector<SatInput>& in, const std::vector<std::size_t>& idx, EpochVerdict& out,
              ConstellationVerdict& cv) {
    std::vector<double> range(in.size(), 0.0), var(in.size(), 0.0);
    std::vector<std::size_t> coded;
    for (std::size_t i : idx) {
        if (!rangeEstimate(in[i], range[i], var[i])) continue;
        var[i] += in[i].geom_var_m2;
        coded.push_back(i);
    }
    cv.n_code = coded.size();
    if (coded.size() < kMinSatellites) return;
    cv.tested = true;

    // The centre: the multi-band satellites (all, when fewer than three have two or more bands).
    std::vector<std::size_t> centre_set;
    for (std::size_t i : coded)
        if (in[i].code.size() >= 2) centre_set.push_back(i);
    if (centre_set.size() < 3) centre_set = coded;
    std::vector<double> r_c, v_c;
    for (std::size_t i : centre_set) { r_c.push_back(range[i]); v_c.push_back(var[i]); }
    const double centre = median(r_c);
    const double centre_var = (kPi / 2.0) * median(v_c) / static_cast<double>(centre_set.size());
    const double s_rob = robustSpread(r_c, centre);

    for (std::size_t i : coded) {
        SatVerdict& v = out.sats[i];
        v.tested = true;
        v.n_bands = static_cast<int>(in[i].code.size());
        v.range_m = range[i];
        v.centre_m = centre;
        v.sigma_m = std::sqrt(var[i] + centre_var);
        v.robust_m = s_rob;
        v.T = std::fabs(range[i] - centre) / std::max(v.sigma_m, s_rob);
        v.over = v.T > kNormalCrit;
    }

    // The band-fit residual: satellites with three or more bands, centred within their band set.
    std::map<std::string, std::vector<std::size_t>> groups;
    for (std::size_t i : coded)
        if (in[i].code.size() >= 3) groups[bandKey(in[i])].push_back(i);
    for (const auto& [key, members] : groups) {
        if (members.size() < kMinResidualGroup) continue;
        const SatInput& first = in[members.front()];
        const std::vector<CodeBand> fb = sortedBands(first);
        std::vector<double> mu;
        for (const auto& b : fb) mu.push_back(ionoCoefficient(first.f_ref_hz, b.freq_hz));
        const auto N = nullBasis(mu);
        const std::size_t m = N.size();
        if (m == 0) continue;
        std::vector<std::vector<double>> z(members.size(), std::vector<double>(m, 0.0));
        std::vector<std::vector<std::vector<double>>> C(members.size(),
                                                        std::vector<std::vector<double>>(m, std::vector<double>(m, 0.0)));
        for (std::size_t g = 0; g < members.size(); ++g) {
            const std::vector<CodeBand> b = sortedBands(in[members[g]]);
            for (std::size_t k = 0; k < m; ++k) {
                for (std::size_t j = 0; j < b.size(); ++j) z[g][k] += N[k][j] * b[j].u_m;
                for (std::size_t l = 0; l < m; ++l)
                    for (std::size_t j = 0; j < b.size(); ++j) C[g][k][l] += N[k][j] * b[j].var_m2 * N[l][j];
            }
        }
        std::vector<double> zc(m), cvar(m), srob(m);
        for (std::size_t k = 0; k < m; ++k) {
            std::vector<double> col, dia;
            for (std::size_t g = 0; g < members.size(); ++g) { col.push_back(z[g][k]); dia.push_back(C[g][k][k]); }
            zc[k] = median(col);
            cvar[k] = (kPi / 2.0) * median(dia) / static_cast<double>(members.size());
            srob[k] = robustSpread(col, zc[k]);
        }
        const double crit = chiSquareCrit(static_cast<int>(m));
        for (std::size_t g = 0; g < members.size(); ++g) {
            std::vector<double> d(m);
            auto Cg = C[g];
            for (std::size_t k = 0; k < m; ++k) {
                d[k] = z[g][k] - zc[k];
                Cg[k][k] = std::max(Cg[k][k] + cvar[k], srob[k] * srob[k]);
            }
            SatVerdict& v = out.sats[members[g]];
            v.resid_tested = true;
            v.resid_dof = static_cast<int>(m);
            v.resid_chi2 = quadForm(Cg, d);
            v.resid_crit = crit;
            if (v.resid_chi2 > crit) v.over = true;
        }
    }

    for (std::size_t i : coded) cv.n_over += out.sats[i].over ? 1 : 0;
    cv.abstained = static_cast<double>(cv.n_over) > kMaxFraction * static_cast<double>(coded.size());
    for (std::size_t i : coded) out.sats[i].declared = out.sats[i].over && !cv.abstained;
}

/// The phase half (measured only): the same cross-section on the L1 phase prefit.
void testPhase(const std::vector<SatInput>& in, const std::vector<std::size_t>& idx, EpochVerdict& out,
               ConstellationVerdict& cv) {
    std::vector<std::size_t> ph;
    for (std::size_t i : idx)
        if (in[i].phase_testable) ph.push_back(i);
    cv.n_phase = ph.size();
    if (ph.size() < kMinSatellites) return;
    cv.phase_tested = true;
    std::vector<double> u, var;
    for (std::size_t i : ph) { u.push_back(in[i].phase_u_m); var.push_back(in[i].phase_var_m2); }
    const double centre = median(u);
    const double centre_var = (kPi / 2.0) * median(var) / static_cast<double>(ph.size());
    const double s_rob = robustSpread(u, centre);
    std::vector<bool> over(ph.size(), false);
    for (std::size_t j = 0; j < ph.size(); ++j) {
        SatVerdict& v = out.sats[ph[j]];
        v.phase_tested = true;
        v.phase_d_m = u[j] - centre;
        v.phase_scale_m = std::max(std::sqrt(var[j] + centre_var), s_rob);
        v.phase_T = std::fabs(v.phase_d_m) / v.phase_scale_m;
        over[j] = v.phase_T > kNormalCrit;
        cv.n_phase_over += over[j] ? 1 : 0;
    }
    cv.phase_abstained = static_cast<double>(cv.n_phase_over) > kMaxFraction * static_cast<double>(ph.size());
    for (std::size_t j = 0; j < ph.size(); ++j) out.sats[ph[j]].phase_over = over[j] && !cv.phase_abstained;
}

}  // namespace

double chiSquareCrit(int dof) {
    if (dof < 1) dof = 1;
    double lo = 0.0, hi = 400.0;
    for (int it = 0; it < 200; ++it) {
        const double mid = 0.5 * (lo + hi);
        if (chiSquareUpper(mid, dof) > kAlpha) lo = mid;
        else hi = mid;
    }
    return 0.5 * (lo + hi);
}

bool rangeEstimate(const SatInput& s, double& range, double& var) {
    if (s.code.empty()) return false;
    if (s.code.size() == 1) {
        const CodeBand& b = s.code.front();
        const double mu = ionoCoefficient(s.f_ref_hz, b.freq_hz);
        range = b.u_m - (s.has_iono ? mu * s.iono_ref_m : 0.0);
        var = b.var_m2 + mu * mu * (s.has_iono ? s.iono_var_m2 : s.iono_prior_var_m2);
        return true;
    }
    // Weighted least squares of u_b = rho + mu_b I.
    double n00 = 0.0, n01 = 0.0, n11 = 0.0, r0 = 0.0, r1 = 0.0;
    for (const auto& b : s.code) {
        const double w = 1.0 / std::max(b.var_m2, 1e-12);
        const double mu = ionoCoefficient(s.f_ref_hz, b.freq_hz);
        n00 += w; n01 += w * mu; n11 += w * mu * mu;
        r0 += w * b.u_m; r1 += w * mu * b.u_m;
    }
    const double det = n00 * n11 - n01 * n01;
    if (std::fabs(det) < 1e-30) return false;
    range = (n11 * r0 - n01 * r1) / det;
    var = n11 / det;
    return true;
}

EpochVerdict evaluateGrossRows(const std::vector<SatInput>& in) {
    EpochVerdict out;
    out.sats.resize(in.size());
    std::map<System, std::vector<std::size_t>> by_sys;
    for (std::size_t i = 0; i < in.size(); ++i) {
        out.sats[i].sat = in[i].sat;
        out.sats[i].sys = in[i].sys;
        out.sats[i].n_bands = static_cast<int>(in[i].code.size());
        by_sys[in[i].sys].push_back(i);
    }
    for (const auto& [sys, idx] : by_sys) {
        ConstellationVerdict cv;
        cv.sys = sys;
        testCode(in, idx, out, cv);
        testPhase(in, idx, out, cv);
        out.cons.push_back(cv);
    }
    return out;
}

std::vector<GrossRowEpisodes::Event> GrossRowEpisodes::step(const std::set<std::string>& present,
                                                            const std::set<std::string>& declared,
                                                            const std::set<std::string>& abstaining,
                                                            GrossRowCounters& counters) {
    std::vector<Event> ev;
    for (auto it = open_.begin(); it != open_.end();) {
        if (!present.count(*it)) {
            ev.push_back({Event::Kind::Lost, *it, false});
            ++counters.lost;
            it = open_.erase(it);
        } else if (!declared.count(*it)) {
            const bool by_abst = abstaining.count(*it) > 0;
            ev.push_back({Event::Kind::Return, *it, by_abst});
            ++counters.returned;
            if (by_abst) ++counters.returned_by_abstention;
            it = open_.erase(it);
        } else {
            ++it;
        }
    }
    for (const auto& s : declared)
        if (present.count(s) && open_.insert(s).second) {
            ev.push_back({Event::Kind::Open, s, false});
            ++counters.opened;
        }
    return ev;
}

}  // namespace gross_row
}  // namespace GnssProcessor
