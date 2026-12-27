#pragma once
/**
 * @file StationCommands.hpp
 * @brief The operator's commands to the station verdict (@c network.station_verdict_commands): a file read while the
 *        network runs.
 *
 * One command a line, its fields separated by commas:
 * @code
 *   <number>,out,<STATION>[,at=<GPS seconds>]
 *   <number>,return,<STATION>[,<x>,<y>,<z>[,confirmed]][,at=<GPS seconds>]
 * @endcode
 * Blank lines and lines starting with '#' are skipped, and a last line without its newline is not read yet (the file may
 * be being written).  The numbers grow: a command is applied once, in order, and a number at or under the last applied
 * one is skipped, also after a warm resume (the last number is in the station memory).  Without @c at a command is
 * applied at the next epoch; with it at the first epoch at or after that time (continuous GPS seconds, the week times
 * 604,800 plus the time of week), and the commands after it wait for it.
 *
 * - **out**: the station goes out by the verdict's out edge and is kept out until a @c return (final reason
 *   @c Operator: no retry, no proof).
 * - **return**: never a return at once: the station-user proves the station by the return's own rule
 *   (network/qc/StationReturn.hpp), and its count of failed retries starts again.  With a coordinate (ECEF, m, in the
 *   roster's convention, as @c network.stations gives it) that coordinate becomes the held one first, the one the
 *   station-user's settled position is compared with (its engine starts from the RINEX header's).  Settled within the
 *   floors, the station returns at it; a horizontal move is adopted at the learned position, and the event says the
 *   operator's coordinate was contradicted; an up-only offset returns the station at the operator's coordinate.
 *   With @c network.station_verdict_up_check an up-only offset over @c network.station_verdict_up_bar_m refuses the
 *   coordinate instead: the station stays out (final reason @c OperatorRefused, no retry) until the next command
 *   (network/qc/StationReturnChecks.hpp).
 * - **return with a coordinate and @c confirmed**: the operator's word on a refused coordinate.  Given again, the same
 *   to @ref kStationSameCoordinateM, it is taken: it is no longer under test, the station is proven once more (its
 *   data, not its height) and returns at it.  A confirmation is for the coordinate that was refused only: with another
 *   one, or for a station with none refused, the command is refused.
 *
 * Refused, counted and said once: a malformed line or one whose number does not grow, a station the run does not hold,
 * an @c out for a station already out by the operator, a @c return for a station that is in, a confirmation of a
 * coordinate that was not refused.  A command refused when due counts as applied, a line refused as read does not.
 *
 * Edges (events of @c network.trace_topology): @c sta_command (applied), @c sta_command_refused and
 * @c sta_operator_confirmed (a refused coordinate taken); the out edge is the verdict's @c sta_out.  Needs @c network.station_verdict_retry.  Empty path (default): nothing is read, every output
 * unchanged to the byte.
 */

#include <Eigen/Dense>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;
struct NetworkRunEndView;

/// A coordinate given again is the same one within this (m): the file's four decimals, and the reduction to the
/// antenna reference point, round far below it.
inline constexpr double kStationSameCoordinateM = 0.001;

/// One operator's command, as its line says it.
struct StationCommand {
    long long number{0};      ///< Its number: the commands are applied in growing order, each once.
    bool out{false};          ///< @c out; else @c return.
    std::string station;      ///< The station's name.
    std::optional<Eigen::Vector3d> ecef;   ///< @c return: the coordinate given (ECEF, m, the roster's convention).
    bool confirmed{false};    ///< @c return with a coordinate: the operator's word on one that was refused.
    double at_s{-1.0};        ///< The time it is applied at (continuous GPS seconds; -1: the next epoch).
};

/// A line of the command file, read.
struct StationCommandLine {
    bool skipped{false};                     ///< Blank or a comment.
    std::optional<StationCommand> command;   ///< The command, when the line is one.
    std::string why;                         ///< Else what is wrong with it.
};

/**
 * @brief Read one line of the command file.
 * @param line The line, without its newline (a carriage return at its end is ignored).
 * @return The command, a skipped line, or what is wrong with it.
 */
StationCommandLine parseStationCommand(const std::string& line);

/// The command file's state in a run (@c NetworkCarryState::station_commands).  @c last_number crosses a warm resume
/// in the station memory (one line @c SC); the rest starts again with the file.
struct StationCommandState {
    long long last_number{0};               ///< The last command applied (or refused).
    std::vector<StationCommand> pending;    ///< The commands read and not applied, in the file's order.
    std::set<std::string> refused_lines;    ///< The malformed lines already said.
    std::filesystem::file_time_type read_time{};   ///< The file's time when it was last read.
    std::uintmax_t read_size{0};            ///< Its size then.
    bool read_once{false};                  ///< The file has been read at least once.
    // The run's tallies, for the run-end report.
    long long n_reads{0};        ///< Readings of the file (its time or its size changed).
    long long n_out{0};          ///< @c out commands applied.
    long long n_return{0};       ///< @c return commands applied.
    long long n_coordinate{0};   ///< Of them, with a coordinate.
    long long n_refused{0};      ///< Commands and lines refused.
    std::vector<std::string> report;   ///< One line per command, for the run-end report.
};

/**
 * @brief The command file's lines not applied yet, from its text: the complete lines, in order.
 * @param text The file's text.
 * @param s    The state: @c pending is set; malformed lines not said before are returned.
 * @return What is wrong with each malformed line not said before.
 */
std::vector<std::string> stationCommandsRead(const std::string& text, StationCommandState& s);

/**
 * @brief The operator's commands of this epoch, before the way back's and the return's steps.
 *
 * Inert with an empty @c network.station_verdict_commands.  Writes the stations' verdict, a held coordinate a command
 * gives, the station-users, the state above and events.
 *
 * @param run The run.
 * @param ep  The epoch.
 */
void networkStationCommands(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief The run-end report of the operator's commands.
 * @param v The run-end view.
 * @return 0.
 */
int networkStationCommandsRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
