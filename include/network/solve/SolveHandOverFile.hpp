#pragma once
/**
 * @file SolveHandOverFile.hpp
 * @brief A hand-over of a finished solve (network/solve/SolveHandOver.hpp) as a file: the way from the engine that
 *        solves the whole network to the one that solves the satellite clocks every second, two processes of this
 *        program (docs/cards/perf/TWE-TWO-ENGINES.md).
 *
 * ### The file
 *
 * | part | bytes |
 * |---|---|
 * | the mark "GNSSHOV" and a zero | 8 |
 * | version of the layout | 4 |
 * | length of the body | 8 |
 * | the body: every number as it lies in memory, so exact to the bit | |
 * | FNV-1a hash of the body | 8 |
 *
 * Both engines are the same program on the same machine: numbers lie as in memory and enumerations as their numbers, so
 * the version is raised when one of those enumerations is renumbered too.  A file whose mark, version, length or hash does not fit is
 * refused with the reason, and the reader's hand-over stays as it was.
 *
 * ### What a reader can rely on
 *
 * - **Never half a file.** It is written under a name ending in ".part" and renamed when whole.
 * - **Stations go by name.** The two engines may list them in another order or hold other ones.
 * - **One solve a file,** named by its epoch (@ref solveHandOverFileName), so a run on files can choose the hand-over of a
 *   set age and two runs read the same.
 *
 * Not in the file: the product solution (@c SolveHandOver::sol), which only the emit reads.  It is null after a read.
 */

#include "network/solve/SolveHandOver.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace GnssProcessor {

/// The version of the layout; raised with every change of it.
inline constexpr unsigned kSolveHandOverFileVersion = 1;

/// @brief What came of reading a hand-over.
struct SolveHandOverRead {
    bool        ok{false};             ///< The hand-over is in.
    std::string why;                   ///< Not ok: the reason.
    int         stations{0};           ///< Stations of the file that the reader has.
    int         stations_unknown{0};   ///< Stations of the file that the reader does not have; their values are left out.
};

/**
 * @brief The name of a hand-over's file.
 * @param t_s The solve's epoch (continuous GPS seconds).
 * @return "hand_over_<GPS week>_<time of week in ms, nine digits>.bin": in the order of time within a week.
 */
std::string solveHandOverFileName(double t_s);

/**
 * @brief The epochs of the hand-overs in a folder, by their files' names (@ref solveHandOverFileName).
 * @param folder The folder; one that is not there holds none.
 * @return Continuous GPS seconds, in the order of time.  A file still being written has another name and is not among them.
 */
std::vector<double> solveHandOverEpochs(const std::filesystem::path& folder);

/**
 * @brief Writes a complete hand-over.
 * @param file      The file; it appears whole or not at all.  Its folder has to exist.
 * @param hand_over The hand-over (@c valid and @c complete).
 * @param stations  The station names in the order of the hand-over's indices.
 * @param[out] why  The reason when it is not written.
 * @return True when the file is there.
 */
bool writeSolveHandOver(const std::filesystem::path& file, const SolveHandOver& hand_over, const std::vector<std::string>& stations,
                        std::string& why);

/**
 * @brief Reads a hand-over.
 * @param file      The file.
 * @param stations  The reader's own station names, in the order of its indices.
 * @param[out] hand_over The hand-over, its stations under the reader's indices; untouched when the file is refused.
 * @return What came of it.
 */
SolveHandOverRead readSolveHandOver(const std::filesystem::path& file, const std::vector<std::string>& stations,
                                    SolveHandOver& hand_over);

}  // namespace GnssProcessor
