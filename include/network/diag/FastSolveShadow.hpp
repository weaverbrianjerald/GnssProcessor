#pragma once
/**
 * @file FastSolveShadow.hpp
 * @brief The fast solve beside the network solve of the same epoch (@c network.trace_fast_solve ->
 *        @c network_fast_solve.csv): how far its satellite clocks are from the network's when the nearly constant values are
 *        one or more epochs old.
 *
 * At the end of every epoch the solve's hand-over is taken (network/solve/SolveHandOver.hpp) and kept for the longest age
 * below.  The epoch's own data rows are then solved again for the satellite clocks alone, once per age, with everything
 * else held at the hand-over of that age (network/solve/FastRows.hpp).  Both solves see the same rows, so what differs is
 * the age of the held values, and what the network solve knows of the clocks from the epochs before.  Age 0 holds this
 * epoch's own values: the part that is not the age.
 *
 * The rows are those the network solve was given: a row that a screen took out of it is out here too.
 *
 * Measure-only: it reads the run and writes its own counters and trace.
 */

#include "common/GnssIdentity.hpp"   // SatId
#include "math/TimeUtils.hpp"                // GnssTime
#include "network/solve/FastRows.hpp"        // FastRowsOut

#include <spdlog/fwd.h>

#include <array>
#include <cstddef>
#include <deque>
#include <iosfwd>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace GnssProcessor {

class NetworkEstimator;
struct FastClockIndex;
struct FastEpoch;
struct NetworkEpoch;
struct NetworkRun;
struct NetworkRunEndView;
struct SolveHandOver;

/// @brief The ages of the held values (s): this epoch's own, one and two epochs of 30 s, and a block of 300 s.
inline constexpr std::array<double, 4> kFastSolveShadowAgesS{0.0, 30.0, 60.0, 300.0};

/// A clock with a phase row at fewer stations than this is counted apart: one or two stations check nothing.
inline constexpr int kFastSolveShadowFewStations = 3;

/// @brief What the shadow gathers over the run, for one age.
struct FastSolveShadowAge {
    long long   epochs{0};          ///< Epochs solved.
    long long   failed{0};          ///< Epochs whose clocks could not be solved.
    long long   clocks{0};          ///< Clocks compared.
    long long   over_5mm{0};        ///< Of them, more than 5 mm from the network's.
    double      sum_sq_m2{0.0};     ///< Sum of the squared differences.
    long long   few{0};             ///< Of them, with a phase row at fewer than @ref kFastSolveShadowFewStations stations.
    double      few_sum_sq_m2{0.0}; ///< Their part of the sum.
    double      max_m{0.0};         ///< The largest difference.
    std::string max_at;             ///< Its satellite and time.
    long long   rows{0};            ///< Data rows used.
    FastRowsOut out;                ///< Data rows left out.
    double      chi2{0.0};          ///< Sum of the squared whitened residuals.
    long long   freedom{0};         ///< The rows less what was solved.
    double      wall_ms{0.0};       ///< Time of the solve, the stations' values and residuals included.
};

/// @brief The shadow's hand-overs and counters (a base of NetworkServiceCounters); nothing in the solve reads them.
struct FastSolveShadowCounters {
    std::deque<std::shared_ptr<const SolveHandOver>> fss_kept;            ///< The last hand-overs, the newest first.
    std::array<FastSolveShadowAge, kFastSolveShadowAgesS.size()> fss_age;   ///< Per age.
};

/**
 * @brief The differences of two sets of satellite clocks, between satellites: each constellation's median is taken off.
 * @param a First set (m).
 * @param b Second set (m).
 * @return Per satellite in both, a constellation of three or more: the difference (m).
 */
std::map<SatId, double> fastClockDifferences(const std::map<SatId, double>& a, const std::map<SatId, double>& b);

/**
 * @brief The satellite clocks of a hand-over.
 * @param hand_over The hand-over.
 * @param index     Its clocks (@c fastClockIndex).
 * @return Per satellite: the clock (m).
 */
std::map<SatId, double> fastClocksOf(const SolveHandOver& hand_over, const FastClockIndex& index);

/**
 * @brief The satellite clocks of a fast solve.
 * @param fast      The fast solve.
 * @param hand_over The hand-over it held its values at.
 * @param index     That hand-over's clocks.
 * @return Per satellite solved: the clock (m).
 */
std::map<SatId, double> fastSolvedClocks(const FastEpoch& fast, const SolveHandOver& hand_over, const FastClockIndex& index);

/**
 * @brief How many stations give each satellite a phase row in a fast solve.
 * @param fast     The fast solve.
 * @param n_clocks Number of clocks of its hand-over.
 * @return Per clock: the stations.
 */
std::vector<int> fastPhaseStations(const FastEpoch& fast, std::size_t n_clocks);

/**
 * @brief The place in a hand-over of each shared column of the epoch.
 * @param est       The estimator, the epoch's shared columns registered.
 * @param hand_over The hand-over.
 * @return Per shared column: its place, or -1 when the hand-over has none.
 */
std::vector<int> fastPlacesOfColumns(const NetworkEstimator& est, const SolveHandOver& hand_over);

/**
 * @brief Adds one epoch of the fast solve to a score, and its clocks to the trace.
 * @param fast      The fast solve.
 * @param hand_over The hand-over it held its values at.
 * @param index     That hand-over's clocks.
 * @param network   The network's clocks of the same epoch (m); empty: none to compare with.
 * @param time      The epoch.
 * @param age_s     The age of the held values (s).
 * @param score     The score.  // written
 * @param trace     @c network_fast_solve.csv; closed: no row.  // written
 */
void scoreFastClocks(const FastEpoch& fast, const SolveHandOver& hand_over, const FastClockIndex& index,
                     const std::map<SatId, double>& network, const GnssTime& time, double age_s, FastSolveShadowAge& score,
                     std::ofstream& trace);

/**
 * @brief Writes a score to the log.
 * @param log   The log.
 * @param title What was solved, and on which values.
 * @param s     The score.
 */
void logFastScore(spdlog::logger& log, const std::string& title, const FastSolveShadowAge& s);

/**
 * @brief Epoch observer (@c network.trace_fast_solve, measure-only): the epoch's clocks by the fast solve against the
 *        network's, per age of the held values.
 *
 * Columns of @c network_fast_solve.csv: week, tow, age_s, sat, diff_mm (fast less network, between satellites), sigma_mm (the
 * fast clock's), held_mm (the held clock less the network's, between satellites: what holding the clock too would give),
 * change_mm (the fast clock less the held one), stations (those that give it a phase row).
 * @param run The network run (written: the counters, the trace).
 * @param ep  The epoch.
 */
void networkFastSolveShadow(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Run-end report of @ref networkFastSolveShadow (one row of kNetworkRunEndReports).
 * @param v The run-end view.
 * @return 0.
 */
int networkFastSolveShadowRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
