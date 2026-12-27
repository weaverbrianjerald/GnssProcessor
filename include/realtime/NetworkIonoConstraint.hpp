#pragma once

/**
 * @file NetworkIonoConstraint.hpp
 * @brief The user's corrections from the network's slant ionosphere: one correction per satellite from the network
 *        receivers' links, its weight, the per-satellite events at both edges and the between-satellite rows
 *        (@c network.closed_loop.iono_file, stage 1; the links come from @c NetworkIonoFile).
 *
 * Corrections, per epoch and constellation, from links whose integers the network holds at that epoch only:
 *  - @c pair (two receivers at the user's site): d_s = I_A - I_B; the receiver term is the median of d over three or
 *    more satellites; a satellite with |d_s - median| above test_k sigma(el) is not used (the two receivers
 *    disagree); the correction is the mean of the two, aligned by the median;
 *  - @c plane (four or more receivers around the user): a reference satellite seen by the user and integer at the
 *    most receivers; per other satellite, the receivers' between-satellite differences fitted by a plane in east and
 *    north, evaluated at the user's a priori position (the reference's correction is zero);
 *  - @c single (one receiver): its value.
 * Each correction carries an arbitrary level per constellation (a receiver term, or the reference's value); only
 * between-satellite differences are applied, so the level cancels together with the receiver terms of the network
 * receivers and of the user, and no state is added.
 *
 * The user's between-satellite pivot: its slant column is zeroed in every between-satellite row (BssdTransform::apply,
 * step 6c), so a non-pivot satellite's slant state is its slant delay minus the pivot's, plus a constant shared by
 * all non-pivot satellites of that pivot's stint, and the pivot's own state, frozen at zero variance, is in no row.
 * The pivot therefore never enters a row, the test or its centre: rows are differences among non-pivot satellites
 * (the stint's constant cancels), against the highest active non-pivot satellite. A pivot hand-over re-forms the rows
 * from the new non-pivot set and is counted; a satellite that has been the pivot returns only after return_ep
 * passing epochs.
 *
 * Cut: a link enters only when the satellite's elevation at that network receiver is at least min_elev_deg (the
 * author's ruling of 2026-11-21: the network's slant ionosphere agrees between the two site receivers to 0.2 to 0.3 cm
 * above 30 degrees and has a tail of centimetres below); the user keeps its own mask, and its satellites without a
 * correction keep a free ionosphere.
 *
 * Weight: sigma(el), one table by elevation bin at the user from the cut up, measured at the user (the closure of the
 * corrections with the converged user's own slant states); an elevation below the first edge takes the first bin.
 * The rows of one constellation against reference r are x_s - x_r = c_s - c_r with covariance D diag(sigma^2) D^T
 * (sigma_r^2 + delta_kl sigma_s^2).
 *
 * Events, per satellite and counted at both edges (standing invariant 7):
 *  - the innovation test: per constellation, u_s = c_s - x_s over the non-pivot satellites with a correction and a
 *    state (their states carry the stint's common constant, which the centre absorbs), centred on the median over
 *    the held ones when two or more are held (a satellite whose integers are not held rests on code and can sit
 *    decimetres off), otherwise over all of them; a satellite
 *    with |u_s - median| above test_k sqrt(sigma_s^2 + P_ss + V_m) fails, V_m = pi / (2 n) times the median of the
 *    n values sigma^2 + P (the median's own variance, so the pivot is not failed while the others are loose); two
 *    satellites: their difference is tested and both fail together;
 *  - an active satellite is released when its correction is missing, a link is not integer, the receivers disagree,
 *    the constellation has too few satellites for the combination, its links drop below the cut, or it fails the
 *    innovation test; on an innovation release its slant variance is reset (refloat), since its state and the
 *    correction conflict; on the other releases the state relaxes with its own process noise;
 *  - a satellite never released is used from its first passing epoch; a released one only after return_ep
 *    consecutive passing epochs (the return is validated); a return interrupted by a failing epoch is counted;
 *  - in the same-epoch form (card IOS section 7) the bound is t(nu; 1 - alpha / 2) sqrt(scale_s^2 + P_ss + V_m), the
 *    scale the t scale of the correction and V_m formed from scale^2 + P; the user's own variance P in this
 *    denominator is implemented as the card wrote it and is not measured;
 *  - every applied correction whose innovation exceeds 2 or 3 sigma (sigma = the test's standard deviation) is
 *    counted per constellation and per satellite, so a steady term that stays inside the test is visible.
 * Plain value types and free functions; the real-time engine owns one @c NetworkIonoConstraint across epochs and
 * applies its rows (@c RealTimeEngine::applyNetworkIonoFile_).
 */

