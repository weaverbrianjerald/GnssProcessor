#pragma once

/**
 * @file OceanTideSource.hpp
 * @brief Which source serves a station's ocean tide loading, the check that refuses the EOT20 grid
 *        for a station, and the one line that counts the sources of a run.
 *
 * Model::Geometry::loadData() tries the sources in order (the Station Information File registry,
 * a BLQ file, the EOT20 load grid) and records the one that served the station. A station that
 * no source serves, or for which the grid is refused, gets zero displacement, an error of
 * centimetres at an ocean site that no residual of the run shows. The network set-up, the user
 * engine and the PPP pipeline therefore print the count of sources when the stations are built and
 * again at the run end, as a warning when a station has no displacement.
 */

#include "corrections/OceanTideModel.hpp"

#include <spdlog/spdlog.h>

#include <memory>
#include <string>
#include <vector>

namespace GnssProcessor {

    /// The source of one station's ocean tide loading coefficients.
    enum class OceanTideSource {
        Off,                      ///< No loading by choice: model_corrections.enable_ocean_tide_loading is off.
        Registry,                 ///< The Station Information File registry: height, east and north.
        BlqFile,                  ///< A BLQ file: height, east and north.
        Grid,                     ///< The EOT20 load grid: height only.
        GridWithoutTranslation,   ///< The EOT20 load grid with the diurnal translation taken out of its height.
        GridRefused,              ///< The EOT20 load grid fails its check at the station (model_corrections.otl_grid_max_departure_mm): zero displacement.
        None                      ///< Loading is on and no source serves the station: zero displacement.
    };

    /// One station of a run and the source of its ocean tide loading.
    struct OceanTideStation {
        std::string     name;                           ///< The name the line prints.
        OceanTideSource source{ OceanTideSource::Off }; ///< The source (Model::Geometry::oceanTideSource()).
    };

    /**
     * @brief The name of a source as the run-start line of one station prints it.
     * @param source The source.
     * @return A short text, for example "EOT20 grid (radial only)".
     */
    const char* oceanTideSourceText(OceanTideSource source);

    /**
     * @brief The warning with which the EOT20 grid is refused for a station: its height loading
     *        departs from that of a tide by more than a bound (otlGridDeparture()).
     * @param coeffs   The grid's coefficients at the station, as read.
     * @param bound_mm The bound, model_corrections.otl_grid_max_departure_mm; 0 refuses nothing and
     *                 computes nothing.
     * @param marker   The name of the station.
     * @return The warning; empty when the grid is taken.
     */
    std::string oceanTideGridRefusal(const OtlStationCoefficients& coeffs, double bound_mm,
                                     const std::string& marker);

    /**
     * @brief The count of sources as one line, naming the stations on the grid, those the grid is
     *        refused for and those without a source.
     *
     * For example "Ocean tide loading by source: registry 48, BLQ file 0, grid 1 (height only:
     * WARK00NZL), grid refused 0, none 1 (no displacement applied: GAMB00PYF)". A station whose
     * source is Off is not counted.
     *
     * @param stations The stations, in the order their names are printed.
     * @return The line, without a prefix.
     */
    std::string oceanTideSourceLine(const std::vector<OceanTideStation>& stations);

    /**
     * @brief Print oceanTideSourceLine(): a warning when a station has no source or the grid is
     *        refused for it, else at info level. Silent when the loading is off for every station.
     * @param log      The logger; a null one prints nothing.
     * @param prefix   Put in front of the line (for example "Network: ").
     * @param stations The stations.
     */
    void logOceanTideSources(const std::shared_ptr<spdlog::logger>& log, const std::string& prefix,
                             const std::vector<OceanTideStation>& stations);

    /**
     * @brief logOceanTideSources() for a run with one receiver.
     * @param log    The logger; a null one prints nothing.
     * @param prefix Put in front of the line (for example "[end of replay] ").
     * @param source The receiver's source.
     */
    void logOceanTideSource(const std::shared_ptr<spdlog::logger>& log, const std::string& prefix,
                            OceanTideSource source);

} // namespace GnssProcessor
