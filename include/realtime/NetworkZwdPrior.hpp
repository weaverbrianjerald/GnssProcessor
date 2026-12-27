#pragma once

/**
 * @file NetworkZwdPrior.hpp
 * @brief The user's wet-delay seed from a network run's station wet delays (@c network.closed_loop.zwd_prior
 *        "seed", card UWD2): the network's table, the interpolation to the user, the neighbour test and the seed's
 *        events at both edges.
 *
 * The table: a network run's @c logs/network_zwd.csv (each station's zenith wet delay and its formal sigma at each
 * emitted epoch) and @c logs/network_stations.csv (each station's ECEF position), read once at engine construction;
 * or the same values from the product file's @c K and @c W records (@c network.closed_loop.zwd_prior_source "wire",
 * card RGW: realtime/NetworkRegionalWire.hpp), through the same insertion functions (setStations, addRow).
 * The user's own station is left out by name.  Positions go to a tangent plane at the centroid of the network's
 * stations (east and north, km) and to ellipsoidal heights (km).
 *
 * The interpolation (the secondary form of the leave-one-out reading, card UWD2), at one network epoch:
 *  - the height slope d: weighted least squares of ln(zwd) = a + b E + c N + d h over the stations present (eight or
 *    more), weights zwd^2 / sigma^2 (the first-order variance of ln zwd), zwd floored at 1 mm;
 *  - the three nearest stations to the point, each reduced to the point's height, zwd_k exp(d (h - h_k)), and
 *    weighted by the inverse squared distance (1 km at the least).
 *
 * The neighbour test: a neighbour's own leave-one-out residual (its value minus the same interpolation from the other
 * stations, d fitted without it) must be within the bound at the seed epoch and at each of the ten network epochs
 * before it where the neighbour is present.  A neighbour failing now is dropped; one passing now but failing in the
 * window has not returned and is dropped too; both are counted by station.  With fewer than two neighbours left there
 * is no seed at that epoch.
 *
 * The seed (form A): one pseudo-observation row on the user's wet-delay state, value the interpolation at the user's a
 * priori position, sigma the configured one (rule "fixed") or the distance and height rule (zwdSeedSigma), applied at the first epoch the state is unseeded and a value exists.  The
 * state is unseeded at birth and again whenever its standard deviation is back at half its birth value or more (a
 * re-birth: resume refloat, snapshot restore).  Events, each counted (standing invariant 7): first use, re-seed, no
 * network epoch, too few stations for the slope, too few neighbours, neighbour dropped or not returned, user outside
 * (nearest network station beyond the bound: no seed for the run, counted once).
 *
 * Plain value types and one owner; the real-time engine holds a @c NetworkZwdPrior when the key is armed
 * (@c RealTimeEngine::initNetworkZwdPrior_, @c RealTimeEngine::applyNetworkZwdPrior_).
 */

