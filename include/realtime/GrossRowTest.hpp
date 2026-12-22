#pragma once
/**
 * @file GrossRowTest.hpp
 * @brief The consumer's gross-error test of each satellite's code (and, measured only, its L1
 *        phase) before the seed, the slip detectors and the measurement update: the statistic,
 *        its null, the abstention and the exclusion episodes, as pure functions and plain types.
 *
 * ## Why before everything else of the epoch
 *
 * Every other test of the consumer reads a state that has already absorbed the gross row: the
 * post-fit worst-row rule reads the residuals of a first pass the row has moved; with a free
 * slant ionosphere a range error on two of three code bands looks dispersive, so the honest band
 * is the outlier; the Melbourne-Wubbena detector reads a code step as a slip and releases every
 * hold paired with that satellite; a satellite that returns after a gap seeds its new ambiguity
 * from the predicted geometry, so a phase a whole number of milliseconds short is carried into
 * the ambiguity and becomes a step of hundreds of kilometres at the next epoch.  The field's gross
 * rows are one pattern: an arc's first epoch, on L1 only, with code and phase both a whole number
 * of milliseconds short.  This test reads the raw prefits of the epoch, before any of those.
 *
 * ## The statistic (code half)
 *
 * For each satellite s of a CDMA constellation, the code prefits of its bands b,
 * u_sb = observed - modelled - satellite code bias, carry the range error of the satellite, the
 * slant ionosphere (mu_b I_s with mu_b = (f_ref / f_b)^2), the receiver clock and the receiver
 * code biases (common to the constellation), the multipath and the error of the predicted
 * position along the line of sight.  The satellite's range estimate is the weighted
 * least-squares fit of u_sb = rho_s + mu_b I_s over its bands: with two bands the
 * ionosphere-free combination, with three the minimum-variance one.  A range error on every band
 * passes through it with coefficient 1 and the slant delay does not enter.  A one-band error d
 * passes with coefficient +2.546 (L1) or -1.546 (L2) on a two-band satellite and +2.327, -0.360,
 * -0.967 on an L1/L2/L5 satellite.  A single-band satellite has no such combination: its range
 * estimate is its one prefit minus its slant ionosphere state (when it has one), and its variance
 * carries that state's variance, or the filter's initial ionosphere variance for a first sighting.
 *
 * The receiver clock and every other common part are removed by the centre, the median of the
 * constellation's multi-band range estimates.  The statistic is
 *
 *     T_s = |rho_s - median_j rho_j| / max(sqrt(sigma_s^2 + sigma_c^2), s_rob),
 *
 * with sigma_s^2 the range estimate's variance from the code variances plus the predicted
 * position's variance along the line of sight (a^T P_pred a), sigma_c^2 = (pi/2) median(sigma_j^2)
 * / n the centre's variance, and s_rob = 1.4826 MAD of the multi-band range estimates about their
 * median (the epoch's own robust spread, which holds the null where the stated sigma under-states
 * the clean spread).
 *
 * ## The second statistic (three or more bands)
 *
 * The residuals of a satellite's own band fit are free of the position, the clock and the
 * ionosphere: they are the n_b - 2 combinations N^T u (N an orthonormal basis of the complement of
 * the columns (1, mu_b)), which only a one-band error moves.  They are not free of the receiver's
 * code biases between bands, which are common to every satellite with the same band set and
 * unknown at a cold start, so they too are centred: component by component, by the median over
 * the constellation's satellites with the same band set (at least three; fewer, and the residual
 * is not tested).  The statistic is z^T C^-1 z of the centred components, C their covariance from
 * the code variances plus the centre's, each diagonal term raised to the component's robust
 * spread where that is larger.
 *
 * ## Null, level and abstention
 *
 * Without a gross row and with the stated model, T_s is about |N(0, 1)| and the residual
 * statistic about chi-square with n_b - 2 degrees of freedom.  The level is fixed: alpha = 1e-6
 * two-sided per satellite-epoch, T_s > 4.8916 or the residual statistic over its chi-square
 * quantile at the same alpha.  It is not tuned on data.  A satellite is over the bar when either
 * statistic is.  If more than a quarter of a constellation's tested satellites are over the bar,
 * the prior is wrong (the position or the clock), not the satellites: the constellation abstains,
 * declares none of them and counts the epoch.  A constellation with fewer than four satellites with
 * a code prefit is not tested (counted).
 *
 * ## The phase half (measured only)
 *
 * The same cross-section on the L1 phase prefit of each satellite with a carried L1 ambiguity:
 * u = observed - modelled - satellite phase bias - ambiguity + mu_1 I, its variance the phase
 * variance plus the ambiguity's, the ionosphere's and the predicted position's.  It is computed,
 * traced and counted, and never acts in this build.
 *
 * ## Exclusion episodes (the two edges)
 *
 * A declared satellite opens an episode; every epoch tests it again.  It returns at the first
 * epoch it is present and not declared (by its own statistic, or because its constellation
 * abstains), and is lost when it leaves the epoch's set while out.  Closure (run end): opened =
 * returned + lost + still out.
 *
 * The engine side (RealTimeEngine::testGrossRows_, RealTimeEngineGrossRows.cpp) builds the inputs,
 * writes the trace and applies the response; this header needs no engine type, and holds the run state the engine
 * keeps (GrossRowState).
 */

