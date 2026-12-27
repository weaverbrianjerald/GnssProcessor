#pragma once
/**
 * @file FastEngine.hpp
 * @brief The fast process of the network at 1 s (@c network.fast_engine.hand_over_dir): the satellite clocks of every
 *        epoch, with the nearly constant values taken from the hand-over files of the network that solves them beside it.
 *
 * ### Two processes
 *
 * The slow process is the network as it is, and writes each finished solve's hand-over to a file
 * (@c network.solve_hand_over_dir, network/solve/SolveHandOverFile.hpp).  The fast one is the same program with the key
 * above.  It has its own station models, slip scan and wind-up counts, and never solves the network.
 *
 * ### An epoch
 *
 * Application::networkProcessEpoch_ runs the network's stages from the admissions to the measurement screen, and then, in one
 * branch and in place of everything a network solve needs:
 *  1. @ref networkFastEngineNote: which arcs broke at this epoch, and every satellite's wind-up count;
 *  2. @ref networkFastEngineTake: the hand-over of the set age, and what has to be matched with it;
 *  3. @ref networkFastEngineLayout: the shared columns' keys, from the stations' own parameters;
 *  4. the shared columns' registration, the network's own;
 *  5. @ref networkFastEngineRows: each station's data rows and nothing else of its block;
 *  6. @ref networkFastEngineSolve: the clocks (network/solve/FastRows.hpp), compared with the network's where the
 *     hand-over of the same epoch is there;
 *  7. @ref networkFastEngineClose: this epoch becomes the previous one.
 *
 * ### What is matched
 *
 *  - An arc by its start: one that broke here while it was tracked needs an arc of the slow engine that began at or after the
 *    break.  The start of this process is no break.
 *  - The wind-up by whole turns: both processes count the same angle, from another start.
 *  - The receiver phase biases: the network's election creates them, so here they are created from the hand-over.
 */

#include "common/GnssIdentity.hpp"            // SatId, SatSignalId
#include "network/diag/FastSolveShadow.hpp"   // FastSolveShadowAge
#include "network/solve/SolveHandOver.hpp"    // SolveHandOver

#include <deque>
#include <map>
#include <string>
#include <vector>

namespace GnssProcessor {

struct EpochAssembly;
struct EpochPassA;
struct NetworkEpoch;
struct NetworkRun;
struct NetworkRunEndView;

/// @brief One epoch's wind-up counts of every station (accumulated cycles).
struct FastWindUpCounts {
    double t_s{-1.0};                               ///< The epoch (continuous GPS seconds).
    std::vector<std::map<SatId, double>> cycles;    ///< Per station index.
};

/// @brief A hand-over as this process reads it.
struct FastHandOver {
    bool          ok{false};                        ///< It is there and can be used.
    SolveHandOver values;                           ///< The solve's values.
    std::vector<std::map<SatId, int>> turns;        ///< Per station index: whole turns counted more here than there.
};

/// @brief Run state of the fast process (NetworkCarryState::fast_engine, null in every other run).
struct NetworkFastEngineState {
    std::vector<std::string> names;                               ///< The stations' names, by index.
    std::vector<std::map<SatSignalId, double>> broken;            ///< Per station index: arcs that broke while tracked, and when.
    std::deque<FastWindUpCounts> windup;                          ///< The last epochs' counts, the newest first.
    FastHandOver held;                                            ///< The hand-over of the set age.
    FastHandOver same;                                            ///< The hand-over of this very epoch, where it is there: the comparison.
};

/// @brief Counters of the fast process (a base of NetworkServiceCounters).
struct FastEngineCounters {
    long long fe_epochs{0};               ///< Epochs that reached the solve.
    long long fe_solved{0};               ///< Of them, with clocks.
    long long fe_no_file{0};              ///< Of them, without the hand-over of the set age.
    long long fe_refused{0};              ///< Files that could not be read.
    std::string fe_refused_why;           ///< The first one's reason.
    long long fe_breaks{0};               ///< Arcs that broke while tracked.
    long long fe_turned{0};               ///< Lines of sight (per epoch) whose wind-up differed by whole turns.
    long long fe_phase_biases{0};         ///< Receiver phase biases created from a hand-over.
    double    fe_max_part_turn{0.0};      ///< The largest part of a turn left after whole turns: near 0, or the counts are not of one angle.
    FastSolveShadowAge fe_age;            ///< Against the network's clocks, values of the set age.
    FastSolveShadowAge fe_same;           ///< The same with the network's values of this very epoch: do they fit these rows?
};

/**
 * @brief Whether this run is the fast process.
 * @param run The run.
 * @return True with a folder in @c network.fast_engine.hand_over_dir.
 */
bool networkFastEngineOn(const NetworkRun& run);

/**
 * @brief Setup builder: the run state of the fast process.  No-op in every other run.
 * @param run The run (written: the run state).
 */
void networkFastEngineArm(NetworkRun& run);

/**
 * @brief Whole turns between two counts of one satellite's wind-up.
 * @param here  The count here (cycles).
 * @param there The count there (cycles).
 * @param[out] part The part of a turn that is left (cycles, not negative).
 * @return How many whole turns more are counted here.
 */
int fastWholeTurns(double here, double there, double& part);

/**
 * @brief Seam: notes the arcs that the slip scan freed at this epoch and every satellite's wind-up count.
 * @param run The run (written: the run state, the counters).
 * @param ep  The epoch, its slip scan done.
 */
void networkFastEngineNote(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Seam: reads the hand-over of the set age, and that of this epoch for the comparison; matches the wind-up; creates
 *        the receiver phase biases it holds.
 * @param run The run (written: the run state, the stations' parameter sets, the counters).
 * @param ep  The epoch.
 */
void networkFastEngineTake(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Seam: the keys of the shared phase biases, every one a present station has.
 * @param run    The run.
 * @param ep     The epoch.
 * @param pass_a The epoch's layout.  // written: shared_phase_keys
 */
void networkFastEngineLayout(NetworkRun& run, const NetworkEpoch& ep, EpochPassA& pass_a);

/**
 * @brief Seam: each station's data rows, in parallel.
 * @param run      The run (written: the stations' births).
 * @param ep       The epoch, its shared columns registered.
 * @param assembly The epoch's assembly.  // written: the data rows
 */
void networkFastEngineRows(NetworkRun& run, const NetworkEpoch& ep, EpochAssembly& assembly);

/**
 * @brief Seam: the satellite clocks of the epoch, and their comparison with the network's.
 * @param run The run (written: the counters, the trace).
 * @param ep  The epoch, its rows built.
 */
void networkFastEngineSolve(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Seam: this epoch becomes the previous one.
 * @param run The run (written: the previous epoch's time).
 * @param ep  The epoch.
 */
void networkFastEngineClose(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Run-end report of the fast process (one row of kNetworkRunEndReports).
 * @param v The run-end view.
 * @return 0.
 */
int networkFastEngineRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