#include <array>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "network/qc/CrossSectionTest.hpp"
#include "realtime/NetworkIonoFile.hpp"
#include <Eigen/Dense>
#include <fstream>
#include <memory>
#include "realtime/NetworkIonoLocal.hpp"
#include "realtime/NetworkIonoRowError.hpp"
#include "realtime/NetworkIonoSameEpoch.hpp"

namespace GnssProcessor {

/// How the receivers' values become one correction per satellite (Nearest: the plane over only the sites nearest
/// the user, same-epoch form only).
enum class IonoFileCombine { Pair, Plane, Single, Nearest };

/// Where a correction's sigma comes from (@c network.closed_loop.iono_file_sigma_form).
enum class IonoFileSigmaForm {
    Table,   ///< Tables by elevation measured on other days (card IOF; the default).
    Epoch    ///< Formed from the network epoch itself (card IOS, realtime/NetworkIonoSameEpoch.hpp).
};

/// Why a satellite has no row this epoch (the release causes).
enum class IonoFileCause : std::size_t {
    Missing = 0,   ///< No link at a needed receiver, no network epoch, or no user state.
    NotInteger,    ///< A needed link's integers are not held by the network at this epoch.
    Disagree,      ///< The two site receivers disagree beyond test_k sigma.
    TooFew,        ///< Too few satellites or receivers for the combination.
    LowElevation,  ///< The needed links are below the elevation cut at the network receivers.
    Innovation,    ///< The row's innovation exceeds test_k sigma (a jump or a conflict).
    Pivot,         ///< The user's between-satellite pivot of its constellation (its slant state is in no row).
    OutsideHull,   ///< Same-epoch form: the user is outside the hull of the satellite's sites (no extrapolation).
    FewSites,      ///< Same-epoch form: fewer than kIonoMinSites sites hold the satellite's links.
    ReferenceNotInteger,   ///< Same-epoch form: the sites suffice for the satellite but not with the reference's integers.
    Count
};

/// Short name of a cause, for the log and the run-end line.
const char* ionoFileCauseName(IonoFileCause cause);

/// Parse a combination name ("pair", "plane", "single", "nearest"); false for anything else.
bool parseIonoFileCombine(const std::string& name, IonoFileCombine& combine);

/// Parse a sigma form name ("table", "epoch"); false for anything else.
bool parseIonoFileSigmaForm(const std::string& name, IonoFileSigmaForm& form);

/// Settings of the corrections and the events.
struct IonoFileSettings {
    IonoFileCombine combine{ IonoFileCombine::Pair };  ///< How the receivers' values combine.
    std::size_t nearest_sites{ 6 };                     ///< Nearest: the sites the plane is fitted over (network.closed_loop.iono_file_nearest_sites).
    IonoFileSigmaForm sigma_form{ IonoFileSigmaForm::Table };   ///< Where the sigma comes from.
    std::vector<std::string> stations;                  ///< Network receivers read (two, one, or four or more).
    double min_elev_deg{ 30.0 };                        ///< Elevation cut at the network receiver, degrees.
    std::vector<double> sigma_elev_deg;                 ///< Lower edges of the elevation bins, degrees, increasing.
    std::vector<double> sigma_m;                        ///< Sigma of one satellite's correction per bin, metres.
    std::map<char, std::vector<double>> sigma_by_system;///< Constellation -> its own sigma per bin (else sigma_m).
    double test_k{ 4.0 };                               ///< Bound of the agreement and innovation tests, in sigma.
    int return_ep{ 4 };                                 ///< Passing epochs before a released satellite returns.
    bool pivot_anchor{ false };                         ///< Rows anchored to the pivot (network.closed_loop.iono_file_pivot_anchor).
    /// pivot_anchor: the slant state's standard deviation at birth at zenith, metres (filter.initial_std.ionosphere);
    /// the screen gives a satellite whose integers are not held this value over sin(elevation) (sin^2 floored at 0.01,
    /// as StateManager::addIonosphereState seeds it).
    double state_birth_std_m{ 0.0 };
    bool error_state{ false };                          ///< The plane rows' error as a state (network.closed_loop.iono_file_error_state).
    bool local{ false };                                ///< The local term on the plane rows (network.closed_loop.iono_file_local).
    IonoLocalBudget local_budget;                       ///< local: its budget (network.closed_loop.iono_file_local_*).

