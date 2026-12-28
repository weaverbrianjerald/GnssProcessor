#pragma once
/**
 * @file FastProduct.hpp
 * @brief The one product of two processes (@c network.fast_engine.slow_product): the fast process writes each of its epochs
 *        whole, its own satellite clocks with everything else of the solve they were computed with.
 *
 * ### Why whole epochs, and why by the fast process
 *
 * A satellite's clock and its biases are estimated against each other, so a clock is only right with the biases it was
 * computed with.  The fast process knows which solve that is (@ref FastSolveInUse); a reader that joined two streams
 * would not.  An epoch with clocks alone would also look, to every rule that compares neighbouring epochs, as if the
 * network had lost its signals.
 *
 * ### Where the rest comes from
 *
 * The slow process writes its product as always.  This one follows that file with the reader of a live user
 * (@ref NetworkProductTail) and joins it with the hand-over files by the epoch.  A solve whose product epoch is not there
 * yet is not taken up yet; one the network withheld is passed over (@ref fastProductState).
 *
 * | in the fast process's epoch | from |
 * |---|---|
 * | satellite clock | the slow product's, moved by the change the fast solve found (so every convention of the wire is the slow product's own) |
 * | its accuracy | the slow product's, grown with the age of the solve |
 * | biases, integer flags, discontinuity counters | the slow product, unchanged |
 * | the solve they belong to | @c solve= on the E line: the epoch's own time says nothing about the age of the biases |
 * | link ionosphere, station wet delays | only in the epoch that takes the solve up: repeated they would pass for new samples |
 *
 * ### What is said once
 *
 * The discontinuity counters are running totals, so they are right over a solve that was never used.  What an epoch says
 * once (a datum change, a retro-bump, a declared level step, a contract, a roster, broadcast records) is joined over all
 * solves since the last one taken up and written in the first epoch written after it (@ref FastProductMarks).  Lost, it
 * would leave a receiver on an ambiguity that no longer fits.
 *
 * A satellite that had just risen when the solve was made is another matter: its values were still settling, and an old solve keeps
 * them as they were.  Its clock is written only while the solve is young (@ref kFastProductYoungLimitS).
 *
 * A satellite without a clock at an epoch keeps its biases in it and has no C and U line.  An epoch without any clock is
 * an H line alone, as an epoch the network withholds.
 */

#include "common/GnssIdentity.hpp"            // SatId
#include "network/emit/FastProductCounters.hpp"
#include "network/solve/FastEngine.hpp"       // FastClock, FastSolveInUse
#include "products/NetworkProductIO.hpp"

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct NetworkEpoch;
struct NetworkRun;
struct NetworkRunEndView;

/// The fewest stations with a phase row on a satellite for its clock to be written: one alone is checked by nothing.
inline constexpr int kFastProductMinStations = 2;

/// Growth of a held solve's clock error with its age, as a variance per second (m^2/s): 0.26 mm per root second, the larger of the
/// two beds on which it was measured (simulator 0.26, day 146 of 2026 0.17).
inline constexpr double kFastProductClockGrowthM2PerS = 0.26e-3 * 0.26e-3;

/// A satellite in view for less than this at the solve (s) had just risen.
inline constexpr double kFastProductYoungS = 600.0;

/// The oldest solve (s) on which the clock of such a satellite is written.  Read on one satellite of the simulator (G25, in view for under five
/// minutes at the solve: 10 mm off at 60 s, 14 at 120, 27 at 300).
inline constexpr double kFastProductYoungLimitS = 60.0;

/// @brief A satellite clock's move since the solve in use.
struct FastClockMove {
    double change_m{0.0};   ///< The clock of this epoch less the solve's (m).
    int    stations{0};     ///< The stations that give it a phase row at this epoch.
    bool   young{false};    ///< It had just risen at the solve.
};

/**
 * @brief The clocks' moves since the solve in use.
 * @param clocks The epoch's clocks (@ref networkFastEngineSolve).
 * @param solve  The solve in use.
 * @return Per satellite with a clock in both.
 */
std::map<SatId, FastClockMove> fastClockMoves(const std::vector<FastClock>& clocks, const SolveHandOver& solve);

/// @brief What the epochs of one or more solves say once, joined.
struct FastProductMarks {
    bool                  datum_changed{false};        ///< One of them changed the clock datum.
    bool                  every_constellation{false};  ///< One of the changes named no constellation, so it holds for all.
    std::set<char>        datum_consts;                ///< The constellations the others named.
    std::set<std::string> retro_sats;                  ///< Satellites one of them bumped.
    std::map<std::string, double> level_step_m;        ///< Per satellite: the sum of the declared clock-level steps.
    std::map<std::pair<std::string, std::string>, double> code_step_m;   ///< Per satellite and signal: the sum of the declared follow steps.
    SbasisContract        contract;                    ///< The newest contract among them; not present when none had one.
    std::optional<NetworkSignalDeclaration> declaration;   ///< The newest signal roster among them.
    std::vector<BroadcastEphemeris> brdc_records;      ///< All broadcast records, in order.
    std::vector<NetworkProductSite> sites;             ///< All station declarations, in order.

