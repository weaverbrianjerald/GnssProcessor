/**
 * @file TraceFile.cpp
 * @brief The one opening of a trace file (logging/TraceFile.hpp).
 */

#include "logging/TraceFile.hpp"

#include <spdlog/spdlog.h>

namespace GnssProcessor {

bool openTraceFile(std::ofstream& out, const std::filesystem::path& path, spdlog::logger& log, std::string_view cannot,
                   std::string_view header) {
    out.open(path);
    if (!out) {
        log.warn("{} {}", cannot, path.string());
        return false;
    }
    out << header;
    return true;
}

}  // namespace GnssProcessor
