#include "realtime/NetworkIonoLocal.hpp"

#include <algorithm>
#include <cmath>

#include <Eigen/Dense>

namespace GnssProcessor {

bool parseIonoLocalShape(const std::string& name, IonoLocalShape& shape) {
    if (name == "gauss") {
        shape = IonoLocalShape::Gauss;
        return true;
    }
    if (name == "exp") {
        shape = IonoLocalShape::Exp;
        return true;
    }
    return false;
}

void IonoLocalSums::add(const IonoLocalSums& o) {
    for (std::size_t b = 0; b < kIonoLocalBins; ++b) {
        sum_xy[b] += o.sum_xy[b];
        n_xy[b] += o.n_xy[b];
    }
    sum_xx += o.sum_xx;
    n_xx += o.n_xx;
}

void ionoLocalAccumulate(const std::vector<std::array<double, 2>>& sites_en, const std::vector<double>& e,
                         IonoLocalSums& sums) {
    const std::size_t n = std::min(sites_en.size(), e.size());
    for (std::size_t i = 0; i < n; ++i) {
        sums.sum_xx += e[i] * e[i];
        ++sums.n_xx;
        for (std::size_t j = i + 1; j < n; ++j) {
            const double d = std::hypot(sites_en[i][0] - sites_en[j][0], sites_en[i][1] - sites_en[j][1]);
            const auto b = static_cast<std::size_t>(d / kIonoLocalBinKm);
            if (b >= kIonoLocalBins) continue;   // beyond the last bin
            sums.sum_xy[b] += e[i] * e[j];
            ++sums.n_xy[b];
        }
    }
}

IonoLocalFitCause ionoLocalFit(const IonoLocalSums& sums, const IonoLocalBudget& budget, IonoLocalFit& fit) {
    if (sums.n_xx < kIonoLocalMinSiteValues) return IonoLocalFitCause::FewValues;
    const double var = sums.sum_xx / static_cast<double>(sums.n_xx);
    std::vector<double> x, y;
    for (std::size_t b = 0; b < kIonoLocalBins; ++b) {
        if (sums.n_xy[b] < kIonoLocalMinPairs) continue;
        const double cb = sums.sum_xy[b] / static_cast<double>(sums.n_xy[b]);
        if (!(cb > 0.0)) continue;
        const double d = (static_cast<double>(b) + 0.5) * kIonoLocalBinKm;
        x.push_back(budget.shape == IonoLocalShape::Gauss ? d * d : d);
        y.push_back(std::log(cb));
    }
    if (x.size() < kIonoLocalMinFitBins) return IonoLocalFitCause::FewBins;
    // The unweighted least-squares line y = icpt + slope x.
    const double m = static_cast<double>(x.size());
    double sx = 0.0, sy = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        sx += x[i];
        sy += y[i];
    }
    const double mx = sx / m, my = sy / m;
    double sxx = 0.0, sxy = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        sxx += (x[i] - mx) * (x[i] - mx);
        sxy += (x[i] - mx) * (y[i] - my);
    }
    const double slope = sxx > 0.0 ? sxy / sxx : 0.0;
    if (!(slope < 0.0)) return IonoLocalFitCause::Slope;
    fit.length_km = budget.shape == IonoLocalShape::Gauss ? std::sqrt(-1.0 / slope) : -1.0 / slope;
    fit.nugget_m2 = budget.nugget_share * var;
    fit.signal_m2 = budget.signal_share * var;
    return IonoLocalFitCause::Ok;
}

double ionoLocalRho(IonoLocalShape shape, double d_km, double length_km) {
    const double r = d_km / length_km;
    return shape == IonoLocalShape::Gauss ? std::exp(-r * r) : std::exp(-r);
}

