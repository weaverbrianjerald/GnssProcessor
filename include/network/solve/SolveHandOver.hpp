#pragma once
/**
 * @file SolveHandOver.hpp
 * @brief What one finished network solve hands on: its values, how sure they are, and what a reader needs to go on from
 *        them without the engine that made them.
 *
 * The reader is a second engine that solves the satellite clocks every second beside the whole solve every 30 s
 * (docs/cards/perf/TWE-TWO-ENGINES.md).
 *
 * ### One solve, whole
 *
 * A hand-over is the record of one solve and owns every value it holds: no pointer leads into the engine, so it may be
 * read while the next solve runs.  Values of two solves are never mixed, because satellite biases, ambiguities and
 * receiver biases move together when the network changes its phase frame.
 *
 * ### It is taken in two steps
 *
 * | step | when | what |
 * |---|---|---|
 * | @ref handOverValues | the solve is accepted | the values, the solution |
 * | @ref handOverSights | the end of the epoch | how sure they are, each arc's start, the wind-up, the whole numbers |
 *
 * The second needs the end of the epoch, because the post-fit screens (RAIM, the gross line-of-sight screen) may still let an arc
 * go, and the harvest writes when an arc's level was last let go.  Today both are taken there, one after the other.
 *
 * ### How sure a value is
 *
 * The reader holds a line of sight's ambiguities and its phase colour and solves the clocks and the slant ionosphere
 * itself.  So @ref HandOverSight::cov is the covariance of those held states with the slant ionosphere free and every
 * other state known, the station's as well as the network's: the inverse of the line of sight's own block of the
 * station's normal equations.  A young arc shows as unsure there, and an arc held at whole numbers as sure.  Left out
 * on purpose:
 *
 * - An error common to every station of a satellite (its phase bias) goes into the satellite clock the reader solves,
 *   as it goes into the clock of the solve itself.
 * - An error common to every satellite of a station goes into the receiver clock the reader solves.
 *
 * The block the leveling harvest keeps (@c PlHarvestBlock) has the satellites' values known but the station's common
 * states free, so its part of one line of sight still holds the second kind.
 */

#include "common/GnssIdentity.hpp"   // SatId, SignalId, ArcId
#include "common/ParamRef.hpp"       // ParamRef

#include <Eigen/Core>

#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace GnssProcessor {

struct NetworkEpoch;
struct NetworkRun;
struct NetworkRunEndView;
struct NetworkSolutionEpoch;

/// @brief A strict order of parameter references (every field), for the maps of this file.
struct ParamRefLess {
    /// @brief The order.
    /// @param a First reference.
    /// @param b Second reference.
    /// @return True when @p a orders before @p b.
    bool operator()(const ParamRef& a, const ParamRef& b) const;
};

/// @brief One local value of the solve.
struct HandOverValue {
    double value{0.0};    ///< The value (absolute).
    double x_lin{0.0};    ///< The state's linearization point then: another one later means it was born again.
    /// Its standard deviation, -1 when not formed.  A line of sight's own state: the root of its entry in
    /// @ref HandOverSight::cov.  A state of the whole station (wet delay, position, receiver bias): with the
    /// satellites' values known.
    double sigma{-1.0};
};

/// @brief One arc of a line of sight, as the engine that solved it cut it.
struct HandOverArc {
    SignalId signal{};         ///< The phase signal.
    /// When the arc's level was last let go: its birth, a slip's response or a screen's drop (continuous GPS seconds).
    /// -1: before this run began (a warm resume).  A reader that saw the arc break at a time s takes the value only
    /// when this is at or after s: the epoch of the solve alone does not say that the solve saw the break.  It is the
    /// later of the last epoch a slip test freed the arc (@ref networkSolveHandOverNote) and
    ///  - of an arc pinned as an edge of the phase datum's tree, the start of its admitted run in the arc ledger: it is
    ///    never harvested, and a carried entry it may still hold is left from its time as a chord;
    ///  - of any other arc, the last re-level of its carried entry.
    double   start_s{-1.0};
    /// A screen let the arc go after the solve, or, not pinned, nothing carries it on: the engine starts it anew at its
    /// next epoch.  The value is that of a phase the screen doubts, so a reader does not take it.  A pinned arc without a
    /// carried entry is held, and the best known of all.
    bool     released{false};
};

