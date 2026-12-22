#pragma once
/**
 * @file StateText.hpp
 * @brief The text of a saved state: the comma-separated line, the strict field parsers, the time stamp and the
 *        replacement of the file in one step.
 *
 * Used by the state files (products/NetworkStateSnapshot, realtime/RtStateSnapshot), by the product emitter's block in them
 * and by the carried covariance's.  Some readers keep their own: the chain memory's and the station memory's blocks
 * (network/state/ChainMemory, StationMemory) the splitter and the number parsers, and the emitter its integer parser,
 * which refuses a value outside int.
 */
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace GnssProcessor {
namespace state_text {

/// @brief Split a line on ','.  The keys and values of the state files never contain commas (sat ids, RINEX signals,
///        "sat|signal" keys, state keys, ISO timestamps), so a plain split is exact.
/// @param line The line, without its end.
/// @return The fields, empty ones kept; one empty field for an empty line.
std::vector<std::string> splitCsv(const std::string& line);

/// @brief Strict full-consumption double parse (round-trips fmt's shortest form).
/// @param s The field.
/// @param v Out: the value; without meaning on failure.
/// @return False when the field is empty, when anything follows the number, or when the number is out of range.  Blanks
///         and a '+' before the number are accepted.
bool parseD(const std::string& s, double& v);

/// @brief Strict full-consumption signed-integer parse; parameters and return as @c parseD.
bool parseI(const std::string& s, long long& v);

/// @brief Strict full-consumption unsigned-integer parse; a field whose first character is '-' is refused.  Parameters and
///        return as @c parseD.
bool parseU(const std::string& s, unsigned long long& v);

/// @brief Strict 0/1 flag parse.
/// @param s The field.
/// @param v Out: the flag; untouched on failure.
/// @return False when the field is neither "0" nor "1".
bool parseB(const std::string& s, bool& v);

/// @brief Strict hex-uint64 parse (the config fingerprint); parameters and return as @c parseD.
bool parseHex64(const std::string& s, uint64_t& v);

/// @brief The UTC time now as "YYYY-MM-DDTHH:MM:SSZ".
std::string utcNowIso();

/**
 * @brief Put the finished temporary file in the place of @p path in one step.
 *
 * @param tmp  The complete, closed temporary file, beside @p path; removed when the replacement fails.
 * @param path The file to replace; it need not exist.
 * @param err  Out, optional: what failed.
 * @return True when @p path holds the new file.
 */
bool replaceFile(const std::filesystem::path& tmp, const std::filesystem::path& path, std::string* err);

} // namespace state_text
} // namespace GnssProcessor
