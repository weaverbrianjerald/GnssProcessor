#pragma once

/**
 * @file NetworkIonoLocal.hpp
 * @brief The user's local ionosphere term (@c network.closed_loop.iono_file_local): the plane correction of the
 *        same-epoch form moved by the collocated residual of its sites, with the exact error variance of that
 *        prediction under a covariance fitted in the run.
 *
 * Per satellite s with a valid plane correction (sites i = 1..n, e_i the site's residual to the plane, positions
 * about the user in km):
 *  - the covariance of the residual field: K_ij = s_l^2 rho(d_ij) + sn^2 [i == j], c_i = s_l^2 rho(d_iu), with
 *    rho(d) = exp(-(d / L)^2) (shape "gauss") or exp(-d / L) (shape "exp");
 *  - A the plane design (1, east, north), P = (A^T A)^-1 A^T, P_0 its first row; the weights
 *    w = P_0 + c^T K^-1 (I - A P), so w^T A = (1, 0, 0): the plane's trend cancels, the correction stays unbiased
 *    under any plane;
 *  - the value a' = w^T y = a + c^T K^-1 e (the plane's value moved by the collocated residual);
 *  - the variance var = (s_l^2 + sn^2 + w^T K w - 2 w^T c) x amp, amp the amplitude factor below; the row's sigma
 *    is its square root and the test's critical value the normal one at alpha 1e-3 (kIonoLocalTestK).
 *
 * The covariance, per constellation, from the sites' residuals of the run's own epochs over the preceding
 * @c window_s (causal: an epoch's residuals enter the window after its own term): every pair of sites of one plane
 * adds e_i e_j to its kIonoLocalBinKm distance bin (to kIonoLocalBins bins), every site adds e_i^2 to the variance.
 * The fit, every @c refit_s: var = the mean squared site residual; the bins with kIonoLocalMinPairs pairs or more
 * and a positive mean, kIonoLocalMinFitBins or more of them; log of the bin means against d^2 (gauss) or d (exp),
 * an unweighted straight line, its slope negative; L from the slope; sn^2 = nugget_share var,
 * s_l^2 = signal_share var.  No fit before the window has run for a whole @c window_s, nor on fewer than
 * kIonoLocalMinSiteValues site values.
 *
 * The amplitude factor (the window's level lags the ionosphere's daily cycle): the largest of the terms enabled,
 *  - @c amp_epoch: this epoch's in-sample plane scale of the satellite, e^T e / (n - 3) (the sites' own residuals,
 *    never the user's), over the window's mean of the same statistic;
 *  - @c amp_recent_s above 0: the mean of that statistic over the preceding @c amp_recent_s seconds over the
 *    window's mean;
 *  - @c amp_min (a floor; 1 bounds the variance below by the window's level);
 * and 1 when none is enabled.  The factor scales K and c together: the weights and the value do not depend on it.
 *
 * Measured offline on the Oregon network (2026 days 316 and 318, `local_budget.py`, budget gauss, nugget share
 * 0.20, the preceding hour, the epoch's amplitude): variance ratio 0.89 and 0.87, the plane's mean squared error
 * over the term's 2.63 and 3.02.  The loader defaults are those values; every number of the budget is a key.
 *
 * Plain value types, free functions and one run-state class (the window of one constellation), owned by
 * @c NetworkIonoConstraint.
 */

#include <array>
#include <cstddef>
#include <deque>
#include <string>
#include <vector>