    /**
     * @brief Sigma of one satellite's correction at the user's elevation.
     * @param elevation_deg  Elevation at the user, degrees.
     * @param constellation  Constellation letter: its own table when one is set, else @c sigma_m.
     * @return The bin's sigma in metres (the first bin below the first edge); negative only for an empty table.
     */
    double sigma(double elevation_deg, char constellation = 0) const;
};

/// A satellite the user offers this epoch (it has a slant state).
struct IonoFileUserSat {
    std::string sat;               ///< Satellite identifier.
    double elevation_deg{ 0.0 };   ///< Elevation at the user, degrees.
};

/// One satellite's correction this epoch.
struct IonoFileCorrection {
    std::string sat;                                ///< Satellite identifier.
    bool valid{ false };                            ///< A correction exists and passed the network-side tests.
    IonoFileCause cause{ IonoFileCause::Missing };  ///< Why not, when @c valid is false.
    double value_m{ 0.0 };                          ///< Correction, metres on GPS L1, arbitrary level per constellation.
    double sigma_m{ 0.0 };                          ///< Its sigma at the user's elevation, metres (the row's weight).
    double elevation_net_deg{ 0.0 };                ///< Mean elevation at the network receivers used, degrees.
    // The same-epoch form only (zero in the table form):
    double scale_m{ 0.0 };        ///< The test's scale: s sqrt(1 + h_u) (plane), MAD / t(nu; 0.75) (pair).
    double t_crit{ 0.0 };         ///< The test's critical value t(nu; 1 - alpha / 2).
    double nu{ 0.0 };             ///< Degrees of freedom (n_sites - 3 for the plane).
    double spread_m{ 0.0 };       ///< The plane's residual standard deviation s, or the pair pool's MAD, metres.
    double leverage_u{ 0.0 };     ///< The user's leverage h_u in the satellite's plane (zero for the pair).
    int n_sites{ 0 };             ///< Sites in the satellite's plane (the pair's pool size for the pair).
    bool inside{ false };         ///< The user is inside the hull of the plane's sites (true for the pair).
    std::string reference;        ///< The plane reference r (the correction is y_s - y_r; empty for the pair).
    std::string sites;            ///< The plane's sites, sorted and joined by commas (empty for the pair).
    // The local term only (realtime/NetworkIonoLocal.hpp; zero and false without it):
    bool local{ false };          ///< The term moved this correction (value, sigma, scale and critical value are its).
    double local_delta_m{ 0.0 };  ///< The move of the plane's value, metres.
    double sigma_plane_m{ 0.0 };  ///< The plane's own sigma before the term, metres.
};

/// East and north offsets (km) of each receiver from the user's a priori position.
using IonoFileOffsets = std::map<std::string, std::array<double, 2>>;

/**
 * @brief East and north offsets of the receivers from the user, in the user's local horizon (km).
 * @param user_ecef  The user's a priori position, metres.
 * @param receivers  Receiver -> ECEF position, metres.
 * @return Receiver -> (east, north) in km.
 */
IonoFileOffsets ionoFileOffsets(const std::array<double, 3>& user_ecef,
                                const std::map<std::string, std::array<double, 3>>& receivers);

/**
 * @brief The two receivers' slant differences that both pair forms start from: one per satellite of @p idx seen by both
 *        receivers of @p st above the elevation cut with integers.
 * @param st    The settings (two stations).
 * @param links The network epoch's links.
 * @param idx   One constellation's satellites, as indices into @p sats.
 * @param sats  The satellites the user offers.
 * @param cand  Written: the satellites with a difference.
 * @param d     Written: their differences, first receiver minus second (m).
 * @param out   Written: the cause of each satellite without one, and each candidate's mean elevation at the receivers.
 * @return False with fewer than @ref kIonoMinPairSatellites of them; their cause is then TooFew.
 */
bool ionoPairDifferences(const IonoFileSettings& st, const NetworkIonoEpoch& links, const std::vector<std::size_t>& idx,
                         const std::vector<IonoFileUserSat>& sats, std::vector<std::size_t>& cand,
                         std::vector<double>& d, std::vector<IonoFileCorrection>& out);

/**
 * @brief This epoch's corrections, one per offered satellite (a pure function of its inputs).
 * @param settings  Combination, receivers and sigma table.
 * @param links  The network epoch's links (nullptr when the network run has no epoch here).
 * @param sats  The satellites the user offers.
 * @param offsets  Receivers' east and north offsets from the user (read by @c plane only).
 * @return One correction per offered satellite, in the order of @p sats.
 */
std::vector<IonoFileCorrection> ionoFileCorrections(const IonoFileSettings& settings, const NetworkIonoEpoch* links,
                                                    const std::vector<IonoFileUserSat>& sats,
                                                    const IonoFileOffsets& offsets);

/// The user's slant state of one offered satellite, as the innovation test reads it.
struct IonoFileUserState {
    double x_m{ 0.0 };     ///< Slant state, metres on GPS L1 (one common offset per constellation, set by the frozen pivot).
    double var_m2{ 0.0 };  ///< Its variance, m^2 (zero for the pivot).
    bool pivot{ false };   ///< The satellite is its constellation's BSSD pivot.
    bool held{ false };    ///< The user's resolver holds its integers (the last census).
    /// Covariance with the other held satellites' slant states, m^2 (pivot_anchor only; filled for held satellites).
    std::map<std::string, double> cov_m2;
};

/// The rows of one constellation: one row per satellite against the reference.
struct IonoFileRows {
    char constellation{ 'G' };      ///< Constellation letter.
    std::string reference;          ///< Reference satellite r.
    std::vector<std::string> sats;  ///< Satellites s, one row x_s - x_r = c_s - c_r each.
};

/// One offered satellite's test and state this epoch (the per-satellite trace reads it).
struct IonoFileSatResult {
    std::string sat;          ///< Satellite identifier.
    bool tested{ false };     ///< It took part in the innovation test (a correction and a state).
    double innov_m{ 0.0 };    ///< Its innovation against the constellation's centre, metres.
    double bound_m{ 0.0 };    ///< The test bound, metres.
    bool active{ false };     ///< Its row is applied this epoch (would be, in the measure-only form).
};

/// What the engine applies this epoch.
struct IonoFileDecision {
    std::vector<IonoFileRows> rows;      ///< Rows by constellation (two or more active satellites).
    std::vector<std::string> refloat;    ///< Satellites whose slant variance is reset (innovation releases).
    std::vector<std::string> events;     ///< One short text per release, return or failed return.
    std::vector<IonoFileSatResult> sats; ///< One per offered satellite, in the order of the corrections.
    /// error_state: the error state's step of every satellite in this epoch's rows (row satellites and row
    /// references, the plane reference excluded); a satellite without a step has no error state after this epoch.
    std::vector<IonoRowErrorStep> row_error;
};

/// Counters of one constellation, printed in the run-end line.
struct IonoFileCounters {
    long epochs_with_rows{ 0 };    ///< Epochs with at least one row applied.
    long rows{ 0 };                ///< Rows applied.
    long first_uses{ 0 };          ///< Satellites used at their first passing epoch (never released before).
    long returns_validated{ 0 };   ///< Released satellites back after return_ep passing epochs.
    long returns_failed{ 0 };      ///< Returns interrupted by a failing epoch.
    long refloats{ 0 };            ///< Slant variances reset on an innovation release.
    long pivot_handovers{ 0 };     ///< Epochs at which the user's pivot of the constellation changed.
    long beyond2{ 0 };             ///< Applied corrections whose innovation exceeds 2 sigma (steady terms show here).
    long beyond3{ 0 };             ///< Applied corrections whose innovation exceeds 3 sigma.
    double expected2{ 0.0 };       ///< Same-epoch form: the count beyond 2 expected under each row's own t(nu).
    double expected3{ 0.0 };       ///< Same-epoch form: the count beyond 3 expected under each row's own t(nu).
    std::array<long, static_cast<std::size_t>(IonoFileCause::Count)> releases{};   ///< Releases by cause.
    /// Same-epoch form: offered satellite-epochs without a correction, by cause (the scope of the form).
    std::array<long, static_cast<std::size_t>(IonoFileCause::Count)> withheld{};
    long corrections{ 0 };         ///< Same-epoch form: offered satellite-epochs with a correction.
    long anchored_epochs{ 0 };     ///< pivot_anchor: epochs whose rows are anchored to the pivot.
    long anchor_handovers{ 0 };    ///< pivot_anchor: anchored epochs at which the pivot changed (the rows re-anchor).
    long anchor_missing{ 0 };      ///< pivot_anchor: fallbacks, the pivot without a correction or a state.
    long anchor_few{ 0 };          ///< pivot_anchor: fallbacks, fewer than kCrossSectionSmallMin values or no pooled degree of freedom.
    long anchor_failed{ 0 };       ///< pivot_anchor: fallbacks, the pivot's correction refused by the screen.
    long anchor_sat_refused{ 0 };  ///< pivot_anchor: satellite-epochs of other satellites the screen refused (no row).
    long anchor_sat_entries{ 0 };  ///< pivot_anchor: refusal edges (a satellite not refused at its last epoch).
    long anchor_sat_returns{ 0 };  ///< pivot_anchor: return edges (a satellite refused at the last epoch, passing now).
    long anchor_tested_pivot{ 0 };  ///< pivot_anchor: epochs whose pivot test was formed.
    long anchor_tested_held{ 0 };   ///< pivot_anchor: formed tests of held satellites (pivot excluded).
    long anchor_tested_float{ 0 };  ///< pivot_anchor: formed tests of satellites not held.
    long anchor_refused_held{ 0 };  ///< pivot_anchor: refusals among them.
    long anchor_refused_float{ 0 }; ///< pivot_anchor: refusals among them.
    long anchor_floor_bound{ 0 };   ///< pivot_anchor: formed tests whose pooled scale was below 1 (the floor bound).
    long local_applied{ 0 };        ///< local: satellite-epochs whose correction the term moved.
    long local_on{ 0 };             ///< local: edges, the term switching on for a satellite.
    long local_off_no_fit{ 0 };     ///< local: edges, switching off because the window has no fit (start-up, too few values).
    long local_off_refused{ 0 };    ///< local: edges, switching off because the window's fit was refused (bins, slope).
    long local_off_plane{ 0 };      ///< local: edges, switching off because the plane correction is withheld or absent.
    long local_no_fit{ 0 };         ///< local: satellite-epochs with a valid plane and no fit.
    long local_refused{ 0 };        ///< local: satellite-epochs with a valid plane and a refused fit.
    long local_site_in{ 0 };        ///< local: sites entering a satellite's site set between two applied epochs.
    long local_site_out{ 0 };       ///< local: sites leaving it.
    long local_primed_epochs{ 0 };  ///< local: network-file epochs before the start that primed the window.
    double local_sum_abs_delta_m{ 0.0 };   ///< local: sum of |delta| over the applied satellite-epochs, metres.
    double local_sum_sigma_ratio{ 0.0 };   ///< local: sum of sigma_local / sigma_plane over them.
};

/// The level of the pivot's screen (pivot_anchor): the two-sided rate at which a sound pivot correction is refused.
inline constexpr double kIonoFileAnchorAlpha = 1e-3;

/// Satellites the median of a receiver pair needs (the table form and the same-epoch form).
inline constexpr std::size_t kIonoMinPairSatellites = 3;

/// The rows of one epoch as a pseudo-observation: H, the residual z and the covariance R.
struct IonoFileRowSystem {
    Eigen::MatrixXd H;   ///< One row per satellite s of each constellation's rows: +1 on s, -1 on the reference.
    Eigen::VectorXd z;   ///< (c_s - c_r) - (x_s - x_r).
    Eigen::MatrixXd R;   ///< Per constellation sigma_s^2 on the diagonal plus sigma_r^2 on every entry of its block.
};

/// error_state: the covariance of a row whose corrections' errors are carried as states, m^2 (0.1 mm squared, the
/// offline filter's floor; it keeps the update regular).
inline constexpr double kIonoRowErrorFloorM2 = 1e-8;

/**
 * @brief The pseudo-observation of the rows: each satellite against its constellation's reference, residual
 *        (c_s - c_r) - (x_s - x_r), covariance sigma_s^2 I + sigma_r^2 11^T within a constellation's block.  With the
 *        reference the pivot (pivot_anchor) the reference's column is the frozen pivot's; the covariance is that of
 *        undifferenced corrections with one free common level per epoch.
 * @param rows   The epoch's rows.
 * @param value  Satellite -> its correction c (m).
 * @param sigma  Satellite -> its correction's sigma (m).
 * @param column Satellite -> its slant state's column.
 * @param x      The state vector.
 * @param error_column error_state: satellite -> its iono row error state's column.  When given, each row also
 *        carries +1 on e_s and -1 on e_r (a satellite without one, the plane reference, has a zero error by
 *        construction), the residual subtracts them, and the covariance is kIonoRowErrorFloorM2 I.
 * @return The system; empty matrices without rows.
 */
IonoFileRowSystem ionoFileRowSystem(const std::vector<IonoFileRows>& rows, const std::map<std::string, double>& value,
                                    const std::map<std::string, double>& sigma,
                                    const std::map<std::string, Eigen::Index>& column, const Eigen::VectorXd& x,
                                    const std::map<std::string, Eigen::Index>* error_column = nullptr);

/**
 * @class NetworkIonoConstraint
 * @brief The per-satellite events of the file corrections across epochs, and the rows of each epoch.
 */
class NetworkIonoConstraint {
public:
    /// Set the settings (combination, receivers, table, test bound, return epochs).
    void setSettings(const IonoFileSettings& settings) { settings_ = settings; }

