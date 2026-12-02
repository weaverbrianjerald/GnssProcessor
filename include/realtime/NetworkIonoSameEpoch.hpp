#pragma once

/**
 * @file NetworkIonoSameEpoch.hpp
 * @brief The same-epoch sigma of the user's file ionosphere (@c network.closed_loop.iono_file_sigma_form "epoch",
 *        card IOS section 6.9): each correction's sigma and test bound are formed from the network epoch itself, with
 *        no table measured on other days.
 *
 * Plane (a user inside a network of receivers):
 *  1. Links whose integers the network holds at the epoch, at or above the cut at the network receiver. Stations
 *     within kIonoSiteRadiusKm of each other are one site (the first listed station gives the site's position); per
 *     satellite s and the plane reference r, y = I_s - I_r is averaged over a site's stations. A satellite needs
 *     kIonoMinSites sites.
 *  2. Per satellite, the least-squares plane y = a + b e + c n over its sites (e, n in km from the user). The
 *     correction is a (the prediction at the user), the user's leverage h_u = (A^T A)^-1 [0, 0], each site's
 *     residual r_j and leverage h_jj.
 *  3. The scale: u_j = r_j / sqrt(1 - h_jj) over every satellite's plane of the constellation at the epoch; MAD the
 *     median absolute deviation of u per elevation band of the satellite at the user (band edges: the cut, then 20,
 *     35 and 50 degrees above it) when the band holds kIonoBandMin values, else over all values.
 *  4. The degrees of freedom: v = |u - median| / MAD over the epoch's values, pooled with the previous epochs of the
 *     run by @c crossSectionTailPooled (the held-link monitor's routine: the 95 % to 50 % quantile ratio, nu fixed at
 *     3 below 100 pooled values, floor 3).
 *  5. The weight: sigma = MAD sqrt(1 + h_u) / t(nu; 0.75) sqrt(nu / (nu - 2)); the test's scale is
 *     MAD sqrt(1 + h_u) / t(nu; 0.75) and its critical value t(nu; 1 - alpha / 2) at alpha = kIonoEpochAlpha.
 *  Scope, each a cause counted per satellite-epoch: no correction for a user outside the hull of the satellite's
 *  sites (OutsideHull: the plane's residuals do not carry the error of an extrapolation), for a satellite with
 *  fewer than kIonoMinSites sites (FewSites), or where the sites are enough for the satellite alone but not with the
 *  reference's integers (ReferenceNotInteger). The plane reference's correction is zero with zero sigma: its error
 *  is common to every other correction and cancels in the between-satellite rows.
 *
 * Pair (a user at a network site, two receivers):
 *  d_s = I_A - I_B over the satellites both receivers hold, aligned by the epoch's median (three or more satellites).
 *  The pool: the aligned d of this epoch less satellite s, and of the previous epochs within kIonoPairPoolSeconds
 *  (at most kIonoPairPoolEpochs epochs in all), kIonoPairPoolMin values or more. MAD over the pool; nu from the whole
 *  pool standardized by its own median and MAD (the same tail routine); a satellite whose v = |d_s - median| / MAD
 *  exceeds the critical value is not used (Disagree). The correction is the mean of the two receivers aligned by the
 *  median, its sigma MAD / t(nu; 0.75) sqrt(nu / (nu - 2)).
 *
 * Plain value types and free functions; the pools are run state owned by @c NetworkIonoConstraint.
 */

#include <array>
#include <cstddef>
#include <deque>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "network/qc/CrossSectionTest.hpp"
#include "realtime/NetworkIonoFile.hpp"

namespace GnssProcessor {

struct IonoFileSettings;
struct IonoFileUserSat;
struct IonoFileCorrection;

/// The test level of the same-epoch form (card IOS section 6.9; the calibration bar of section 4).
inline constexpr double kIonoEpochAlpha = 1e-3;
/// Stations within this distance of each other are one site (co-located receivers share their ionosphere and are
/// one point of the plane, card IOS section 6.2).
inline constexpr double kIonoSiteRadiusKm = 1.0;
/// Sites a satellite's plane needs (three unknowns and one residual).
inline constexpr std::size_t kIonoMinSites = 4;
/// Values an elevation band needs for its own scale.
inline constexpr std::size_t kIonoBandMin = 20;
/// The fit point of the degrees of freedom (the 95 % point).
inline constexpr double kIonoNuFitP2 = 0.05;
/// The pair's pool: epochs within this many seconds of the current one...
inline constexpr double kIonoPairPoolSeconds = 300.0;
/// ...at most this many epochs in all (the current one included)...
inline constexpr std::size_t kIonoPairPoolEpochs = 10;
/// ...and at least this many values (six to eight satellites of one epoch are too few, card IOS section 6.5).
inline constexpr std::size_t kIonoPairPoolMin = 20;

/// The run state of the same-epoch form, per constellation.
struct IonoSameEpochPools {
    std::map<char, CrossSectionPool> plane;   ///< Standardized plane residuals of the recent epochs (nu).
    std::map<char, std::deque<std::pair<double, std::vector<double>>>> pair;   ///< (GPS seconds, aligned d) per epoch.
};

/**
 * @brief The elevation band of the same-epoch scale: edges at the cut, then at 20, 35 and 50 degrees above it.
 * @param elevation_deg  Elevation at the user, degrees.
 * @param cut_deg  The elevation cut at the network receiver, degrees.
 * @return The band index (0 below the second edge).
 */
int ionoSameEpochBand(double elevation_deg, double cut_deg);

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
 * @param pools  The run state (updated).
 * @param[out] out  The corrections, filled at @p idx.
 */
void ionoSameEpochCorrections(const IonoFileSettings& settings, const NetworkIonoEpoch& links,
                              const std::vector<std::size_t>& idx, const std::vector<IonoFileUserSat>& sats,
                              const std::map<std::string, std::array<double, 2>>& offsets, double gps_seconds,
                              IonoSameEpochPools& pools, std::vector<IonoFileCorrection>& out);

}  // namespace GnssProcessor