IonoLocalTerm ionoLocalTerm(const std::vector<std::array<double, 2>>& sites_en, const std::vector<double>& e,
                            const IonoLocalFit& fit, IonoLocalShape shape) {
    IonoLocalTerm out;
    const std::size_t n = sites_en.size();
    if (n < 4 || e.size() != n || !(fit.length_km > 0.0)) return out;
    const Eigen::Index N = static_cast<Eigen::Index>(n);
    Eigen::MatrixXd A(N, 3), K(N, N);
    Eigen::VectorXd c(N), ev(N);
    for (Eigen::Index i = 0; i < N; ++i) {
        const auto& p = sites_en[static_cast<std::size_t>(i)];
        A(i, 0) = 1.0;
        A(i, 1) = p[0];
        A(i, 2) = p[1];
        ev(i) = e[static_cast<std::size_t>(i)];
        c(i) = fit.signal_m2 * ionoLocalRho(shape, std::hypot(p[0], p[1]), fit.length_km);
        for (Eigen::Index j = 0; j < N; ++j) {
            const auto& q = sites_en[static_cast<std::size_t>(j)];
            K(i, j) = fit.signal_m2 * ionoLocalRho(shape, std::hypot(p[0] - q[0], p[1] - q[1]), fit.length_km)
                    + (i == j ? fit.nugget_m2 : 0.0);
        }
    }
    const Eigen::LLT<Eigen::MatrixXd> llt(K);
    if (llt.info() != Eigen::Success) return out;
    const Eigen::Matrix3d AtA = A.transpose() * A;
    const Eigen::FullPivLU<Eigen::Matrix3d> lu(AtA);
    if (!lu.isInvertible()) return out;
    const Eigen::MatrixXd P = lu.inverse() * A.transpose();   // 3 x n
    const Eigen::VectorXd Kc = llt.solve(c);                    // K^-1 c
    const Eigen::MatrixXd IAP = Eigen::MatrixXd::Identity(N, N) - A * P;
    const Eigen::VectorXd w = P.row(0).transpose() + IAP.transpose() * Kc;
    out.delta_m = Kc.dot(ev);
    const double var = fit.signal_m2 + fit.nugget_m2 + w.dot(K * w) - 2.0 * w.dot(c);
    out.var_m2 = std::max(var, 1e-12);
    out.plane_s2_m2 = ev.squaredNorm() / static_cast<double>(N - 3);
    out.w.assign(w.data(), w.data() + N);
    out.ok = true;
    return out;
}

const IonoLocalFit* IonoLocalWindow::fitAt(double t, const IonoLocalBudget& budget, IonoLocalFitCause& cause) {
    if (!attempted_ || t - attempt_t_ >= budget.refit_s) {
        attempted_ = true;
        attempt_t_ = t;
        IonoLocalSums sums;
        double s2_sum = 0.0;
        long s2_n = 0;
        for (const auto& ep : epochs_) {
            if (ep.t < t - budget.window_s || ep.t >= t) continue;
            sums.add(ep.sums);
            s2_sum += ep.s2_sum;
            s2_n += ep.s2_n;
        }
        mean_s2_ = s2_n > 0 ? s2_sum / static_cast<double>(s2_n) : 0.0;
        // The window is whole when its first epoch lies within one refresh of its start (a run, or a file, holding
        // less than that before the epoch has no fit yet).
        if (!started_ || first_t_ > t - budget.window_s + budget.refit_s) cause_ = IonoLocalFitCause::Short;
        else cause_ = ionoLocalFit(sums, budget, fit_);
        ++attempts_[static_cast<std::size_t>(cause_)];
    }
    cause = cause_;
    return cause_ == IonoLocalFitCause::Ok ? &fit_ : nullptr;
}

double IonoLocalWindow::amplitude(double t, double plane_s2, const IonoLocalBudget& budget) const {
    if (!(mean_s2_ > 0.0)) return 1.0;
    bool any = false;
    double a = 0.0;
    if (budget.amp_epoch) {
        a = std::max(a, plane_s2 / mean_s2_);
        any = true;
    }
    if (budget.amp_recent_s > 0.0) {
        double s = 0.0;
        long k = 0;
        for (const auto& ep : epochs_) {
            if (ep.t < t - budget.amp_recent_s || ep.t >= t) continue;
            s += ep.s2_sum;
            k += ep.s2_n;
        }
        if (k > 0) {
            a = std::max(a, s / static_cast<double>(k) / mean_s2_);
            any = true;
        }
    }
    if (budget.amp_min > 0.0) {
        a = std::max(a, budget.amp_min);
        any = true;
    }
    return any ? a : 1.0;
}

void IonoLocalWindow::add(double t, const IonoLocalSums& sums, double s2_sum, long s2_n,
                          const IonoLocalBudget& budget) {
    if (!started_) {
        started_ = true;
        first_t_ = t;
    }
    epochs_.push_back({ t, sums, s2_sum, s2_n });
    const double keep = std::max(budget.window_s, budget.amp_recent_s);
    while (!epochs_.empty() && epochs_.front().t < t - keep) epochs_.pop_front();
}

}  // namespace GnssProcessor