    /**
     * @brief Joins one more solve's epoch, a later one than those before.
     * @param solve Its record.
     */
    void add(const NetworkProductRecord& solve);

    /// @brief Forgets the events and keeps what stands (contract, roster, broadcast records, stations): for a file that begins
    ///        here and has nothing before it that could have changed.
    void onlyStanding();

    /// @brief The constellations of the E line's field: empty for all of them.
    /// @return The set to write.
    std::set<char> writtenConstellations() const { return every_constellation ? std::set<char>{} : datum_consts; }
};

/// @brief One epoch of the one product.
struct FastProductEpoch {
    NetworkSolutionEpoch epoch;      ///< What is written.
    int n_clocks{0};                 ///< Satellites with a clock.
    int n_without{0};                ///< Satellites the solve had a clock for and the fast solve did not.
    int n_few{0};                    ///< Of them, seen in phase by too few stations.
    int n_young{0};                  ///< Of them, just risen at a solve that is no longer young.
};

/**
 * @brief Forms an epoch: the solve's own, its clocks moved to this epoch.
 * @param solve  The slow product's epoch of the solve in use.
 * @param clocks The clocks' moves since that solve, per satellite.
 * @param now    This epoch.
 * @param age_s  The age of the solve (s).
 * @param marks  What has to be said once; null when nothing has.
 * @param owed_level_m Per satellite: clock-level steps said earlier while it had no clock.  They go with a clock record.
 * @return The epoch.
 */
FastProductEpoch fastProductEpoch(const NetworkProductRecord& solve, const std::map<SatId, FastClockMove>& clocks, const GnssTime& now,
                                  double age_s, const FastProductMarks* marks, const std::map<std::string, double>& owed_level_m = {});

/**
 * @brief Whether two runs stand on one a priori clock product.  A run names the files in force in its own time window, so two runs
 *        on the same products differ in their lists when their windows meet different days.  They agree when a clock file is in
 *        both, or any file when one of them names no clock file.
 * @param a One run's list, its files joined by "+" (SbasisContract::apriori_product_id).
 * @param b The other's.
 * @return True when they agree.
 */
bool fastProductSameApriori(const std::string& a, const std::string& b);

/// @brief Whether the slow product has said anything about an epoch.
enum class FastProductState {
    NotYet,      ///< Not there, and nothing later either.
    Written,     ///< There.
    Withheld     ///< Not there, but a later one is: the network did not emit it.
};

/// @brief Run state of the one product (@c NetworkFastEngineState::product, null when none is asked for).
struct NetworkFastProduct {
    std::unique_ptr<NetworkProductTail>        slow;      ///< Follows the slow run's product.
    std::map<long long, NetworkProductRecord>  solves;    ///< Its epochs from the solve in use on, by whole continuous GPS seconds.
    long long                                  newest{-1};   ///< The newest epoch read.
    long long                                  taken{-1};    ///< The solve whose marks were taken up last.
    std::unique_ptr<NetworkProductWriter>      out;       ///< The product; opened with the contract of the first solve used.
    std::optional<FastProductMarks>            marks;     ///< Said by the solves taken up and not written yet.
    std::map<std::string, double>              owed_level_m;   ///< Per satellite: the clock-level step that waits for its next clock.
    SbasisContract                             contract;  ///< The contract written last.
    bool                                       compared{false};   ///< The slow run's contract was held against this run.
    bool                                       status{false};   ///< The slow product carries H lines, so this one does.
};

/**
 * @brief Setup builder: the reader of the slow product.  No-op without @c network.fast_engine.slow_product.
 * @param run The run, its fast process armed (written: the run state).
 */
void networkFastProductArm(NetworkRun& run);

/**
 * @brief Seam: reads what the slow process has written since the last epoch.  Before @ref networkFastEngineTake, which asks for it.
 *        With the first contract it refuses a slow run on another a priori clock product (a clock record is a correction to it).
 * @param run The run (written: the run state).
 * @throws std::runtime_error When the two runs do not stand on one a priori clock product.
 */
void networkFastProductRead(NetworkRun& run);

/**
 * @brief What the slow product says about an epoch.
 * @param product The run state.
 * @param t_s     The epoch (continuous GPS seconds).
 * @return Its state.
 */
FastProductState fastProductState(const NetworkFastProduct& product, double t_s);

/**
 * @brief Seam: writes this epoch.
 * @param run    The run, the epoch's clocks solved (written: the product, the run state, the counters).
 * @param ep     The epoch.
 * @param in_use What @ref networkFastEngineTake returned.
 * @param clocks What @ref networkFastEngineSolve returned.
 */
void networkFastProductWrite(NetworkRun& run, const NetworkEpoch& ep, const FastSolveInUse& in_use, const std::vector<FastClock>& clocks);

/**
 * @brief Run-end report of the one product (one row of kNetworkRunEndReports).  It closes the file, reads it back and writes
 *        network_contract_check.csv, as the network's own report does for a run that solves the network.
 * @param v The run-end view.
 * @return 0.
 */
int networkFastProductRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