    /// The settings in use.
    const IonoFileSettings& settings() const { return settings_; }

    /**
     * @brief This epoch's corrections in the configured sigma form.
     *
     * The table form is @c ionoFileCorrections (a pure function, unchanged); the same-epoch form adds the epoch's
     * values to the run state of its pools and counts the satellite-epochs without a correction by cause.
     *
     * @param links  The network epoch's links (nullptr when the network run has no epoch here).
     * @param sats  The satellites the user offers.
     * @param offsets  Receivers' east and north offsets from the user.
     * @param gps_seconds  Continuous GPS seconds of the epoch.
     * @return One correction per offered satellite, in the order of @p sats.
     */
    std::vector<IonoFileCorrection> corrections(const NetworkIonoEpoch* links, const std::vector<IonoFileUserSat>& sats,
                                                const IonoFileOffsets& offsets, double gps_seconds);

    /**
     * @brief The events of one epoch and the rows to apply.
     *
     * Runs the innovation test over the non-pivot satellites, advances each offered satellite's state (release,
     * return, first use; the pivot is released with cause Pivot and returns only through a validated return), counts
     * a change of the user's pivot as a hand-over, releases the active satellites the user no longer offers (cause
     * Missing), and forms one row set per constellation with two or more active satellites: the reference is the
     * active non-pivot satellite with the highest elevation (the pivot is never active).
     *
     * @param corr  This epoch's corrections (ionoFileCorrections), one per offered satellite.
     * @param state  The user's slant state of each offered satellite, by satellite.
     * @param elevation  The user's elevation of each offered satellite, by satellite, degrees.
     * @return Rows, refloats and the epoch's event texts.
     */
    IonoFileDecision decide(const std::vector<IonoFileCorrection>& corr,
                            const std::map<std::string, IonoFileUserState>& state,
                            const std::map<std::string, double>& elevation);

