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
 *  1. @ref networkFastEngineNote: which arcs broke at this epoch, which signals are tracked, and every satellite's wind-up count;
 *  2. @ref networkFastEngineTake: the solve this epoch uses (below), and what has to be matched with it;
 *  3. @ref networkFastEngineLayout: the shared columns' keys, from the stations' own parameters;
 *  4. the shared columns' registration, the network's own;
 *  5. @ref networkFastEngineRows: each station's data rows and nothing else of its block;
 *  6. @ref networkFastEngineSolve: the clocks (network/solve/FastRows.hpp), compared with the network's where the
 *     hand-over of the same epoch is there;
 *  7. @ref networkFastEngineClose: this epoch becomes the previous one.
 *
 * ### The solve in use
 *
 * An epoch uses the newest solve that is at least @c network.fast_engine.age_s old by its epoch, and keeps it until the
 * next one is that old.  So a solve goes on through the epochs between two network epochs, and through one that is late,
 * withheld or unreadable, up to @c network.fast_engine.max_age_s; an epoch beyond that has no clocks.  The choice
 * follows the files' epochs and never the wall clock, so a run on files can be repeated.  What became of the solve is said for each epoch
 * (@ref FastSolveInUse).
 *
 * ### Breaks
 *
 * The slip scan is the network's own.  Its wide-lane test stands on two samples at the second epoch, so it waits after the start
 * (@c network.fast_engine.mw_wait_s), as it does in a network started from a saved state.
 * Each break gets a verdict at the first solve in use from its epoch on: the slow engine cut the arc too, or this process
 * alone, whose arc then stays out until the slow engine begins it anew.  An arc that breaks at every epoch waits with every one of
 * its breaks; one whose arc that solve does not have gets no verdict.
 *
 * ### What is matched
 *
 *  - An arc by its start: one that broke here while it was tracked needs an arc of the slow engine that began at or after the
 *    break.
 *  - An arc by its tracking: a held ambiguity is carried over unbroken tracking only, so a signal that came back, or that this
 *    process has had only since its own start, waits for a solve from then on.
 *  - The wind-up by whole turns: both processes count the same angle, from another start.
 *  - The receiver phase biases: the network's election creates them, so here they are created from the hand-over.
 */

#include "common/GnssIdentity.hpp"            // SatId, SatSignalId
#include "network/diag/FastSolveShadow.hpp"   // FastSolveShadowAge
#include "network/solve/FastRows.hpp"         // FastTracked
#include "network/solve/SolveHandOver.hpp"    // SolveHandOver

#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace GnssProcessor {

struct EpochAssembly;
struct EpochPassA;
struct NetworkEpoch;
struct NetworkFastProduct;   // network/emit/FastProduct.hpp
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

/// @brief What became of the solve in use at an epoch.
enum class FastSolveUse : unsigned char {
    None,      ///< No solve of a usable age has been there yet.
    TakenUp,   ///< A newer one is in use from this epoch on.
    GoesOn,    ///< The one of the epoch before; the next is not due yet.
    Missing,   ///< The one of the epoch before, although the next is due: late, withheld or unreadable.
    TooOld     ///< The last one is older than the limit: it is not used.
};

/// @brief The solve an epoch uses (what @ref networkFastEngineTake hands to the epoch's later stages).
struct FastSolveInUse {
    FastSolveUse use{FastSolveUse::None};   ///< What became of it.
    double t_s{-1.0};                       ///< Its epoch (continuous GPS seconds); the last one's when too old, -1 without one.
    std::vector<double> passed_s;           ///< @c TakenUp: the epochs of the solves between the last one and this one, never used.

    /// @brief Whether the epoch has values to hold.
    /// @return True unless there is no solve or it is too old.
    bool usable() const { return use == FastSolveUse::TakenUp || use == FastSolveUse::GoesOn || use == FastSolveUse::Missing; }
};

/// @brief A satellite clock of an epoch, with what stands behind it (what @ref networkFastEngineSolve hands on).
struct FastClock {
    SatId  sat;                ///< The satellite.
    double clock_m{0.0};       ///< The clock (m).
    double sigma_m{0.0};       ///< Its standard deviation against the level (m).
    int    stations{0};        ///< The stations that give it a phase row at this epoch.
    int    solve_stations{0};  ///< Those that did in the solve in use.
};

/// @brief A break of an arc that waits for its verdict.
struct FastBreak {
    double        t_s{0.0};   ///< Its epoch.
    std::uint16_t causes{0};  ///< The bits of what freed the arc.
};

