/**
 * @file CovarianceRounding.cpp
 * @brief The judgment of a whole covariance (include/filter/CovarianceRounding.hpp).
 */

#include "filter/CovarianceRounding.hpp"

#include <Eigen/Cholesky>
#include <Eigen/Eigenvalues>

#include <cmath>

namespace GnssProcessor {

namespace {

/// The states with a variance above zero, and the covariance over them scaled to unit variances.
struct Scaled {
    std::vector<Eigen::Index> states;
    Eigen::MatrixXd           C;
};

Scaled scaledToUnitVariances(const Eigen::MatrixXd& P) {
    Scaled s;
    for (Eigen::Index i = 0; i < P.rows(); ++i)
        if (P(i, i) > 0.0) s.states.push_back(i);
    const auto n = static_cast<Eigen::Index>(s.states.size());
    Eigen::VectorXd inverse_sigma(n);
    for (Eigen::Index a = 0; a < n; ++a)
        inverse_sigma(a) = 1.0 / std::sqrt(P(s.states[static_cast<std::size_t>(a)], s.states[static_cast<std::size_t>(a)]));
    s.C.resize(n, n);
    for (Eigen::Index b = 0; b < n; ++b)
        for (Eigen::Index a = 0; a < n; ++a)
            s.C(a, b) = P(s.states[static_cast<std::size_t>(a)], s.states[static_cast<std::size_t>(b)])
                      * inverse_sigma(a) * inverse_sigma(b);
    return s;
}

}  // namespace

bool covarianceIsValid(const Eigen::MatrixXd& P) {
    if (!P.allFinite()) return false;
    if ((P.diagonal().array() < 0.0).any()) return false;
    Scaled s = scaledToUnitVariances(P);
    if (s.states.empty()) return true;
    const double n = static_cast<double>(P.rows());
    s.C.diagonal().array() += n * n * std::numeric_limits<double>::epsilon();
    return Eigen::LLT<Eigen::MatrixXd>(s.C).info() == Eigen::Success;
}

Eigen::Index weakestState(const Eigen::MatrixXd& P) {
    Eigen::Index lowest = -1;
    if (P.rows() > 0 && P.diagonal().minCoeff(&lowest) < 0.0) return lowest;
    const Scaled s = scaledToUnitVariances(P);
    if (s.states.empty()) return -1;
    const Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> solver(s.C);   // eigenvalues ascending
    Eigen::Index largest = 0;
    solver.eigenvectors().col(0).cwiseAbs().maxCoeff(&largest);
    return s.states[static_cast<std::size_t>(largest)];
}

void addVariance(Eigen::MatrixXd& P, const std::vector<Eigen::Index>& states, double variance) {
    for (const Eigen::Index i : states)
        if (P(i, i) != 0.0) P(i, i) += variance;
}

} // namespace GnssProcessor
