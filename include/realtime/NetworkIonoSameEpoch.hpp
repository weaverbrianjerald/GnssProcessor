#pragma once

/**
 * @file NetworkIonoSameEpoch.hpp
 * @brief The same-epoch sigma of the user's file ionosphere (@c network.closed_loop.iono_file_sigma_form "epoch",
 *        card IOS section 7): each correction's sigma and test bound are formed from the network epoch itself, with
 *        no table measured on other days.
 *
 * Plane (a user inside a network of receivers): the per-satellite prediction interval.
 *  1. Links whose integers the network holds at the epoch, at or above the cut at the network receiver. Stations
 *     within kIonoSiteRadiusKm of each other are one site (the first listed station gives the site's position); per
 *     satellite s and the plane reference r, y = I_s - I_r is averaged over a site's stations.
 *  2. Per satellite, the least-squares plane y = a + b e + c n over its n sites (e, n in km from the user). The
 *     correction is a (the prediction at the user) and h_u = (A^T A)^-1 [0, 0] the user's leverage.
 *  3. The statistic and its null: s^2 = RSS / (n - 3) of that satellite's plane alone; the prediction error over
 *     s sqrt(1 + h_u) is Student's t with nu = n - 3 (exact for independent equal-variance normal errors on a true
 *     plane). The test's scale is s sqrt(1 + h_u), its critical value t(nu; 1 - alpha / 2) at alpha = kIonoEpochAlpha.
 *  4. The weight: sigma = s sqrt(1 + h_u) sqrt(nu / (nu - 2)), the standard deviation of that t, finite from nu = 3:
 *     a satellite needs kIonoMinSites (6) sites.
 *  Calibration (card IOS section 7, 2026 days 143 to 147): within the bar on every day at the 30 and 15 degree cuts.
 *  The pooled cross-section scale of the epoch (section 6.9) is not used: the residuals' pooled tail is lighter
 *  than the prediction errors' (section 7). Scope, each a cause counted per satellite-epoch: no correction for a
 *  user outside the hull of the satellite's sites (OutsideHull: no measured extrapolation), for a satellite with
 *  fewer than kIonoMinSites sites (FewSites), or where the sites suffice for the satellite alone but not with the
 *  reference's integers (ReferenceNotInteger). The plane reference's correction is zero with zero sigma: its error
 *  is common to every other correction and cancels in the between-satellite rows.
 *
 * Nearest (@c network.closed_loop.iono_file_combine "nearest"): the plane form above over only the
 *  @c IonoFileSettings::nearest_sites sites nearest the user (default 6, nu = 3); every other rule unchanged, the
 *  hull test on the kept sites. Leave-one-out at 45 Oregon receivers (2026 days 316 and 318, 35 to 75 km from the
 *  nearest three, 30 deg or more): 16.2 mm rms against 24.6 for the plane over every receiver, the stated sigma
 *  honest (rms z 0.95 against 0.94), and the error decorrelated within about 5 min where the full plane's stands.
 *
 * Pair (a user at a network site, two receivers):
 *  d_s = I_A - I_B over the satellites both receivers hold, aligned by the epoch's median (three or more satellites).
 *  The pool: the aligned d of this epoch less satellite s, and of the previous epochs within kIonoPairPoolSeconds
 *  (at most kIonoPairPoolEpochs epochs in all), kIonoPairPoolMin values or more. MAD over the pool; nu from the whole
 *  pool standardized by its own median and MAD (@c crossSectionTail, the held-link monitor's routine: 3 below 100
 *  values, which a 5-minute pool of one pair is); a satellite whose v = |d_s - median| / MAD exceeds
 *  t(nu; 1 - alpha / 2) / t(nu; 0.75) is not used (Disagree). The correction is the mean of the two receivers aligned
 *  by the median, its sigma MAD / t(nu; 0.75) sqrt(nu / (nu - 2)), the test's scale MAD / t(nu; 0.75). Calibrated
 *  in the core, conservative in the tail (card IOS section 7).
 *
 * Plain value types and free functions; the pair's pool is run state owned by @c NetworkIonoConstraint.
 */

#include <array>
#include <cstddef>
#include <deque>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "realtime/NetworkIonoFile.hpp"
#include "realtime/NetworkIonoRowError.hpp"

namespace GnssProcessor {

struct IonoFileSettings;
struct IonoFileUserSat;
struct IonoFileCorrection;

/// The test level of the same-epoch form (the calibration bar of card IOS section 4).
inline constexpr double kIonoEpochAlpha = 1e-3;
/// Stations within this distance of each other are one site (co-located receivers share their ionosphere and are
/// one point of the plane, card IOS section 6.2).
inline constexpr double kIonoSiteRadiusKm = 1.0;
/// Sites a satellite's plane needs: three unknowns and nu = n - 3 >= 3, the fewest degrees of freedom whose t has a
/// finite variance (the weight).
inline constexpr std::size_t kIonoMinSites = 6;
/// The fit point of the pair's degrees of freedom (the 95 % point).
inline constexpr double kIonoNuFitP2 = 0.05;
/// The pair's pool: epochs within this many seconds of the current one...
inline constexpr double kIonoPairPoolSeconds = 300.0;
/// ...at most this many epochs in all (the current one included)...
inline constexpr std::size_t kIonoPairPoolEpochs = 10;
/// ...and at least this many values (six to eight satellites of one epoch are too few, card IOS section 6.5).
inline constexpr std::size_t kIonoPairPoolMin = 20;

/// The run state of the same-epoch form: the pair's pool per constellation, (GPS seconds, aligned d) per epoch, and
/// the plane reference held under the error state.
struct IonoSameEpochPools {
    std::map<char, std::deque<std::pair<double, std::vector<double>>>> pair;   ///< Constellation -> recent epochs.
    /// error_state: constellation -> the plane reference, held while it is offered and usable at kIonoMinSites
    /// sites or more with the user inside their hull.
    std::map<char, std::string> plane_ref;
};

/**
 * @brief Whether a point lies strictly inside the convex hull of others: the directions from it to them leave no
 *        gap of 180 degrees or more (three or more points).
 * @param p  The point (east, north).
 * @param pts  The other points.
 * @return True when inside.
 */
bool ionoInsideHull(const std::array<double, 2>& p, const std::vector<std::array<double, 2>>& pts);

/**
 * @brief The same-epoch corrections of one constellation (the plane and pair forms above; @c single has no measured
 *        form and is refused at load).
 * @param settings  Combination, receivers and cut.
 * @param links  The network epoch's links.
 * @param idx  Indices of the constellation's offered satellites in @p sats and @p out.
 * @param sats  The satellites the user offers.
 * @param offsets  Receivers' east and north offsets from the user (km).
 * @param gps_seconds  Continuous GPS seconds of the epoch (the pair's pool).
 * @param pools  The run state (updated by the pair form).
 * @param[out] out  The corrections, filled at @p idx.
 * @param[out] residuals  When not null, the plane form appends each valid correction's site residuals
 *        (y_site - the plane at the site, one per site, against the plane reference); the pair form appends none.
 */
void ionoSameEpochCorrections(const IonoFileSettings& settings, const NetworkIonoEpoch& links,
                              const std::vector<std::size_t>& idx, const std::vector<IonoFileUserSat>& sats,
                              const std::map<std::string, std::array<double, 2>>& offsets, double gps_seconds,
                              IonoSameEpochPools& pools, std::vector<IonoFileCorrection>& out,
                              std::vector<IonoSiteResidual>* residuals = nullptr);

}  // namespace GnssProcessor