    /// Counters by constellation letter.
    const std::map<char, IonoFileCounters>& counters() const { return counters_; }

    /**
     * @brief error_state: prime the error model's correlation time once, at the run's first epoch, from the network
     *        file's own residuals over [start - kIonoTauWindowSeconds, start): at each file epoch, every satellite with
     *        a link at a listed receiver (its elevation the mean over those receivers) goes through the plane form,
     *        with pools of its own (the run's held reference starts at the first epoch).  local: in a walk of its own
     *        (its own pools), the local term's window is primed likewise over [start - window_s, start).  A no-op
     *        without either and after the first call; a file holding less than the window primes what it holds
     *        (counted).
     * @param file  The network file.
     * @param start  Continuous GPS seconds of the run's first epoch.
     * @param offsets  Receivers' east and north offsets from the user.
     */
    void primeRowError(const NetworkIonoFile& file, double start, const IonoFileOffsets& offsets);

    /// error_state: the error model (its correlation time per constellation and its counters).
    const IonoRowErrorModel& rowError() const { return row_error_; }

    /// The run-end line: per constellation, rows, first uses, releases by cause, refloats and returns.
    std::string runEndLine() const;

private:
    /// One satellite's use across epochs.
    struct SatUse {
        bool active{ false };    ///< Its row is applied.
        bool released{ false };  ///< It has been released at least once (a return must be validated).
        int streak{ 0 };         ///< Consecutive passing epochs while returning.
    };

