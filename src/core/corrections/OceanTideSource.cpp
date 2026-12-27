/**
 * @file OceanTideSource.cpp
 * @brief The names of the ocean tide loading sources, the check of the EOT20 grid and the line that counts the sources.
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
            case OceanTideSource::GridRefused:            return "EOT20 grid refused, zero displacement";
            case OceanTideSource::None:                   return "none, zero displacement";
        }
        return "unknown";
    }

    std::string oceanTideGridRefusal(const OtlStationCoefficients& coeffs, double bound_mm,
                                     const std::string& marker) {
        if (bound_mm <= 0.0) return {};
        const OtlGridDeparture departure = otlGridDeparture(coeffs);
        if (departure.within(bound_mm)) return {};
        return fmt::format("Ocean tide loading: the EOT20 grid is refused for marker '{}': its K2 is {:.1f} mm from {} of "
                           "S2, its P1 {:.1f} mm from {} of K1, the bound is {:g} mm "
                           "(model_corrections.otl_grid_max_departure_mm); no displacement is applied",
                           marker, departure.k2_mm, OTL_RATIO_K2_S2, departure.p1_mm, OTL_RATIO_P1_K1, bound_mm);
    }

    std::string oceanTideSourceLine(const std::vector<OceanTideStation>& stations) {
        std::size_t registry = 0, blq = 0, grid = 0, without_translation = 0, refused = 0, none = 0;
        std::string grid_names, refused_names, none_names;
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
                case OceanTideSource::GridRefused: ++refused; append(refused_names, s.name); break;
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
        line += fmt::format(", grid refused {}", refused);
        if (refused > 0) line += fmt::format(" (no displacement applied: {})", refused_names);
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
        const bool zero_displacement = count(OceanTideSource::None) + count(OceanTideSource::GridRefused) > 0;
        log->log(zero_displacement ? spdlog::level::warn : spdlog::level::info,
                 "{}{}", prefix, oceanTideSourceLine(stations));
    }

    void logOceanTideSource(const std::shared_ptr<spdlog::logger>& log, const std::string& prefix,
                            OceanTideSource source) {
        logOceanTideSources(log, prefix, { OceanTideStation{ "this receiver", source } });
    }

} // namespace GnssProcessor
