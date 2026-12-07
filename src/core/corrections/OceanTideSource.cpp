/**
 * @file OceanTideSource.cpp
 * @brief The names of the ocean tide loading sources and the line that counts them.
 */

#include "corrections/OceanTideSource.hpp"

#include <fmt/format.h>

#include <algorithm>

namespace GnssProcessor {

    const char* oceanTideSourceText(OceanTideSource source) {
        switch (source) {
            case OceanTideSource::Off:                    return "off";
            case OceanTideSource::Registry:               return "SIF";
            case OceanTideSource::BlqFile:                return "BLQ";
            case OceanTideSource::Grid:                   return "EOT20 grid (radial only)";
            case OceanTideSource::GridWithoutTranslation: return "EOT20 grid (radial only), diurnal translation removed";
            case OceanTideSource::None:                   return "none, zero displacement";
        }
        return "unknown";
    }

    std::string oceanTideSourceLine(const std::vector<OceanTideStation>& stations) {
        std::size_t registry = 0, blq = 0, grid = 0, without_translation = 0, none = 0;
        std::string grid_names, none_names;
        auto append = [](std::string& list, const std::string& name) {
            if (!list.empty()) list += ", ";
            list += name;
        };
        for (const OceanTideStation& s : stations) {
            switch (s.source) {
                case OceanTideSource::Off:      break;
                case OceanTideSource::Registry: ++registry; break;
                case OceanTideSource::BlqFile:  ++blq; break;
                case OceanTideSource::GridWithoutTranslation:
                    ++without_translation;
                    [[fallthrough]];
                case OceanTideSource::Grid:     ++grid; append(grid_names, s.name); break;
                case OceanTideSource::None:     ++none; append(none_names, s.name); break;
            }
        }
        std::string line = fmt::format("Ocean tide loading by source: registry {}, BLQ file {}, grid {}",
                                       registry, blq, grid);
        if (grid > 0)
            line += fmt::format(" (height only{}: {})",
                                without_translation > 0
                                    ? fmt::format(", diurnal translation removed at {}", without_translation)
                                    : std::string(),
                                grid_names);
        line += fmt::format(", none {}", none);
        if (none > 0) line += fmt::format(" (no displacement applied: {})", none_names);
        return line;
    }

    void logOceanTideSources(const std::shared_ptr<spdlog::logger>& log, const std::string& prefix,
                             const std::vector<OceanTideStation>& stations) {
        auto count = [&stations](OceanTideSource source) {
            return std::count_if(stations.begin(), stations.end(),
                                 [source](const OceanTideStation& s) { return s.source == source; });
        };
        if (!log || count(OceanTideSource::Off) == static_cast<std::ptrdiff_t>(stations.size())) return;
        log->log(count(OceanTideSource::None) > 0 ? spdlog::level::warn : spdlog::level::info,
                 "{}{}", prefix, oceanTideSourceLine(stations));
    }

    void logOceanTideSource(const std::shared_ptr<spdlog::logger>& log, const std::string& prefix,
                            OceanTideSource source) {
        logOceanTideSources(log, prefix, { OceanTideStation{ "this receiver", source } });
    }

} // namespace GnssProcessor