    // --- decide, step by step ---
    /// The innovation test's result per correction.
    struct InnovationTest {
        std::vector<bool>   ok;      ///< The correction passes (true when it was not tested).
        std::vector<double> innov;   ///< Its innovation (m).
        std::vector<double> bound;   ///< The bound it was compared with (m).
    };
    /// The scale of a correction in the test, and its critical factor, by the configured sigma form.
    double testScale_(const IonoFileCorrection& c) const;
    double testK_(const IonoFileCorrection& c) const;   ///< @copydoc testScale_
    /// Each constellation's pivot of this epoch; a change is counted as a hand-over.
    std::map<char, std::string> trackPivots_(const std::map<std::string, IonoFileUserState>& state,
                                             IonoFileDecision& dec);
    /// The innovation test over the non-pivot satellites with a correction and a state.
    InnovationTest testInnovations_(const std::vector<IonoFileCorrection>& corr,
                                    const std::map<std::string, IonoFileUserState>& state) const;
    /// Advance each offered satellite's use, and release the active satellites that are no longer offered.
    void stepUses_(const std::vector<IonoFileCorrection>& corr, const std::map<std::string, IonoFileUserState>& state,
                   const InnovationTest& test, IonoFileDecision& dec);
    /// The per-satellite results for the trace, and the count of the applied corrections beyond 2 and 3 sigma.
    void recordResults_(const std::vector<IonoFileCorrection>& corr,
                        const std::map<std::string, IonoFileUserState>& state, const InnovationTest& test,
                        IonoFileDecision& dec);
    /// The row sets, one per constellation with enough active satellites, before the error model.
    std::vector<IonoFileRows> formRows_(const std::vector<IonoFileCorrection>& corr,
                                        const std::map<std::string, IonoFileUserState>& state,
                                        const std::map<std::string, double>& elevation,
                                        const std::map<char, std::string>& pivot_now, IonoFileDecision& dec);