#include <Eigen/Dense>

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace GnssProcessor {

/// One network station of the table.
struct NetworkZwdStation {
    std::string name;        ///< Station name as the network writes it (e.g. "SPRA00USA").
    double e_km{ 0.0 };      ///< East on the tangent plane at the network centroid (km).
    double n_km{ 0.0 };      ///< North on the tangent plane at the network centroid (km).
    double h_km{ 0.0 };      ///< Ellipsoidal height (km).
};

/// One station's value at one network epoch.
struct NetworkZwdValue {
    std::size_t station{ 0 };   ///< Index into NetworkZwdFile::stations().
    double zwd_m{ 0.0 };        ///< The network's zenith wet delay (m).
    double sigma_m{ 0.0 };      ///< Its formal sigma (m).
};

/// The troposphere posture a run states in its @c gnss_config.log (or a product in its tropo= token).
struct ZwdTroposphere {
    std::string apriori;          ///< "Troposphere a priori: source=..." (e.g. "gpt3").
    std::string mapping;          ///< "mapping=..." (e.g. "nmf").
    std::string gradients;        ///< The gradient columns ("on" or "off"): a network's stations', a user's own.
    std::string gradients_from;   ///< Where a network's gradients were read (named in the seed's run-start line).
};

/**
 * @brief A network run's station wet delays, by epoch.
 */
class NetworkZwdFile {
public:
    /**
     * @brief Read @p logs_dir's @c network_zwd.csv and @c network_stations.csv.
     * @param logs_dir         The network run's logs folder.
     * @param exclude_station  A station left out of the table (the user's own name); empty for none.
     * @param error            Set to the reason when the read fails (missing file or column, no station, no row).
     * @return The table; empty on failure.
     */
    static NetworkZwdFile read(const std::string& logs_dir, const std::string& exclude_station, std::string& error);

    /**
     * @brief Build a table directly (tests).
     * @param stations_ecef  Station names and ECEF positions (m).
     * @param rows           Per epoch (continuous GPS seconds): station name, zwd (m), sigma (m).
     * @return The table, positions projected as by read().
     */
    static NetworkZwdFile fromRows(
        const std::vector<std::pair<std::string, Eigen::Vector3d>>& stations_ecef,
        const std::map<double, std::vector<std::tuple<std::string, double, double>>>& rows);

    /**
     * @brief Set the table's stations and its frame (the tangent plane at their centroid), dropping any rows.
     *
     * The file reader and the wire source (realtime/NetworkRegionalWire) call it once, with the stations in the order
     * their source lists them (the frame's centroid is summed in that order).
     * @param stations_ecef  Station names and ECEF positions (m), the user's own already left out.
     */
    void setStations(const std::vector<std::pair<std::string, Eigen::Vector3d>>& stations_ecef);

    /**
     * @brief Add one station's value at one network epoch (the file reader's rows and the wire's @c W records).
     * @param gps_seconds  Continuous GPS seconds of the epoch (keyed to 0.1 s).
     * @param station      The station's name.
     * @param zwd_m        Its zenith wet delay (m).
     * @param sigma_m      Its formal sigma (m).
     * @return False, and nothing added, for a station not in the table (the user's own, or one without a position)
     *         or a sigma not above zero.
     */
    bool addRow(double gps_seconds, std::string_view station, double zwd_m, double sigma_m);

    /// The stations of the table.
    const std::vector<NetworkZwdStation>& stations() const { return stations_; }

    /// The name of every station of the table, in its order.
    std::vector<std::string> stationNames() const;

    /**
     * @brief The values at the network epoch @p gps_seconds (continuous GPS seconds, matched to 0.1 s).
     * @return Null when the network wrote no row at that epoch.
     */
    const std::vector<NetworkZwdValue>* epoch(double gps_seconds) const;

    /**
     * @brief The up to @p n network epochs strictly before @p gps_seconds, newest first.
     * @return Pointers into the table (never null).
     */
    std::vector<const std::vector<NetworkZwdValue>*> epochsBefore(double gps_seconds, int n) const;

    /**
     * @brief The network epochs in [@p from, @p to) (matched to 0.1 s), in time order (the station events of card RGW).
     * @return (GPS seconds, values) per epoch; the pointers live as long as the table.
     */
    std::vector<std::pair<double, const std::vector<NetworkZwdValue>*>> epochsBetween(double from, double to) const;

    /**
     * @brief A point's east, north (km) and ellipsoidal height (km) in the table's frame.
     * @param ecef  The point (m).
     */
    NetworkZwdStation project(const Eigen::Vector3d& ecef) const;

    /// Number of epochs read.
    std::size_t epochCount() const { return epochs_.size(); }
    /// Number of value rows read (all epochs).
    std::size_t rowCount() const { return rows_; }

private:
    static std::int64_t keyOf(double gps_seconds);
    void setFrame(const std::vector<std::pair<std::string, Eigen::Vector3d>>& stations_ecef);

    std::vector<NetworkZwdStation> stations_;
    std::map<std::string, std::size_t, std::less<>> index_;   ///< Station name -> index into stations_.
    std::map<std::int64_t, std::vector<NetworkZwdValue>> epochs_;
    Eigen::Vector3d centroid_{ Eigen::Vector3d::Zero() };
    double lat0_{ 0.0 };
    double lon0_{ 0.0 };
    std::size_t rows_{ 0 };
};

/**
 * @brief The height slope d of one epoch: weighted least squares of ln(zwd) = a + b E + c N + d h.
 * @param file     The table (station positions).
 * @param values   The epoch's values.
 * @param exclude  A station index left out of the fit (a neighbour's own test); SIZE_MAX for none.
 * @param d        Set to the slope (per km) on success.
 * @return False with fewer than eight stations or a singular fit.
 */
bool zwdHeightSlope(const NetworkZwdFile& file, const std::vector<NetworkZwdValue>& values, std::size_t exclude,
                    double& d);

/**
 * @brief The three nearest stations to a point, nearest first, among @p values without @p exclude.
 * @return Indices into @p values (fewer than three when fewer are present).
 */
std::vector<std::size_t> zwdNearestThree(const NetworkZwdFile& file, const std::vector<NetworkZwdValue>& values,
                                         const NetworkZwdStation& point, std::size_t exclude);

/**
 * @brief The height-reduced, inverse squared distance weighted mean of the chosen neighbours at a point.
 * @param file     The table (positions).
 * @param values   The epoch's values.
 * @param chosen   Indices into @p values.
 * @param point    The point.
 * @param d        The epoch's height slope (per km).
 * @return The interpolated zwd (m).
 */
double zwdInterpolate(const NetworkZwdFile& file, const std::vector<NetworkZwdValue>& values,
                      const std::vector<std::size_t>& chosen, const NetworkZwdStation& point, double d);

/// The seed's sigma rule (from UserZwdPriorConfig; every number is the network's own, none is built in).
struct ZwdSigmaRule {
    bool distance_height{ false };   ///< False: rule "fixed" (ZwdPriorSettings::sigma_m); true: zwdSeedSigma.
    std::vector<double> bins_km;     ///< Ascending edges of the weighted neighbour distance D (km).
    std::vector<double> bins_m;      ///< s(D) per bin (m), one more than the edges; the last at and beyond the last edge.
    double slope_sd_per_km{ 0.0 };   ///< Spread of the height slope d over hours and days (per km).
};

/// The terms of one seed's sigma under the distance and height rule.
struct ZwdSeedSigma {
    double d_km{ 0.0 };         ///< D: the inverse squared distance weighted mean distance of the neighbours (km).
    double lever_m_km{ 0.0 };   ///< The height lever |sum_k w_k zwd_k exp(d (h - h_k)) (h - h_k)| (m km).
    double s_d_m{ 0.0 };        ///< The distance term s(D) (m).
    double s_h_m{ 0.0 };        ///< The height term lever * slope_sd_per_km (m).
    double sigma_m{ 0.0 };      ///< sqrt(s_d_m^2 + s_h_m^2) (m).
    std::size_t bin{ 0 };       ///< The bin of D: the number of edges at or below it (bins_km.size() = beyond the last).
};

/**
 * @brief The seed's sigma under the distance and height rule, from the same neighbours, weights and slope as
 *        zwdInterpolate.
 *
 * The weights are those of zwdInterpolate, normalized: w_k = (1 / dist_k^2) / sum_j (1 / dist_j^2), dist_k the plane
 * distance from the point to neighbour k with the same 1 km floor.  Then
 *  - D = sum_k w_k dist_k, and s(D) = rule.bins_m[b], b the number of rule.bins_km edges at or below D;
 *  - lever = |sum_k w_k zwd_k exp(d (h - h_k)) (h - h_k)| (m km), the derivative of the interpolated value with
 *    respect to the slope d, so that the slope's spread over hours and days, rule.slope_sd_per_km, maps to the value
 *    as s_h = lever * rule.slope_sd_per_km;
 *  - sigma = sqrt(s(D)^2 + s_h^2).
 * On the Oregon bed (card UWD2, row S1h) the arms carry s(D) 7 mm below 50 km, 9 mm at 50 to 75 km, 12.5 mm beyond,
 * and a slope spread of 0.157 per km; those numbers are the arms', never this function's.
 * @param file     The table (positions).
 * @param values   The epoch's values.
 * @param chosen   Indices into @p values (the neighbours kept by the test; not empty).
 * @param point    The point (the user).
 * @param d        The epoch's height slope (per km).
 * @param rule     The rule's bins and slope spread (distance_height true; bins_m one longer than bins_km).
 * @return The terms and the sigma.
 */
ZwdSeedSigma zwdSeedSigma(const NetworkZwdFile& file, const std::vector<NetworkZwdValue>& values,
                          const std::vector<std::size_t>& chosen, const NetworkZwdStation& point, double d,
                          const ZwdSigmaRule& rule);

/**
 * @brief A station's own leave-one-out residual at one epoch (its value minus the interpolation from the others).
 * @param file      The table.
 * @param values    The epoch's values.
 * @param k         Index into @p values of the station tested.
 * @param residual  Set to the residual (m) on success.
 * @return False when the slope cannot be fitted without the station or fewer than one other station is present.
 */
bool zwdOwnResidual(const NetworkZwdFile& file, const std::vector<NetworkZwdValue>& values, std::size_t k,
                    double& residual);

/**
 * @brief Read the troposphere posture a network run states in @p logs_dir/gnss_config.log.
 *
 * The a priori model and the mapping function come from the "Troposphere a priori: source=..., mapping=..." line.
 * The gradients come from the "Network stations: tropo_grad=..." line (the stations' own key,
 * network.estimate_tropo_gradients); a log written before that line existed falls back to the "Toggles:
 * tropo_grad=..." line, the single receiver's key, and @c gradients_from says which line was read.
 * @param error  Set when the file, the a priori line or both gradient lines are missing.
 * @return The posture (fields empty on failure).
 */
ZwdTroposphere readZwdTroposphere(const std::string& logs_dir, std::string& error);

/**
 * @brief The refusal when the network run's a priori model or mapping function differs from the user's.
 *
 * The network's wet delay is the residual to its a priori model under its mapping function, so it is comparable with
 * the user's state only when both are equal.  The gradients are no part of it: a gradient has no part at the zenith,
 * and the seed's sigma comes from stations compared with each other under the network's own setting
 * (zwdPostureCheck states a gradient difference).
 * @param network  The posture the network run states (readZwdTroposphere).
 * @param user     The user's posture.
 * @param logs_dir The network run's logs folder (named in the message).
 * @return Empty when the a priori model and the mapping function are equal; otherwise the message naming both
 *         postures.
 */
std::string zwdPostureRefusal(const ZwdTroposphere& network, const ZwdTroposphere& user, const std::string& logs_dir);

/**
 * @brief zwdPostureRefusal, naming where the network states its posture ("<logs>/gnss_config.log"; the wire source
 *        names the product file's tropo= token).
 * @param network  The posture the network states.
 * @param user     The user's posture.
 * @param where    Where the network states it (named in the message).
 * @return Empty when the a priori model and the mapping function are equal; otherwise the message naming both
 *         postures.
 */
std::string zwdPostureRefusalAt(const ZwdTroposphere& network, const ZwdTroposphere& user, const std::string& where);

/// The seed's posture check: the refusal, and the posture's part of the seed's run-start line.
struct ZwdPostureCheck {
    std::string refusal;            ///< Non-empty when the a priori model or the mapping function differs.
    bool gradients_differ{ false }; ///< The network's gradient setting differs from the user's (accepted, stated).
    std::string line;               ///< "troposphere posture ..." (empty with a refusal).
};

/**
 * @brief Check the network's troposphere posture against the user's, the same on both sources (card RGW).
 *
 * A different a priori model or mapping function refuses (zwdPostureRefusalAt).  A difference in the gradients alone
 * is accepted and stated ("gradients: network off, user on: accepted, the seed is the zenith value"): the seed is a
 * zenith wet delay.
 * @param network  The posture the network states (readZwdTroposphere, or regionalParseTropo on the tropo= token).
 * @param user     The user's posture.
 * @param where    Where the network states it (named in a refusal, and in the line when @c gradients_from is empty).
 * @return The check.
 */
ZwdPostureCheck zwdPostureCheck(const ZwdTroposphere& network, const ZwdTroposphere& user, const std::string& where);

/// Settings of the seed (from UserZwdPriorConfig).
struct ZwdPriorSettings {
    double sigma_m{ 0.009 };       ///< The seed's sigma (m).
    double max_km{ 75.0 };         ///< No seed beyond this distance to the nearest network station (km).
    double neighbour_m{ 0.020 };   ///< The neighbour test's bound (m).
    int return_epochs{ 10 };       ///< Network epochs before the seed epoch a neighbour must also pass.
    double rebirth_fraction{ 0.5 };///< Unseeded again when the state sd >= this times its birth sd.
    ZwdSigmaRule rule;             ///< The sigma rule ("fixed" by default: sigma_m).
};

/// The seed's run counters (printed by NetworkZwdPrior::runEndLine).
struct ZwdPriorCounters {
    int first_use{ 0 };            ///< Seeds at the state's first birth.
    int reseed{ 0 };               ///< Seeds after a re-birth.
    int rebirths{ 0 };             ///< Re-births seen (state sd back at the re-birth fraction of its birth sd).
    int no_epoch{ 0 };             ///< Unseeded epochs without a network row.
    int no_slope{ 0 };             ///< Unseeded epochs with fewer than eight stations or a singular fit.
    int too_few_neighbours{ 0 };   ///< Unseeded epochs with fewer than two neighbours after the test.
    int neighbour_drop{ 0 };       ///< Neighbours dropped because they fail the test now.
    int neighbour_not_returned{ 0 };///< Neighbours dropped because they failed within the return window.
    bool outside{ false };         ///< The user is beyond max_km from every network station (no seed for the run).
    std::map<std::string, int> dropped_by_station;   ///< Drops and non-returns by station.
    std::vector<int> seeds_by_bin;          ///< Distance and height rule: seeds per bin of D (bins_km.size() + 1).
    std::vector<double> sigmas_applied_m;   ///< Distance and height rule: each applied seed's sigma (m), in order.
};

/// What the engine does at this epoch.
struct ZwdSeedDecision {
    bool apply{ false };           ///< Apply one row now.
    double value_m{ 0.0 };         ///< The interpolated zwd (m).
    double sigma_m{ 0.0 };         ///< Its sigma (m).
    bool reseed{ false };          ///< True for a re-seed after a re-birth.
    std::array<std::string, 3> neighbours{};   ///< Names of the neighbours used ("" for a dropped one).
    std::array<double, 3> neighbour_sigma_m{};  ///< Their network formal sigmas at this epoch (m; 0 for a dropped one).
    bool rule_applied{ false };    ///< True when the sigma came from the distance and height rule (terms below).
    ZwdSeedSigma terms;            ///< The rule's terms (rule_applied only).
};

/**
 * @brief The seed's owner: the table, the user's place in it, the seeded flag and the counters.
 */
class NetworkZwdPrior {
public:
    /**
     * @brief Set the table, the user's a priori position and the settings; decides "outside" once.
     * @param file      The network table (moved in).
     * @param user_ecef The user's a priori position (m).
     * @param settings  The seed's settings.
     */
    void setup(NetworkZwdFile file, const Eigen::Vector3d& user_ecef, const ZwdPriorSettings& settings);

    /**
     * @brief Decide this epoch: re-birth test, then a seed if the state is unseeded and a value exists.
     * @param gps_seconds  The epoch (continuous GPS seconds).
     * @param state_sd     The user's wet-delay state's standard deviation now (m).
     * @param birth_sd     Its standard deviation at birth (initial_std.troposphere, m).
     * @return The decision; counters updated.
     */
    ZwdSeedDecision decide(double gps_seconds, double state_sd, double birth_sd);

    /**
     * @brief The network's wet delay at the user's place at any epoch, for a caller without a state to seed (card VRS).
     *
     * The interpolation of @ref decide from the nearest stations whose own residual passes, without its seed state, its
     * return rule and its counters.
     *
     * @param gps_seconds Continuous GPS seconds of the epoch.
     * @return The zenith wet delay (m), or nothing when the epoch, the height slope or two usable neighbours are missing.
     */
    std::optional<double> valueAt(double gps_seconds) const;

    /// The table (the station events of card RGW read it at the run end).
    const NetworkZwdFile& file() const { return file_; }
    /// The table, for the handover's filler to grow it (card RGW version 2: rows at or before the user's epoch).
    NetworkZwdFile& growingFile() { return file_; }

    /// The run-start line (table size, user distance, settings).
    std::string runStartLine() const;
    /// The run-end line (every counter; "0 first_use" on an armed run means inert wiring).  Under the distance and
    /// height rule it adds the rule, its bins, the seeds per bin (the bin at and beyond the last edge is named
    /// extrapolation) and the minimum, median and maximum sigma applied.
    std::string runEndLine() const;
    /// The counters (tests).
    const ZwdPriorCounters& counters() const { return counters_; }

private:
    /// The distance and height rule's part of the run-end line (empty under rule "fixed").
    std::string runEndRuleText() const;

    NetworkZwdFile file_;
    NetworkZwdStation user_;
    ZwdPriorSettings settings_;
    ZwdPriorCounters counters_;
    double nearest_km_{ 0.0 };
    std::string nearest_name_;
    bool seeded_{ false };
    bool ever_seeded_{ false };
};

}  // namespace GnssProcessor