/// @brief What the solve knew of one line of sight beyond its values.
struct HandOverSight {
    std::vector<ParamRef>       ref;       ///< Its held states (ambiguities, phase colours), the order of @ref cov.
    Eigen::MatrixXd             cov;       ///< Their covariance (m^2; the file banner says given what); empty when not formed.
    std::vector<HandOverArc>    arcs;      ///< Its arcs, one per ambiguity.
    std::vector<SignalId>       code;      ///< The code signals of its data rows, a band's second one included.
    std::vector<SignalId>       phase;     ///< The phase signals of its data rows, a band's second one included.
    double windup_cyc{0.0};                ///< Accumulated phase wind-up in the values (cycles).
    double windup_s{-1.0};                 ///< The epoch it was last advanced to (continuous GPS seconds); -1: none kept.
};

/// @brief A pair of ambiguities the network holds at whole numbers of cycles.
struct HandOverLink {
    int       station{-1};    ///< Station index.
    SatId     sat{};          ///< The satellite.
    SignalId  signal_1{};     ///< First signal of the pair.
    SignalId  signal_2{};     ///< Second signal of the pair.
    long long n1{0};          ///< The whole number of the first (cycles).
    long long n2{0};          ///< The whole number of the second (cycles).
    /// When it was decided (continuous GPS seconds).  A decision binds from the next solve on, so at the
    /// hand-over's own epoch it is not yet in the values.
    double    decided_s{-1.0};
};

/// @brief What one finished network solve hands on (the file banner).
struct SolveHandOver {
    bool   valid{false};   ///< The values are in.
    double t_s{-1.0};      ///< The solve's epoch (continuous GPS seconds).
    std::vector<std::string> shared_label;                  ///< The shared columns' labels (NetworkEstimator::sharedColumnLabel).
    std::vector<double>      shared_value;                  ///< Their emitted values (absolute), in the same order.
    std::unordered_map<std::string, int> shared_place;      ///< Label -> its place in the two lists.
    std::vector<std::map<ParamRef, HandOverValue, ParamRefLess>> local;   ///< Per station index: every local state but those free at every epoch.
    std::shared_ptr<const NetworkSolutionEpoch> sol;        ///< The solution of that epoch as solved (before the emit), its one-time marks taken off.
    double sigma0{0.0};    ///< The solve's within-epoch sigma0, for the emit.
    // ---- The second step ----
    bool   complete{false};                                 ///< The two below and the deviations in @ref local are in.
    std::vector<std::map<SatId, HandOverSight>> sights;     ///< Per station index.
    std::vector<HandOverLink> links;                        ///< The pairs held at whole numbers.
};

