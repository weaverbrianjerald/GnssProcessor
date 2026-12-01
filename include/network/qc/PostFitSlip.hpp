#pragma once
/**
 * @file PostFitSlip.hpp
 * @brief The post-fit slip flag of warm float links (network.raim_postfit_slip; card PSF): a response class of the
 *        within-epoch RAIM tier, after its sigma0 classes.
 *
 * ## What it answers
 *
 * A slip that no pre-solve detector flags at 30 s (the (+4, +5) slip: MW one wide-lane cycle and late, the
 * ionosphere-free time difference under its floor) leaves on the link's two post-fit phases the part the free slant
 * ionosphere cannot absorb: along u = (mu2, -1) / sqrt(1 + mu2^2), mu2 = (lambda2 / lambda1)^2, about 11 mm at the
 * slip epoch for (+4, +5), absorbed by the float ambiguities over the following epochs.  This file forms that
 * evidence and decides which link to reset; the within-epoch tier (network/qc/RaimWithinEpoch.cpp) re-floats the
 * link at its station and re-solves the epoch, worst link first, one per pass, as the user's post-fit screen does
 * (KalmanFilter::validatePostFitResiduals: select the gate row, dispatch it, rebuild).
 *
 * ## The statistic
 *
 * Per warm link with two phase bands: p = u . (r1, r2) from the epoch's post-fit residuals; dp = p(t) - p(t-1) on a
 * link seen at the previous processed epoch (a step: a standing per-link offset cancels); s = 1.4826 MAD of the dp of
 * the station's other links in the same elevation band (the ring fix's sign bands) over the previous
 * @ref GnssProcessor::kPostFitSlipScaleS "kPostFitSlipScaleS", at least @ref GnssProcessor::kPostFitSlipScaleMin
 * "kPostFitSlipScaleMin" values; z = |dp| / s.  The bar is the empirical (1 - alpha) quantile of the z of the
 * network's other warm links over the trailing pool (at least 10 / alpha values), alpha =
 * @ref GnssProcessor::kPostFitSlipAlpha "kPostFitSlipAlpha".  No fixed floor and no normal quantile: the field's
 * post-fit tail is far from normal (card PSF section 4).  Without a scale or a bar there is no test, and a counter.
 * The scale and the bar are frozen for the epoch's passes.  A link whose ambiguity a detector freed this epoch is
 * neither tested nor pooled; a flagged link stays out of every pool for @ref GnssProcessor::kPostFitSlipEpisodeS
 * "kPostFitSlipEpisodeS" (its episode) and is still tested in it (a slip repeated after the reset is seen).
 *
 * ## State
 *
 * @ref GnssProcessor::PostFitSlipState "PostFitSlipState" is run state (NetworkCarryState::postfit_slip, a kRunFields
 * row), cold at a resume.  Plain values; the functions below are pure on their arguments.
 */

#include <cstddef>
#include <deque>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

/// The stated false-trip rate per warm link-epoch: about 0.05 re-floats per epoch on a 55-station GPS network, a tenth
/// of the geometry-free trigger's warm re-floats on the 2026 days (card PSF, method point 1).
inline constexpr double kPostFitSlipAlpha = 1.0e-4;
/// The normal-theory bar at the same level, Phi^-1(1 - alpha / 2) for alpha = 1e-4: the bar of a cold start, until the
/// pool holds kPostFitSlipPoolFactor / alpha values (the statistic is standardized by the station's robust scale).
inline constexpr double kPostFitSlipNormalZ = 3.890591886;
/// Values the pool must hold before the empirical bar replaces the normal one, as a multiple of 1 / alpha (ten values
/// beyond the quantile).
inline constexpr double kPostFitSlipPoolFactor = 10.0;
/// The station-band scale's trailing span (s): 60 epochs at 30 s.
inline constexpr double kPostFitSlipScaleS = 1800.0;
/// Values the station-band scale needs.
inline constexpr std::size_t kPostFitSlipScaleMin = 50;
/// A flagged link's episode (s): out of every pool while its re-floated ambiguities re-converge (card PSF p0: the
/// float absorbs a slip within about ten epochs).
inline constexpr double kPostFitSlipEpisodeS = 600.0;
/// The tolerance on "the previous processed epoch" (s) around the 30 s step.
inline constexpr double kPostFitSlipStepTolS = 1.0;

/// One warm link's projected post-fit phase at the epoch.
struct PostFitSlipSample {
    int         sta{-1};         ///< Station (roster) index.
    std::string sat;             ///< Satellite ("G05").
    double      elev_deg{0.0};   ///< Elevation (deg).
    double      p_m{0.0};        ///< The projection u . (r1, r2) (m).
    bool        freed{false};    ///< A detector freed one of its ambiguities this epoch (not tested, not pooled).
};

/// The link the gate selected.
struct PostFitSlipPick {
    int         sta{-1};         ///< Station index.
    std::string sat;             ///< Satellite.
    int         band{0};         ///< Elevation band.
    double      dp_m{0.0};       ///< The step (m).
    double      scale_m{0.0};    ///< The station-band scale (m).
    double      z{0.0};          ///< |dp| / scale.
};

/// The epoch's frozen bar.
struct PostFitSlipBar {
    bool   formed{false};        ///< A bar exists (always, once alpha is valid: normal before the pool is full).
    bool   empirical{false};     ///< The empirical quantile of a full pool; false: the normal-theory bar of a cold start.
    double z_bar{std::numeric_limits<double>::quiet_NaN()};   ///< The (1 - alpha) quantile of the pool's z.
    std::size_t pool_n{0};       ///< Values behind it.
};

