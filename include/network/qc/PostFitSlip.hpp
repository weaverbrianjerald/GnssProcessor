#pragma once
/**
 * @file PostFitSlip.hpp
 * @brief The post-fit slip flag of float links (network.raim_postfit_slip): a response class of the
 *        within-epoch RAIM tier, after its sigma0 classes, tested against the same epoch's other links.
 *
 * ## What it answers
 * A slip that no pre-solve detector flags at 30 s (the (+4, +5) slip: MW one wide-lane cycle and late, the
 * ionosphere-free time difference under its floor) leaves on the link's two post-fit phases the part the free slant
 * ionosphere cannot absorb: along u = (mu2, -1) / sqrt(1 + mu2^2), mu2 = (lambda2 / lambda1)^2, about 11 mm at the
 * slip epoch for (+4, +5), absorbed by the float ambiguities over the following epochs.  This file forms that
 * evidence and decides which link to reset; the within-epoch tier (network/qc/RaimWithinEpoch.cpp) re-floats the
 * link at its station and re-solves the epoch, worst link first, one per pass.  Held links are never reset.
 *
 * ## The test (network/qc/CrossSectionTest.hpp, shared with the held-link monitor)
 * Detection: per link with two phase bands, p = u . (r1, r2) from the epoch's post-fit residuals and its one-epoch
 * change dp = p(t) - p(t-1) (a link seen at the previous processed epoch); v = |dp - median| / MAD over every link of
 * the network in the same elevation band at this epoch (every band together below kPostFitSlipBandMin links); the
 * critical value is Student's t at the two-sided kPostFitSlipAlpha, its degrees of freedom from the pooled values named
 * below (fixed at 3 under 100, a gross-error test; on the 95 % point under 200, else the 99 %); no test under 8 links.
 * Identification: the worst float link beyond the critical value.  Adaptation: re-float, re-solve; detection and
 * identification repeat on the re-solved epoch.  Held links stay in the reference but are never identified: a hold has
 * its own owner (the held-link monitor), and a single epoch's step cannot tell a slip from noise on it (on a simulated
 * run with injected slips the slip stepped 12.5 mm and the false releases up to 11.9 mm).  The degrees of freedom are
 * estimated on the values of the last kCrossSectionPoolEpochs epochs (a later pass of an epoch replaces that epoch's
 * values).  Links a pre-solve detector freed this epoch, and links already
 * dispatched in this epoch, are neither tested nor in the reference.  Named cases: a station whose links' median v
 * stands out of the other stations' medians (the same t test over the stations), and a satellite whose median v over
 * at least kPostFitSlipSatMin stations stands out of the other satellites', are reported as station-wide and
 * satellite-wide events, and their links are not flagged one by one.  Kept across epochs are only each link's last
 * projection (for its step) and the pooled values above: the test exists for a new station from its second epoch.
 *
 * ## State
 * @ref GnssProcessor::PostFitSlipState "PostFitSlipState" is run state (NetworkCarryState::postfit_slip, a kRunFields
 * row), cold at a resume.  Plain values; the functions below are pure on their arguments.
 */

#include "network/qc/CrossSectionTest.hpp"   // CrossSectionPool

#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace GnssProcessor {

/// The stated false-flag probability of one link-epoch's test (two-sided): about 0.05 re-floats per epoch on a
/// 55-station GPS network.
inline constexpr double kPostFitSlipAlpha = 1.0e-4;
/// The fit point of the degrees of freedom (two-sided tail of the cross-section's 99 % point): nearer the 1e-4 tail
/// the critical value comes from than the 95 % point.
inline constexpr double kPostFitSlipFitP2 = 0.01;
/// Links an elevation band needs for its own centre and scale (else every band together).
inline constexpr std::size_t kPostFitSlipBandMin = 30;
/// Links a station needs for its median in the station-wide test.
inline constexpr std::size_t kPostFitSlipStationMin = 4;
/// Stations a satellite needs for its median in the satellite-wide test.
inline constexpr std::size_t kPostFitSlipSatMin = 5;
/// The tolerance on "the previous processed epoch" (s) around the 30 s step.
inline constexpr double kPostFitSlipStepTolS = 1.0;

/// One link's projected post-fit phase at the epoch.
struct PostFitSlipSample {
    int         sta{-1};         ///< Station (roster) index.
    std::string sat;             ///< Satellite ("G05").
    double      elev_deg{0.0};   ///< Elevation (deg).
    double      p_m{0.0};        ///< The projection u . (r1, r2) (m).
    bool        freed{false};    ///< A detector freed one of its ambiguities this epoch (not tested, not referenced).
    bool        held{false};     ///< A ring-fix hold of the link is in force: in the reference, never acted on here.
};

