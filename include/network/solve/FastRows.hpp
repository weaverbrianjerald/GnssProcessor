#pragma once
/**
 * @file FastRows.hpp
 * @brief One epoch's fast solve on the network's own types: a station's data rows and the values the last finished
 *        network solve handed over, made into the fast solve's input (network/solve/FastSolve.hpp), and the solve over
 *        all stations.
 *
 * ### What becomes of a column
 *
 * | column | in the fast solve |
 * |---|---|
 * | satellite clock | solved |
 * | satellite phase or code bias | held as it is |
 * | receiver clock, slant ionosphere | solved |
 * | ambiguity | held, with the line of sight's covariance |
 * | phase colour | carried on from the solve's epoch: its value decays, its variance grows back to the stationary one |
 * | wet delay, inter-system bias, receiver bias, position | held, with its own variance |
 *
 * ### A row needs all its held values
 *
 * A row that reads a value the hand-over cannot give is left out and counted by reason (@ref FastRowsOut): a satellite or
 * signal the solve did not have, an ambiguity born or born again since, one the engine let go after the solve, one the
 * reader itself saw break later than the solve's arc began, one it has not tracked without a gap since the solve's epoch.
 * So a slip costs the rows of its signal until the next hand-over that knows it, and nothing else.
 *
 * ### Two readers
 *
 * A reader inside the engine that solved shares its parameters, and knows an ambiguity by its linearization point
 * (@ref FastReader, the default).  A reader in another process has its own history (@c FastReader::apart): it knows an
 * arc by its start, moves its own whole turns of wind-up into the held ambiguity, and takes a row only when the solve
 * used the same signal on that line of sight.  It carries an ambiguity from the solve's epoch to now over unbroken tracking only:
 * whether a signal slipped while it was away is a question to a carried level, and such a reader has none.
 */

#include "common/GnssIdentity.hpp"            // SatId, SatSignalId
#include "network/solve/FastSolve.hpp"

#include <map>
#include <vector>

namespace GnssProcessor {

struct NetStation;
struct NetworkKnobs;
struct StationAssembly;
struct SolveHandOver;

/// @brief Which of a hand-over's shared values are satellite clocks, formed once per hand-over.
struct FastClockIndex {
    std::vector<int>   clock_of_place;   ///< Place in the hand-over -> index among the clocks, or -1.
    std::vector<int>   place_of_clock;   ///< Index among the clocks -> place in the hand-over.
    std::vector<SatId> sat;              ///< The satellite of each clock.
};

/**
 * @brief The satellite clocks among a hand-over's shared values.
 * @param hand_over The hand-over.
 * @return Their index.
 */
FastClockIndex fastClockIndex(const SolveHandOver& hand_over);

/// @brief Data rows left out of the fast solve, by reason (a row counts under the first that applies).
struct FastRowsOut {
    long long no_shared{0};     ///< A satellite or signal without a value from the solve.
    long long no_local{0};      ///< A station value the solve did not have.
    long long born_again{0};    ///< An ambiguity or bias with another linearization point than at the solve.
    long long released{0};      ///< An ambiguity the engine let go after the solve.
    long long opened{0};        ///< An ambiguity the reader saw break after the solve's epoch: the next solve that saw it heals it.
    long long only_here{0};     ///< One it saw break before the solve's epoch, on an arc of the solve that is older: the engine did not see it.
    long long returned{0};      ///< One whose signal it has tracked without a gap only since after the solve's epoch (a reader apart).
    long long other_signal{0};  ///< A signal the solve did not use on this line of sight (a reader apart).
    long long no_windup{0};     ///< A satellite whose wind-up count the reader cannot compare (a reader apart).
    long long no_variance{0};   ///< A value whose variance the hand-over could not form.

