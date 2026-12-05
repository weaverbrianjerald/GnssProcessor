/**
 * @file CovarianceAudit.cpp
 * @brief Measure-only audit of the filter covariance after each writer (processing.cov_audit).
 */

#include "filter/CovarianceAudit.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <limits>

namespace GnssProcessor {

namespace {

/// An eigenvalue below this counts as negative in the run-end counters (m^2).  The solver's own error is about
/// machine epsilon times the largest eigenvalue (1e-16 x 1e6 m^2 for unresolved ambiguities), so a frozen pivot's
/// exact zero reads as a few 1e-10; the trace keeps the raw value for the reader.
constexpr double kNegativeEigenvalueM2 = -1e-9;

Eigen::VectorXd symmetricEigenvalues(const Eigen::MatrixXd& M) {
    const Eigen::MatrixXd S = 0.5 * (M + M.transpose());
    Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(S, Eigen::EigenvaluesOnly);
    return es.eigenvalues();   // ascending
}

}  // namespace

CovStats covStats(const Eigen::MatrixXd& P) {
    CovStats c;
    c.n = static_cast<int>(P.rows());
    if (c.n == 0 || P.cols() != P.rows()) return c;
    c.min_var = std::numeric_limits<double>::infinity();
    for (Eigen::Index i = 0; i < P.rows(); ++i) {
        const double v = P(i, i);
        if (!(v > 0.0)) ++c.n_nonpos;
        if (!(v >= c.min_var)) {   // also takes a NaN, which then stays the reported minimum
            c.min_var = v;
            c.min_var_i = static_cast<int>(i);
        }
    }
    c.max_asym = (P - P.transpose()).cwiseAbs().maxCoeff();
    const Eigen::VectorXd ev = symmetricEigenvalues(P);
    c.min_eig = ev(0);
    c.max_eig = ev(ev.size() - 1);
    return c;
}

UpdateStats updateStats(const Eigen::MatrixXd& P_before, const Eigen::MatrixXd& H, const Eigen::MatrixXd& R) {
    UpdateStats u;
    u.rows = static_cast<int>(R.rows());
    if (u.rows == 0) return u;
    u.r_min = R.diagonal().minCoeff();
    u.r_max = R.diagonal().maxCoeff();
    u.r_min_eig = symmetricEigenvalues(R)(0);
    if (H.rows() == R.rows() && H.cols() == P_before.rows()) {
        const Eigen::MatrixXd S = H * P_before * H.transpose() + R;
        const Eigen::VectorXd ev = symmetricEigenvalues(S);
        u.s_min_eig = ev(0);
        const double lo = ev.cwiseAbs().minCoeff();
        u.s_cond = lo > 0.0 ? ev.cwiseAbs().maxCoeff() / lo : std::numeric_limits<double>::infinity();
    }
    return u;
}

void CovarianceAudit::configure(bool enable, double dump_from_s, double dump_to_s, const std::string& log_dir) {
    enable_ = enable;
    if (!enable_) return;
    dump_from_s_ = dump_from_s;
    dump_to_s_ = dump_to_s;
    log_dir_ = log_dir;
    dump_dir_ = (std::filesystem::path(log_dir) / "cov_audit_dump").string();
    std::error_code ec;
    std::filesystem::create_directories(log_dir_, ec);
    if (dump_from_s_ >= 0.0) std::filesystem::create_directories(dump_dir_, ec);
    trace_.open((std::filesystem::path(log_dir_) / "cov_audit.csv").string());
    if (trace_)
        trace_ << "tow,epoch,step,writer,n,min_var,min_var_i,n_nonpos,max_asym,min_eig,max_eig,"
                  "rows,r_min,r_max,r_min_eig,s_min_eig,s_cond\n";
}

void CovarianceAudit::beginEpoch(double tow_s) {
    if (!enable_) return;
    tow_s_ = tow_s;
    ++epoch_;
    step_ = 0;
    labels_done_ = false;
}

bool CovarianceAudit::inWindow() const {
    return dump_from_s_ >= 0.0 && tow_s_ >= dump_from_s_ && tow_s_ <= dump_to_s_;
}

void CovarianceAudit::writeRow(const std::string& writer, const CovStats& c, const UpdateStats* u) {
    if (!trace_) return;
    trace_ << fmt::format("{:.3f},{},{},{},{},{:.9e},{},{},{:.3e},{:.9e},{:.6e}", tow_s_, epoch_, step_, writer, c.n,
                          c.min_var, c.min_var_i, c.n_nonpos, c.max_asym, c.min_eig, c.max_eig);
    if (u)
        trace_ << fmt::format(",{},{:.6e},{:.6e},{:.6e},{:.9e},{:.6e}\n", u->rows, u->r_min, u->r_max, u->r_min_eig,
                              u->s_min_eig, u->s_cond);
    else
        trace_ << ",,,,,,\n";
}

void CovarianceAudit::noteHealth(const std::string& writer, const CovStats& c) {
    ++steps_checked_;
    const std::string where = fmt::format("{}@{}", writer, epoch_);
    if (c.n_nonpos > 0) {
        ++nonpos_steps_;
        if (first_nonpos_.empty()) first_nonpos_ = where;
    }
    if (c.n > 0 && c.min_eig < kNegativeEigenvalueM2) {
        ++negeig_steps_;
        if (first_negeig_.empty()) first_negeig_ = where;
    }
    if (c.n > 0 && (!any_seen_ || c.min_eig < min_eig_seen_)) {
        min_eig_seen_ = c.min_eig;
        any_seen_ = true;
    }
}

void CovarianceAudit::dumpMatrix(const std::string& stem, const Eigen::MatrixXd& M) {
    std::ofstream f((std::filesystem::path(dump_dir_) / (stem + ".txt")).string());
    if (!f) return;
    f << M.rows() << ' ' << M.cols() << '\n';
    for (Eigen::Index i = 0; i < M.rows(); ++i) {
        for (Eigen::Index j = 0; j < M.cols(); ++j) f << fmt::format("{}{:.17g}", j ? " " : "", M(i, j));
        f << '\n';
    }
    ++matrices_dumped_;
}

void CovarianceAudit::dumpLabels(const std::vector<std::string>& labels) {
    if (labels_done_ || labels.empty()) return;
    std::ofstream f((std::filesystem::path(dump_dir_) / fmt::format("{:.1f}_labels.txt", tow_s_)).string());
    for (const auto& l : labels) f << l << '\n';
    labels_done_ = true;
}

void CovarianceAudit::check(const std::string& writer, const Eigen::MatrixXd& P,
                            const std::vector<std::string>& labels) {
    if (!enable_) return;
    ++step_;
    const CovStats c = covStats(P);
    writeRow(writer, c, nullptr);
    noteHealth(writer, c);
    if (inWindow()) {
        dumpLabels(labels);
        dumpMatrix(fmt::format("{:.1f}_{:03d}_{}_P", tow_s_, step_, writer), P);
    }
}

void CovarianceAudit::checkUpdate(const std::string& writer, const Eigen::MatrixXd& P_before,
                                  const Eigen::MatrixXd& H, const Eigen::MatrixXd& R,
                                  const Eigen::VectorXd& innovation, const Eigen::MatrixXd& P_after,
                                  const std::vector<std::string>& labels) {
    if (!enable_) return;
    ++step_;
    const CovStats c = covStats(P_after);
    const UpdateStats u = updateStats(P_before, H, R);
    writeRow(writer, c, &u);
    noteHealth(writer, c);
    if (inWindow()) {
        dumpLabels(labels);
        const std::string stem = fmt::format("{:.1f}_{:03d}_{}", tow_s_, step_, writer);
        dumpMatrix(stem + "_Pb", P_before);
        dumpMatrix(stem + "_H", H);
        dumpMatrix(stem + "_R", R);
        dumpMatrix(stem + "_v", innovation);
        dumpMatrix(stem + "_P", P_after);
    }
}

std::string CovarianceAudit::runEndLine() const {
    if (!enable_) return {};
    return fmt::format("Covariance audit (processing.cov_audit): {} steps checked over {} epochs; non-positive "
                       "variance at {} steps (first {}); eigenvalue below {:.0e} m^2 at {} steps (first {}); smallest "
                       "eigenvalue seen {:.3e} m^2; {} matrices dumped",
                       steps_checked_, epoch_, nonpos_steps_, first_nonpos_.empty() ? "none" : first_nonpos_,
                       kNegativeEigenvalueM2, negeig_steps_, first_negeig_.empty() ? "none" : first_negeig_,
                       any_seen_ ? min_eig_seen_ : 0.0, matrices_dumped_);
}

}  // namespace GnssProcessor