/// The link the test identified.
struct PostFitSlipPick {
    int         sta{-1};         ///< Station index.
    std::string sat;             ///< Satellite.
    int         band{0};         ///< Elevation band.
    double      dp_m{0.0};       ///< The step (m).
    double      v{0.0};          ///< |dp - band median| / band MAD.
    bool        held{false};     ///< The link is held (in the reference, never identified).
};

/// One pass's cross-section: the tested links, the tail, and the named station-wide and satellite-wide cases.
struct PostFitSlipCross {
    std::vector<PostFitSlipPick> rows;   ///< Every tested link with its step and statistic.
    bool        formed{false};           ///< At least 8 links (else no test this pass).
    bool        cold{false};             ///< Fewer than 100 pooled values: the degrees of freedom fixed at 3.
    double      nu{0.0};                 ///< Degrees of freedom.
    double      crit{0.0};               ///< Critical value of v.
    std::set<int>         station_wide;  ///< Stations named as station-wide events.
    std::set<std::string> sat_wide;      ///< Satellites named as satellite-wide events.
    std::map<int, double>         station_v;   ///< The named stations' standardized medians.
    std::map<std::string, double> sat_v;       ///< The named satellites' standardized medians.
};

/// Run counters (the T2 run-end report prints them).
struct PostFitSlipCounters {
    long long samples{0};        ///< Link-epochs with a projection (the final solve of each epoch).
    long long tested{0};         ///< Link-epochs tested (the first pass of each epoch).
    long long no_step{0};        ///< ...not seen at the previous processed epoch.
    long long freed_skip{0};     ///< ...freed by a detector this epoch.
    long long no_cross{0};       ///< Epochs without a usable cross-section (fewer than 8 links).
    long long cold_epochs{0};    ///< Epochs on the cold tail (8 links or more, under 100 pooled values, nu 3).
    long long flagged{0};        ///< Links dispatched (re-floated and re-solved).
    long long rebuilds{0};       ///< Re-solves the flag launched.
    long long budget_left{0};    ///< Epochs left with a link beyond the critical value, the re-solve budget spent.
    long long held_beyond{0};    ///< Held links beyond the critical value, left to the held-link monitor (not acted on).
    long long station_events{0}; ///< Station-wide events named.
    long long sat_events{0};     ///< Satellite-wide events named.
    double    max_v{0.0};        ///< Largest v dispatched.
};

/// The flag's run state.
struct PostFitSlipState {
    /// (station, satellite) -> (time, p) of the last epoch the link had a projection.
    std::map<std::pair<int, std::string>, std::pair<double, double>> last_p;
    double next_course_s{-1.0};     ///< The next time a point of the tail's course is kept.
    /// The tail's course: (time, links, nu, critical value) at the first epoch of every hour with a cross-section.
    std::vector<std::tuple<double, std::size_t, double, double>> course;
    CrossSectionPool pool;          ///< The recent epochs' standardized steps (the tail estimate, pooled).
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
 * @brief One pass's cross-section and test: the steps of the links seen at the previous processed epoch (neither
 *        freed by a detector nor already @p dispatched), their robust standardization in their elevation bands, the
 *        tail and its critical value, and the station-wide and satellite-wide cases.
 * @param st         The state (the links' last projections, read; the pool of the tail estimate, written).
 * @param samples    This pass's projections.
 * @param dispatched Links already dispatched in this epoch.
 * @param t_s        This epoch (continuous GPS seconds).
 * @param first_pass The epoch's first pass (its values join the pool); later passes replace them.
 * @return The cross-section.
 */
PostFitSlipCross postFitSlipCrossSection(PostFitSlipState& st, const std::vector<PostFitSlipSample>& samples,
                                         const std::set<std::pair<int, std::string>>& dispatched, double t_s,
                                         bool first_pass);

/**
 * @brief Identification: the worst link without a ring-fix hold beyond the critical value, outside the named
 *        station-wide and satellite-wide cases.
 * @param cs The pass's cross-section.
 * @return The link, if any.
 */
std::optional<PostFitSlipPick> postFitSlipSelect(const PostFitSlipCross& cs);

/**
 * @brief The epoch's commit after its last pass: the links' projections kept for the next epoch's steps, and the
 *        sample counters.
 * @param st      The state (written).
 * @param samples The final solve's projections.
 * @param t_s     This epoch (continuous GPS seconds).
 */
void postFitSlipCommit(PostFitSlipState& st, const std::vector<PostFitSlipSample>& samples, double t_s);

}  // namespace GnssProcessor