/// @brief Counters of the hand-over's instrument (a base of NetworkServiceCounters); nothing in the solve reads them.
struct SolveHandOverCounters {
    long long sho_taken{0};             ///< Hand-overs taken and checked.
    long long sho_values{0};            ///< Their local values.
    long long sho_sights{0};            ///< Their lines of sight.
    long long sho_sights_no_cov{0};     ///< Of them, without a covariance (their block is not positive definite).
    long long sho_sights_no_windup{0};  ///< Of them, whose wind-up was not advanced to the solve's epoch.
    long long sho_arcs{0};              ///< Their arcs.
    long long sho_arcs_new{0};          ///< Of them, started at the solve's own epoch.
    long long sho_arcs_released{0};     ///< Of them, let go by a screen after the solve.
    long long sho_arcs_before{0};       ///< Of them, older than this run.
    long long sho_links{0};             ///< Pairs held at whole numbers.
    long long sho_rows{0};              ///< Data rows the values were put back into.
    double    sho_max_row_m{0.0};       ///< The largest difference of a row from the solve's own (m).
    double    sho_wall_ms{0.0};         ///< Time to take them.
    double    sho_max_wall_ms{0.0};     ///< The slowest.
    double    sho_max_bytes{0.0};       ///< The largest (bytes of numbers, labels left out).
    long long sho_arcs_pinned{0};       ///< Of them, pinned as edges of the phase datum's tree.
    double    sho_first_s{-1.0};        ///< The first epoch the note saw (continuous GPS seconds).
    std::map<ArcId, double> sho_freed_s;   ///< Arc -> the last epoch a slip test freed it (continuous GPS seconds).
    long long sho_files{0};             ///< Files written (network.solve_hand_over_dir).
    long long sho_files_failed{0};      ///< Hand-overs that could not be written.
    double    sho_file_ms{0.0};         ///< Time to write them.
    double    sho_max_file_ms{0.0};     ///< The slowest.
    std::vector<double> sho_if_sigma_m; ///< Per arc pair with a covariance: the sigma of its ionosphere-free held phase (m), every 10th hand-over.
};

/**
 * @brief First step: the values of the epoch's accepted solve and the solution, before the emit.
 *
 * Every shared value, and every local value but the receiver clock and the slant ionospheres, which are free at every
 * epoch.  Clears the second step's part.
 * @param run The network run.
 * @param ep  The epoch, its solve accepted and its solution prepared.
 * @param[out] hand_over The hand-over; @c valid is false afterwards when the epoch's solution does not fit the columns.
 */
void handOverValues(const NetworkRun& run, const NetworkEpoch& ep, SolveHandOver& hand_over);

/**
 * @brief Second step, at the end of the same epoch: how sure the values are, each arc's start and release, the signals
 *        of the rows, the wind-up and the whole numbers held.
 * @param run The network run, after the harvest and the post-fit screens.
 * @param ep  The epoch of the first step.
 * @param[in,out] hand_over The hand-over of the first step; @c complete is true afterwards when it is this epoch's.
 */
void handOverSights(const NetworkRun& run, const NetworkEpoch& ep, SolveHandOver& hand_over);

/**
 * @brief The standard deviation of the ionosphere-free combination of two held phases of a line of sight.
 * @param sight    The line of sight.
 * @param signal_1 First phase signal.
 * @param signal_2 Second phase signal.
 * @param gamma    Squared frequency of the first over that of the second.
 * @return The deviation (m), the line of sight's phase colour included; -1 when the sight has no covariance or
 *         lacks one of the ambiguities.
 */
double handOverIonoFreeSigma(const HandOverSight& sight, const SignalId& signal_1, const SignalId& signal_2,
                             double gamma);

/**
 * @brief Epoch observer, right after the slip scan: notes the arcs the slip tests freed at this epoch, for
 *        @ref HandOverArc::start_s.
 *
 * It stands before the solve, so an epoch whose solve is withheld counts too.  Runs when somebody takes hand-overs
 * (@c network.trace_solve_hand_over, @c network.solve_hand_over_dir, @c network.trace_fast_solve).
 * @param run The network run (written: the note).
 * @param ep  The epoch, its slip tests done.
 */
void networkSolveHandOverNote(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Epoch observer: takes a hand-over in both steps at the end of the epoch.  With @c network.solve_hand_over_dir it
 *        writes it as a file there (network/solve/SolveHandOverFile.hpp); with @c network.trace_solve_hand_over it puts the
 *        values back into the solve's own data rows by name and counts.  Nothing the solve or the product reads.
 *
 * The rows are the test: a label or a reference that stands for two columns, or a value under the wrong name, shows as
 * a row that differs from the solve's.
 * @param run The network run (written: the counters).
 * @param ep  The epoch.
 */
void networkSolveHandOverCheck(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Run-end report of @ref networkSolveHandOverCheck (one row of kNetworkRunEndReports).
 * @param v The run-end view.
 * @return 0.
 */
int networkSolveHandOverRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