/// Run counters (the T2 run-end report prints them).
struct PostFitSlipCounters {
    long long samples{0};        ///< Link-epochs with a projection (the final solve of each epoch).
    long long tested{0};         ///< ...with a step, a scale and a bar (the opportunities).
    long long no_step{0};        ///< ...not seen at the previous processed epoch.
    long long no_scale{0};       ///< ...without a station-band scale.
    long long no_bar{0};         ///< Epochs whose pool held too few values for the bar.
    long long freed_skip{0};     ///< ...freed by a detector this epoch.
    long long flagged{0};        ///< Links dispatched (re-floated and re-solved).
    long long rebuilds{0};       ///< Re-solves the flag launched.
    long long budget_left{0};    ///< Links above the bar when the re-solve budget ran out.
    long long recoupled{0};      ///< Flagged links back in the pools after their episode.
    long long normal_epochs{0};  ///< Epochs tested against the normal-theory bar (the pool not yet full).
    long long normal_flags{0};   ///< Links dispatched against the normal-theory bar.
    long long bar_switches{0};   ///< Switches from the normal-theory bar to the empirical one (an event each).
    long long holds_released{0}; ///< Dispatched links whose ring-fix hold was released in the same epoch.
    double    max_z{0.0};        ///< Largest z dispatched.
};

/// The flag's run state.
struct PostFitSlipState {
    /// (station, satellite) -> (time, p) of the last epoch the link had a projection.
    std::map<std::pair<int, std::string>, std::pair<double, double>> last_p;
    /// (station, band) -> trailing (time, dp) of its links outside episodes.
    std::map<std::pair<int, int>, std::deque<std::pair<double, double>>> sta_band_dp;
    /// The network's trailing pool of z (oldest first), capped at kPostFitSlipPoolFactor / alpha values.
    std::deque<double> pool_z;
    /// (station, satellite) -> the end of the link's episode (continuous GPS seconds).
    std::map<std::pair<int, std::string>, double> episode_until;
    bool empirical_live{false};     ///< The bar has switched to the empirical quantile.
    PostFitSlipCounters counters;   ///< Run counters.
};

/**
 * @brief The projection of two phase post-fit residuals on the direction the slant ionosphere cannot absorb.
 * @param r1_m    Residual of the shorter-wavelength band (m).
 * @param r2_m    Residual of the longer-wavelength band (m).
 * @param lam1_m  Its wavelength (m).
 * @param lam2_m  The longer wavelength (m).
 * @return u . (r1, r2) with u = (mu2, -1) / sqrt(1 + mu2^2), mu2 = (lam2 / lam1)^2.
 */
double postFitSlipProjection(double r1_m, double r2_m, double lam1_m, double lam2_m);

/**
 * @brief The epoch's bar, frozen for its passes: the empirical (1 - alpha) quantile of a full pool, else the
 *        normal-theory quantile at the same level (a cold start).
 * @param pool  The pool's z values.
 * @param alpha The false-trip rate (the normal bar is kPostFitSlipNormalZ, written for alpha = 1e-4).
 * @return The bar; empirical once the pool holds kPostFitSlipPoolFactor / alpha values.
 */
PostFitSlipBar postFitSlipBar(const std::deque<double>& pool, double alpha);

/**
 * @brief The station-band scale at @p t: 1.4826 MAD of the trailing dp before @p t.
 * @param st   The state.
 * @param sta  Station index.
 * @param band Elevation band.
 * @param t_s  This epoch (continuous GPS seconds).
 * @return The scale (m); NaN with fewer than kPostFitSlipScaleMin values or a zero spread.
 */
double postFitSlipScale(const PostFitSlipState& st, int sta, int band, double t_s);

/**
 * @brief Select the gate link: the worst z above the bar among the tested links not yet dispatched this epoch (a link
 *        in its episode is tested too).
 * @param st         The state (read).
 * @param samples    This pass's projections.
 * @param bar        The epoch's frozen bar.
 * @param scales     The epoch's frozen station-band scales ((station, band) -> m), filled on first use.
 * @param dispatched Links already dispatched this epoch.
 * @param t_s        This epoch.
 * @return The pick, or none.
 */
std::optional<PostFitSlipPick> postFitSlipSelectGateLink(const PostFitSlipState& st,
                                                         const std::vector<PostFitSlipSample>& samples,
                                                         const PostFitSlipBar& bar,
                                                         std::map<std::pair<int, int>, double>& scales,
                                                         const std::set<std::pair<int, std::string>>& dispatched,
                                                         double t_s);

/**
 * @brief Commit the epoch's final projections: steps into the station-band histories and z into the pool (links not
 *        freed, not in an episode, not dispatched), every link's last projection, the dispatched links' episodes,
 *        and the epoch's counters.
 * @param st         The state; updated.
 * @param samples    The final solve's projections.
 * @param scales     The epoch's frozen scales (may be extended here).
 * @param dispatched The links dispatched this epoch.
 * @param t_s        This epoch.
 * @param alpha      The false-trip rate (the pool's cap).
 * @return The links whose episode ended this epoch (back in the pools).
 */
std::vector<std::pair<int, std::string>> postFitSlipCommit(PostFitSlipState& st,
                                                          const std::vector<PostFitSlipSample>& samples,
                                                          std::map<std::pair<int, int>, double>& scales,
                                                          const std::set<std::pair<int, std::string>>& dispatched,
                                                          double t_s, double alpha);

}  // namespace GnssProcessor