/// @brief Run state of the fast process (NetworkCarryState::fast_engine, null in every other run).
struct NetworkFastEngineState {
    std::vector<std::string> names;                               ///< The stations' names, by index.
    double first_s{-1.0};                                         ///< This process's first epoch.
    double before_s{-1.0};                                        ///< The epoch before this one.
    std::vector<std::map<SatSignalId, double>> broken;            ///< Per station index: arcs that broke while tracked, and when.
    std::vector<std::multimap<SatSignalId, FastBreak>> unjudged;  ///< Per station index: the breaks that wait for their verdict.
    std::vector<std::map<SatSignalId, FastTracked>> tracked;      ///< Per station index: the phase signals' stretches without a gap.
    std::deque<FastWindUpCounts> windup;                          ///< The last epochs' counts, the newest first.
    std::vector<double> there;                                    ///< The epochs of the hand-over files, as last listed.
    double spacing_s{0.0};                                        ///< The shortest time between two of them; 0: not known.
    double looked_s{-1.0};                                        ///< The newest epoch whose file was looked at, taken up or not.
    FastHandOver held;                                            ///< The solve in use.
    FastHandOver same;                                            ///< The hand-over of this very epoch, where it is there: the comparison.
    std::shared_ptr<NetworkFastProduct> product;                  ///< The product it writes; null when none is asked for.
};

/// @brief Counters of the fast process (a base of NetworkServiceCounters).
struct FastEngineCounters {
    long long fe_epochs{0};               ///< Epochs that reached the solve.
    long long fe_solved{0};               ///< Of them, with clocks.
    long long fe_taken{0};                ///< Of them, those that took up a newer solve.
    long long fe_goes_on{0};              ///< Of them, on the solve of the epoch before, the next not due yet.
    long long fe_missing{0};              ///< Of them, on the solve of the epoch before, although the next was due.
    long long fe_too_old{0};              ///< Of them, without clocks: the last solve was beyond the limit.
    long long fe_none{0};                 ///< Of them, without clocks: no solve of a usable age had been there yet.
    long long fe_passed{0};               ///< Solves finished and never used.
    double    fe_oldest_s{0.0};           ///< The oldest solve an epoch used (s).
    long long fe_refused{0};              ///< Files that could not be read.
    std::string fe_refused_why;           ///< The first one's reason.
    long long fe_breaks{0};               ///< Breaks of arcs while tracked, each epoch's its own.
    long long fe_breaks_shared{0};        ///< Of them, those the slow engine cut too.
    long long fe_breaks_alone{0};         ///< Of them, those only this process cut.
    long long fe_turned{0};               ///< Lines of sight (per epoch) whose wind-up differed by whole turns.
    long long fe_phase_biases{0};         ///< Receiver phase biases created from a hand-over.
    double    fe_max_part_turn{0.0};      ///< The largest part of a turn left after whole turns: near 0, or the counts are not of one angle.
    FastSolveShadowAge fe_age;            ///< Against the network's clocks, the values of the solve in use.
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
 * @brief Seam: notes the arcs that the slip scan freed at this epoch, the signals tracked and every satellite's wind-up count.
 * @param run The run (written: the run state, the counters, how long the wide-lane test still waits).
 * @param ep  The epoch, its slip scan done.
 */
void networkFastEngineNote(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Seam: chooses the solve this epoch uses, and reads that of this epoch for the comparison; matches the wind-up;
 *        creates the receiver phase biases they hold; gives the breaks the solve can speak of their verdict.
 * @param run The run (written: the run state, the stations' parameter sets, the counters, the event trace).
 * @param ep  The epoch.
 * @return The solve in use.
 */
FastSolveInUse networkFastEngineTake(NetworkRun& run, const NetworkEpoch& ep);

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
 *
 * Columns of @c network_fast_clocks.csv: week, tow, solve_age_s (the age of the solve in use), sat, clock_m, sigma_mm,
 * stations (those that give it a phase row), solve_stations (those that did in the solve).
 * @param run    The run (written: the counters, the traces).
 * @param ep     The epoch, its rows built.
 * @param in_use What @ref networkFastEngineTake returned.
 * @return The clocks on the solve in use; none where the epoch has none.
 */
std::vector<FastClock> networkFastEngineSolve(NetworkRun& run, const NetworkEpoch& ep, const FastSolveInUse& in_use);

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