    /// @brief Adds another count.
    /// @param o The other.
    void add(const FastRowsOut& o);
    /// @brief All of them.
    /// @return The sum.
    long long total() const {
        return no_shared + no_local + born_again + released + opened + only_here + returned + other_signal + no_windup + no_variance;
    }
};

/// @brief A phase signal's present stretch of tracking without a gap (continuous GPS seconds).
struct FastTracked {
    double since_s{-1.0};   ///< Its first epoch.
    double last_s{-1.0};    ///< Its last one so far.
};

/// @brief How a reader stands to the engine that made the hand-over (the file banner).
struct FastReader {
    bool apart{false};   ///< Another process: the members below are read.
    /// Per station index: the arcs that broke while the reader tracked them, and when (continuous GPS seconds).
    const std::vector<std::map<SatSignalId, double>>* broken{nullptr};
    /// Per station index: the whole turns of wind-up that the reader counts more than the solve did, at the solve's epoch.
    /// A satellite absent here cannot be compared.
    const std::vector<std::map<SatId, int>>* turns{nullptr};
    /// Per station index: the phase signals' present stretches.  Null: not asked (a signal absent here has none).
    const std::vector<std::map<SatSignalId, FastTracked>>* tracked{nullptr};
};

/// @brief One station's input to the fast solve, with what it came from.
struct FastStation {
    FastSolve::Station station;      ///< The input.
    std::vector<SatId> sat;          ///< The satellite of each line of sight.
    long long          rows{0};      ///< Its rows.
    FastRowsOut        out;          ///< The rows left out.
};

/**
 * @brief A station's input to the fast solve.
 * @param knobs        The run's knobs (the phase colour's time constant and variance).
 * @param st           The station (its parameter set).
 * @param R            Its data rows, split into shared and local columns.
 * @param place_of_col The place in the hand-over of each shared column of the epoch, or -1.
 * @param hand_over        The values of the last finished solve, both steps taken.
 * @param clocks       Its satellite clocks (@ref fastClockIndex).
 * @param station      The station's index.
 * @param now_s        The epoch (continuous GPS seconds).
 * @param reader       How the reader stands to the engine that made the hand-over.
 * @return The input; without a line of sight when the solve did not have the station.
 */
FastStation fastStation(const NetworkKnobs& knobs, const NetStation& st, const StationAssembly& R,
                        const std::vector<int>& place_of_col, const SolveHandOver& hand_over, const FastClockIndex& clocks,
                        int station, double now_s, const FastReader& reader = {});

/// @brief The fast solve of one epoch.
struct FastEpoch {
    FastSolve::Clocks                     clocks;     ///< The clocks' changes from the hand-over, in the order of the index.
    std::vector<FastStation>              stations;   ///< Per station index: its input.
    std::vector<FastSolve::StationStates> states;     ///< Per station index: its own values; empty unless asked for.
    long long   n_stations{0};                        ///< Stations that entered.
    long long   rows{0};                              ///< Their rows.
    FastRowsOut out;                                  ///< The rows left out.
};

/**
 * @brief The satellite clocks of one epoch with everything else held at the last finished solve.
 *
 * The stations' parts run in parallel, each on its own slot; the sum is serial and in station order, so the result does
 * not depend on the number of threads.
 * @param knobs        The run's knobs.
 * @param stations     The stations.
 * @param asm_res      Per station index: its data rows (a slot not @c ok is passed over).
 * @param place_of_col The place in the hand-over of each shared column of the epoch, or -1.
 * @param hand_over        The values of the last finished solve, both steps taken.
 * @param clocks       Its satellite clocks.
 * @param now_s        The epoch (continuous GPS seconds).
 * @param with_states  Also the stations' own values and residuals.
 * @param n_threads    Threads.
 * @param reader       How the reader stands to the engine that made the hand-over.
 * @return The solve.
 */
FastEpoch fastSolveEpoch(const NetworkKnobs& knobs, const std::vector<NetStation>& stations,
                         const std::vector<StationAssembly>& asm_res, const std::vector<int>& place_of_col,
                         const SolveHandOver& hand_over, const FastClockIndex& clocks, double now_s, bool with_states,
                         int n_threads, const FastReader& reader = {});

}  // namespace GnssProcessor