    IonoFileSettings settings_;                ///< Settings.
    std::map<std::string, SatUse> use_;        ///< Satellite -> its use.
    std::map<char, IonoFileCounters> counters_;///< Constellation -> counters.
    std::map<char, std::string> pivot_;        ///< Constellation -> the user's pivot at the last epoch.
    std::map<std::string, std::array<long, 2>> beyond_by_sat_;   ///< Satellite -> applied corrections beyond 2, 3 sigma.
    std::map<char, CrossSectionSmallPool> anchor_pool_;   ///< pivot_anchor: the screen's pooled epochs per constellation.
    std::map<char, std::string> anchor_last_;        ///< pivot_anchor: the pivot of the last anchored epoch.
    std::map<char, std::set<std::string>> anchor_refused_;   ///< pivot_anchor: satellites the screen refused last epoch.
    std::map<char, std::vector<double>> anchor_scales_;      ///< pivot_anchor: the pooled scale of every formed test.

    /**
     * @brief pivot_anchor: the screen of one constellation's epoch and its anchor.
     *
     * Every satellite with a correction and a state is tested in one pass against the others (the small cross-section
     * of network/qc/CrossSectionTest in its full-covariance form: each left out of its own centre and scale, the
     * pooled scale floored at 1); a refused satellite other than the pivot loses its row for the epoch and leaves the
     * pivot's centre and scale; its refusal and its return are counted. The covariance is by state class: the
     * correction's variance plus, for a held satellite, its slant state's current covariance with the other held
     * satellites (the frame's common error), for a satellite not held its state's variance at birth
     * (state_birth_std_m^2 / sin^2(el)) with no cross terms, for the pivot nothing. The per-epoch family rate is about
     * the number of satellites times kIonoFileAnchorAlpha.
     *
     * @param elevation The user's elevations, degrees (the birth variance of a satellite not held).
     * @param refused   Written: the satellites other than the pivot the screen refused this epoch.
     * @return The pivot when its correction passes the screen, else empty (today's rows, counted).
     */
    std::string anchorPivot_(char cons, const std::vector<IonoFileCorrection>& corr,
                             const std::map<std::string, IonoFileUserState>& state,
                             const std::map<std::string, double>& elevation,
                             const std::map<char, std::string>& pivot_now, IonoFileDecision& dec,
                             std::set<std::string>& refused);
    IonoSameEpochPools pools_;                 ///< The same-epoch form's pools (run state).