#include "common/GnssTypes.hpp"

#include <cstddef>
#include <fstream>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

/// The key's three values (@c processing.gross_row_test, derived from
/// @c network.closed_loop.gross_row_test).
enum class GrossRowMode {
    Off,      ///< Nothing measured, nothing written (byte-identical).
    Measure,  ///< The statistic computed, traced and counted; nothing acts.
    Act       ///< As Measure, and the code half acts on the declared satellites.
};

/**
 * @brief Parse the key's text.
 * @param text "off", "measure" or "act".
 * @return The mode; any other text reads as @c GrossRowMode::Off.
 */
GrossRowMode parseGrossRowMode(const std::string& text);

/**
 * @brief The key's text of a mode.
 * @param mode The mode.
 * @return "off", "measure" or "act".
 */
const char* grossRowModeName(GrossRowMode mode);

namespace gross_row {

/// The level: alpha = 1e-6 two-sided per satellite-epoch.
inline constexpr double kAlpha = 1e-6;
/// The two-sided standard-normal quantile at @ref kAlpha.
inline constexpr double kNormalCrit = 4.891638475699;
/// The constellation abstains when more than this fraction of its tested satellites is over the bar.
inline constexpr double kMaxFraction = 0.25;
/// The fewest satellites with a code prefit for a constellation to be tested.
inline constexpr std::size_t kMinSatellites = 4;
/// The fewest satellites with the same band set for the band-fit residual to be centred and tested.
inline constexpr std::size_t kMinResidualGroup = 3;

/**
 * @brief The upper chi-square quantile at @ref kAlpha.
 * @param dof Degrees of freedom (at least 1).
 * @return The quantile, by bisection on the exact upper tail (the closed forms for even and odd
 *         degrees of freedom): 23.928, 27.631, 30.665, 33.377 for 1 to 4.
 */
double chiSquareCrit(int dof);

/// One code band of a satellite.
struct CodeBand {
    char   digit{'0'};    ///< RINEX frequency digit ('1', '2', '5', ...).
    double freq_hz{0.0};  ///< Nominal carrier frequency (Hz).
    double u_m{0.0};      ///< Prefit: observed - modelled - satellite code bias (m).
    double var_m2{0.0};   ///< The code row's variance (m^2).
};

/// One satellite's inputs to the test.
struct SatInput {
    std::string sat;                 ///< Satellite identifier ("G24").
    System      sys{System::GPS};    ///< Constellation.
    double      elev_deg{0.0};       ///< Elevation (degrees), for the trace.
    std::vector<CodeBand> code;      ///< One code prefit per band (empty: no code half for it).
    double geom_var_m2{0.0};         ///< Predicted position variance along the line of sight (m^2).
    bool   has_ambiguity{false};     ///< The satellite carries an ambiguity state.
    bool   has_iono{false};          ///< The satellite carries a slant ionosphere state.
    double iono_ref_m{0.0};          ///< That state (m, on the reference carrier).
    double iono_var_m2{0.0};         ///< Its variance (m^2).
    double iono_prior_var_m2{25.0};  ///< The initial ionosphere variance, for a single band without a state (m^2).
    double f_ref_hz{1575.42e6};      ///< The reference carrier of the ionosphere state (Hz).
    bool   phase_testable{false};    ///< The phase half has an L1 prefit with a carried ambiguity.
    double phase_u_m{0.0};           ///< That prefit (m).
    double phase_var_m2{0.0};        ///< Its variance (m^2).
};

/// One satellite's verdict.
struct SatVerdict {
    std::string sat;               ///< Satellite identifier.
    System      sys{System::GPS};  ///< Constellation.
    int    n_bands{0};             ///< Code bands tested.
    bool   tested{false};          ///< The code half tested it (its constellation had enough satellites).
    double range_m{0.0};           ///< Range estimate before the centre (m).
    double centre_m{0.0};          ///< The constellation's centre (m).
    double sigma_m{0.0};           ///< sqrt(sigma_s^2 + sigma_c^2) (m).
    double robust_m{0.0};          ///< The epoch's robust spread s_rob (m).
    double T{0.0};                 ///< The range statistic.
    bool   resid_tested{false};    ///< The band-fit residual was centred and tested.
    int    resid_dof{0};           ///< Its degrees of freedom.
    double resid_chi2{0.0};        ///< Its statistic.
    double resid_crit{0.0};        ///< Its quantile at alpha.
    bool   over{false};            ///< Over the bar on either statistic.
    bool   declared{false};        ///< Over the bar and its constellation does not abstain.
    bool   phase_tested{false};    ///< The phase half tested it.
    double phase_d_m{0.0};         ///< Phase prefit about the constellation's median (m).
    double phase_scale_m{0.0};     ///< The phase statistic's scale (m).
    double phase_T{0.0};           ///< The phase statistic.
    bool   phase_over{false};      ///< Over the bar, the phase constellation not abstaining (measured only).
};

/// One constellation's epoch.
struct ConstellationVerdict {
    System sys{System::GPS};      ///< Constellation.
    std::size_t n_code{0};        ///< Satellites with a code prefit.
    bool   tested{false};         ///< At least @ref kMinSatellites of them.
    std::size_t n_over{0};        ///< Over the bar.
    bool   abstained{false};      ///< More than @ref kMaxFraction over the bar: none declared.
    std::size_t n_phase{0};       ///< Satellites the phase half could test.
    bool   phase_tested{false};   ///< At least @ref kMinSatellites of them.
    std::size_t n_phase_over{0};  ///< Over the phase bar.
    bool   phase_abstained{false};///< The phase half abstains.
};

/// The epoch's verdict.
struct EpochVerdict {
    std::vector<SatVerdict> sats;            ///< One per input satellite, in input order.
    std::vector<ConstellationVerdict> cons;  ///< One per constellation present.
};

/**
 * @brief Test one epoch's satellites.
 * @param in The satellites (any order; GLONASS and other FDMA satellites should not be passed).
 * @return The verdicts.
 */
EpochVerdict evaluateGrossRows(const std::vector<SatInput>& in);

/**
 * @brief The range estimate of a satellite's code bands and its variance from the code variances.
 *
 * Exposed for the unit tests.  With one band: the prefit minus mu I (the ionosphere state, when
 * present), variance the code variance plus mu^2 times the ionosphere state's variance (or the
 * prior's).  With two or more: the weighted least-squares fit of rho + mu_b I.
 *
 * @param s        The satellite.
 * @param range    Written: the estimate (m).
 * @param var      Written: its variance (m^2), without the geometry and the centre.
 * @return false when the satellite has no code band.
 */
bool rangeEstimate(const SatInput& s, double& range, double& var);

/// Run-scope counters of the test.
struct GrossRowCounters {
    long long epochs = 0;                  ///< Epochs tested.
    long long sat_epochs = 0;              ///< Satellite-epochs the code half tested.
    long long single_band = 0;             ///< Of them, single-band.
    long long over_range = 0;              ///< Over the range bar.
    long long over_resid = 0;              ///< Over the residual bar.
    long long resid_tested = 0;            ///< Satellite-epochs with a residual tested.
    long long declared = 0;                ///< Declared satellite-epochs.
    long long declared_single_band = 0;    ///< Of them, single-band.
    long long declared_whole = 0;          ///< Act: left the epoch whole (no ambiguity state).
    long long declared_code_out = 0;       ///< Act: code rows out (carried ambiguities).
    long long abstained = 0;               ///< Constellation-epochs that abstained.
    long long too_few = 0;                 ///< Constellation-epochs not tested (fewer than four).
    long long phase_sat_epochs = 0;        ///< Satellite-epochs the phase half tested.
    long long phase_over = 0;              ///< Over the phase bar (measured only).
    long long phase_abstained = 0;         ///< Constellation-epochs the phase half abstained.
    long long opened = 0;                  ///< Episodes opened.
    long long returned = 0;                ///< Episodes returned (present and not declared).
    long long returned_by_abstention = 0;  ///< Of them, by their constellation's abstention.
    long long lost = 0;                    ///< Episodes lost (left the set while out).
};

/// The exclusion episodes: one per declared satellite, each closed by a return or a loss.
class GrossRowEpisodes {
public:
    /// One edge.
    struct Event {
        enum class Kind { Open, Return, Lost };
        Kind kind{Kind::Open};     ///< The edge.
        std::string sat;           ///< The satellite.
        bool by_abstention{false}; ///< A return because its constellation abstained.
    };

    /**
     * @brief Advance by one epoch.
     * @param present    Satellites of the epoch's set (before any response).
     * @param declared   Satellites declared this epoch.
     * @param abstaining Satellites whose constellation abstained this epoch.
     * @param counters   Written: opened, returned, returned_by_abstention, lost.
     * @return The epoch's edges, returns and losses first, then the opens.
     */
    std::vector<Event> step(const std::set<std::string>& present, const std::set<std::string>& declared,
                            const std::set<std::string>& abstaining, GrossRowCounters& counters);

    /// @return Episodes still open.
    std::size_t open() const { return open_.size(); }

    /// @return True when opened = returned + lost + still open.
    bool closureHolds(const GrossRowCounters& c) const {
        return c.opened == c.returned + c.lost + static_cast<long long>(open_.size());
    }

private:
    std::set<std::string> open_;
};

/// Run state of the test at the user.
struct GrossRowState {
    GrossRowEpisodes episodes;   ///< The exclusion episodes, over the run.
    GrossRowCounters counters;   ///< Run counters.
    std::ofstream trace;         ///< The trace, opened at the first epoch the test runs.
    bool trace_tried{ false };   ///< The trace's open was attempted (once per run).
};

}  // namespace gross_row
}  // namespace GnssProcessor