namespace GnssProcessor {

/// The correlation shape of the residual field.
enum class IonoLocalShape {
    Gauss,   ///< rho(d) = exp(-(d / L)^2).
    Exp      ///< rho(d) = exp(-d / L).
};

/// Parse a shape name ("gauss", "exp"); false for anything else.
bool parseIonoLocalShape(const std::string& name, IonoLocalShape& shape);

/// The budget of the term: every number a key of @c network.closed_loop.iono_file_local_*.
struct IonoLocalBudget {
    IonoLocalShape shape{ IonoLocalShape::Gauss };   ///< Correlation shape.
    double nugget_share{ 0.20 };    ///< sn^2 over the window's mean squared site residual.
    double signal_share{ 0.80 };    ///< s_l^2 over the same.
    double window_s{ 3600.0 };      ///< The covariance window: the preceding this many seconds.
    double refit_s{ 600.0 };        ///< The fit is refreshed every this many seconds.
    bool amp_epoch{ true };         ///< Amplitude term: the epoch's own plane scale over the window's mean.
    double amp_recent_s{ 0.0 };     ///< Amplitude term: the mean over the preceding this many seconds (0: off).
    double amp_min{ 0.0 };          ///< Amplitude floor (0: none).
};

/// Width of a distance bin of the covariance, km.
inline constexpr double kIonoLocalBinKm = 10.0;
/// Distance bins (to kIonoLocalBins x kIonoLocalBinKm km); pairs farther apart enter no bin.
inline constexpr std::size_t kIonoLocalBins = 15;
/// Pairs a bin needs to enter the fit.
inline constexpr long kIonoLocalMinPairs = 50;
/// Bins the fit needs.
inline constexpr std::size_t kIonoLocalMinFitBins = 3;
/// Site values the variance needs.
inline constexpr long kIonoLocalMinSiteValues = 200;
/// The test's critical value of a row with the term: the two-sided normal quantile at alpha 1e-3.
inline constexpr double kIonoLocalTestK = 3.2905;

/// The binned sums of the residual field (one epoch's, or a window's).
struct IonoLocalSums {
    std::array<double, kIonoLocalBins> sum_xy{};   ///< Per bin: sum of e_i e_j over the site pairs.
    std::array<long, kIonoLocalBins> n_xy{};       ///< Per bin: pairs.
    double sum_xx{ 0.0 };                          ///< Sum of e_i^2 over the sites.
    long n_xx{ 0 };                                ///< Site values.
    /// Add another set of sums.
    void add(const IonoLocalSums& o);
};

/**
 * @brief Add one plane's site residuals to the binned sums.
 * @param sites_en  The sites' (east, north) about the user, km.
 * @param e  Their residuals to the plane, metres (same order).
 * @param[in,out] sums  The sums.
 */
void ionoLocalAccumulate(const std::vector<std::array<double, 2>>& sites_en, const std::vector<double>& e,
                         IonoLocalSums& sums);

/// The fitted covariance.
struct IonoLocalFit {
    double signal_m2{ 0.0 };   ///< s_l^2.
    double length_km{ 0.0 };   ///< L.
    double nugget_m2{ 0.0 };   ///< sn^2.
};

/// Why a window has no fit.
enum class IonoLocalFitCause {
    Ok,          ///< A fit.
    Short,       ///< The window has not run for a whole window_s (counted as no fit).
    FewValues,   ///< Fewer than kIonoLocalMinSiteValues site values (counted as no fit).
    FewBins,     ///< Fewer than kIonoLocalMinFitBins usable bins (counted as refused).
    Slope        ///< A non-negative slope (counted as refused).
};

/**
 * @brief The covariance fit of a window's sums (the Short cause is the window's, never returned here).
 * @param sums  The window's sums.
 * @param budget  Shape and shares.
 * @param[out] fit  The fit, when Ok.
 * @return Ok or the cause.
 */
IonoLocalFitCause ionoLocalFit(const IonoLocalSums& sums, const IonoLocalBudget& budget, IonoLocalFit& fit);

/// The correlation at distance @p d_km.
double ionoLocalRho(IonoLocalShape shape, double d_km, double length_km);

/// One satellite's term (before the amplitude factor).
struct IonoLocalTerm {
    bool ok{ false };            ///< Formed (three or more sites beyond the plane's unknowns, K regular).
    double delta_m{ 0.0 };       ///< c^T K^-1 e: the move of the plane's value.
    double var_m2{ 0.0 };        ///< s_l^2 + sn^2 + w^T K w - 2 w^T c (floored at 1e-12), before the amplitude.
    double plane_s2_m2{ 0.0 };   ///< The plane's in-sample scale e^T e / (n - 3) (the amplitude's statistic).
    std::vector<double> w;       ///< The weights on the sites' y.
};

/**
 * @brief The term of one satellite.
 * @param sites_en  The sites' (east, north) about the user, km (the user is the origin).
 * @param e  The sites' residuals to the plane, metres (same order).
 * @param fit  The covariance.
 * @param shape  The correlation shape.
 * @return The term; not ok for fewer than four sites or a singular system.
 */
IonoLocalTerm ionoLocalTerm(const std::vector<std::array<double, 2>>& sites_en, const std::vector<double>& e,
                            const IonoLocalFit& fit, IonoLocalShape shape);

/**
 * @class IonoLocalWindow
 * @brief The causal covariance of one constellation: per epoch the binned sums and the plane scales, the fit over
 *        the preceding window refreshed every refit_s, and the means the amplitude factor reads.
 *
 * Order within an epoch: @c fitAt and @c amplitude first (they read epochs strictly before @p t), then @c add.
 */
class IonoLocalWindow {
public:
    /**
     * @brief The fit at epoch @p t: refreshed when refit_s has passed since the last attempt (or never attempted),
     *        from the epochs in [t - window_s, t).
     * @param t  Continuous GPS seconds.
     * @param budget  The budget.
     * @param[out] cause  Ok or why there is no fit.
     * @return The fit, or nullptr.
     */
    const IonoLocalFit* fitAt(double t, const IonoLocalBudget& budget, IonoLocalFitCause& cause);