    /// error_state: steps the error model for every constellation of the epoch (its sites' residuals and the
    /// satellites of its rows) and withholds the rows the model does not apply.
    void stepRowError_(const std::vector<IonoFileCorrection>& corr, std::vector<IonoFileRows>& rows,
                       IonoFileDecision& dec);

    /**
     * @brief The plane form's corrections of one network-file epoch for each listed receiver's satellites (their
     *        elevation the mean over those receivers), with pools of its own; @p use receives each constellation's
     *        site residuals.  The primings' shared walk.
     */
    template <class Use>
    void walkFileResiduals_(const NetworkIonoFile& file, double from, double to, const IonoFileOffsets& offsets,
                            Use&& use);

    /**
     * @brief local: the term of every valid plane correction of this epoch (value, sigma, scale and critical value
     *        replaced), its edges counted, then the epoch's residuals added to each constellation's window.
     */
    void applyLocal_(std::vector<IonoFileCorrection>& out, const IonoFileOffsets& offsets);

    /// local: one constellation's epoch of site residuals into its window (after that epoch's terms).
    void addLocalEpoch_(double t, char cons, const std::vector<IonoSiteResidual>& residuals,
                        const IonoFileOffsets& offsets);

    /// local: the run-end clause of one constellation (applied, edges by cause, sites, restarts, the fits).
    std::string localRunEndClause_(char cons, const IonoFileCounters& c) const;

    /// local: one satellite's term state at its last epoch.
    struct LocalUse {
        bool on{ false };              ///< The term moved its correction.
        std::set<std::string> sites;   ///< Its sites then.
    };
    std::map<char, IonoLocalWindow> local_window_;   ///< local: the window per constellation (run state).
    std::map<std::string, LocalUse> local_use_;      ///< local: satellite -> its term at its last epoch.
    std::set<std::string> local_switched_;           ///< local: satellites whose term switched on or off this epoch.
    std::vector<std::string> local_events_;          ///< local: this epoch's edge texts (moved into the decision).
    IonoRowErrorModel row_error_;                                      ///< error_state: the model (run state).
    std::map<char, std::vector<IonoSiteResidual>> epoch_residuals_;   ///< error_state: this epoch's site residuals.
    double epoch_t_{ 0.0 };                                            ///< error_state: this epoch's GPS seconds.
    bool primed_{ false };                                             ///< error_state: the correlation time is primed.
};

/// Run state of the network's slant ionosphere at the user (network.closed_loop.iono_file).
struct IonoFileSupplyState {
    /// The network run's slant ionosphere and integer flags (network.closed_loop.iono_file); null when off.
    std::unique_ptr<NetworkIonoFile> file;
    /// The file corrections' per-satellite events and counters (network.closed_loop.iono_file).
    NetworkIonoConstraint constraint;
    /// East and north offsets of the file's receivers from the consumer's a priori position (plane).
    IonoFileOffsets offsets;
    /// The per-satellite trace of the file corrections (logs/iono_file_trace.csv; open only with the key on).
    std::ofstream trace;
};

}  // namespace GnssProcessor
