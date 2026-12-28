#pragma once
/**
 * @file TraceFile.hpp
 * @brief How a trace file is opened: its first lines are written at once, and a file that cannot be opened costs its
 *        rows and not the run.
 */

#include <filesystem>
#include <fstream>
#include <string_view>

namespace spdlog { class logger; }

namespace GnssProcessor {

/**
 * @brief Opens a trace file, emptied if it exists, and writes its header; warns when it cannot be opened.
 *
 * The traces of the network's run (NetworkRunTraces::openAll), of its built-in user, of the real-time engine and of the
 * baseline's rovers are opened here.  Apart stand a file the run cannot do without (the replay's closed_loop_trace.csv,
 * whose owner ends the run), the network's live record, and the files of owners without a logger (the covariance audit,
 * the output age).  The folder must exist.
 *
 * @param out    The stream; it stays closed when the file cannot be opened, and its writers test it (@c if (out)).
 * @param path   The file.
 * @param log    The logger of the warning.
 * @param cannot The warning up to the path, for example "Network: failed to open ionosphere trace".
 * @param header The file's first lines, line ends included; empty when the caller writes them later.
 * @return Whether the file is open.
 */
bool openTraceFile(std::ofstream& out, const std::filesystem::path& path, spdlog::logger& log, std::string_view cannot,
                   std::string_view header);

}  // namespace GnssProcessor