    /**
     * @brief The amplitude factor of a satellite's term at @p t (after @c fitAt).
     * @param t  Continuous GPS seconds.
     * @param plane_s2  This epoch's in-sample plane scale of the satellite.
     * @param budget  The budget.
     * @return The factor; 1 when no term is enabled, or the window holds no scale.
     */
    double amplitude(double t, double plane_s2, const IonoLocalBudget& budget) const;

    /**
     * @brief Add one epoch (after its terms).
     * @param t  Continuous GPS seconds (non-decreasing).
     * @param sums  The epoch's binned sums.
     * @param s2_sum  Sum of the epoch's plane scales.
     * @param s2_n  Planes in that sum.
     * @param budget  The budget (the retention span).
     */
    void add(double t, const IonoLocalSums& sums, double s2_sum, long s2_n, const IonoLocalBudget& budget);

    /// The window's mean plane scale at the last fit attempt (0 before one).
    double windowMeanS2() const { return mean_s2_; }

    /// The outcome of the last fit attempt and its fit (meaningful when Ok).
    IonoLocalFitCause lastCause() const { return cause_; }
    /// The last fit attempt's fit (meaningful when lastCause() is Ok).
    const IonoLocalFit& lastFit() const { return fit_; }
    /// Fit attempts by outcome, indexed by IonoLocalFitCause.
    const std::array<long, 5>& attempts() const { return attempts_; }

private:
    /// One epoch's contribution.
    struct Epoch {
        double t{ 0.0 };
        IonoLocalSums sums;
        double s2_sum{ 0.0 };
        long s2_n{ 0 };
    };
    std::deque<Epoch> epochs_;        ///< Epochs within the retention span, in time order.
    bool started_{ false };           ///< An epoch has been added.
    double first_t_{ 0.0 };           ///< The first epoch added (the window's start-up).
    bool attempted_{ false };         ///< A fit has been attempted.
    double attempt_t_{ 0.0 };         ///< Time of the last attempt.
    IonoLocalFitCause cause_{ IonoLocalFitCause::Short };   ///< Its outcome.
    IonoLocalFit fit_;                ///< Its fit, when Ok.
    double mean_s2_{ 0.0 };           ///< Its window's mean plane scale.
    std::array<long, 5> attempts_{};  ///< Fit attempts by outcome.
};

}  // namespace GnssProcessor
